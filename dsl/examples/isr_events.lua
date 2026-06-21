-- isr_events.lua — regenerates tests/isr_events/isr_events_module.c
local cfl = require("cfl_dsl")

local m = cfl.module("isr_events")

m:chain("listener", { auto_start = true }, {
  cfl.m_call("rx_listener"),
})

m:chain("heartbeat", { auto_start = true }, {
  cfl.one_shot("beat"),
  cfl.time_delay(5),
  cfl.reset_self(),
})

return m
