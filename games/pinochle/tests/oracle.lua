-- The ORIGINAL pinochle cart's rules, meld, scoring and CPU, driven headless over a file of deals so its every bid,
-- trump, pass, meld, card and score can be compared line for line with the C port (tests/pinochle-rules.mjs).
-- The flow is the original main.lua's; where it waits for you, this plays the CPU's own choice for your seat:
-- bid what it suggests (or pass), name its best trump, pass what it would pass.
--
--   lua oracle.lua <original pinochle/app dir> <deals file>
local appDir, dealsFile = arg[1], arg[2]
assert(appDir and dealsFile, "usage: lua oracle.lua <pinochle/app dir> <deals file>")
package.path = appDir .. "/?.lua;" .. package.path
package.preload["lib.cards"] = function() return { val = {}, rand = function() error("no shuffling here") end } end

local rules = require("rules")
local meld = require("meld")
local scoring = require("scoring")
local bot = require("bot")
local AGGRO = {[2] = -0.2, [3] = 0.1, [4] = 0.2}
local SEATCH = {S = 0, H = 1, C = 2, D = 3}

local out = {}
local function emit(s) out[#out + 1] = s end

local function moveCards(from, to, idx)
  table.sort(idx, function(a, b) return a > b end)
  for _, i in ipairs(idx) do to[#to + 1] = table.remove(from, i) end
end
local function ids(hand, idx)
  local t = {}
  for _, i in ipairs(idx) do t[#t + 1] = hand[i].id end
  return table.concat(t, " ")
end

local teamScore = {0, 0}
for line in io.lines(dealsFile) do
  local hands, seat = {{}, {}, {}, {}}, 1
  for part in line:gmatch("[^|]+") do
    for id in part:gmatch("%S+") do
      local r, s, c = id:sub(1, 1), id:sub(2, 2), tonumber(id:sub(3, 3))
      hands[seat][#hands[seat] + 1] = {rank = r, suit = s, id = r .. s, copy = c, uid = id}
    end
    seat = seat + 1
  end
  for s = 1, 4 do rules.sortHand(hands[s]) end

  -- bidding: west, partner, east, then you
  local highBid, declarer = nil, nil
  for _, s in ipairs({2, 3, 4}) do
    local b = bot.suggestBid(hands[s], {aggro = AGGRO[s], highBid = highBid})
    if b then highBid, declarer = b, s end
    emit("B " .. (s - 1) .. " " .. (b or 0))
  end
  local mine = bot.suggestBid(hands[1], {highBid = highBid})
  if mine then highBid, declarer = mine, 1 end
  emit("B 0 " .. (mine or 0))
  if not declarer then
    declarer, highBid = 1, scoring.MIN_BID
    emit("F")
  end
  local trump = meld.bestTrump(hands[declarer])
  emit("R " .. SEATCH[trump])

  -- the pass: partner sends four, declarer returns four
  local partner = rules.partner(declarer)
  local idx = bot.choosePass(hands[partner], trump)
  emit("X " .. (partner - 1) .. " " .. ids(hands[partner], idx))
  moveCards(hands[partner], hands[declarer], idx)
  rules.sortHand(hands[declarer], trump)
  if partner == 1 then rules.sortHand(hands[1], trump) end
  idx = bot.chooseReturn(hands[declarer], trump)
  emit("X " .. (declarer - 1) .. " " .. ids(hands[declarer], idx))
  moveCards(hands[declarer], hands[partner], idx)
  rules.sortHand(hands[partner], trump)
  if declarer == 1 then rules.sortHand(hands[1], trump) end

  -- meld
  local teamMeld = {0, 0}
  for s = 1, 4 do
    assert(#hands[s] == 12, "pass left a hand at " .. #hands[s])
    local pts, list = meld.score(hands[s], trump)
    local names = {}
    for _, m in ipairs(list) do names[#names + 1] = m.name .. "=" .. m.pts end
    emit("M " .. (s - 1) .. " " .. pts .. " " .. table.concat(names, ","))
    teamMeld[rules.teamOf(s)] = teamMeld[rules.teamOf(s)] + pts
  end
  rules.sortHand(hands[1], trump)

  -- twelve tricks
  local teamTricks = {0, 0}
  local trick, turn = {}, declarer
  for t = 0, 11 do
    for _ = 1, 4 do
      local i = bot.choosePlay(hands[turn], {trump = trump, trick = trick, seat = turn,
        partnerSeat = rules.partner(turn), tricksLeft = 12 - t})
      local c = table.remove(hands[turn], i)
      trick[#trick + 1] = {seat = turn, card = c}
      emit("P " .. (turn - 1) .. " " .. c.id)
      turn = rules.nextSeat(turn)
    end
    local winner = rules.trickWinner(trick, trump)
    local pts = 0
    for _, p in ipairs(trick) do pts = pts + rules.counter[p.card.rank] end
    if t == 11 then pts = pts + rules.LAST_TRICK end
    teamTricks[rules.teamOf(winner)] = teamTricks[rules.teamOf(winner)] + pts
    emit("T " .. (winner - 1) .. " " .. pts)
    trick, turn = {}, winner
  end
  assert(teamTricks[1] + teamTricks[2] == 250, "a hand did not total 250")

  local dt = rules.teamOf(declarer)
  local ot = 3 - dt
  local rd = scoring.scoreTeam{ bid = highBid, meld = teamMeld[dt], tricks = teamTricks[dt] }
  local ro = scoring.scoreTeam{ meld = teamMeld[ot], tricks = teamTricks[ot] }
  teamScore[dt] = teamScore[dt] + rd.delta
  teamScore[ot] = teamScore[ot] + ro.delta
  local d = {}
  d[dt], d[ot] = rd.delta, ro.delta
  emit(string.format("S %d %d %d %d", d[1], d[2], teamScore[1], teamScore[2]))
  local w = scoring.winner(teamScore, dt)
  if w then
    emit("G " .. (w - 1))
    teamScore = {0, 0}
  end
end
io.write(table.concat(out, "\n"), "\n")
