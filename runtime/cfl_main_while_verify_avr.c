/*
 * cfl_main_while_verify_avr.c — WHILE + continuous VERIFY on hardware.
 *
 * Single auto-start chain (same shape as tests/while_verify):
 *   node 0  ONE_SHOT(reset_counter)
 *   node 1  WHILE(wait_for_3)     — CONTINUE while counting, DISABLE at 3
 *   node 2  VERIFY(verify_is_3)   — continuous monitor; counter must stay 3
 *   node 3  ONE_SHOT(print_pass)
 *   node 4  TIME_DELAY(1000ms)    — pace one PASS per second
 *   node 5  RESET_SELF            — restart the cycle
 *
 * The WHILE counts 3 ticks (~3 ms) then PASS prints; TIME_DELAY then holds for
 * ~1 s so the loop repeats at ~1 Hz. Serial shows a short WHILE burst + PASS #n
 * each second, forever.
 *
 * Build: `make while-verify-avr` / `make flash-while_verify`.
 */

#include <avr/pgmspace.h>
#include <stdio.h>
#include <stdint.h>

#include "../include/cfl_engine.h"
#include "../include/cfl_progmem.h"
#include "../include/cfl_board_atmega328.h"

static int      g_counter = 0;
static uint16_t g_passes  = 0;

static cfl_status_t reset_counter(cfl_engine_t* eng, uint8_t node_idx,
                                  uint8_t event_id, uint16_t event_data)
{
    (void)eng; (void)node_idx; (void)event_data;
    if (event_id != CFL_EVENT_INIT) return CFL_CONTINUE;
    g_counter = 0;
    printf_P(PSTR("reset counter -> 0\n"));
    return CFL_CONTINUE;
}

/* WHILE polls this each event: CONTINUE while counting, DISABLE when done. */
static cfl_status_t wait_for_3(cfl_engine_t* eng, uint8_t node_idx,
                               uint8_t event_id, uint16_t event_data)
{
    (void)eng; (void)node_idx; (void)event_data; (void)event_id;
    if (g_counter >= 3) {
        printf_P(PSTR("WHILE exit (counter=%d)\n"), g_counter);
        return CFL_DISABLE;
    }
    g_counter++;
    printf_P(PSTR("WHILE poll (counter=%d)\n"), g_counter);
    return CFL_CONTINUE;
}

/* VERIFY (continuous): OK -> CONTINUE; anything else -> engine RESETs chain. */
static cfl_status_t verify_is_3(cfl_engine_t* eng, uint8_t node_idx,
                                uint8_t event_id, uint16_t event_data)
{
    (void)eng; (void)node_idx; (void)event_data; (void)event_id;
    if (g_counter == 3) return CFL_CONTINUE;
    printf_P(PSTR("VERIFY FAIL (counter=%d) -> chain reset\n"), g_counter);
    return CFL_TERMINATE;
}

static cfl_status_t print_pass(cfl_engine_t* eng, uint8_t node_idx,
                               uint8_t event_id, uint16_t event_data)
{
    (void)eng; (void)node_idx; (void)event_data;
    if (event_id != CFL_EVENT_INIT) return CFL_CONTINUE;
    g_passes++;
    printf_P(PSTR("PASS #%u\n"), g_passes);
    return CFL_CONTINUE;
}

enum { FN_RESET_COUNTER = 0, FN_WAIT_FOR_3 = 1, FN_VERIFY_IS_3 = 2, FN_PRINT_PASS = 3 };

static const cfl_user_fn_t wv_user_fns[] = {
    [FN_RESET_COUNTER] = reset_counter,
    [FN_WAIT_FOR_3]    = wait_for_3,
    [FN_VERIFY_IS_3]   = verify_is_3,
    [FN_PRINT_PASS]    = print_pass
};

static const PROGMEM uint16_t wv_params[] = {
    1000   /* off 0: TIME_DELAY target (ms) */
};

#define NODE(kind, fn, count, off) \
    { (uint8_t)(kind), (fn), CFL_FN_NONE, (count), (off) }

static const PROGMEM cfl_node_desc_t wv_nodes[] = {
    NODE(CFL_KIND_ONE_SHOT,   FN_RESET_COUNTER, 0, 0),
    NODE(CFL_KIND_WHILE,      FN_WAIT_FOR_3,    0, 0),
    NODE(CFL_KIND_VERIFY,     FN_VERIFY_IS_3,   0, 0),
    NODE(CFL_KIND_ONE_SHOT,   FN_PRINT_PASS,    0, 0),
    NODE(CFL_KIND_TIME_DELAY, CFL_FN_NONE,      1, 0),
    NODE(CFL_KIND_RESET_SELF, CFL_FN_NONE,      0, 0)
};

static const PROGMEM cfl_chain_desc_t wv_chains[] = {
    {  0, 6, 1, 0 }
};

static const cfl_module_t wv_module = {
    .chains        = wv_chains,
    .nodes         = wv_nodes,
    .params_pool   = wv_params,
    .user_fns      = wv_user_fns,
    .chain_count   = 1,
    .node_count    = 6,
    .user_fn_count = 4
};

#define N_CHAINS 1
#define N_NODES  6
static uint8_t  ce[(N_CHAINS + 7) / 8];
static uint8_t  ne[(N_NODES  + 7) / 8];
static uint8_t  ni[(N_NODES  + 7) / 8];
static uint16_t ns[N_NODES];

static cfl_engine_t engine = {
    .module           = &wv_module,
    .chain_enable     = ce,
    .node_enable      = ne,
    .node_initialized = ni,
    .node_scratch     = ns,
    .panic            = cfl_board_panic
};

int main(void)
{
    cfl_board_init("while_verify");
    cfl_engine_init(&engine);
    cfl_board_run(&engine);   /* never returns */
    return 0;
}
