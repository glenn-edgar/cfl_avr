# Examples

Two families, all on the shared [board layer](board.md):

- **Behavioural tests** — also build & run natively on Linux (`make test`); each
  has a hardware twin `runtime/cfl_main_<name>_avr.c`.
- **I/O examples** — AVR-only, exercising real peripherals.

## Behavioural tests

| Test | Demonstrates | Hardware behaviour |
|---|---|---|
| `heartbeat` | ONE_SHOT, TIME_DELAY, RESET_SELF, two parallel chains | `HB n` @1 Hz over serial; LED @2 Hz |
| `state_machine` | ENABLE_CHAINS, TERMINATE_SELF, state-as-chain | A→B→C cycle, ~1 s/state |
| `while_verify` | WHILE loop + continuous VERIFY | reset→WHILE 1‑3→PASS @1 Hz |
| `init_term` | INIT_TERM RAII, reverse TERMINATE sweep | ACQUIRE→workers@2 Hz/4 s→HALT+RELEASE |
| `isr_events` | ISR-safe push, user event ids | heartbeat + `RX_FRAME` per byte received |

Linux: `make test`. AVR: `make <name>-avr` then `make flash-<name>`.

## I/O examples (Arduino Nano)

| Example | I/O type | Pin / peripheral | Notes |
|---|---|---|---|
| `heartbeat` | digital **out** | D13 LED | (above) |
| `adc_monitor` | analog **in** | ADC, internal 1.1 V bandgap | computes VCC mV/sec + VERIFY supply-window watchdog; no external parts |
| `button` | digital **in** + ext-INT | D2 / INT0 | jumper D2→GND; ISR self-masks for debounce, rearm chain re-enables after 200 ms |
| `isr_events` | event **in** via ISR | USART0 RX | send any byte to fire `EVENT_RX_FRAME` |
| `pwm` | PWM **out** | D9 / Timer1 OC1A | 16-bit Fast PWM, `ICR1=15999` → exactly 1.000 kHz; chain ramps duty 0→100→0% |

AVR: `make <name>-avr` / `make flash-<name>`. All verified on hardware; see the
[hardware guide](hardware.md) for flashing and the serial gotchas.

!!! note "No DAC"
    The ATmega328P has an ADC (input) but no DAC. PWM (`pwm` example) is the only
    analog-style output; RC-filter it for a smooth level. Timer0 drives the engine
    tick, so the D5/D6 hardware-PWM pins are unavailable — use Timer1 (D9/D10).
