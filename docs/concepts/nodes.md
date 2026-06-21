# Nodes & kinds

A node's **kind** byte fully determines how it reacts to events. Each node also
carries a primary fn index (`fn_idx`), a secondary fn index (`fn_idx_2`, used by
`INIT_TERM`), and a param slice (`param_off` / `param_count`) into the module's
`uint16_t` pool. `CFL_FN_NONE` (0xFF) marks an unused fn slot.

## Built-in kinds

| Kind | INIT | TICK / user event | TERMINATE |
|---|---|---|---|
| `NOP` | — | CONTINUE | — |
| `M_CALL` | calls fn | calls fn; **its return drives dispatch** | calls fn |
| `ONE_SHOT` | calls fn (the work) | DISABLE | — |
| `TIME_DELAY` | scratch = 0 | accumulate `data`; `≥ param[0]` → DISABLE else HALT | — |
| `ENABLE_CHAINS` | enable chain ids in params | DISABLE | — |
| `DISABLE_CHAINS` | disable chain ids in params | DISABLE | — |
| `RESET_SELF` | — | RESET | — |
| `TERMINATE_SELF` | — | TERMINATE | — |
| `WHILE` | — | fn CONTINUE → HALT (loop); fn DISABLE → exit | — |
| `VERIFY` | — | fn CONTINUE → CONTINUE; else → RESET chain | — |
| `INIT_TERM` | calls fn (acquire) | CONTINUE (passive) | calls `fn_idx_2` (release) |

User kinds may extend from `CFL_KIND_USER` (32) upward.

## Notes & idioms

- **`ONE_SHOT` vs `M_CALL`:** `ONE_SHOT` does work on INIT then removes itself;
  it cannot influence chain control. To "do work once then end the chain", use
  `M_CALL` returning `CFL_TERMINATE`.
- **`TIME_DELAY` is blocking:** non-tick events return HALT while it waits, so
  later siblings don't see them until the delay elapses. `data` is the elapsed
  time unit the application chose (this engine pushes ms per tick).
- **`VERIFY` is continuous:** it runs on *every* event after INIT — a watchdog
  (voltage band, stall, ack-pending count). Any non-CONTINUE resets the chain.
- **`INIT_TERM` is RAII for chains:** acquire on INIT, release on the
  reverse-order TERMINATE sweep when the chain is disabled/reset.
- **`ENABLE_CHAINS`/`DISABLE_CHAINS`/`INIT_TERM`** read **chain ids** from their
  param slice; the [DSL](../dsl.md) lets you reference chains by name.

## Return codes

| Code | Meaning |
|---|---|
| `CFL_CONTINUE` | node stays active; event flows to next sibling |
| `CFL_HALT` | node stays active; event blocked from later siblings (other chains still see it) |
| `CFL_DISABLE` | TERMINATE this node, clear its enable bit; event continues to next sibling |
| `CFL_RESET` | reverse-TERMINATE sweep then re-enable this chain; event goes to next chain |
| `CFL_TERMINATE` | reverse-TERMINATE sweep, leave chain disabled; event goes to next chain |

`INIT` and `TERMINATE` callback return values are **ignored**.
