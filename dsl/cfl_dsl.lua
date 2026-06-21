--[[
  cfl_dsl.lua — a tiny LuaJIT DSL that emits cfl_avr module tables as C.

  The chip runs flat const tables (cfl_node_desc_t / cfl_chain_desc_t / a packed
  uint16 param pool / a user-fn pointer table). Writing those by hand is error
  prone — the layout invariants (chains own a CONTIGUOUS node range, params are
  sliced by offset+count, fns referenced by 8-bit index) are exactly the kind of
  bookkeeping a generator should own.

  This DSL lets you describe a program declaratively; :generate() resolves every
  index/offset and emits a `<name>_module.c` byte-compatible with what the engine
  consumes. See README.md and examples/.

  Usage:
    local cfl = require("cfl_dsl")
    local m = cfl.module("heartbeat")
    m:chain("heartbeat", { auto_start = true }, {
      cfl.one_shot("send_heartbeat"),
      cfl.time_delay(1000),
      cfl.reset_self(),
    })
    io.write(m:generate())          -- or return m, and let gen.lua write it
]]

local cfl = {}

----------------------------------------------------------------------
-- Node kinds.  Each entry: C macro + which fields the kind uses (for
-- validation and nicer comments).
----------------------------------------------------------------------
local KIND = {
  nop            = { macro = "CFL_KIND_NOP" },
  m_call         = { macro = "CFL_KIND_M_CALL",         fn = true },
  one_shot       = { macro = "CFL_KIND_ONE_SHOT",       fn = true },
  time_delay     = { macro = "CFL_KIND_TIME_DELAY",     params = true },
  enable_chains  = { macro = "CFL_KIND_ENABLE_CHAINS",  params = true },
  disable_chains = { macro = "CFL_KIND_DISABLE_CHAINS", params = true },
  reset_self     = { macro = "CFL_KIND_RESET_SELF" },
  terminate_self = { macro = "CFL_KIND_TERMINATE_SELF" },
  while_         = { macro = "CFL_KIND_WHILE",          fn = true },
  verify         = { macro = "CFL_KIND_VERIFY",         fn = true },
  init_term      = { macro = "CFL_KIND_INIT_TERM",      fn = true, fn2 = true, params = true },
}

----------------------------------------------------------------------
-- Node constructors.  Each returns a plain table the Module collects.
-- params entries are either numbers (literals) or { chain = "name" }
-- references resolved to a chain index at generate() time.
----------------------------------------------------------------------
local function node(kind, t)
  t = t or {}
  t.kind = kind
  return t
end

local function chain_args(...)
  local out = {}
  for _, a in ipairs({ ... }) do
    if type(a) == "string" then out[#out + 1] = { chain = a }
    elseif type(a) == "number" then out[#out + 1] = a
    else error("chain id must be a name (string) or numeric id, got " .. type(a)) end
  end
  return out
end

function cfl.nop()              return node("nop") end
function cfl.m_call(fn)         return node("m_call",   { fn = fn }) end
function cfl.one_shot(fn)       return node("one_shot", { fn = fn }) end
function cfl.time_delay(ms)
  assert(type(ms) == "number", "time_delay(ms) expects a number")
  return node("time_delay", { params = { ms } })
end
function cfl.enable_chains(...)  return node("enable_chains",  { params = chain_args(...) }) end
function cfl.disable_chains(...) return node("disable_chains", { params = chain_args(...) }) end
function cfl.reset_self()        return node("reset_self") end
function cfl.terminate_self()    return node("terminate_self") end
function cfl.while_(fn)          return node("while_", { fn = fn }) end
cfl.poll = cfl.while_                      -- alias (`while` is a Lua keyword)
function cfl.verify(fn)          return node("verify", { fn = fn }) end
function cfl.init_term(acquire, release, chains)
  return node("init_term", { fn = acquire, fn2 = release, params = chain_args(unpack(chains or {})) })
end

----------------------------------------------------------------------
-- Module
----------------------------------------------------------------------
local Module = {}
Module.__index = Module

function cfl.module(name)
  assert(type(name) == "string" and #name > 0, "module name required")
  return setmetatable({ name = name, chains = {}, include_prefix = "../../include/" }, Module)
end

-- chain(name, opts, nodes)  |  chain(name, nodes)
function Module:chain(name, opts, nodes)
  if nodes == nil then nodes, opts = opts, {} end   -- 2-arg form
  assert(type(name) == "string", "chain name required")
  assert(type(nodes) == "table", "chain needs a node list")
  for _, n in ipairs(nodes) do
    assert(KIND[n.kind], "bad node kind: " .. tostring(n.kind))
  end
  self.chains[#self.chains + 1] = {
    name       = name,
    auto_start = opts.auto_start and 1 or 0,
    nodes      = nodes,
  }
  return self
end

local function fn_enum(name)              -- send_heartbeat -> FN_SEND_HEARTBEAT
  return "FN_" .. name:upper()
end

-- Resolve all indexes/offsets; returns a layout table used by emit.
function Module:_resolve()
  local chain_index = {}
  for i, ch in ipairs(self.chains) do
    if chain_index[ch.name] then error("duplicate chain name: " .. ch.name) end
    chain_index[ch.name] = i - 1
  end

  -- Flatten nodes; chains own a contiguous range.
  local flat = {}
  for _, ch in ipairs(self.chains) do
    ch.node_first = #flat
    for _, n in ipairs(ch.nodes) do flat[#flat + 1] = { node = n, chain = ch } end
    ch.node_count = #ch.nodes
  end

  -- Collect user fns in first-appearance order (primary then secondary).
  local fn_index, fn_order = {}, {}
  local function add_fn(name)
    if name and not fn_index[name] then
      fn_index[name] = #fn_order
      fn_order[#fn_order + 1] = name
    end
  end
  for _, e in ipairs(flat) do add_fn(e.node.fn); add_fn(e.node.fn2) end

  -- Pack params; each param-bearing node gets a contiguous slice.
  local pool = {}
  for i, e in ipairs(flat) do
    local n = e.node
    if n.params and #n.params > 0 then
      n._off, n._count = #pool, #n.params
      for _, p in ipairs(n.params) do
        if type(p) == "table" and p.chain then
          local idx = chain_index[p.chain]
          if not idx then error("node references unknown chain: " .. p.chain) end
          pool[#pool + 1] = { value = idx, label = "->" .. p.chain }
        else
          pool[#pool + 1] = { value = p }
        end
      end
    else
      n._off, n._count = 0, 0
    end
    n._index = i - 1
  end

  return { chain_index = chain_index, flat = flat, fn_index = fn_index,
           fn_order = fn_order, pool = pool }
end

----------------------------------------------------------------------
-- C emission
----------------------------------------------------------------------
local function rep(s, n) return string.rep(s, n) end
local function pad(s, w) return s .. rep(" ", math.max(0, w - #s)) end

function Module:generate()
  local L = self:_resolve()
  local name = self.name
  local out = {}
  local function w(s) out[#out + 1] = s end

  -- header
  w(("/*\n * %s_module.c — GENERATED by cfl_dsl (LuaJIT). DO NOT EDIT.\n"):format(name))
  w(" * Regenerate with:  make dsl   (or  luajit dsl/gen.lua dsl/examples/" .. name .. ".lua)\n */\n")
  w(('#include "%scfl_engine.h"\n'):format(self.include_prefix))
  w(('#include "%scfl_progmem.h"\n\n'):format(self.include_prefix))

  -- fn enum + extern decls + user_fns table
  if #L.fn_order > 0 then
    local maxn = 0
    for _, fn in ipairs(L.fn_order) do maxn = math.max(maxn, #fn_enum(fn)) end
    w("enum {\n")
    for i, fn in ipairs(L.fn_order) do
      w(("    %s = %d%s\n"):format(pad(fn_enum(fn), maxn), i - 1, i < #L.fn_order and "," or ""))
    end
    w("};\n\n")

    for _, fn in ipairs(L.fn_order) do
      w(("extern cfl_status_t %s(cfl_engine_t* eng, uint8_t node_idx,\n"):format(fn))
      w(("%suint8_t event_id, uint16_t event_data);\n"):format(rep(" ", #("extern cfl_status_t " .. fn .. "("))))
    end
    w("\n")

    w(("static const cfl_user_fn_t %s_user_fns[] = {\n"):format(name))
    for i, fn in ipairs(L.fn_order) do
      w(("    [%s] = %s%s\n"):format(pad(fn_enum(fn), maxn), fn, i < #L.fn_order and "," or ""))
    end
    w("};\n\n")
  end

  -- params pool (C forbids a 0-length array; emit a single 0 placeholder)
  w(("static const PROGMEM uint16_t %s_params[] = {\n"):format(name))
  if #L.pool == 0 then
    w("    0   /* unused: this module has no node params */\n")
  else
    for i, p in ipairs(L.pool) do
      local comma = i < #L.pool and "," or ""
      local cmt = p.label and ("   /* " .. p.label .. " */") or ""
      w(("    %d%s%s\n"):format(p.value, comma, cmt))
    end
  end
  w("};\n\n")

  -- nodes
  w(("static const PROGMEM cfl_node_desc_t %s_nodes[] = {\n"):format(name))
  -- column widths
  local KW, FW = 0, 0
  for _, e in ipairs(L.flat) do
    KW = math.max(KW, #KIND[e.node.kind].macro)
    local fn = e.node.fn and fn_enum(e.node.fn) or "CFL_FN_NONE"
    FW = math.max(FW, #fn)
  end
  for i, e in ipairs(L.flat) do
    local n = e.node
    if e.chain.node_first == n._index then
      w(("    /* chain %d \"%s\" */\n"):format(L.chain_index[e.chain.name], e.chain.name))
    end
    local fn  = n.fn  and fn_enum(n.fn)  or "CFL_FN_NONE"
    local fn2 = n.fn2 and fn_enum(n.fn2) or "CFL_FN_NONE"
    local comma = i < #L.flat and "," or ""
    w(("    { %s, %s, %s, %d, %d }%s  /* %d */\n"):format(
        pad(KIND[n.kind].macro, KW), pad(fn, FW), pad(fn2, FW),
        n._count, n._off, comma, n._index))
  end
  w("};\n\n")

  -- chains
  w(("static const PROGMEM cfl_chain_desc_t %s_chains[] = {\n"):format(name))
  w("    /* first count auto reserved */\n")
  for i, ch in ipairs(self.chains) do
    local comma = i < #self.chains and "," or ""
    w(("    { %4d, %4d, %4d, %6d }%s  /* %s */\n"):format(
        ch.node_first, ch.node_count, ch.auto_start, 0, comma, ch.name))
  end
  w("};\n\n")

  -- module struct
  w(("const cfl_module_t %s_module = {\n"):format(name))
  w(("    .chains        = %s_chains,\n"):format(name))
  w(("    .nodes         = %s_nodes,\n"):format(name))
  w(("    .params_pool   = %s_params,\n"):format(name))
  w(("    .user_fns      = %s_user_fns,\n"):format(name))
  w(("    .chain_count   = %d,\n"):format(#self.chains))
  w(("    .node_count    = %d,\n"):format(#L.flat))
  w(("    .user_fn_count = %d\n"):format(#L.fn_order))
  w("};\n")

  return table.concat(out)
end

return cfl
