--[[
  gen.lua — run a cfl_dsl spec and emit its module C.

  Usage:
    luajit dsl/gen.lua <spec.lua> [out.c]

  The spec file requires cfl_dsl, builds a module, and returns it. gen.lua
  resolves package.path so the spec can `require("cfl_dsl")` regardless of CWD,
  then writes the generated C to <out.c> (or stdout if omitted).
]]

local here = arg[0]:match("^(.*)[/\\]") or "."
package.path = here .. "/?.lua;" .. package.path

local spec = assert(arg[1], "usage: luajit gen.lua <spec.lua> [out.c]")
local m = assert(dofile(spec), "spec '" .. spec .. "' must return a cfl.module")
assert(type(m.generate) == "function", "spec did not return a cfl.module")

-- Optional include-path override (e.g. CFL_INCLUDE_PREFIX="" with -Iinclude).
local prefix = os.getenv("CFL_INCLUDE_PREFIX")
if prefix then m.include_prefix = prefix end

local c = m:generate()
if arg[2] then
  local f = assert(io.open(arg[2], "w"))
  f:write(c); f:close()
  io.stderr:write(("cfl_dsl: wrote %s (%d bytes)\n"):format(arg[2], #c))
else
  io.write(c)
end
