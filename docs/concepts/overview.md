# Overview — the chain-flow model

## The pieces

- **Event** — a `(event_id: u8, data: u16)` pair. `TIME_TICK` is just another
  event; user events start at `CFL_EVENT_USER_BASE` (16).
- **Node** — the unit of behaviour. Each node has a **kind** (NOP, M_CALL,
  TIME_DELAY, WHILE, VERIFY, INIT_TERM, …), up to two function indexes, and a
  slice of a packed `uint16_t` parameter pool.
- **Chain** — a contiguous sequence of nodes (typically 2–10). A chain is the
  unit of enable/disable.
- **Module** — the const, flash-resident half of a compiled program: the chains,
  nodes, param pool, and the user-fn pointer table.
- **Engine** — the RAM-resident half: bit-packed state, the event queue, and the
  dispatcher.

## How it runs

```
ISR ───► cfl_send_event_isr(eng, id, data)
                 │
                 ▼
           [ event queue ]
                 │
main ──► cfl_engine_pump(eng)
            │
            ▼
      for each queued event:
        for each enabled chain c (declaration order):
          for each enabled node n in c (with lazy INIT on first hit):
            status = handler(n, event, data)
            dispatch: CONTINUE→next node · HALT→stop chain ·
                      DISABLE→terminate+disable node · RESET→reset chain ·
                      TERMINATE→disable chain
```

An ISR (timer, UART RX, …) pushes events; the main loop drains the queue. Idle
chains never run.

## Memory model (why it's cheap)

- Cross-table references are **`uint8_t` indexes**, never pointers — PROGMEM is
  read once per dispatch step, never chased (avoids the AVR LPM penalty).
- Per-node runtime state is **bit-packed**: one bit each in `chain_enable[]`,
  `node_enable[]`, `node_initialized[]`, plus one `uint16_t` scratch per node.

See [RAM & flash budget](../budget.md) for measured numbers.

## State machines are *programs of chains*

Each state of a state machine is **one chain**. Transitions are
`ENABLE_CHAINS` / `DISABLE_CHAINS` (or the `RESET`/`TERMINATE` return codes), not
links inside a single chain. See the `state_machine` [example](../examples.md).
