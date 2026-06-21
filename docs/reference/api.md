# Engine API

The public API is in `include/cfl_engine.h`; types and node kinds are in
`include/cfl_types.h`; Harvard/atomic shims are in `include/cfl_progmem.h`.

## Lifecycle

```c
void cfl_engine_init(cfl_engine_t* eng);   // clear state, auto-enable chains
void cfl_engine_pump(cfl_engine_t* eng);   // drain the queue completely
```

## Event queue

```c
void cfl_send_event    (cfl_engine_t* eng, uint8_t id, uint16_t data); // main ctx (cli/sei)
void cfl_send_event_isr(cfl_engine_t* eng, uint8_t id, uint16_t data); // ISR ctx (no guard)
void cfl_engine_time_tick(cfl_engine_t* eng, uint16_t elapsed_units);  // TIME_TICK helper
```

## Chain control (other chains only)

```c
void cfl_chain_enable (cfl_engine_t* eng, uint8_t chain_id);
void cfl_chain_disable(cfl_engine_t* eng, uint8_t chain_id);  // reverse TERMINATE sweep
void cfl_chain_reset  (cfl_engine_t* eng, uint8_t chain_id);  // disable then enable
```

Calling these on `current_chain` panics — self uses `CFL_RESET`/`CFL_TERMINATE`.

## Helpers (callable from user fns)

```c
uint16_t cfl_node_param      (const cfl_engine_t*, uint8_t node, uint8_t i);
uint8_t  cfl_node_param_count(const cfl_engine_t*, uint8_t node);
uint16_t cfl_node_scratch_get(const cfl_engine_t*, uint8_t node);
void     cfl_node_scratch_set(cfl_engine_t*,       uint8_t node, uint16_t v);
```

## User function signature

```c
typedef cfl_status_t (*cfl_user_fn_t)(cfl_engine_t* eng, uint8_t node_idx,
                                      uint8_t event_id, uint16_t event_data);
```

Return matters only on the dispatch path; INIT/TERMINATE returns are ignored.

## Wiring an engine instance

The caller owns the bitmap + scratch buffers (sized to the module's counts) and
the `cfl_engine_t`:

```c
#define N_CHAINS 2
#define N_NODES  6
static uint8_t  ce[(N_CHAINS+7)/8], ne[(N_NODES+7)/8], ni[(N_NODES+7)/8];
static uint16_t ns[N_NODES];

static cfl_engine_t engine = {
    .module = &my_module,
    .chain_enable = ce, .node_enable = ne, .node_initialized = ni,
    .node_scratch = ns,
    .panic = my_panic_hook,     // optional
};
```

## Panic hook

```c
typedef void (*cfl_panic_hook_t)(cfl_engine_t*, cfl_panic_code_t, uint16_t);
```

Codes: `QUEUE_OVERFLOW`, `INVALID_KIND`, `INVALID_CHAIN`, `INVALID_NODE`,
`SELF_MODIFY`. The hook should record the cause and reset; the engine never
returns from a panic. See the [board layer](../board.md) for the AVR
implementation (`.noinit` crash record + watchdog).

## Compile-time config

`CFL_EVENT_QUEUE_SIZE` (default 16, must be a power of two) sets the queue depth.
Each slot is 3 B on AVR — see [budget](../budget.md).
