/*
 * cfl_main_isr_events_avr.c — ISR-safe event push on real hardware.
 *
 * Faithful AVR version of the "Modbus-RX-in-ISR" pattern: the USART0 RX
 * interrupt decodes an incoming byte and pushes a user event (EVENT_RX_FRAME)
 * straight into the engine queue via cfl_send_event_isr() — no cli/sei, because
 * the ISR is already atomic. The main-context pump drains the queue and
 * delivers it to the listener chain. Send any byte to the board's serial port
 * to fire a frame event.
 *
 * Chain 0 (listener, always on):
 *   node 0  M_CALL(rx_listener) — prints on EVENT_RX_FRAME, idle otherwise
 * Chain 1 (heartbeat, parallel):
 *   node 1  ONE_SHOT(beat) -> node 2 TIME_DELAY(1000ms) -> node 3 RESET_SELF
 *
 * Serial shows HEARTBEAT #n every second, with RX_FRAME lines appearing
 * whenever a byte is received — proving the ISR push interleaves with the
 * timer-driven heartbeat.
 *
 * Build: `make isr-events-avr` / `make flash-isr_events`.
 */

#include <avr/io.h>
#include <avr/interrupt.h>
#include <avr/pgmspace.h>
#include <stdio.h>
#include <stdint.h>

#include "../include/cfl_engine.h"
#include "../include/cfl_progmem.h"
#include "../include/cfl_board_atmega328.h"

#define EVENT_RX_FRAME  (CFL_EVENT_USER_BASE + 0)

static uint16_t g_rx_count   = 0;
static uint16_t g_beat_count = 0;

static cfl_status_t rx_listener(cfl_engine_t* eng, uint8_t node_idx,
                                uint8_t event_id, uint16_t event_data)
{
    (void)eng; (void)node_idx;
    if (event_id == EVENT_RX_FRAME) {
        g_rx_count++;
        printf_P(PSTR("RX_FRAME data=0x%04x (count=%u)\n"), event_data, g_rx_count);
    }
    return CFL_CONTINUE;
}

static cfl_status_t beat(cfl_engine_t* eng, uint8_t node_idx,
                         uint8_t event_id, uint16_t event_data)
{
    (void)eng; (void)node_idx; (void)event_data;
    if (event_id != CFL_EVENT_INIT) return CFL_CONTINUE;
    g_beat_count++;
    printf_P(PSTR("HEARTBEAT (#%u)\n"), g_beat_count);
    return CFL_CONTINUE;
}

enum { FN_RX_LISTENER = 0, FN_BEAT = 1 };

static const cfl_user_fn_t isr_user_fns[] = {
    [FN_RX_LISTENER] = rx_listener,
    [FN_BEAT]        = beat
};

static const PROGMEM uint16_t isr_params[] = {
    1000   /* off 0: heartbeat TIME_DELAY target (ms) */
};

#define NODE(kind, fn, count, off) \
    { (uint8_t)(kind), (fn), CFL_FN_NONE, (count), (off) }

static const PROGMEM cfl_node_desc_t isr_nodes[] = {
    NODE(CFL_KIND_M_CALL,     FN_RX_LISTENER, 0, 0),  /* 0 */
    NODE(CFL_KIND_ONE_SHOT,   FN_BEAT,        0, 0),  /* 1 */
    NODE(CFL_KIND_TIME_DELAY, CFL_FN_NONE,    1, 0),  /* 2 */
    NODE(CFL_KIND_RESET_SELF, CFL_FN_NONE,    0, 0)   /* 3 */
};

static const PROGMEM cfl_chain_desc_t isr_chains[] = {
    {  0, 1, 1, 0 },   /* listener  — auto_start */
    {  1, 3, 1, 0 }    /* heartbeat — auto_start */
};

static const cfl_module_t isr_module = {
    .chains        = isr_chains,
    .nodes         = isr_nodes,
    .params_pool   = isr_params,
    .user_fns      = isr_user_fns,
    .chain_count   = 2,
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
    .module           = &isr_module,
    .chain_enable     = ce,
    .node_enable      = ne,
    .node_initialized = ni,
    .node_scratch     = ns,
    .panic            = cfl_board_panic
};

/* Real USART0 RX ISR — the "Modbus ISR". Already atomic, so use the ISR-safe
 * push. Reading UDR0 clears the RXC flag. */
ISR(USART_RX_vect)
{
    uint8_t b = UDR0;
    cfl_send_event_isr(&engine, EVENT_RX_FRAME, (uint16_t)b);
}

int main(void)
{
    cfl_board_init("isr_events");
    /* The board brought up USART0 as TX-only; add RX + RX-complete interrupt
     * so incoming bytes drive EVENT_RX_FRAME. */
    UCSR0B |= _BV(RXEN0) | _BV(RXCIE0);

    cfl_engine_init(&engine);
    cfl_board_run(&engine);   /* enables interrupts, never returns */
    return 0;
}
