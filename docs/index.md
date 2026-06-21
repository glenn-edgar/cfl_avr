# cfl_avr

An **event-driven chain-flow engine** for 8-bit Harvard-architecture MCUs (AVR
family; originally a PSoC4 pattern refined across many chips). It executes
compile-time tables of *nodes* grouped into *chains*, driven by a FIFO of
`(event_id, data)` events. The chip runs flat const tables — no interpreter, no
parse tree.

A 100-chain / 100-node program costs ~50 B of engine RAM. Each idle chain costs
zero CPU.

## What it is / isn't

- **Is:** a runtime that pumps a FIFO and broadcasts each event to every enabled
  chain; nodes react by *kind* and return one of five codes that drive dispatch.
- **Isn't:** an RTOS (no threads/preemption), an interpreter (the DSL emits C
  arrays at build time), or a state-machine library (state machines are *built*
  from chains via enable/disable transitions).

## Where to start

| If you want to… | Read |
|---|---|
| Understand the model | [Concepts → Overview](concepts/overview.md) |
| Know what each node does | [Nodes & kinds](concepts/nodes.md) |
| Understand the pump/dispatch loop | [Events & dispatch](concepts/dispatch.md) |
| See *why* it's built this way | [Design lessons](concepts/design-lessons.md) |
| Call the engine from C | [Engine API](reference/api.md) |
| Generate module tables | [DSL (LuaJIT)](dsl.md) |
| Port to a new chip | [Board support & porting](board.md) |
| Run it on real hardware | [Hardware guide](hardware.md) |
| Budget RAM/flash | [RAM & flash budget](budget.md) |

## Status

The engine, five behavioural tests, five I/O examples, and a LuaJIT codegen DSL
all run and are verified on an Arduino Nano (ATmega328P), built and flashed from
a Raspberry Pi. See [Examples](examples.md) and the [Hardware guide](hardware.md).

## Building the docs

```sh
pip install mkdocs-material
mkdocs serve      # live preview at http://127.0.0.1:8000
mkdocs build      # static site -> site/
```
