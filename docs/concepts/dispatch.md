# Events & dispatch

## The pump

`cfl_engine_pump(eng)` drains the queue completely:

```c
while (queue_pop(&ev)) {
    for (c = 0; c < chain_count; c++) {
        if (!chain_enabled(c)) continue;
        current_chain = c;
        dispatch_chain(c, ev.event_id, ev.event_data);
    }
    current_chain = NONE;
}
```

Each chain walks its nodes first-to-last; the return code decides what happens
next (see [return codes](nodes.md#return-codes)).

## Lazy INIT

A node is *armed* when its chain is enabled, but its INIT callback does not fire
until the **first event reaches it**. Because `TIME_DELAY` HALTs while waiting, a
downstream `ENABLE_CHAINS` node's INIT (and its side effect) doesn't run until the
delay completes — "do X, wait, then transition" falls out for free, with no
explicit sequencing state.

## Teardown: reverse-order TERMINATE sweep

Disabling or resetting a chain walks its nodes **last-to-first**, firing
TERMINATE on each *initialized* node before clearing the enable bits — the mirror
of init order, required for `INIT_TERM` RAII. TERMINATE fires **before** the
enable bit clears so a node can release acquired state.

## Iterator order matters (a real subtlety)

The pump walks chains in declaration order and re-checks the enable bit each
iteration. So:

- A transition to a **higher-indexed** chain takes effect **the same tick**.
- A transition to a **lower-indexed** (already-passed) chain costs **one extra
  tick**.

The `state_machine` example shows this: A→B→C land same-tick, but the C→A wrap is
one tick later. Keep it in mind when ordering chains for tight timing.

## Self-modification rule

`cfl_chain_enable/disable/reset` are **"other chains only"** — calling them on
`current_chain` panics (`CFL_PANIC_SELF_MODIFY`), because self-disable mid-walk
would invalidate the dispatcher's iterator. A chain modifies *itself* via the
`CFL_RESET` / `CFL_TERMINATE` return codes instead.

## ISR-safe vs main-context push

- `cfl_send_event_isr()` — for ISR context; **no** cli/sei guard (the ISR is
  already atomic).
- `cfl_send_event()` — for main context; brackets the queue write with
  save-SREG/cli … restore.

Picking the wrong one corrupts the queue. Queue overflow is fatal:
`cfl_panic(CFL_PANIC_QUEUE_OVERFLOW)` — no silent drops.

!!! warning "Don't block the pump"
    A handler that blocks long enough (e.g. a multi-line `printf` burst) while a
    high-rate timer ISR keeps enqueuing can overflow the 16-slot queue. This bit
    us once; see the [Hardware guide](../hardware.md#the-queue-overflow-brick)
    for the cause and the fix (slower tick / shorter handlers).
