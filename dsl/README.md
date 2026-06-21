# cfl_dsl — LuaJIT code generator for cfl_avr modules

The engine runs flat, const tables: `cfl_node_desc_t[]`, `cfl_chain_desc_t[]`, a
packed `uint16_t` param pool, and a `cfl_user_fn_t[]` pointer table, all tied
together by 8-bit indexes and offsets (README lesson #20: *codegen-friendly, not
interpreter-friendly*). Hand-writing those means tracking, by hand:

- each chain's **contiguous** node range (`node_first` / `node_count`)
- each node's **param slice** (`param_off` / `param_count`) into one shared pool
- each fn's **index** into the user-fn table
- **chain ids** referenced by `ENABLE_CHAINS` / `DISABLE_CHAINS` / `INIT_TERM`

This DSL owns all of that bookkeeping. You describe chains and nodes; it resolves
indexes/offsets and emits a `<name>_module.c` byte-compatible with the engine.

## Quick start

```lua
-- dsl/examples/heartbeat.lua
local cfl = require("cfl_dsl")
local m = cfl.module("heartbeat")

m:chain("heartbeat", { auto_start = true }, {
  cfl.one_shot("send_heartbeat"),
  cfl.time_delay(3),
  cfl.reset_self(),
})
m:chain("led_blink", { auto_start = true }, {
  cfl.one_shot("toggle_led"),
  cfl.reset_self(),
})

return m       -- gen.lua writes m:generate()
```

Generate:

```sh
luajit dsl/gen.lua dsl/examples/heartbeat.lua            # -> stdout
luajit dsl/gen.lua dsl/examples/heartbeat.lua out.c      # -> file
make dsl                                                 # regenerate all -> dsl/generated/
```

## Node constructors

| DSL | Kind | Args |
|---|---|---|
| `cfl.nop()`                         | NOP            | — |
| `cfl.m_call(fn)`                    | M_CALL         | fn called every event; its return drives dispatch |
| `cfl.one_shot(fn)`                  | ONE_SHOT       | fn on INIT, then DISABLE |
| `cfl.time_delay(ms)`                | TIME_DELAY     | one u16 param |
| `cfl.enable_chains(a, b, ...)`      | ENABLE_CHAINS  | chain **names** (or numeric ids) |
| `cfl.disable_chains(a, ...)`        | DISABLE_CHAINS | chain names / ids |
| `cfl.reset_self()`                  | RESET_SELF     | — |
| `cfl.terminate_self()`              | TERMINATE_SELF | — |
| `cfl.while_(fn)` (alias `cfl.poll`) | WHILE          | fn: CONTINUE→loop, DISABLE→exit |
| `cfl.verify(fn)`                    | VERIFY         | continuous monitor; non-CONTINUE → chain RESET |
| `cfl.init_term(acq, rel, {names})`  | INIT_TERM      | acquire fn, release fn, chain names |

`cfl.module(name)` then `m:chain(name, opts, nodes)` (opts `{ auto_start=true }`;
the 2-arg `m:chain(name, nodes)` defaults `auto_start=false`).

Chains are laid out in declaration order; their index is their position. Chain
**names** in `enable_chains`/`init_term`/etc. are resolved to those indexes, so
you never hardcode an id.

## What it emits

A `<name>_module.c` with: the `FN_*` enum, `extern` user-fn decls, the
`user_fns[]` table, the packed `params[]` pool (with `->chain` provenance
comments), the `nodes[]` and `chains[]` tables, and the `cfl_module_t`. User
functions are `extern` — you still write their bodies (the work) in C.

## Round-trip / fidelity

The examples regenerate the five hand-written `tests/*/*_module.c`. To verify the
generated tables are functionally identical, build each Linux test against its
generated module and run it:

```sh
for t in heartbeat state_machine while_verify init_term isr_events; do
  CFL_INCLUDE_PREFIX="" luajit dsl/gen.lua dsl/examples/$t.lua /tmp/${t}_module.c
  gcc -std=c11 -Os -Wall -Wextra -Wpedantic -Iinclude \
      tests/$t/main.c /tmp/${t}_module.c runtime/cfl_engine.c -o /tmp/${t}_dsl && /tmp/${t}_dsl
done
```

All five report `result: PASS`. (`CFL_INCLUDE_PREFIX` overrides the default
`../../include/` include path; set it to `""` and use `-Iinclude`.)

## Files

- `cfl_dsl.lua` — the library (constructors + `Module:generate()`)
- `gen.lua`     — runner: `luajit gen.lua <spec.lua> [out.c]`
- `examples/`   — one spec per existing module
- `generated/`  — `make dsl` output (gitignored)
