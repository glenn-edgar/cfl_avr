-- state_machine.lua — regenerates tests/state_machine/state_machine_module.c
-- A -> B -> C -> A.  Each state = one chain; transitions enable the next chain
-- and TERMINATE_SELF drops the current one. Note enable_chains() references
-- chains by NAME — the DSL resolves them to indexes.
local cfl = require("cfl_dsl")

local m = cfl.module("state_machine")

m:chain("A", { auto_start = true }, {
  cfl.one_shot("print_a"),
  cfl.time_delay(3),
  cfl.enable_chains("B"),
  cfl.terminate_self(),
})

m:chain("B", {}, {
  cfl.one_shot("print_b"),
  cfl.time_delay(3),
  cfl.enable_chains("C"),
  cfl.terminate_self(),
})

m:chain("C", {}, {
  cfl.one_shot("print_c"),
  cfl.time_delay(3),
  cfl.enable_chains("A"),
  cfl.terminate_self(),
})

return m
