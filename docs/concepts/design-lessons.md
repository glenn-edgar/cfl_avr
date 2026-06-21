# Design lessons

These are the decisions that came out of a multi-round design dialog informed by
PSoC4-era war stories. They are **not negotiable without new evidence** — each
has a known failure mode that motivated it. (Full prose lives in the root
`README.md`.)

1. **Indexes, not pointers.** Cross-table refs are `uint8_t`; PROGMEM read once
   per step, never chased (avoids nested AVR `LPM`).
2. **Bit-packed state.** `chain_enable` / `node_enable` / `node_initialized`
   bitmaps + one `uint16_t` scratch per node.
3. **Event-driven dispatch.** `TIME_TICK` is just an event; idle chains cost zero
   CPU; bursty I/O (ISR push) is natural.
4. **Each chain stands alone.** A RESET/TERMINATE in chain A doesn't suppress
   event delivery to chain B.
5. **Chain control is "other chains only."** Self uses return codes; self-modify
   via the API panics.
6. **INIT/TERMINATE are not queued.** Engine-synthesized, targeted; return values
   ignored (prevents init-time races/loops).
7. **Lazy INIT.** Fires on first event delivery, not eagerly on enable.
8. **Reverse-order TERMINATE sweep** on disable — mirrors init order (RAII).
9. **TERMINATE fires before the enable bit clears** — node can release state.
10. **Continuous VERIFY** — runs every event; non-OK → chain RESET (watchdog).
11. **States are chains; transitions are enable/disable** — not links in one chain.
12. **`ONE_SHOT` discards fn return; `M_CALL` propagates it.**
13. **Queue overflow → panic → reset.** No silent drops.
14. **ISR-safe push skips cli/sei**; naming discipline is the only defense.
15. **Skip suspend/resume & change_state** — never used on PSoC; don't add.
16. **Five return codes total** — CONTINUE/HALT/DISABLE/RESET/TERMINATE.
17. **Time ticks are events too** — `data` = elapsed time units.
18. **`data` is 16 bits** — pass an index into a user table for richer payloads.
19. **Engine vs user separation** — engine does dispatch/bitmaps/queue/panic;
    user does work in `cfl_user_fn_t` callbacks indexed by `fn_idx`.
20. **Codegen-friendly, not interpreter-friendly** — the [DSL](../dsl.md) emits C
    arrays; the chip runs the table.
