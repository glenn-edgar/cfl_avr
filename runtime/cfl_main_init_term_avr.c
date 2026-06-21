/*
 * cfl_main_init_term_avr.c — INIT_TERM session-scope RAII on hardware.
 *
 * Chain 0 (session, auto_start):
 *   node 0  INIT_TERM(acquire_workers / release_workers, [W_A, W_B])
 *   node 1  TIME_DELAY(4000ms)   — session lifetime
 *   node 2  M_CALL(halt_session) — TICK -> TERMINATE the chain
 *                                  -> INIT_TERM TERMINATE fires release
 * Chain 1/2 (worker A / B, enabled by ACQUIRE, not auto_start):
 *   ONE_SHOT(print) -> TIME_DELAY(500ms) -> RESET_SELF   (prints at 2 Hz)
 *
 * On boot: ACQUIRE [1,2] enables both workers; they print WORKER A/B at ~2 Hz
 * for ~4 s; then HALT_SESSION + RELEASE [1,2] disables them (reverse-order
 * TERMINATE sweep) and the board goes quiet. Re-opening the serial port resets
 * the board, replaying the whole acquire/work/release lifecycle.
 *
 * Build: `make init-term-avr` / `make flash-init_term`.
 */

#include <avr/pgmspace.h>
#include <stdio.h>
#include <stdint.h>

#include "../include/cfl_engine.h"
#include "../include/cfl_progmem.h"
#include "../include/cfl_board_atmega328.h"

enum { CHAIN_SESSION = 0, CHAIN_WORKER_A = 1, CHAIN_WORKER_B = 2, CHAIN_COUNT = 3 };
enum { FN_ACQUIRE = 0, FN_RELEASE = 1, FN_HALT_SESSION = 2, FN_PRINT_A = 3, FN_PRINT_B = 4 };

static cfl_status_t acquire_workers(cfl_engine_t* eng, uint8_t node_idx,
                                    uint8_t event_id, uint16_t event_data)
{
    (void)event_data;
    if (event_id != CFL_EVENT_INIT) return CFL_CONTINUE;
    uint8_t pc = cfl_node_param_count(eng, node_idx);
    printf_P(PSTR("ACQUIRE ["));
    for (uint8_t i = 0; i < pc; i++) {
        uint8_t cid = (uint8_t)cfl_node_param(eng, node_idx, i);
        printf_P(PSTR("%s%u"), i ? "," : "", cid);
        cfl_chain_enable(eng, cid);
    }
    printf_P(PSTR("]\n"));
    return CFL_CONTINUE;
}

static cfl_status_t release_workers(cfl_engine_t* eng, uint8_t node_idx,
                                    uint8_t event_id, uint16_t event_data)
{
    (void)event_data;
    if (event_id != CFL_EVENT_TERMINATE) return CFL_CONTINUE;
    uint8_t pc = cfl_node_param_count(eng, node_idx);
    printf_P(PSTR("RELEASE ["));
    for (uint8_t i = 0; i < pc; i++) {
        uint8_t cid = (uint8_t)cfl_node_param(eng, node_idx, i);
        printf_P(PSTR("%s%u"), i ? "," : "", cid);
        cfl_chain_disable(eng, cid);
    }
    printf_P(PSTR("]\n"));
    return CFL_CONTINUE;
}

static cfl_status_t halt_session(cfl_engine_t* eng, uint8_t node_idx,
                                 uint8_t event_id, uint16_t event_data)
{
    (void)eng; (void)node_idx; (void)event_data;
    if (event_id == CFL_EVENT_INIT) {
        printf_P(PSTR("HALT_SESSION\n"));
        return CFL_CONTINUE;
    }
    if (event_id == CFL_EVENT_TERMINATE) return CFL_CONTINUE;
    return CFL_TERMINATE;   /* first TICK after INIT: end the chain */
}

static cfl_status_t print_a(cfl_engine_t* eng, uint8_t node_idx,
                            uint8_t event_id, uint16_t event_data)
{
    (void)eng; (void)node_idx; (void)event_data;
    if (event_id != CFL_EVENT_INIT) return CFL_CONTINUE;
    printf_P(PSTR("WORKER A\n"));
    return CFL_CONTINUE;
}

static cfl_status_t print_b(cfl_engine_t* eng, uint8_t node_idx,
                            uint8_t event_id, uint16_t event_data)
{
    (void)eng; (void)node_idx; (void)event_data;
    if (event_id != CFL_EVENT_INIT) return CFL_CONTINUE;
    printf_P(PSTR("WORKER B\n"));
    return CFL_CONTINUE;
}

static const cfl_user_fn_t it_user_fns[] = {
    [FN_ACQUIRE]      = acquire_workers,
    [FN_RELEASE]      = release_workers,
    [FN_HALT_SESSION] = halt_session,
    [FN_PRINT_A]      = print_a,
    [FN_PRINT_B]      = print_b
};

static const PROGMEM uint16_t it_params[] = {
    CHAIN_WORKER_A, CHAIN_WORKER_B,   /* off 0..1: INIT_TERM chain ids   */
    4000,                              /* off 2: session TIME_DELAY (ms)  */
    500                                /* off 3: worker TIME_DELAY (ms)   */
};

#define NODE(kind, fn1, fn2, count, off) \
    { (uint8_t)(kind), (fn1), (fn2), (count), (off) }

static const PROGMEM cfl_node_desc_t it_nodes[] = {
    /* chain 0 — session */
    NODE(CFL_KIND_INIT_TERM,  FN_ACQUIRE,      FN_RELEASE,  2, 0),  /* 0 */
    NODE(CFL_KIND_TIME_DELAY, CFL_FN_NONE,     CFL_FN_NONE, 1, 2),  /* 1 */
    NODE(CFL_KIND_M_CALL,     FN_HALT_SESSION, CFL_FN_NONE, 0, 0),  /* 2 */

    /* chain 1 — worker A */
    NODE(CFL_KIND_ONE_SHOT,   FN_PRINT_A,      CFL_FN_NONE, 0, 0),  /* 3 */
    NODE(CFL_KIND_TIME_DELAY, CFL_FN_NONE,     CFL_FN_NONE, 1, 3),  /* 4 */
    NODE(CFL_KIND_RESET_SELF, CFL_FN_NONE,     CFL_FN_NONE, 0, 0),  /* 5 */

    /* chain 2 — worker B */
    NODE(CFL_KIND_ONE_SHOT,   FN_PRINT_B,      CFL_FN_NONE, 0, 0),  /* 6 */
    NODE(CFL_KIND_TIME_DELAY, CFL_FN_NONE,     CFL_FN_NONE, 1, 3),  /* 7 */
    NODE(CFL_KIND_RESET_SELF, CFL_FN_NONE,     CFL_FN_NONE, 0, 0)   /* 8 */
};

static const PROGMEM cfl_chain_desc_t it_chains[] = {
    {  0, 3, 1, 0 },   /* session  — auto_start */
    {  3, 3, 0, 0 },   /* worker A — enabled by ACQUIRE */
    {  6, 3, 0, 0 }    /* worker B — enabled by ACQUIRE */
};

static const cfl_module_t it_module = {
    .chains        = it_chains,
    .nodes         = it_nodes,
    .params_pool   = it_params,
    .user_fns      = it_user_fns,
    .chain_count   = CHAIN_COUNT,
    .node_count    = 9,
    .user_fn_count = 5
};

#define N_CHAINS 3
#define N_NODES  9
static uint8_t  ce[(N_CHAINS + 7) / 8];
static uint8_t  ne[(N_NODES  + 7) / 8];
static uint8_t  ni[(N_NODES  + 7) / 8];
static uint16_t ns[N_NODES];

static cfl_engine_t engine = {
    .module           = &it_module,
    .chain_enable     = ce,
    .node_enable      = ne,
    .node_initialized = ni,
    .node_scratch     = ns,
    .panic            = cfl_board_panic
};

int main(void)
{
    cfl_board_init("init_term");
    cfl_engine_init(&engine);
    cfl_board_run(&engine);   /* never returns */
    return 0;
}
