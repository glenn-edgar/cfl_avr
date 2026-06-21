# Board support & porting

The engine (`runtime/cfl_engine.c` + headers) compiles unchanged on Linux, AVR,
and ARM Cortex-M. Everything chip-specific lives in a **board layer**; for the
Arduino Nano that's `runtime/cfl_board_atmega328.c` + `include/cfl_board_atmega328.h`.

## What the board layer provides

```c
void cfl_board_init(const char* app_name); // clock-implicit periph + USART stdout + boot banner
void cfl_board_run (cfl_engine_t* eng);     // start tick, sei, pump loop (never returns)
void cfl_board_panic(cfl_engine_t*, cfl_panic_code_t, uint16_t); // .noinit record + WDT reset
void cfl_board_led_toggle(void);
void cfl_board_led_set(uint8_t on);
```

A test/app then reduces to its module table + user-fn bodies + a tiny `main`:

```c
int main(void) {
    cfl_board_init("my_app");
    cfl_engine_init(&engine);
    cfl_board_run(&engine);   // never returns
}
```

## ATmega328P specifics

- **Tick:** Timer0 CTC @ **100 Hz** (10 ms), ISR pushes `TIME_TICK` with
  `data = 10` (so `TIME_DELAY` params stay in **milliseconds**). 100 Hz leaves
  ample headroom for a blocking `printf` so the queue can't overflow — see the
  [hardware guide](hardware.md#the-queue-overflow-brick).
- **Console:** USART0 @ 57600 8N1, TX wired to `stdout` (`printf`/`printf_P`).
- **LED:** PB5 / D13.
- **Panic:** stash code/arg in a `.noinit` struct, `wdt_enable(WDTO_2S)`, spin.
  The 2 s timeout is deliberate — the old Nano bootloader can't survive a short
  watchdog (see [hardware guide](hardware.md#the-watchdog-brick)).

## Porting to a new chip

Write one `runtime/cfl_board_<chip>.c` providing the five functions above:

1. a periodic timer ISR calling `cfl_send_event_isr(eng, CFL_EVENT_TIME_TICK, ms)`,
2. a `stdout` path (or stub `printf`),
3. an LED helper,
4. a panic hook (record cause, reset),
5. `cfl_board_run` = attach engine, start tick, enable interrupts, `for(;;){ pump; sleep; }`.

The engine, types, and DSL are untouched. `include/cfl_progmem.h` already maps
PROGMEM/atomic ops to no-ops off-AVR.
