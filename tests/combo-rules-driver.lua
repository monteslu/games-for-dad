-- combo-rules-driver.lua: runs the original Lua game's own merge.lua (and the tier tables of its balls.lua) over
-- generated tables and prints each with the original's answers, for tests/combo-rules.mjs to replay through the C
-- port (build/native/games/combo/combo_rules_check).
--
--   lua tests/combo-rules-driver.lua <the original's combo/app directory> <seed> <count>
--
-- Lines:  life <maxAllowed> <n> <tiers...> = <lifeCost> <life> <warning>
--         score <tier> <combo> = <mergeScore>
-- Numbers print with %.17g. merge.lua and the tables are pure; nothing is stubbed.

local appdir, seed, count = arg[1], tonumber(arg[2]), tonumber(arg[3])
assert(appdir and seed and count, "usage: lua combo-rules-driver.lua <app dir> <seed> <count>")
package.path = appdir .. "/?.lua;" .. package.path
local merge = require("merge")
local balls = require("balls")

local state = math.tointeger(seed) & 0xffffffff
if state == 0 then state = 0x9e3779b9 end
local function nextu32()
  local x = state
  x = x ~ ((x << 13) & 0xffffffff)
  x = x ~ (x >> 17)
  x = x ~ ((x << 5) & 0xffffffff)
  state = x
  return x
end
local function rint(n) return 1 + (nextu32() % n) end
local function f(v) return string.format("%.17g", v) end

for _ = 1, count do
  local n = rint(16) - 1
  local list, tiers = {}, {}
  for i = 1, n do
    local t = rint(balls.TIERS)
    if rint(3) > 1 then t = rint(2) end
    tiers[i] = t
    list[i] = { tier = t, dead = false }
  end
  local maxAllowed = ({ 24, 24, 24, 12, 40 })[rint(5)]
  print(string.format("life %d %d %s = %s %s %d", maxAllowed, n, table.concat(tiers, " "), f(merge.lifeCost(list)),
    f(merge.life(list, maxAllowed)), merge.warning(list, maxAllowed) and 1 or 0))
  local tier, combo = rint(balls.TIERS), ({ 1, 1, 2, 4, 8, 0 })[rint(6)]
  print(string.format("score %d %d = %s", tier, combo, f(merge.mergeScore(tier, combo))))
end
