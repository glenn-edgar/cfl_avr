/*
 * cfl_main_heartbeat_avr.c — heartbeat app on the ATmega328P board layer.
 *
 * Two auto-start chains, driven by the board's 1 kHz tick:
 *   chain 0 "heartbeat" : ONE_SHOT(HB print) -> TIME_DELAY(1000ms) -> RESET_SELF
 *   chain 1 "led_blink" : ONE_SHOT(LED tog)  -> TIME_DELAY(250ms)  -> RESET_SELF
 * => "HB n" once per second over USART, LED toggles at 2 Hz on PB5/D13.
 *
 * Only the module table + user-fn bodies live here; all chip glue is in
 * cfl_board_atmega328.c. Build: `make heartbeat-avr` / `make flash-heartbeat`.
 */

#include <avr/pgmspace.h>
#include <stdio.h>
#include <stdint.h>

#include "../include/cfl_engine.h"
#include "../include/cfl_progmem.h"
#include "../include/cfl_board_atmega328.h"

/* ---- user functions ---- */
static uint16_t g_hb_count = 0;

static cfl_status_t send_heartbeat(cfl_engine_t* eng, uint8_t node_idx,
                                   uint8_t event_id, uint16_t event_data)
{
    (void)eng; (void)node_idx; (void)event_data;
    if (event_id != CFL_EVENT_INIT) return CFL_CONTINUE;  /* ONE_SHOT: INIT only */
    g_hb_count++;
    printf_P(PSTR("HB %u\n"), g_hb_count);
    return CFL_CONTINUE;
}

static cfl_status_t toggle_led(cfl_engine_t* eng, uint8_t node_idx,
                               uint8_t event_id, uint16_t event_data)
{
    (void)eng; (void)node_idx; (void)event_data;
    if (event_id != CFL_EVENT_INIT) return CFL_CONTINUE;
    cfl_board_led_toggle();
    return CFL_CONTINUE;
}

/* ---- compiled program (PROGMEM) ---- */
enum { FN_SEND_HEARTBEAT = 0, FN_TOGGLE_LED = 1 };

static const cfl_user_fn_t hb_user_fns[] = {
    [FN_SEND_HEARTBEAT] = send_heartbeat,
    [FN_TOGGLE_LED]     = toggle_led
};

static const PROGMEM uint16_t hb_params[] = {
    1000,  /* off 0: heartbeat period (ms)        */
    250    /* off 1: LED half-period (ms) -> 2 Hz */
};

static const PROGMEM cfl_node_desc_t hb_nodes[] = {
    /* chain 0 — heartbeat (nodes 0..2) */
    { CFL_KIND_ONE_SHOT,   FN_SEND_HEARTBEAT, CFL_FN_NONE, 0, 0 },
    { CFL_KIND_TIME_DELAY, CFL_FN_NONE,       CFL_FN_NONE, 1, 0 },
    { CFL_KIND_RESET_SELF, CFL_FN_NONE,       CFL_FN_NONE, 0, 0 },
    /* chain 1 — led_blink (nodes 3..5) */
    { CFL_KIND_ONE_SHOT,   FN_TOGGLE_LED,     CFL_FN_NONE, 0, 0 },
    { CFL_KIND_TIME_DELAY, CFL_FN_NONE,       CFL_FN_NONE, 1, 1 },
    { CFL_KIND_RESET_SELF, CFL_FN_NONE,       CFL_FN_NONE, 0, 0 }
};

static const PROGMEM cfl_chain_desc_t hb_chains[] = {
    {  0,    3,    1,    0 },   /* heartbeat */
    {  3,    3,    1,    0 }    /* led_blink */
};

static const cfl_module_t hb_module = {
    .chains        = hb_chains,
    .nodes         = hb_nodes,
    .params_pool   = hb_params,
    .user_fns      = hb_user_fns,
    .chain_count   = 2,
    .node_count    = 6,
    .user_fn_count = 2
};

/* ---- engine RAM ---- */
#define N_CHAINS 2
#define N_NODES  6
static uint8_t  ce[(N_CHAINS + 7) / 8];
static uint8_t  ne[(N_NODES  + 7) / 8];
static uint8_t  ni[(N_NODES  + 7) / 8];
static uint16_t ns[N_NODES];

static cfl_engine_t engine = {
    .module           = &hb_module,
    .chain_enable     = ce,
    .node_enable      = ne,
    .node_initialized = ni,
    .node_scratch     = ns,
    .panic            = cfl_board_panic
};

int main(void)
{
    cfl_board_init("heartbeat");
    cfl_engine_init(&engine);
    cfl_board_run(&engine);   /* never returns */
    return 0;
}
