-- heartbeat.lua — regenerates tests/heartbeat/heartbeat_module.c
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

return m
