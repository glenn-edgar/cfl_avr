-- init_term.lua — regenerates tests/init_term/init_term_module.c
-- INIT_TERM acquires the two worker chains on INIT and releases them on the
-- reverse-order TERMINATE sweep. The worker chain ids are resolved by name.
local cfl = require("cfl_dsl")

local m = cfl.module("init_term")

m:chain("session", { auto_start = true }, {
  cfl.init_term("acquire_workers", "release_workers", { "worker_a", "worker_b" }),
  cfl.time_delay(4),
  cfl.m_call("halt_session"),
})

m:chain("worker_a", {}, {
  cfl.one_shot("print_a"),
  cfl.reset_self(),
})

m:chain("worker_b", {}, {
  cfl.one_shot("print_b"),
  cfl.reset_self(),
})

return m
