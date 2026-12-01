-- eightball-rules-driver.lua: runs the original Lua game's own rules.lua and bot.lua over generated situations and
-- prints each situation with the original's answer, one line each, for tests/eightball-rules.mjs to replay through
-- the C port (build/native/games/eightball/eightball_rules_check).
--
--   lua tests/eightball-rules-driver.lua <the original's eightball/app directory> <seed> <count>
--
-- Lines:
--   judge <g0> <g1> <seat> <pocketed 16 x 0/1> <first> <scratch> <rail> <break> <npot> <pots...> <noff> <offs...>
--         = <foul> <lose> <win> <cont> <rerack> <assigned> <reason with _ for spaces>
--   bot <target> <cx> <cz> <rngseed> <16 x num,x,z,pocketed>
--         = <choose ok> <angle> <power> <ballnum> | <safety ok> <angle> <power> <ballnum> | <place x> <place z>
-- Groups and targets: 0 none (open), 1 solids, 2 stripes, 3 the eight. Numbers print with %.17g.
--
-- Nothing is stubbed: both modules are pure. The random number generator handed to the bot is xorshift32 (the same
-- one the C check uses), so both sides draw the same numbers.

local appdir, seed, count = arg[1], tonumber(arg[2]), tonumber(arg[3])
assert(appdir and seed and count, "usage: lua eightball-rules-driver.lua <app dir> <seed> <count>")
package.path = appdir .. "/?.lua;" .. package.path
local rules = require("rules")
local bot = require("bot")
local tbl = require("table3d")

local state = 0
local function seedrng(s)
  state = math.tointeger(s) & 0xffffffff
  if state == 0 then state = 0x9e3779b9 end
end
local function nextu32()
  local x = state
  x = x ~ ((x << 13) & 0xffffffff)
  x = x ~ (x >> 17)
  x = x ~ ((x << 5) & 0xffffffff)
  state = x
  return x
end
local function rnd() return (nextu32() >> 8) / 16777216.0 end
local function rint(n) return 1 + (nextu32() % n) end

local GROUPNAME = { [0] = nil, [1] = rules.SOLIDS, [2] = rules.STRIPES }
local function gid(g)
  if g == rules.SOLIDS then return 1 elseif g == rules.STRIPES then return 2 elseif g == "eight" then return 3 end
  return 0
end
local function b(v) return v and 1 or 0 end
local function f(v) return string.format("%.17g", v) end

seedrng(seed)
for _ = 1, count do
  -- ── a judged shot ──
  local pocketed = {}
  for n = 0, 15 do pocketed[n] = false end
  local g0 = 0
  if rnd() < 0.7 then g0 = rint(2) end
  local g1 = g0 == 0 and 0 or (3 - g0)
  -- balls already down before the shot, sometimes a whole group (so the 8 is on)
  local before = rint(14) - 1
  if rnd() < 0.25 then
    for n = 1, 7 do pocketed[n] = true end
  end
  for _ = 1, before do
    local n = rint(15)
    if n ~= 8 then pocketed[n] = true end
  end
  -- this shot's balls
  local pots, npot = {}, 0
  local k = rint(5) - 1
  if rnd() < 0.15 then k = 0 end
  for _ = 1, k do
    local n = rint(15)
    if rnd() < 0.15 then n = 8 end
    if not pocketed[n] then
      pocketed[n] = true
      npot = npot + 1
      pots[npot] = n
    end
  end
  local offs, noff = {}, 0
  if rnd() < 0.05 then
    local n = rnd() < 0.5 and 8 or rint(15)
    if not pocketed[n] then pocketed[n] = true; noff = 1; offs[1] = n end
  end
  local seat = rint(2)
  local groups = { [1] = GROUPNAME[g0], [2] = GROUPNAME[g1] }
  local balls = {}
  for n = 0, 15 do balls[#balls + 1] = { num = n, pocketed = pocketed[n] } end
  local st = { groups = groups, balls = balls }
  local first = nil
  if rnd() < 0.85 then first = rint(15) end
  local shot = { firstHit = first, pocketed = pots, cueScratched = rnd() < 0.2, railAfter = rnd() < 0.5,
                 isBreak = rnd() < 0.1, offTable = offs }
  local v = rules.judge(st, seat, shot)
  local pm = {}
  for n = 0, 15 do pm[#pm + 1] = tostring(b(pocketed[n])) end
  local line = { "judge", g0, g1, seat - 1, table.concat(pm, ""), first or -1, b(shot.cueScratched), b(shot.railAfter),
                 b(shot.isBreak), npot }
  for i = 1, npot do line[#line + 1] = pots[i] end
  line[#line + 1] = noff
  for i = 1, noff do line[#line + 1] = offs[i] end
  line[#line + 1] = "="
  line[#line + 1] = b(v.foul); line[#line + 1] = b(v.lose); line[#line + 1] = b(v.win)
  line[#line + 1] = b(v.continue); line[#line + 1] = b(v.rerack); line[#line + 1] = gid(v.assigned)
  line[#line + 1] = v.reason and v.reason:gsub(" ", "_") or "-"
  print(table.concat(line, " "))

  -- ── the CPU's choice on a table ──
  local bb = {}
  local cx = (rnd() * 2 - 1) * (tbl.W - tbl.BALL_R)
  local cz = (rnd() * 2 - 1) * (tbl.H - tbl.BALL_R)
  bb[1] = { num = 0, x = cx, z = cz, pocketed = false }
  local order = {}
  for n = 1, 15 do order[n] = n end
  for i = 15, 2, -1 do local j = rint(i); order[i], order[j] = order[j], order[i] end
  local downs = rint(16) - 1
  for i = 1, 15 do
    bb[i + 1] = { num = order[i], x = (rnd() * 2 - 1) * (tbl.W - tbl.BALL_R), z = (rnd() * 2 - 1) * (tbl.H - tbl.BALL_R),
                  pocketed = i <= downs }
  end
  local target = ({ nil, rules.SOLIDS, rules.STRIPES, "eight" })[rint(4)]
  local rs = nextu32()
  local parts = { "bot", gid(target), f(cx), f(cz), rs }
  for i = 1, 16 do
    parts[#parts + 1] = string.format("%d,%s,%s,%d", bb[i].num, f(bb[i].x), f(bb[i].z), b(bb[i].pocketed))
  end
  local saved = state
  seedrng(rs)
  local snap = { balls = bb, cue = { x = cx, z = cz } }
  local c = bot.chooseShot(snap, target, rnd)
  local s = bot.safetyShot(snap, target, rnd)
  local p = bot.placeCue({ balls = bb, cue = bb[1] }, target)
  state = saved
  parts[#parts + 1] = "="
  if c then parts[#parts + 1] = string.format("1 %s %s %d", f(c.angle), f(c.power), c.target)
  else parts[#parts + 1] = "0 0 0 -1" end
  parts[#parts + 1] = "|"
  if s then parts[#parts + 1] = string.format("1 %s %s %d", f(s.angle), f(s.power), s.target)
  else parts[#parts + 1] = "0 0 0 -1" end
  parts[#parts + 1] = "|"
  parts[#parts + 1] = string.format("%s %s", f(p.x), f(p.z))
  print(table.concat(parts, " "))
end
