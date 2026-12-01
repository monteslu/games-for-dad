-- The ORIGINAL spades cart's rules, scoring and CPU, driven headless over a file of deals so its every bid, card
-- and score can be compared line for line with the C port (tests/spades-rules.mjs runs both and diffs them).
-- The game flow below is the original main.lua's: west, partner, east bid, then you (here the CPU's own suggested
-- bid, which is what the bid picker defaults to); west leads; the taker leads; scores carry until a team wins.
--
--   lua oracle.lua <original spades/app dir> <deals file>
local appDir, dealsFile = arg[1], arg[2]
assert(appDir and dealsFile, "usage: lua oracle.lua <spades/app dir> <deals file>")
package.path = appDir .. "/?.lua;" .. package.path

-- the shared cards lib wants love.graphics for its art; the pure logic only needs the rank values
package.preload["lib.cards"] = function()
  local val = {}
  for i, r in ipairs({"2", "3", "4", "5", "6", "7", "8", "9", "T", "J", "Q", "K", "A"}) do val[r] = i + 1 end
  return { val = val }
end

local rules = require("rules")
local scoring = require("scoring")
local bot = require("bot")
local V = require("lib.cards").val
local AGGRO = {[2] = -0.25, [3] = 0, [4] = 0.25}

local out = {}
local function emit(s) out[#out + 1] = s end

local teamScore, teamBags = {0, 0}, {0, 0}
for line in io.lines(dealsFile) do
  local hands, seat = {{}, {}, {}, {}}, 1
  for part in line:gmatch("[^|]+") do
    for id in part:gmatch("%S+") do
      local c = {rank = id:sub(1, 1), suit = id:sub(2, 2), id = id}
      hands[seat][#hands[seat] + 1] = c
    end
    seat = seat + 1
  end
  for s = 1, 4 do rules.sortHand(hands[s]) end

  local bids, books = {}, {0, 0, 0, 0}
  local trick, spadesBroken = {}, false
  local voids = {{}, {}, {}, {}}
  local playedSuit = {S = {}, H = {}, C = {}, D = {}}

  local function teamNeed(team)
    local teamBid, toward = 0, 0
    for s = 1, 4 do
      if rules.teamOf(s) == team and bids[s] and bids[s] > 0 then
        teamBid = teamBid + bids[s]
        toward = toward + books[s]
      end
    end
    return teamBid > 0 and toward < teamBid
  end
  local function nilActive(s) return bids[s] == 0 and books[s] == 0 end
  local function botCtx(s)
    local partner = rules.partner(s)
    local oppNilSeat = nil
    for o = 1, 4 do
      if rules.teamOf(o) ~= rules.teamOf(s) and bids[o] and nilActive(o) then oppNilSeat = o end
    end
    return { seat = s, trick = trick, spadesBroken = spadesBroken, needMore = teamNeed(rules.teamOf(s)),
      myNilActive = nilActive(s), partnerSeat = partner, partnerNilActive = nilActive(partner),
      oppNilSeat = oppNilSeat, voids = voids, playedSuit = playedSuit }
  end

  for _, s in ipairs({2, 3, 4}) do
    bids[s] = bot.suggestBid(hands[s], {bids = bids, partnerSeat = rules.partner(s), aggro = AGGRO[s]})
    emit("B " .. (s - 1) .. " " .. bids[s])
  end
  bids[1] = bot.suggestBid(hands[1], {bids = bids, partnerSeat = 3})
  emit("B 0 " .. bids[1])

  local turn = 2
  for _ = 1, 13 do
    for _ = 1, 4 do
      local idx = bot.choose(hands[turn], botCtx(turn))
      local legal, ok = rules.legalPlays(hands[turn], trick, spadesBroken), false
      for _, i in ipairs(legal) do if i == idx then ok = true end end
      assert(ok, "the original bot picked an illegal card")
      local c = hands[turn][idx]
      if #trick > 0 and c.suit ~= trick[1].card.suit then voids[turn][trick[1].card.suit] = true end
      playedSuit[c.suit][V[c.rank]] = true
      table.remove(hands[turn], idx)
      trick[#trick + 1] = {seat = turn, card = c}
      if c.suit == "S" then spadesBroken = true end
      emit("P " .. (turn - 1) .. " " .. c.id)
      turn = rules.nextSeat(turn)
    end
    local winner = rules.bookWinner(trick)
    books[winner] = books[winner] + 1
    emit("T " .. (winner - 1))
    trick = {}
    turn = winner
  end

  local r1 = scoring.scoreTeam({members = {1, 3}, bids = bids, books = books}, teamBags[1])
  local r2 = scoring.scoreTeam({members = {2, 4}, bids = bids, books = books}, teamBags[2])
  teamScore[1], teamScore[2] = teamScore[1] + r1.delta, teamScore[2] + r2.delta
  teamBags[1], teamBags[2] = r1.bags, r2.bags
  emit(string.format("S %d %d %d %d %d %d", r1.delta, r2.delta, r1.bags, r2.bags, teamScore[1], teamScore[2]))
  if (teamScore[1] >= scoring.GAME_TO or teamScore[2] >= scoring.GAME_TO) and teamScore[1] ~= teamScore[2] then
    emit("G " .. (teamScore[1] > teamScore[2] and 0 or 1))
    teamScore, teamBags = {0, 0}, {0, 0}
  end
end
io.write(table.concat(out, "\n"), "\n")
