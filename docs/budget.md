# RAM & flash budget

Measured on the ATmega328P (`avr-nm` / `avr-size`).

## Engine RAM model

Per engine instance:

| Component | AVR size |
|---|---|
| `cfl_engine_t` struct | **64 B** (fixed) |
| └ event queue (16 × 3 B) | 48 B — tunable via `CFL_EVENT_QUEUE_SIZE` |
| └ pointers + indices + panic hook | 16 B |
| `chain_enable[]` | `⌈C/8⌉` B |
| `node_enable[]` | `⌈N/8⌉` B |
| `node_initialized[]` | `⌈N/8⌉` B |
| `node_scratch[]` | `2·N` B |
| board crash record (`.noinit`) | 6 B (shared) |

**Engine RAM = 64 + ⌈C/8⌉ + 2·⌈N/8⌉ + 2·N (+6 board)** — roughly **75–100 B**
across the example programs.

## Full-app RAM (data + bss)

Format strings live in flash (`printf_P` + `PSTR`), so most of each app's RAM is
the engine struct plus a small stdio `FILE`:

| App | RAM |
|---|---|
| heartbeat | 135 B |
| state_machine | 153 B |
| while_verify | 143 B |
| init_term | 149 B |
| isr_events | 133 B |
| adc_monitor | 133 B |
| button | 132 B |
| pwm | 118 B |

On a 2 KB-SRAM part that's **~6–7 %**. Flash per app is ~5 KB of ~30 KB usable.

## Levers

- **`CFL_EVENT_QUEUE_SIZE`** — 16 → 8 saves 24 B of RAM (watch for overflow under
  bursty load; see [dispatch](concepts/dispatch.md)).
- **`PSTR`/`printf_P`** — keeps format strings in flash; ~halved app RAM vs plain
  `printf`.
- **Bigger programs** scale as `2·N` (scratch) plus a bit/node for the bitmaps.
