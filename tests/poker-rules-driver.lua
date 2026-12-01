-- poker rules driver: runs an ORIGINAL games-for-dad poker cart's main.lua (unchanged) with the LOVE and wasmcart
-- calls stubbed, feeds it a seeded random input schedule frame by frame, and prints the schedule and every change
-- of the game's state (read from the closures' upvalues). tests/poker-rules.mjs writes the traces with it and the C
-- rules must replay them exactly.
--
--   lua poker-rules-driver.lua <app dir> <game: jacks|stud5|stud7> <seed> <frames>
--
-- Stubs that matter for the rules: love.math.random is a fixed LCG (the C checker runs the same one: the shuffle
-- stirs it in), the sounds module is silent (the original's sound variant picks also drew from love.math.random,
-- which only the host's seed decides), dt is exactly 1/60.
local appDir, game, seed, frames = arg[1], arg[2], tonumber(arg[3]), tonumber(arg[4])
print(string.format("game %s %d", game, seed))
package.path = appDir .. "/?.lua;" .. package.path

-- the host random: the C side's tests/poker-rules host_random does the same
local hs = 12345
local function hostRandom(n)
  hs = (hs * 1103515245 + 12345) % 2147483648
  return hs % math.floor(n) + 1
end

local nop = function() end
local img = { getWidth = function() return 500 end, getHeight = function() return 726 end }
local gfx = setmetatable({ newImage = function() return img end, newFont = function() return {} end,
  getWidth = function() return 1920 end, getHeight = function() return 1080 end }, { __index = function() return nop end })
local downNow, ptrDown, ptrX, ptrY = {}, false, 0, 0
love = {
  graphics = gfx,
  audio = { newSource = function() return { stop = nop, setVolume = nop, play = nop } end },
  pad = { isDown = function(b) return downNow[b] == true end },
  math = { random = function(n) return hostRandom(n) end },
}
wc = { pointer = function(slot)
  if slot == 1 then return ptrX, ptrY, ptrDown and 1 or 0, ptrDown end
  return 0, 0, 0, false
end }
package.loaded["lib.sounds"] = { loadAll = nop, play = nop }

if game == "eval" then
  -- the evaluator alone: random hands (biased toward made hands) through the original poker.lua
  local cards, poker = require("lib.cards"), require("lib.poker")
  local es = seed
  local function er(n) es = (es * 1664525 + 1013904223) % 4294967296; return (es >> 8) % n end
  local R, S = cards.RANKS, cards.SUITS
  local function hand(n)
    local h, used = {}, {}
    local pool = 2 + er(12)  -- a few ranks only: pairs, trips, boats come often
    local suits = 1 + er(4)  -- a few suits only: flushes come often
    while #h < n do
      local r, s
      if er(3) == 0 then r, s = R[1 + er(13)], S[1 + er(4)]
      else
        local lo = er(14 - math.min(pool, 13))
        r, s = R[1 + lo + er(math.min(pool, 13))], S[1 + er(suits)]
      end
      if er(9) == 0 then r = ({ "A", "2", "3", "4", "5" })[1 + er(5)] end  -- the wheel
      if not used[r .. s] then used[r .. s] = true; h[#h + 1] = { rank = r, suit = s, id = r .. s } end
    end
    return h
  end
  local function ids(h) local t = {} for i, c in ipairs(h) do t[i] = c.id end return table.concat(t, ",") end
  local function set(x, n) local t = "" for i = 1, n do t = t .. (x[i] and "1" or "0") end return t end
  for _ = 1, frames do
    local a, b = hand(5), hand(5)
    local k, _, idx = poker.evaluate(a)
    print(string.format("e %s %s %s %s %s %d", ids(a), k, set(idx, 5), table.concat(poker.strength(a), ","), ids(b), poker.compare(a, b)))
    local h7 = hand(7)
    local k7, _, idx7 = poker.best5(h7)
    print(string.format("b %s %s %s", ids(h7), k7, set(idx7, 7)))
  end
  return
end
dofile(appDir .. "/main.lua")
love.load()

-- every upvalue reachable from love.update / love.draw, by name (the game's locals)
local function upvalues()
  local seen, out = {}, {}
  local function walk(fn)
    if seen[fn] then return end
    seen[fn] = true
    local i = 1
    while true do
      local name, val = debug.getupvalue(fn, i)
      if not name then break end
      if out[name] == nil then out[name] = { fn = fn, i = i } end
      if type(val) == "function" then walk(val) end
      i = i + 1
    end
  end
  walk(love.update)
  walk(love.draw)
  return out
end
local UP = upvalues()
local function get(name)
  local u = UP[name]
  if not u then return nil end
  local _, v = debug.getupvalue(u.fn, u.i)
  return v
end

local function cardStr(c, dealer)
  if not c then return "--" end
  local s = c.id
  if c.held then s = s .. "h" end
  if c.flying then s = s .. "f" end
  if dealer ~= nil and c.faceUp then s = s .. "u" end
  return s
end
local function setStr(set, n)
  if not set then return "-" end
  local s = ""
  for i = 1, n do s = s .. (set[i] and "1" or "0") end
  return s
end
local function str(v) if v == nil then return "-" end return tostring(v):gsub(" ", "_") end

local function snapshot()
  if game == "jacks" then
    local hand = get("hand")
    local cs = {}
    for i = 1, 5 do cs[i] = cardStr(hand[i]) end
    return table.concat({ get("state"), get("bankroll"), get("focus"), table.concat(cs, ","), str(get("resultText")),
      setStr(get("resultIdx"), 5), get("lastWin"), str(get("moneyMood")), tostring(get("refillMsg")),
      tostring(get("confirmHeld")) }, " ")
  end
  local N = game == "stud7" and 7 or 5
  local p, d = get("pHand"), get("dHand")
  local ps, ds = {}, {}
  for i = 1, N do ps[i] = cardStr(p[i], true); ds[i] = cardStr(d[i], true) end
  local menu, labels = get("MENU"), {}
  for i, m in ipairs(menu) do labels[i] = (m.label:gsub(" ", "")) end
  local w = get("winIdx")
  return table.concat({ get("state"), get("bankroll"), get("staked"), get("street"), get("focus"), get("pendingBet"),
    tostring(get("raisedThisStreet")), table.concat(ps, ","), table.concat(ds, ","),
    (#labels > 0 and table.concat(labels, ",") or "-"), str(get("dealerLine")), str(get("actionLine")),
    str(get("resultText")), w and setStr(w.p, N) or "-", w and setStr(w.d, N) or "-", str(get("moneyMood")),
    get("dealerFace"), tostring(get("refillMsg")), tostring(get("confirmHeld")) }, " ")
end

-- the input schedule: its own LCG (not the host's), pressing what a person would, plus bounces and stray taps
local is = seed
local function irand(n)
  is = (is * 1664525 + 1013904223) % 4294967296
  return (is >> 8) % n
end
local BUTTONS = { "a", "b", "left", "right", "up", "down" }
local BIT = { a = 1, b = 2, left = 4, right = 8, up = 16, down = 32 }
-- tap targets (centres in the original's 1920x1080 layout): jacks: 0 the button, 1..5 the cards; stud: the three
-- spots of the button column (0 is DEAL too); -1 an empty spot of the felt
local TAPS
if game == "jacks" then
  TAPS = { [0] = { 960, 950 } }
  for i = 1, 5 do TAPS[i] = { 238 + (i - 1) * 296 + 130, 420 + 189 } end
else
  TAPS = { [0] = { 1750, 586 }, [1] = { 1750, 758 }, [2] = { 1750, 930 } }
end
TAPS[-1] = { 40, 300 }

local events = {}  -- frame -> {down mask, ptr, target}
local f = 1
while f <= frames do
  local kind = irand(100)
  local hold = 1 + irand(12)
  local down, ptr, target = 0, false, -1000
  -- stud: fewer menu moves (each one risks walking onto FOLD), so hands reach the showdown
  local T = game == "jacks" and { 38, 46, 76, 80 } or { 52, 62, 72, 75 }
  if kind < T[1] then down = BIT.a
  elseif kind < T[2] then down = BIT.b
  elseif kind < T[3] then down = BIT[BUTTONS[3 + irand(4)]]
  elseif kind < T[4] then down = BIT.a | BIT.b
  else
    ptr = true
    local n = game == "jacks" and 6 or 3
    target = irand(n + 1) - 1
    if game ~= "jacks" and irand(3) > 0 then target = irand(2) end
  end
  events[f] = { down, ptr, target }
  local gap = irand(10) < 2 and 1 + irand(8) or 4 + irand(40)  -- now and then a bounce-fast press
  events[f + hold] = events[f + hold] or { 0, false, -1000 }
  f = f + hold + gap
end

local cur = { 0, false, -1000 }
local last = nil
for frame = 1, frames do
  local e = events[frame]
  if e then
    cur = e
    for _, b in ipairs(BUTTONS) do downNow[b] = (e[1] & BIT[b]) ~= 0 end
    ptrDown = e[2]
    local t = TAPS[e[3]] or TAPS[-1]
    ptrX, ptrY = t[1], t[2]
    print(string.format("i %d %d %d %d", frame, e[1], e[2] and 1 or 0, e[3] == -1000 and -1 or e[3]))
  end
  love.update(1 / 60)
  local s = snapshot()
  if s ~= last then
    print(string.format("s %d %s", frame, s))
    last = s
  end
end
print(string.format("end %d", frames))
