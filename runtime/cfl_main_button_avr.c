/*
 * cfl_main_button_avr.c — digital input via the INT0 external interrupt.
 *
 * Wiring (one jumper, no other parts): button — or just a wire — from D2 to GND.
 * D2/PD2 is configured as input with the internal pull-up, so it idles HIGH and
 * a tap to GND is a falling edge = a "press".
 *
 * Flow:
 *   ISR(INT0_vect) masks INT0 (hardware debounce) and pushes EVENT_BUTTON via
 *   the ISR-safe path. The handler chain toggles the on-board LED + prints, then
 *   enables the "rearm" chain, which waits 200 ms and re-enables INT0 — so
 *   contact bounce during the window is ignored.
 *
 *   chain 0 "handler" (auto_start): M_CALL(on_button)
 *   chain 1 "rearm"   (enabled by a press):
 *       TIME_DELAY(200ms) -> ONE_SHOT(rearm_int0) -> TERMINATE_SELF
 *
 * Serial shows "BUTTON #n  LED=on/off" on each debounced press; the on-board
 * LED (D13) toggles too.
 *
 * Build: `make button-avr` / `make flash-button`.
 */

#include <avr/io.h>
#include <avr/interrupt.h>
#include <avr/pgmspace.h>
#include <stdio.h>
#include <stdint.h>

#include "../include/cfl_engine.h"
#include "../include/cfl_progmem.h"
#include "../include/cfl_board_atmega328.h"

#define EVENT_BUTTON  (CFL_EVENT_USER_BASE + 0)

enum { CH_HANDLER = 0, CH_REARM = 1, CH_COUNT = 2 };
enum { FN_ON_BUTTON = 0, FN_REARM_INT0 = 1 };

static uint16_t g_presses = 0;
static uint8_t  g_led     = 0;

/* M_CALL: runs on every event; acts only on EVENT_BUTTON. */
static cfl_status_t on_button(cfl_engine_t* eng, uint8_t node_idx,
                              uint8_t event_id, uint16_t event_data)
{
    (void)node_idx; (void)event_data;
    if (event_id != EVENT_BUTTON) return CFL_CONTINUE;
    g_presses++;
    g_led ^= 1;
    cfl_board_led_set(g_led);
    printf_P(PSTR("BUTTON #%u  LED=%s\n"), g_presses, g_led ? "on" : "off");
    cfl_chain_enable(eng, CH_REARM);   /* start the 200 ms debounce re-arm */
    return CFL_CONTINUE;
}

/* ONE_SHOT: re-enable INT0 after the debounce delay. */
static cfl_status_t rearm_int0(cfl_engine_t* eng, uint8_t node_idx,
                               uint8_t event_id, uint16_t event_data)
{
    (void)eng; (void)node_idx; (void)event_data;
    if (event_id != CFL_EVENT_INIT) return CFL_CONTINUE;
    EIFR  = _BV(INTF0);    /* drop any edge latched while masked */
    EIMSK |= _BV(INT0);
    return CFL_CONTINUE;
}

static const cfl_user_fn_t btn_user_fns[] = {
    [FN_ON_BUTTON]  = on_button,
    [FN_REARM_INT0] = rearm_int0
};

static const PROGMEM uint16_t btn_params[] = {
    200   /* off 0: debounce / re-arm delay (ms) */
};

#define NODE(kind, fn, count, off) \
    { (uint8_t)(kind), (fn), CFL_FN_NONE, (count), (off) }

static const PROGMEM cfl_node_desc_t btn_nodes[] = {
    /* chain 0 — handler */
    NODE(CFL_KIND_M_CALL,        FN_ON_BUTTON,  0, 0),  /* 0 */
    /* chain 1 — rearm */
    NODE(CFL_KIND_TIME_DELAY,    CFL_FN_NONE,   1, 0),  /* 1 */
    NODE(CFL_KIND_ONE_SHOT,      FN_REARM_INT0, 0, 0),  /* 2 */
    NODE(CFL_KIND_TERMINATE_SELF, CFL_FN_NONE,  0, 0)   /* 3 */
};

static const PROGMEM cfl_chain_desc_t btn_chains[] = {
    { 0, 1, 1, 0 },   /* handler — auto_start          */
    { 1, 3, 0, 0 }    /* rearm   — enabled by a press  */
};

static const cfl_module_t btn_module = {
    .chains        = btn_chains,
    .nodes         = btn_nodes,
    .params_pool   = btn_params,
    .user_fns      = btn_user_fns,
    .chain_count   = CH_COUNT,
    .node_count    = 4,
    .user_fn_count = 2
};

#define N_CHAINS 2
#define N_NODES  4
static uint8_t  ce[(N_CHAINS + 7) / 8];
static uint8_t  ne[(N_NODES  + 7) / 8];
static uint8_t  ni[(N_NODES  + 7) / 8];
static uint16_t ns[N_NODES];

static cfl_engine_t engine = {
    .module           = &btn_module,
    .chain_enable     = ce,
    .node_enable      = ne,
    .node_initialized = ni,
    .node_scratch     = ns,
    .panic            = cfl_board_panic
};

ISR(INT0_vect)
{
    EIMSK &= (uint8_t)~_BV(INT0);   /* mask: debounce until rearm re-enables */
    cfl_send_event_isr(&engine, EVENT_BUTTON, 0);
}

static void button_init(void)
{
    DDRD  &= (uint8_t)~_BV(PD2);    /* D2 = input            */
    PORTD |= _BV(PD2);              /* enable internal pull-up */
    EICRA  = (EICRA & ~_BV(ISC00)) | _BV(ISC01);  /* INT0 on falling edge */
    EIFR   = _BV(INTF0);
    EIMSK |= _BV(INT0);
}

int main(void)
{
    cfl_board_init("button");
    button_init();
    printf_P(PSTR("press a button / jumper D2->GND\n"));
    cfl_engine_init(&engine);
    cfl_board_run(&engine);   /* never returns */
    return 0;
}
