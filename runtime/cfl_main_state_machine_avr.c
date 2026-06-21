/*
 * cfl_main_state_machine_avr.c — three-state cycle A -> B -> C -> A on hardware.
 *
 * State = chain. Transitions via ENABLE_CHAINS (forward) + TERMINATE_SELF
 * (drop the old state). Each state holds for ~1 s (TIME_DELAY 1000 ms) so the
 * cycle is observable over USART. Same node shape as the Linux state_machine
 * test (tests/state_machine/state_machine_module.c); only the delay (3 -> 1000)
 * and the user-fn bodies (printf over USART) differ.
 *
 * Expected serial: STATE = A, B, C, A, B, C ... ~1 s apart, forever.
 * (Forward A->B->C transition is same-tick; the C->A wrap costs one extra tick
 * because the dispatcher walks chains in index order — see README lesson #4/#11.)
 *
 * Build: `make state-machine-avr` / `make flash-state_machine`.
 */

#include <avr/pgmspace.h>
#include <stdio.h>
#include <stdint.h>

#include "../include/cfl_engine.h"
#include "../include/cfl_progmem.h"
#include "../include/cfl_board_atmega328.h"

enum { CHAIN_A = 0, CHAIN_B = 1, CHAIN_C = 2, CHAIN_COUNT = 3 };
enum { FN_PRINT_A = 0, FN_PRINT_B = 1, FN_PRINT_C = 2 };

static cfl_status_t print_a(cfl_engine_t* eng, uint8_t node_idx,
                            uint8_t event_id, uint16_t event_data)
{
    (void)eng; (void)node_idx; (void)event_data;
    if (event_id != CFL_EVENT_INIT) return CFL_CONTINUE;
    printf_P(PSTR("STATE = A\n"));
    return CFL_CONTINUE;
}
static cfl_status_t print_b(cfl_engine_t* eng, uint8_t node_idx,
                            uint8_t event_id, uint16_t event_data)
{
    (void)eng; (void)node_idx; (void)event_data;
    if (event_id != CFL_EVENT_INIT) return CFL_CONTINUE;
    printf_P(PSTR("STATE = B\n"));
    return CFL_CONTINUE;
}
static cfl_status_t print_c(cfl_engine_t* eng, uint8_t node_idx,
                            uint8_t event_id, uint16_t event_data)
{
    (void)eng; (void)node_idx; (void)event_data;
    if (event_id != CFL_EVENT_INIT) return CFL_CONTINUE;
    printf_P(PSTR("STATE = C\n"));
    return CFL_CONTINUE;
}

static const cfl_user_fn_t sm_user_fns[] = {
    [FN_PRINT_A] = print_a,
    [FN_PRINT_B] = print_b,
    [FN_PRINT_C] = print_c
};

/* Per state: TIME_DELAY target (ms) + the chain id to enable next. */
static const PROGMEM uint16_t sm_params[] = {
    1000, CHAIN_B,
    1000, CHAIN_C,
    1000, CHAIN_A
};

#define NODE(kind, fn, count, off) \
    { (uint8_t)(kind), (fn), CFL_FN_NONE, (count), (off) }

static const PROGMEM cfl_node_desc_t sm_nodes[] = {
    /* chain A — nodes 0..3 */
    NODE(CFL_KIND_ONE_SHOT,       FN_PRINT_A,  0, 0),
    NODE(CFL_KIND_TIME_DELAY,     CFL_FN_NONE, 1, 0),
    NODE(CFL_KIND_ENABLE_CHAINS,  CFL_FN_NONE, 1, 1),
    NODE(CFL_KIND_TERMINATE_SELF, CFL_FN_NONE, 0, 0),

    /* chain B — nodes 4..7 */
    NODE(CFL_KIND_ONE_SHOT,       FN_PRINT_B,  0, 0),
    NODE(CFL_KIND_TIME_DELAY,     CFL_FN_NONE, 1, 2),
    NODE(CFL_KIND_ENABLE_CHAINS,  CFL_FN_NONE, 1, 3),
    NODE(CFL_KIND_TERMINATE_SELF, CFL_FN_NONE, 0, 0),

    /* chain C — nodes 8..11 */
    NODE(CFL_KIND_ONE_SHOT,       FN_PRINT_C,  0, 0),
    NODE(CFL_KIND_TIME_DELAY,     CFL_FN_NONE, 1, 4),
    NODE(CFL_KIND_ENABLE_CHAINS,  CFL_FN_NONE, 1, 5),
    NODE(CFL_KIND_TERMINATE_SELF, CFL_FN_NONE, 0, 0)
};

static const PROGMEM cfl_chain_desc_t sm_chains[] = {
    /* first count auto_start _reserved */
    {  0,    4,    1,         0 },   /* A auto-starts */
    {  4,    4,    0,         0 },
    {  8,    4,    0,         0 }
};

static const cfl_module_t sm_module = {
    .chains        = sm_chains,
    .nodes         = sm_nodes,
    .params_pool   = sm_params,
    .user_fns      = sm_user_fns,
    .chain_count   = CHAIN_COUNT,
    .node_count    = 12,
    .user_fn_count = 3
};

/* ---- engine RAM ---- */
#define N_CHAINS 3
#define N_NODES  12
static uint8_t  ce[(N_CHAINS + 7) / 8];
static uint8_t  ne[(N_NODES  + 7) / 8];
static uint8_t  ni[(N_NODES  + 7) / 8];
static uint16_t ns[N_NODES];

static cfl_engine_t engine = {
    .module           = &sm_module,
    .chain_enable     = ce,
    .node_enable      = ne,
    .node_initialized = ni,
    .node_scratch     = ns,
    .panic            = cfl_board_panic
};

int main(void)
{
    cfl_board_init("state_machine");
    cfl_engine_init(&engine);
    cfl_board_run(&engine);   /* never returns */
    return 0;
}
