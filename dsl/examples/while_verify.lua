-- while_verify.lua — regenerates tests/while_verify/while_verify_module.c
local cfl = require("cfl_dsl")

local m = cfl.module("while_verify")

m:chain("while_verify", { auto_start = true }, {
  cfl.one_shot("reset_counter"),
  cfl.while_("wait_for_3"),
  cfl.verify("verify_is_3"),
  cfl.one_shot("print_pass"),
  cfl.time_delay(2),
  cfl.reset_self(),
})

return m
