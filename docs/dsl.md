# DSL (LuaJIT)

The engine runs flat const tables tied together by 8-bit indexes and offsets.
Writing those by hand means tracking contiguous node ranges, packed param slices,
fn indexes, and chain-id references — exactly what a generator should own. The
`dsl/` directory holds a small LuaJIT code generator that emits an engine-compatible
`<name>_module.c` from a declarative spec.

> The in-tree quick reference is `dsl/README.md`; this page mirrors it.

## Example

```lua
local cfl = require("cfl_dsl")
local m = cfl.module("state_machine")

m:chain("A", { auto_start = true }, {
  cfl.one_shot("print_a"),
  cfl.time_delay(3),
  cfl.enable_chains("B"),     -- chain referenced by NAME -> resolved to an index
  cfl.terminate_self(),
})
-- ...chains B, C...
return m
```

```sh
luajit dsl/gen.lua dsl/examples/state_machine.lua        # -> stdout
luajit dsl/gen.lua dsl/examples/state_machine.lua out.c  # -> file
make dsl                                                 # regenerate all -> dsl/generated/
```

## Node constructors

`nop`, `m_call(fn)`, `one_shot(fn)`, `time_delay(ms)`, `enable_chains(...)`,
`disable_chains(...)`, `reset_self()`, `terminate_self()`, `while_(fn)` (alias
`poll`), `verify(fn)`, `init_term(acquire, release, {chain_names})`.

`cfl.module(name)` then `m:chain(name, {auto_start=…}, nodes)`. Chains are laid
out in declaration order; their index is their position, and chain **names** in
`enable_chains`/`init_term`/etc. are resolved to those indexes automatically.

## What it emits / what it doesn't

Emits the `FN_*` enum, `extern` user-fn declarations, the `user_fns[]` table, the
packed `params[]` pool, the `nodes[]`/`chains[]` tables, and the `cfl_module_t`.
You still write the user-function **bodies** in C.

## Fidelity

The five `dsl/examples/*.lua` regenerate the hand-written `tests/*/*_module.c`.
Built against the generated modules, all five Linux tests still report
`result: PASS` (clean under `-Wall -Wextra -Wpedantic`).
