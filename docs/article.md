# Not Everything Needs an RTOS: A Chain-Flow Engine for 8-bit AVR

Twenty years ago I wrote a little control pattern for a PSoC4 with 4 KB of SRAM.
No RTOS, no scheduler, no dynamic allocation — just *chains of small nodes*
reacting to *events*. It shipped, it ran for years, and I kept re-porting the
idea every time a new chip crossed my bench. This week I finally cleaned it up,
ported it to the 8-bit AVR, verified every piece on real hardware, documented it,
and open-sourced it under MIT.

It's called **cfl_avr**, and it fits a 100-node program in about 50 bytes of RAM.

## The idea

A lot of embedded work isn't "real-time" in the RTOS sense. It's *reactive*: a
timer ticks, a byte arrives, a voltage sags — and some small sequence of steps
needs to run in response. You can model that with threads and priorities, or you
can model it as what it actually is.

In cfl_avr, the program is a set of **chains** (short sequences of **nodes**), and
the runtime pumps a FIFO of `(event, data)` pairs, broadcasting each event to
every enabled chain. Nodes have *kinds* — delay, one-shot, while-loop, a
continuous verify/watchdog, an RAII-style acquire/release, "enable these other
chains" — and each returns one of just five codes that drive the dispatcher. A
state machine isn't links inside one chain; it's a *program of chains*, where
transitions enable and disable each other.

The whole thing is built for Harvard-architecture pain: every cross-table
reference is an 8-bit index, not a pointer, so flash is read once per step and
never chased. Per-node state is bit-packed. `TIME_TICK` is just another event.
Idle chains cost zero CPU.

## What "done" looks like

I don't trust a design until it runs on metal, so I built and flashed everything
onto a $3 Arduino Nano (ATmega328P), driven from a Raspberry Pi over SSH:

- **Five behavioural tests** — heartbeat, a three-state machine, a while/verify
  loop, RAII session lifecycle, and an ISR-driven event path — each running
  natively on Linux *and* on the AVR.
- **Five I/O examples**, all scope/serial-verified: GPIO blink, **ADC**
  (measuring the supply rail off the internal bandgap — no external parts), a
  debounced **INT0 button**, a UART-RX interrupt feeding the event queue, and
  **1.000 kHz PWM** on Timer1.
- A **LuaJIT code-generator** that emits the engine's flat C tables from a
  readable spec — so the index/offset bookkeeping is owned by a tool, not by
  hand. (Round-trip verified: regenerate the tables, rebuild the tests, still
  green.)
- A full **MkDocs** documentation site.

Footprint after tuning: ~**80 bytes** of engine RAM, ~**130 bytes** per complete
app, ~**5 KB** of flash out of 30. On a 2 KB-SRAM part, that's headroom to spare.

## The war story (there's always one)

One example bricked the board. Hard. avrdude couldn't even talk to it.

The chain logic was fine — the failure was a collision of three small truths. The
demo printed a burst of serial lines; at the 1 kHz tick rate, each blocking
`printf` let the timer ISR pile up events faster than the loop could drain a
16-slot queue → overflow → panic. The panic handler did the textbook thing: arm
the watchdog, reset. But *this* Nano carries the **old ATmegaBOOT bootloader**
(the giveaway: it flashes at 57600, not Optiboot's 115200), which doesn't disable
a fast watchdog on boot — so a 15 ms timeout re-reset the chip before the
programmer could ever sync. Classic brick.

Three fixes, each a small lesson:

1. **Drop the tick to 100 Hz** so a chatty handler can never outrun the queue.
2. **Lengthen the panic watchdog to 2 s** so the bootloader gets a chance to
   recover itself.
3. **Move format strings to flash** (`PSTR`/`printf_P`) — which, as a bonus,
   roughly *halved* every app's RAM.

Recovery took a power-cycle and a flash timed to the bootloader's power-on window.
Nothing teaches you a chip's boot path like having to sneak past it.

## A note on how it was built

This whole effort — the port, the hardware bring-up, the LuaJIT DSL, the docs,
even diagnosing that watchdog brick — was developed using **Claude Code**, with
the AI agent driving the toolchain directly: cross-compiling, flashing over SSH to
the Raspberry Pi, reading the serial console and scope output back, and reasoning
about the failures in the loop. The engineering judgment and the design lessons
stayed human; the mechanical edit-build-flash-observe cycle got dramatically
faster. It's the most productive embedded bring-up I've done — and worth its own
post.

## Take it

It's MIT-licensed and public:

👉 **[github.com/glenn-edgar/cfl_avr](https://github.com/glenn-edgar/cfl_avr)**

If you work on small MCUs and have ever reached for an RTOS when an event loop
would do, I'd love your eyes on it. And if you've got your own "the bootloader
fought back" story, drop it in the comments.

*#EmbeddedSystems #AVR #Firmware #OpenSource #IoT #Microcontrollers #ClaudeCode*
