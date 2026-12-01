-- Bowling - ten frames, no clock, no way to lose badly.
--
-- BUILT ON THE DEFAULT RENDERER. Every solid thing here -- the lane, the
-- gutters, the ten pins, the ball -- is created through
-- love.physics3d.debug, which makes the collision shape AND the mesh that
-- draws it from the same numbers. There is no second description of the
-- geometry anywhere, so the picture cannot disagree with the simulation.
--
-- That is deliberate. Minigolf was built the other way -- art authored
-- separately from colliders -- and every rendering bug in it was a mesh
-- disagreeing with its body: a bumper offset twice and hanging in the sky,
-- a flat cap colliding as a 267x161 wall, a mirrored camera. Starting from
-- the physics view means those bugs cannot be written in the first place.
--
-- SCALE. Physics runs in cart pixels via b3.set_meter, as everywhere else
-- in this family. A real lane is 60 feet from foul line to headpin and 42
-- inches wide; at 34 px per foot that is 2040 x 119 -- too long for one
-- screen, so the lane is laid along +z and the camera watches it from the
-- side, square-on, framing the ball and the rack together.
--
-- THE FAMILY RULE: nothing moves unless he moves it. No shot clock, no
-- timer on the aim, and the ball waits at the foul line until he throws.

local theme  = require("lib.theme")
local ui     = require("lib.ui")
local sounds = require("lib.sounds")
local art    = require("art")
local dream  = require("3DreamEngine.init")
local dbg    = love.physics3d.debug

-- ── the alley, in cart pixels ─────────────────────────────────────────

local PPM      = 90                 -- pixels per metre
local GRAVITY  = -9.81 * PPM

-- THE LANE'S WIDTH IS SET BY THE RACK, not chosen.
--
-- A real lane is 42in wide with pins on 12in centres -- exactly 3.5 times
-- the spacing -- and that ratio is not decorative: it is what puts the
-- corner pins just inside the boards, clearing the gutter by about 0.6in.
--
-- At 300 this was WRONG IN A WAY YOU COULD SEE. The outermost pins sit at
-- 1.5 spacings (144px) and are 22px in radius, so their outer edge lands at
-- 166px against a half-width of 150 -- the corner pins overhung the lane by
-- 16px and stood partly over the gutter, which is not a tight rack, it is
-- an impossible one.
--
-- 344 is 3.58 spacings: true to life, plus a couple of px of margin because
-- at this scale a 2px clearance disappears into a rounding error.
local LANE_W   = 344
-- LONG, close to life. A real lane is 60ft from foul line to headpin and
-- 42in wide -- about 17:1. This ran at 4.6:1 for a while because a LEVEL
-- side camera flattens a long rack into a single row, and the length had to
-- pay for that. The 45-degree tilt fixes it at the source: looking down at
-- the deck opens the four rows out again, so the lane can be its real
-- proportions. 4200:300 is 14:1, most of the way there while keeping the
-- ball big enough to see.
-- SHORTENED 10%, from 4600. The ball starts at the far left of the frame
-- and sat about 150px from the edge -- close enough that a thumb coming in
-- from the left of a tablet lands on it rather than beside it. A shorter
-- run brings the foul line in and gives that hand somewhere to start.
--
-- The pins move with it (PIN_ROW_Z below), so the RUN shortens rather than
-- the rack sliding down a longer lane -- the proportions of the alley stay
-- what they were.
local LANE_LEN = 4140               -- foul line to the pit

-- WHERE THE BOARDS START.
--
-- The lane used to begin at z=0 and the ball at z=120, so the near end of
-- the alley sat hard against the left edge of the frame with the ball
-- almost on top of it. Chopping the boards back moves the whole left edge
-- of the picture inward -- the camera frames the ball and the rack, and
-- the ball comes with it -- which is what actually opens up room for a
-- hand on a tablet.
--
-- The ball starts ON the foul line plus its own radius, so these two can
-- never drift apart: boards before the ball are boards nobody uses.
local FOUL_Z   = 620
local LANE_Y   = 0                  -- the lane surface sits at y=0
local GUTTER_W = 90
local WALL_H   = 60

-- THE PIT, behind the pin deck. At 68px per foot (the lane is 60ft over
-- 4080px) a real ten-foot pit is 680px. The first version had a backboard
-- 179px past the back row -- 2.6 feet -- so pins bounced straight off it
-- and back onto the deck instead of flying away and staying gone.
local PIT_LEN   = 680
local PIT_DEPTH = 150               -- how far below the lane the well sits

local BALL_R   = 52
-- PIN_R IS THE PIN'S WIDEST RADIUS -- its belly -- because that is what
-- everything else measures clearance against: whether the rack fits on the
-- boards, where the deck ends, whether a pin has been shifted off its spot.
--
-- TRUE TO SCALE. Pins sit on 12in centres and PIN_SPACING is 96px, so the
-- lane runs at 8px per inch, and a real pin is 4.766in at the belly -- a
-- radius of 19. It was 28.6, FIFTY PERCENT TOO FAT, which left gaps
-- between neighbours of 0.40 of the spacing where a real rack has 0.60.
-- A rack packed that tightly cannot help but chain-react, which is why
-- almost every ball was striking.
local PIN_R    = 19
-- A real pin is 15in tall, which at 8px per inch is 120.
local PIN_H    = 120

-- Where the pins stand. Ten pins, four rows, 12in centres -- the real
-- triangle, pointing back at the bowler.
local PIN_SPACING = 96
local PIN_ROW_Z   = 3740            -- the headpin, moved with the lane

-- ── PIN ACTION ────────────────────────────────────────────────────────
--
-- The pins knocking EACH OTHER down is the entire game. A ball 8.5in across
-- can physically touch three or four pins in a ten-pin rack; the other six
-- or seven fall because the pins they were standing next to hit them. That
-- chain reaction is what separates a strike from a split, and it is the
-- thing a bowling game has to get right.
--
-- IT WAS NOT HAPPENING. Measured across a spread of aims, a dead-centre
-- hit took 9 pins but EVERY pocket and edge hit took exactly 1 -- a pin
-- would topple and its neighbours would ignore it. Three causes, all here:
--
--   1. DAMPING. Pins ran at 0.6 linear / 0.7 angular, which bleeds a struck
--      pin's velocity away almost as fast as it is given, so it fell over
--      in place instead of travelling into its neighbours. Real pins are
--      hardwood on hardwood: they slide and tumble a long way, and the only
--      honest damping is the friction that is already modelled.
--   2. RESTITUTION 0.08 -- nearly dead. A pin absorbed the impact instead
--      of passing it on. Maple on maple is springy; a pin struck hard
--      visibly bounces off its neighbour.
--   3. MASS RATIO 7.66:1. A real ball is 14lb against a 3.5lb pin, so 4:1.
--      At nearly twice that the ball ploughs straight through the rack
--      barely deflecting, which is both wrong and much less interesting --
--      the deflection is what carries the ball into the 5 pin behind.
local BALL_FRICTION, BALL_REST, BALL_ROLL = 0.18, 0.05, 0.004

-- Maple on maple. Friction moderate (pins skid across a waxed deck),
-- restitution high enough that a hit is passed along rather than swallowed.
local PIN_FRICTION,  PIN_REST            = 0.22, 0.55

-- Densities, chosen for a 4:1 ball-to-pin mass ratio -- real bowling's.
-- The pin's own volume comes out of its six stacked hulls, so this is set
-- against that rather than picked to look right.
local PIN_DENSITY  = 0.9
-- RE-SOLVED when the pins were slimmed to true scale. A thinner pin is a
-- much lighter one -- the volume fell from 187899 to 65771 -- so the old
-- 1.15 left the ball at 11.4 times a pin's mass instead of the 4:1 a real
-- 14lb ball and 3.5lb pin give. 0.40 puts it back.
local BALL_DENSITY = 0.40

-- How much a pin resists being spun and shoved. Small but not zero: a real
-- pin does eventually stop, and zero damping leaves deadwood sliding around
-- the deck for the whole settle beat.
local PIN_LIN_DAMP, PIN_ANG_DAMP = 0.04, 0.06

-- SIDE VIEW. The camera stands off the left rail, rides above the deck, and
-- looks square across the lane and down at it, so a throw travels
-- left-to-right across the screen. It backs off as the ball-to-rack span
-- grows so both stay in frame; this floor keeps it from crowding the pins
-- on the last few feet.
local SIDE_CAM_MIN_X = 900
-- How far the camera rides above the deck, as an ANGLE. 45 degrees is
-- halfway between a level side view (which flattens the rack into one row)
-- and a top-down plan (which loses the pins standing up).
--
-- 52 rather than 45: a little more of the deck turned toward the viewer,
-- which opens the four rows of the rack out further and shows more of the
-- lane's surface -- the boards and the ball's line along them are most of
-- what there is to look at. Still well short of a plan view, so the pins
-- keep their height and a standing pin still reads as standing.
local CAM_TILT       = math.rad(52)
-- The camera's FOV is VERTICAL. On a 16:9 frame the horizontal half-angle
-- is what actually has to cover the lane's length, so the fitting maths
-- works from this, not from the 56 passed to setFov.
local CAM_FOV        = 42
local CAM_HALF_H     = math.atan(math.tan(math.rad(CAM_FOV) * 0.5) * (1920 / 1080))
local CAM_FIT_SLACK  = 1.10        -- breathing room, see the fit in love.draw

-- Throwing. Pull back from the ball like every other game in the family.
-- HOW FAR HE HAS TO DRAG FOR FULL POWER.
--
-- 300 was too far, and the reason is a layout one rather than a feel one.
-- The pull is `dy` measured DOWNWARD from wherever the finger lands, the
-- scoreboard owns the top 200px, and the spin meter's tap zone owned
-- everything below y=846 -- so a drag needed 300px of clear travel inside
-- a 646px band. Start any lower than y=546 and FULL POWER WAS
-- UNREACHABLE, with nothing on screen to say so.
--
-- 180 opens that start band from 346px to 526px, and a shorter stroke is
-- the right direction anyway for a hand that should never have to reach.
-- 180 -> 300. There is real room on the approach behind the foul line, and
-- a short throw of the stroke makes power a twitchy thing to set: every
-- pixel was worth 0.55% of full speed, so the difference between a soft
-- roll and a hard one was a couple of centimetres of finger travel. A
-- longer pull spends that range over a distance the hand can actually
-- meter, and the drag no longer has to start high on the screen because
-- direction and power now share one gesture rather than fighting for room.
local MAX_PULL  = 300
local MAX_SPEED = 1500
-- How far BACK UP THE LANE the ball is drawn at full power, in world units.
-- Purely a display distance -- the ball is thrown from the foul line either
-- way -- and sized to the approach behind the line so a full pull reads
-- clearly without leaving the frame.
local PULL_WORLD = 760
-- ── THE HOOK ──────────────────────────────────────────────────────────
--
-- A real hook is not the ball spinning like a top. It is SIDE ROLL: the
-- ball leaves the hand rotating about a tilted axis, skids down the oiled
-- front of the lane barely gripping, and then -- as it reaches the dry
-- back end and the side rotation bites -- friction turns that rotation
-- into a sideways force and the ball arcs into the pocket. The curve
-- happens LATE, which is exactly why a hook is worth having: it comes in
-- at an angle no straight ball can.
--
-- THE OLD CODE SET ANGULAR VELOCITY ABOUT Y, which is a ball spinning
-- about the vertical -- a top. That produces no meaningful lateral force
-- at all, so the "hook" did nothing. Meanwhile drawAim drew a 21-board
-- curve, so the preview promised an arc the physics never delivered.
--
-- Modelled here as a lateral force proportional to side rotation, ramped
-- in over the length of the lane so the ball goes straight early and turns
-- late. Box3D gives us b3.body_apply_force, so this is real force on a
-- real body rather than the position of the ball being written directly.
local MAX_SPIN     = 3.2            -- rad/s of side rotation at a full sweep
-- Peak lateral force, as a multiple of the ball's own weight.
--
-- SOLVED, not guessed. Over the bite phase (1836px at 1500px/s, so 1.22s)
-- with the ramp giving a mean acceleration of HOOK_FORCE*g/2, the lateral
-- displacement is 0.5*a*t^2. A full hook should move the ball about ten
-- BOARDS -- a strong but ordinary league hook -- and a board is 344/39 =
-- 8.8px here, so ten boards is 88px. That puts HOOK_FORCE at 0.27.
--
-- The first value, 0.62, worked out to 23 boards: measured on screen, a
-- dead-centre aim with full spin hooked clean off the edge of the lane
-- into the gutter.
--
-- 0.27 -> 0.45 -> 0.80. Ten boards is a textbook league hook and it read as
-- decorative: full curve versus straight barely moved where the ball
-- finished. Sixteen boards was better but still polite.
--
-- 0.80 is about THIRTY boards -- most of the lane's width. That is more
-- than any real bowler hooks, and it is the right call for this game: the
-- curve is one of only three things the player sets, so it has to be a
-- decision you can SEE from the couch. A big arc is legible; a subtle one
-- is indistinguishable from luck. (Displacement scales linearly with
-- HOOK_FORCE, so 0.80/0.27 * 10 boards.)
-- 0.80 -> 0.58 -> 0.38. Once the spin was actually kept alive (see the re-assert
-- in love.update) the SAME force produced far more curve than it had when
-- it was fighting a rotation that had already decayed to nothing -- the
-- measured spread went 1956 -> 8565 px without touching this number. 0.80
-- was tuned against a dead ball; against a live one it hooks off the lane.
-- 0.58 still gutter-balled a full-spin shot before it reached the rack, so
-- the sustained spin is worth roughly half what the old fake shove was.
-- 0.62 -> 0.34. Only tunable once the aim bug was out of the way: every
-- earlier value was measured against shots that gutter-balled at 17 deg of
-- phantom aim, so the curve looked weak and the number kept going up. With
-- a straight pull actually going straight, 0.62 swung the ball 201px --
-- more than the lane's 172px half-width. 0.34 lands it near 110px, which
-- is a big, clearly visible arc that still finishes on the boards.
local HOOK_FORCE   = 0.34
-- Where down the lane the hook starts to bite, as a fraction of the run.
-- Real oil patterns run about 40ft of a 60ft lane.
-- 0.55 -> 0.18. MEASURED: with the old value the ball sat dead straight
-- until 77% of the way down the lane, then swung 400px in the last
-- stretch. That is a jerk at the end, not a hook -- and it is why the
-- curve "barely affected the ball" no matter how high HOOK_FORCE went. The
-- force was fine; it simply had almost no lane left to act over.
--
-- Real oil covers 40ft of a 60ft lane, but this is a game read from a
-- couch: the curve has to be visible as a PATH, not just as a different
-- final position. Biting from 18% gives the ball most of the lane to bend
-- across, so it leaves the hand, tracks, and turns -- and you can see
-- which way it is going while it still matters.
local HOOK_START   = 0.18

-- ── THE SPIN DIAL ─────────────────────────────────────────────────────
--
-- Spin gets its OWN control, because a bowler's line and a bowler's hook
-- are genuinely independent: you pick which board to roll over, and
-- separately your grip and release decide how much the ball turns over.
-- Welding them to one axis, which is what this used to do, is not a
-- simplification -- it removes a real choice and makes aiming punish you.
--
-- A ROW OF STOPS, NOT A TIMING BAR. A moving marker that has to be
-- stopped at the right instant is a reaction test, and this family's rule
-- is that nothing moves unless he moves it. These stops sit still, keep
-- their setting between balls, and can be ignored entirely: the middle is
-- no spin, and a player who never touches them gets a straight ball
-- forever and a perfectly good game.
--
--   << <  |  > >>      hard left, left, straight, right, hard right
--
-- A SWEEPING MARKER, TAPPED. The marker travels left-to-right and back
-- along the meter and a single tap stops it: where it stops is the spin.
-- Centre is straight, the ends are a full hook either way.
--
-- This is the third click of the classic golf meter (Links, Hot Shots
-- Golf), and it is the right shape for this player. The dexterity it asks
-- for is RHYTHM -- watch a thing move, press when it is where you want it
-- -- which is a judgement an old hand keeps long after fine motor control
-- for small targets goes. There is nothing to drag, nothing small to hit,
-- and one input does the whole job.
--
-- It is also slow on purpose. A full sweep takes SPIN_SWEEP seconds, which
-- is unhurried enough to watch the marker approach the middle and press,
-- and the middle is WIDE (see SPIN_DEAD): a tap anywhere near the centre
-- is a straight ball, so someone who just taps without watching gets the
-- simple game and never knows the meter was doing anything.
-- 1.7, not 2.6. The slow sweep was chosen to be unhurried, but in the hand
-- it reads as WAITING rather than as a choice -- you have already decided
-- where you want it long before the marker gets there. Quicker feels like a
-- meter you are playing rather than one you are sitting through, and the
-- wide dead zone (SPIN_DEAD) still means a tap without watching is straight.
local SPIN_SWEEP  = 1.7            -- seconds for one end-to-end pass
local SPIN_DEAD   = 0.16           -- fraction of the bar that reads as straight
local spinPos     = 0              -- -1..1, where the marker is right now
local spinDir     = 1              -- which way it is travelling
local spinSet     = false          -- has it been stopped for this ball?
local aimSpinVal  = 0              -- the spin the stop chose

-- THREE PHYSICS INPUTS, TWO GESTURES.
--
-- Bowling is direction, power and curve -- the last being real spin, which
-- Box3D turns into a late hook down the dry end of the lane.
--
--   1. THE PULLBACK sets DIRECTION AND POWER together, exactly like the
--      cue in Eight Ball and Minigolf: the drag is a vector, its angle is
--      the line and its length is how hard, and the ball goes opposite it.
--      One motion, because that is one decision -- "roll it there, that
--      hard" -- and it is the motion every cue sport already taught him.
--   2. THE CURVE METER then sweeps for a single tap.
--
-- Direction was briefly its own step. That was wrong: it made the player do
-- two gestures for a thing they describe in one breath, and it did not
-- match the other games in the collection.
local powerSet    = false          -- has the pull been locked in for this ball?
local powerVal    = 0              -- 0..1, the power that pull chose

-- Where the dial sits. Big and low, well clear of the throw drag.
--
-- SIZED TO 24 MILLIMETRES PER STOP, the touch-target floor that the Xbox
-- Accessibility Guidelines (107) and the Game Accessibility Guidelines
-- arrive at independently for tablets. On the 10-inch tablet this is
-- played on -- 1920px across roughly 217mm -- 24mm is 212px, so five stops
-- want about 1060px of the 1920.
--
-- The first pass used 128px stops: 14.5mm. Comfortably above what a phone
-- app would use, and comfortably below what an eighty-five-year-old hand
-- is entitled to. A floor is a floor, not a target.
local SPIN_UI_W = 1080
local SPIN_UI_X = (1920 - SPIN_UI_W) / 2
-- TALLER. At 96px the bar read as a thin strip under a big 3D scene, and
-- the marker inside it was a sliver -- the one moving thing in the game
-- should not be the smallest. 150 gives the track real presence and the
-- marker room to be seen crossing it from across a room.
local SPIN_UI_Y = 876
local SPIN_UI_H = 150

-- ── AIM ───────────────────────────────────────────────────────────────
--
-- DERIVED FROM THE LANE, not chosen. The ball travels 4080px from the foul
-- line to the headpin, and the furthest its centre can usefully be off the
-- centreline when it gets there is half the lane minus its own radius --
-- past that it is in the gutter. That is an angle of 0.029 rad, 1.7
-- degrees. A bowling lane is a very long, very narrow thing and the useful
-- range of aim on one is genuinely tiny.
--
-- THE CLAMP WAS 0.28 RAD -- 9.5 times too permissive, 16 degrees, which
-- puts the ball 1180px sideways by the time it reaches the pins on a lane
-- whose half-width is 172. It is why every "aimed" shot was really a gutter
-- ball that clipped the corner pin on its way past, and why pin action
-- looked broken when the ball was simply never reaching the rack.
-- FULL SWEEP REACHES THE GUTTER, by design. The first correction clamped
-- at the last line the ball can hold on the boards -- half the lane minus
-- its radius, +-120px -- but the rack itself spans +-144, so the entire
-- aim range landed inside the pins and EVERY shot struck. A game where no
-- line can miss is not easier, it is not a game.
--
-- So the clamp is the gutter's own centre: at full sweep the ball leaves
-- the boards, exactly as a real bad line does. Everything between is a
-- real choice, and the pocket is a target you can miss on either side.
local AIM_TRAVEL  = PIN_ROW_Z - FOUL_Z              -- foul line to headpin
-- THE AIM GOES WHERE YOU POINT IT, gutter included.
--
-- The geometric answer -- the angle that just reaches the gutter centre --
-- is about 4 degrees, because a lane is 3120 long and 344 wide. That is
-- honest physics and terrible feel: the line barely leaves centre however
-- far the cursor moves, so the gesture reads as ignored.
--
-- 30 degrees instead. Far more than the boards can hold, and that is the
-- point: if someone wants a sharp angle that gutters immediately, that is
-- their shot to take. Restricting the range to only the lines that CAN
-- work does not make the game easier, it makes it feel broken -- the aim
-- has to answer the finger, and missing has to be possible.
local MAX_AIM     = math.rad(30)
-- How much finger travel spends the whole aim range. A deliberate, gentle
-- sweep -- this is a game for someone who should not have to be precise,
-- and the whole span is only 1.7 degrees.
local AIM_DRAG_PX = 260
-- How far off straight-back the DRAG may point before the aim is at full
-- swing, in radians. 35 degrees: a comfortable wedge either side of
-- straight, so the whole aim range is reachable without contorting the
-- stroke, and a drag that wanders a few degrees does not lurch the line.
-- The drag's angle maps STRAIGHT THROUGH to the ball's line, 1:1, up to
-- this much off straight-back. No compression: point the pull 20 degrees
-- off and the ball leaves 20 degrees off. That is what "follows the
-- cursor" means, and it is how the pool games behave.
local AIM_SPREAD  = math.rad(30)

-- ── state ─────────────────────────────────────────────────────────────

local world
local ballBody, pins = nil, {}
local frameNo, ballNo = 1, 1        -- frame 1..10, ball 1 or 2
local rolls = {}                    -- every roll's pin count, in order
local state = "aim"                 -- aim | rolling | settling | between | done
local settleT = 0
local aimAngle, aimPull, aimSpin = 0, 0, 0
-- The spin the ball was actually THROWN with, held for the whole roll.
-- Separate from aimSpin, which is the aiming UI's live value and gets
-- reset the moment the next ball is placed -- the hook needs to keep
-- pulling long after that.
local throwSpin = 0
local dragFrom = nil
local msg, msgT = nil, 0
local standingAtFrameStart = 10
local t = 0

-- Audio state for the shot in flight. The roll is a long sound that has to
-- be cut when the ball arrives or drops in the channel, and the crash must
-- fire exactly once per roll rather than every frame the ball is near the
-- rack.
local rollingSound, hitRack, inGutter = false, false, false
local prevStanding = 10

-- FORWARD DECLARATION. endOfBall fires the celebration, and it is defined
-- well above the effects that draw it. A `local function` declared later
-- is a different upvalue entirely, so without this the strike handler
-- would call nil -- and only on a strike, which is the least convenient
-- moment to find out.
local burstSparks

local function setMsg(s, secs) msg, msgT = s, secs or 2.2 end

-- ── HEADLESS INTROSPECTION ────────────────────────────────────────────
--
-- The host can read two named debug fields, `score` and `aux`. That is the
-- whole channel, so the rest of the game's state is PACKED into aux --
-- enough for a test harness to drive ten frames and check the scoring
-- without the cart shipping any cheat keys or a debug HUD.
--
--   score : the running total, straight out of scoreGame
--   aux   : frame*100000 + ball*10000 + stateCode*1000 + rollCount*10
--           + lastRoll
--
-- aux carries the ROLL COUNT and the LAST ROLL'S PIN COUNT rather than the
-- pins currently standing. A harness cannot infer the rolls from standing
-- counts: the rack resets between frames, so sampling before and after a
-- ball straddles the reset and reports 0 for every second ball. The cart
-- already knows exactly what each ball knocked down -- it is what gets
-- pushed into `rolls` -- so it says so directly.
--
-- rollCount is 0..21 and lastRoll is 0..10, so both fit: aux stays under
-- the i32 the field is declared as.
--
-- Read with romdev's wasm({op:'read', name:'aux'}).
local STATE_CODE = { aim = 1, rolling = 2, settling = 3, between = 4, done = 5 }

-- scoreGame is defined further down; declared here so this can call it.
-- A `local function` declared later is a different upvalue entirely.
local scoreGame

local function publishState()
  if not love.debugValue then return end
  local total = scoreGame(rolls)
  love.debugValue(0, total)

  -- FIELD WIDTHS, chosen so nothing can carry into its neighbour:
  --   lastRoll  0..10   -> 11 values, low field
  --   rollCount 0..21   -> 22 values
  --   state     0..5    -> 8  (round up, room to spare)
  --   ball      1..4    -> 6  (see below)
  --   frame     1..10
  --
  -- BALL NEEDS SIX VALUES, NOT FOUR. The tenth frame increments ballNo
  -- once more as it finishes, so a game that ends on the third fill ball
  -- leaves ballNo at 4 -- and with only four values that carried into the
  -- frame field and reported FRAME 11. The game was right; the packing
  -- was too tight. Six leaves room and costs nothing.
  -- A strike is TEN, so lastRoll needs eleven values and cannot live in a
  -- single decimal digit -- packing it against 10 would make a strike read
  -- as zero with a phantom extra roll counted above it.
  local code = STATE_CODE[state] or 0
  local n = math.min(#rolls, 21)
  local last = math.min(rolls[#rolls] or 0, 10)
  -- The spin MARKER's position rides in the low field, 0..200 for -1..+1.
  -- A harness that wants a straight ball has to know where the marker is;
  -- guessing from a frame count would drift the moment SPIN_SWEEP changed.
  local mk = math.floor((math.max(-1, math.min(1, spinPos)) + 1) * 100 + 0.5)
  love.debugValue(1, (((frameNo * 6 + ballNo) * 8 + code) * 22 * 11
                     + n * 11 + last) * 201 + mk)
end

-- ── camera ────────────────────────────────────────────────────────────
--
-- 3Dream wants a WORLD matrix, not a view matrix. RIGHT is forward x up:
-- the other order gives a left-handed basis and mirrors the whole scene.
local function camWorld(eye, target)
  local up = dream.vec3(0, 1, 0)
  local f = (target - eye):normalize()
  if math.abs(f:dot(up)) > 0.999 then up = dream.vec3(0, 0, 1) end
  local r = f:cross(up):normalize()
  local u = r:cross(f):normalize()
  return dream.mat4({
    r.x, u.x, -f.x, eye.x,
    r.y, u.y, -f.y, eye.y,
    r.z, u.z, -f.z, eye.z,
    0,   0,    0,   1,
  })
end

-- Project a point in the world onto the screen, so the 2D aim line and HUD
-- land where the 3D actually is. Minigolf shipped without this and its aim
-- line sat up to 174px away from the ball it belonged to.
local projR, projU, projF, projEye, projTanX, projTanY
local function setProjection(eye, target, fov)
  local f = (target - eye):normalize()
  local up = dream.vec3(0, 1, 0)
  local r = f:cross(up):normalize()
  local u = r:cross(f):normalize()
  projR, projU, projF, projEye = r, u, f, eye
  projTanY = math.tan(math.rad(fov / 2))
  projTanX = projTanY * (1920 / 1080)
end

local U = 120                       -- px per world unit, shared with dbg

-- THE INVERSE of toScreen: put a screen pixel back on the lane.
--
-- Ported from Eight Ball, which learned this the hard way -- and the lesson
-- is worth repeating because I got it wrong here twice. A pull-back gesture
-- is a VECTOR NEGATION: the ball goes opposite the drag. A negation is only
-- meaningful in a space where both axes mean the same kind of thing, so it
-- has to happen in WORLD coordinates. Doing it on screen deltas means
-- reasoning about which of screen-x and screen-y agrees with the lane's
-- axes through the projection, and negating only one component MIRRORS the
-- vector instead of reversing it. Both of my earlier attempts did exactly
-- that, which is why aiming looked dead: the angle was computed from a
-- sideways pixel distance against a fixed constant, so it barely moved.
--
-- Casts the pixel's ray and intersects it with the horizontal plane at the
-- ball's centre height, which is the plane the ball rolls on.
local function screenToWorld(sx, sy)
  if not projR then return nil end
  -- pixel -> normalised device coords -> a direction in world space
  local ndx = (sx / 1920 - 0.5) * 2 * projTanX
  local ndy = (0.5 - sy / 1080) * 2 * projTanY
  local dx = projF.x + projR.x * ndx + projU.x * ndy
  local dy = projF.y + projR.y * ndx + projU.y * ndy
  local dz = projF.z + projR.z * ndx + projU.z * ndy
  if math.abs(dy) < 1e-9 then return nil end
  -- how far along that ray until it reaches the ball's plane
  local t = ((BALL_R / U) - projEye.y) / dy
  if t <= 0 then return nil end
  return (projEye.x + dx * t) * U, (projEye.z + dz * t) * U
end

local function toScreen(px, py, pz)
  if not projR then return px, py end
  local dx = px / U - projEye.x
  local dy = py / U - projEye.y
  local dz = pz / U - projEye.z
  local x = dx * projR.x + dy * projR.y + dz * projR.z
  local y = dx * projU.x + dy * projU.y + dz * projU.z
  local z = dx * projF.x + dy * projF.y + dz * projF.z
  if z <= 0.001 then return -9999, -9999 end
  return (x / (z * projTanX)) * 960 + 960,
         (-y / (z * projTanY)) * 540 + 540
end

-- ── building the alley ────────────────────────────────────────────────

-- The ten-pin triangle, in lane coordinates. Row 1 is the headpin.
local function pinSpots()
  local spots = {}
  for row = 0, 3 do
    for i = 0, row do
      local x = (i - row / 2) * PIN_SPACING
      local z = PIN_ROW_Z + row * PIN_SPACING * 0.87   -- equilateral rows
      spots[#spots + 1] = { x = x, z = z }
    end
  end
  return spots
end

-- A PIN, as a stack of tapered hulls on one dynamic body.
--
-- It was a single capsule, and a capsule is the wrong shape for this in a
-- way you can feel: it stands on a hemisphere, so it balances on a curve,
-- self-rights after a glancing hit, and refuses to stay down. A real pin
-- has a FLAT base, which is what makes it tip and stay tipped.
--
-- Box3D cannot help here with a mesh or a compound -- both are static-only
-- ("Mesh collision only creates contacts on static bodies") and a pin is
-- dynamic. What it does have is hull builders: b3CreateCylinder takes a
-- yOffset, so several hulls attach to ONE dynamic body and fuse. That is
-- what these four sections are.
--
-- Proportions follow a real pin: 15in tall, 2.25in across the base, 4.7in
-- at the belly, waisted to ~1.8in at the neck, rounded head.
-- Sides per hull. 14 was chosen to be round enough to ROLL convincingly;
-- now that the pins are textured and the camera comes in close at the rack,
-- they also have to be round enough to LOOK round, and a 14-sided silhouette
-- against a dark backdrop reads as a cut gem. Meshes are shared by size
-- signature, so ten pins still cost six meshes at any segment count.
local PIN_SEG = 22
local function newPin(x, z)
  local b = b3.body_new(world, x, PIN_H / 2, z, 2)     -- 2 = dynamic

  -- Heights as fractions of PIN_H, measured from the pin's own centre
  -- (the body origin sits at PIN_H/2, so the base is at -PIN_H/2).
  local H = PIN_H
  -- The real USBC profile, in inches: 2.25 across the base, 4.766 at the
  -- belly, waisted to 1.797 at the neck, 2.812 at the head. Divided
  -- through by the belly (which is PIN_R) those are the ratios below --
  -- so the pin's SHAPE is now measured rather than eyeballed, the same as
  -- its width.
  local rBase, rBelly, rNeck, rHead =
    PIN_R * 0.472, PIN_R * 1.000, PIN_R * 0.377, PIN_R * 0.590

  -- Each section wears its OWN SLICE of the pin texture, given as the
  -- fraction of the pin's height it occupies -- centre y, plus or minus
  -- half its height, remapped from the pin's -0.5H..+0.5H onto 0..1. That
  -- is what carries the two red neck stripes across six separate meshes as
  -- one continuous livery; without it every section would repeat the whole
  -- texture and the pin would wear six pairs of stripes.
  local function vr(centre, height)
    return { (centre - height / 2) + 0.5, (centre + height / 2) + 0.5 }
  end

  -- base: a flat-bottomed cylinder, barely tapered. Wide enough to STAND
  -- on -- the first pass ran it at 0.62 and the pins came to a point like
  -- skittles, which both looks wrong and makes them tip too easily.
  local s1 = dbg.cylinder(b, H * 0.10, rBase, -H * 0.45, PIN_SEG, PIN_DENSITY,
                          "pin", vr(-0.45, 0.10))
  -- the flare from base up into the belly
  local s2 = dbg.cone(b, H * 0.20, rBase, rBelly, -H * 0.30, PIN_SEG, PIN_DENSITY,
                      "pin", vr(-0.30, 0.20))
  -- belly: the widest part, nearly straight
  local s3 = dbg.cone(b, H * 0.16, rBelly, rBelly * 0.96, -H * 0.12, PIN_SEG, PIN_DENSITY,
                      "pin", vr(-0.12, 0.16))
  -- neck: the waist, tapering hard
  local s4 = dbg.cone(b, H * 0.28, rBelly * 0.96, rNeck, H * 0.10, PIN_SEG, PIN_DENSITY,
                      "pin", vr(0.10, 0.28))
  -- head: flares back out, then a rounded cap rather than a point
  local s5 = dbg.cone(b, H * 0.16, rNeck, rHead, H * 0.32, PIN_SEG, PIN_DENSITY,
                      "pin", vr(0.32, 0.16))
  local s6 = dbg.cone(b, H * 0.10, rHead, rHead * 0.62, H * 0.45, PIN_SEG, PIN_DENSITY,
                      "pin", vr(0.45, 0.10))

  for _, s in ipairs({ s1, s2, s3, s4, s5, s6 }) do
    b3.shape_set_material(s, PIN_FRICTION, PIN_REST)
  end
  b3.body_set_linear_damping(b, PIN_LIN_DAMP)
  b3.body_set_angular_damping(b, PIN_ANG_DAMP)
  return { body = b, x = x, z = z, down = false }
end

-- ── surfaces ──────────────────────────────────────────────────────────
--
-- The default renderer draws every body, and now it can draw them WEARING
-- something. The geometry is unchanged -- the same dbg.box that makes the
-- collider makes the mesh -- so texturing cannot introduce the class of bug
-- that comes from art and colliders being described separately.
--
-- uvScale is texture repeats per PIXEL, which is what keeps a texture the
-- same physical size on a 4600px lane and on a 12px lip. The alternative,
-- fitting 0..1 to each face, smears one and tiles the other to mush.
local function defineSkins()
  local tex = art.makeTextures()

  -- THE LIGHT RIG. The renderer's defaults are tuned to make a COLLIDER
  -- readable -- ambient 0.42, so nothing is ever lost in shadow. That is
  -- exactly what makes a finished picture look flat: high ambient shrinks
  -- the gap between a face in the light and a face out of it, and that gap
  -- IS the modelling.
  --
  -- So: ambient down to 0.24, a strong warm key from high above and
  -- slightly behind the bowler (an alley's lights are over the lane), and a
  -- dim cool fill from the opposite side to keep the far gutter from going
  -- to pure black. Warm key against cool fill is what gives the pins a lit
  -- side and a shadow side instead of one average brightness.
  dbg.setLightRig({
    ambient       = 0.24,
    key           = { -0.30, 0.90, 0.32 },
    keyColor      = { 1.00, 0.94, 0.82 },
    keyIntensity  = 1.00,
    fill          = { 0.70, 0.30, -0.45 },
    fillColor     = { 0.48, 0.58, 0.86 },
    fillIntensity = 0.42,
  })

  -- THE LANE. The one surface whose UV is not a free choice.
  --
  -- Its texture is 39 BOARDS across, and on a top face u runs across the
  -- lane (X) while v runs down it (Z). So u must repeat EXACTLY ONCE over
  -- the full width -- 1/LANE_W -- or the tiling saws a board in half at the
  -- gutter, which is instantly visible as a seam of the wrong width. v is
  -- free, and repeats every ~1200px so the grain does not stretch over a
  -- 4600px runway.
  dbg.defineSkin("lane", { texture = tex.lane, uvScale = { 1 / LANE_W, 1 / 1200 } })
  dbg.defineSkin("deck", { texture = tex.deck, uvScale = 1 / 420 })
  dbg.defineSkin("gutter", { texture = tex.gutter, uvScale = 1 / 260 })
  dbg.defineSkin("wall", { texture = tex.wall, uvScale = 1 / 300 })

  -- The room. Tiled coarsely -- these are big surfaces seen at a distance,
  -- and a fine repeat on a 3000px wall turns to noise.
  dbg.defineSkin("floor",   { texture = tex.floor,   uvScale = 1 / 480 })
  dbg.defineSkin("ceiling", { texture = tex.ceiling, uvScale = 1 / 900 })
  dbg.defineSkin("masking", { texture = tex.masking, uvScale = 1 / 1100 })

  -- The ball is a sphere, so uvScale does not apply -- a sphere's UVs
  -- already wrap it exactly once, which is what the marbling and the
  -- finger holes are authored against. It gets extra segments instead,
  -- because it is the object the eye tracks for the whole roll.
  dbg.defineSkin("ball", { texture = tex.ball, segments = 32, roughness = 0.25 })

  -- THE PINS. No uvScale: the texture is authored as one pin from base to
  -- head, and each of the six hulls takes its own slice of it (see newPin),
  -- so the mapping is already exact and scaling it would only break the
  -- alignment of the neck stripes.
  dbg.defineSkin("pin", { texture = tex.pin, roughness = 0.35 })
end

-- THE ROOM.
--
-- Without this the alley is a lit plank floating in a void, and the void is
-- most of the screen. A bowling alley is a ROOM -- a dim one, with a bright
-- lane in it -- and the room is what tells the eye how big the lane is and
-- where the light is coming from.
--
-- These are STATIC BODIES placed where the ball can never reach: outside
-- the gutter walls, above the ceiling line, behind the pit. They are real
-- collision geometry, which keeps the renderer's one invariant intact --
-- the mesh is built from the shape, so decor cannot drift away from what it
-- claims to be -- while being unreachable, so they change no outcome.
--
-- AND THE ROOM MUST NOT ENCLOSE THE CAMERA.
--
-- This is the whole difficulty, and the first attempt got it wrong in the
-- most complete way available: a ceiling at y=1160 with the camera at
-- y=2795 put the eye ABOVE the roof looking down at its underside, and the
-- frame was a solid dark slab with the alley nowhere in it.
--
-- The camera is derived, not fixed: it stands off at `dist` and rides
-- `dist * tan(45deg)` above the deck, and `dist` grows with the span it has
-- to hold. At the setup framing -- the widest span, ball at the foul line
-- -- it reaches x = -2730, y = 2795. So the room is sized from THAT, with
-- margin, rather than from the lane.
local ROOM_X    = 3600            -- side walls, well outside the camera's -2730
local ROOM_Y    = 3400            -- ceiling, above the camera's 2795
local ROOM_FLOOR = -150
local ROOM_Z_PAD = 1200           -- how far the room runs past each end

local function buildRoom()
  local midZ = LANE_LEN / 2
  local halfZ = LANE_LEN / 2 + ROOM_Z_PAD
  local OUT  = LANE_W / 2 + GUTTER_W          -- outside the gutter wall

  -- THE APPROACH, behind the foul line. A bowler stands somewhere, and
  -- ending the boards at z=0 makes the lane look like it was cut off.
  --
  -- WIDER THAN THE LANE and running to the near wall. At lane width it read
  -- as a stub jutting into the void off the left edge of frame -- a piece
  -- of geometry rather than a place. An approach is the widest part of the
  -- floor in a real alley, not the narrowest.
  -- THE APPROACH: the darker boards left of the foul line, where a bowler
  -- walks up. A real one is 15ft and this is a little over, because it is
  -- the part of the picture the player's own hand occupies -- it wants to
  -- read as somewhere to stand, not as a thin strip.
  --
  -- It was 53ft once, sized off the room rather than off the lane, and
  -- cutting that back was right. But cutting it is not enough on its own:
  -- the camera fits ball-to-rack, so 632px of the 780 it had was simply
  -- OFF SCREEN. See APPROACH_SHOWN in love.draw, which is what actually
  -- brings it into frame.
  -- IT HAS TO RUN OFF THE FRAME, in both directions.
  --
  -- At OUT+900 the approach ended at x=-1162, well inside the room's own
  -- walls at +-3600 -- so its far corner sat in mid-air with carpet
  -- visible above and to the left of it, which reads as a plank floating
  -- in a room rather than as the floor the player is standing on.
  --
  -- Widened toward the camera (which stands off at -x) and pushed further
  -- back in z, so both edges leave the frame and the corner is never seen.
  -- It is the ground under his feet; ground does not have a corner.
  -- Deep enough in z that its FAR edge is off the top of the frame too.
  -- The width fixed the left side, but the receding edge still sloped in
  -- from x=131 at y=210 down to x=59 at y=320 -- a triangle of the room
  -- showing through the top-left corner, which is the last place a floor
  -- is allowed to end.
  local apHalf = (52 * (PIN_ROW_Z - FOUL_Z) / 60) * 0.5
  local ap = b3.body_new(world, -700, -20, FOUL_Z - apHalf, 0)
  dbg.box(ap, OUT + 2600, 20, apHalf, nil, "deck")

  -- THE FLOOR of the room, wide and low, running the whole length. It
  -- catches the dim fill light and gives the alley something to stand on.
  local fl = b3.body_new(world, 0, ROOM_FLOOR, midZ, 0)
  dbg.box(fl, ROOM_X, 16, halfZ, nil, "floor")

  -- SIDE WALLS. Only the FAR one is ever seen -- the camera stands off the
  -- -x rail looking across, so the -x wall would sit behind the eye and the
  -- +x wall is the backdrop the lane is seen against. Both are built
  -- anyway: the camera swings with the fit, and a room with one wall is a
  -- room that breaks the moment the framing changes.
  for _, side in ipairs({ -1, 1 }) do
    local w = b3.body_new(world, side * ROOM_X, ROOM_Y / 2, midZ, 0)
    dbg.box(w, 20, ROOM_Y / 2, halfZ, nil, "wall")
  end

  -- THE CEILING, dark, so the top of the frame is not empty void. Above the
  -- camera, or it becomes the picture.
  local ce = b3.body_new(world, 0, ROOM_Y, midZ, 0)
  dbg.box(ce, ROOM_X, 20, halfZ, nil, "ceiling")

  -- THE BACK WALL behind the pit, the surface the pins are seen against.
  -- It is the backdrop of every shot, so it gets the masking that a real
  -- alley has above the deck.
  -- Well clear of the pit's far end (4709 with the shortened lane), so
  -- the backdrop never intersects the well the pins fall into.
  local bw = b3.body_new(world, 0, ROOM_Y / 2, LANE_LEN + 900, 0)
  dbg.box(bw, ROOM_X, ROOM_Y / 2, 20, nil, "masking")

  -- The wall behind the BOWLER, closing the room at the near end.
  local nw = b3.body_new(world, 0, ROOM_Y / 2, -halfZ, 0)
  dbg.box(nw, ROOM_X, ROOM_Y / 2, 20, nil, "wall")
end

local function buildAlley()
  if world then b3.world_destroy(world) end
  dbg.reset()
  world = b3.world_new(0, GRAVITY, 0)

  -- THE LANE. A thin box. Untextured it drew as a ruled plane -- a
  -- flattened box is the case a box outline renders worst -- but SKINNED it
  -- stays a box, because the boards now say where the surface is and the
  -- solid edge is what the ball visibly rolls between.
  local laneMid  = (FOUL_Z + LANE_LEN) / 2
  local laneHalf = (LANE_LEN - FOUL_Z) / 2
  local laneBody = b3.body_new(world, 0, -20, laneMid, 0)
  dbg.box(laneBody, LANE_W / 2, 20, laneHalf, nil, "lane")

  -- THE GUTTERS, one either side, dropped below the lane so a ball that
  -- leaves the boards falls in and cannot come back.
  for _, side in ipairs({ -1, 1 }) do
    local gx = side * (LANE_W / 2 + GUTTER_W / 2)
    local g = b3.body_new(world, gx, -70, laneMid, 0)
    dbg.box(g, GUTTER_W / 2, 20, laneHalf, nil, "gutter")
    -- the outer wall, so the ball cannot leave the building
    local w = b3.body_new(world, side * (LANE_W / 2 + GUTTER_W), WALL_H / 2,
                          laneMid, 0)
    dbg.box(w, 12, WALL_H / 2, laneHalf, nil, "wall")
    -- the lip between lane and gutter: what makes the gutter a real edge
    local lip = b3.body_new(world, side * (LANE_W / 2 + 6), -34, laneMid, 0)
    dbg.box(lip, 6, 34, laneHalf, nil, "deck")
  end

  -- ── THE PIT ─────────────────────────────────────────────────────────
  --
  -- A REAL PIT IS A HOLE, not a wall a foot behind the pins.
  --
  -- It used to be a backboard 179px past the back row -- 2.6 feet at this
  -- scale, where a real pit is about ten. Pins hit it and bounced straight
  -- back onto the deck, which looks wrong and is wrong: a struck pin is
  -- supposed to fly off the back and DISAPPEAR.
  --
  -- So the boards now stop at the end of the pin deck and the floor falls
  -- away into a well. Pins that fly off the back drop into it and stay
  -- there; the ball follows them. The backboard is still present, but it
  -- is far enough away and low enough that nothing reaches it at speed.
  local deckEndZ = PIN_ROW_Z + 3 * PIN_SPACING * 0.87 + PIN_R * 2

  -- The pit floor, well below the lane, so anything that leaves the deck
  -- falls out of play instead of rolling back into it.
  local pitFloor = b3.body_new(world, 0, -PIT_DEPTH, deckEndZ + PIT_LEN / 2, 0)
  dbg.box(pitFloor, LANE_W / 2 + GUTTER_W, 20, PIT_LEN / 2, nil, "deck")

  -- The kickback walls either side of the pit, which is what a real one
  -- has -- pins rattle off them rather than escaping sideways.
  for _, side in ipairs({ -1, 1 }) do
    local k = b3.body_new(world, side * (LANE_W / 2 + GUTTER_W),
                          -PIT_DEPTH / 2, deckEndZ + PIT_LEN / 2, 0)
    dbg.box(k, 12, PIT_DEPTH / 2 + WALL_H, PIT_LEN / 2, nil, "wall")
  end

  -- The backboard, at the far end of the pit and padded (low restitution),
  -- so anything that does reach it drops rather than rebounds.
  local back = b3.body_new(world, 0, -PIT_DEPTH / 2, deckEndZ + PIT_LEN, 0)
  local bs = dbg.box(back, LANE_W / 2 + GUTTER_W, PIT_DEPTH / 2 + WALL_H, 24,
                     nil, "masking")
  b3.shape_set_material(bs, 0.9, 0.02)

  buildRoom()

  pins = {}
  for _, s in ipairs(pinSpots()) do
    pins[#pins + 1] = newPin(s.x, s.z)
  end

  ballBody = nil
end

local function placeBall()
  if ballBody then b3.body_destroy(ballBody) end
  ballBody = b3.body_new(world, 0, BALL_R, FOUL_Z + BALL_R, 2)
  local s = dbg.sphere(ballBody, BALL_R, BALL_DENSITY, "ball")
  b3.shape_set_material(s, BALL_FRICTION, BALL_REST, BALL_ROLL)
  b3.body_set_linear_damping(ballBody, 0.08)
  b3.body_set_angular_damping(ballBody, 0.12)
  b3.body_set_bullet(ballBody, true)
  aimAngle, aimPull, aimSpin = 0, 0, 0
  dragFrom = nil
  -- A new ball is a new shot: the crash may fire again, and the pin count
  -- baseline restarts from whatever is standing now (which is NOT ten on
  -- the second ball of a frame).
  hitRack, inGutter = false, false
  -- The meter starts sweeping again for the next ball. Spin is a choice
  -- made per throw, not a setting -- which is also what keeps the tenth
  -- frame's fill balls from inheriting whatever the last one used.
  spinSet, aimSpinVal = false, 0
  powerSet, powerVal = false, 0
  local standing = 0
  for _, p in ipairs(pins) do
    if not p.down then standing = standing + 1 end
  end
  prevStanding = standing
end

-- ── scoring ───────────────────────────────────────────────────────────
--
-- Real ten-pin scoring, including the tenth-frame extras: a strike or
-- spare there earns fill balls, and their pins count into that frame.
-- ASSIGNS the forward-declared local above; not `local function`, which
-- would shadow it and leave publishState calling nil.
scoreGame = function(rs)
  local total, i = 0, 1
  local frames = {}
  for f = 1, 10 do
    local a = rs[i]
    if a == nil then break end
    if a == 10 then                                   -- strike
      local b, c = rs[i + 1], rs[i + 2]
      total = total + 10 + (b or 0) + (c or 0)
      frames[f] = (b and c) and total or nil
      i = i + 1
    else
      local b = rs[i + 1]
      if b == nil then break end
      if a + b == 10 then                             -- spare
        local c = rs[i + 2]
        total = total + 10 + (c or 0)
        frames[f] = c and total or nil
      else
        total = total + a + b
        frames[f] = total
      end
      i = i + 2
    end
  end
  return total, frames
end

-- ── input ─────────────────────────────────────────────────────────────

local edges, prevDown, lastEdge = {}, {}, {}
local frameCount, DEBOUNCE = 0, 6
local padUsed = false

local function readEdges()
  frameCount = frameCount + 1
  for k in pairs(edges) do edges[k] = nil end
  for _, b in ipairs({ "a", "b", "x", "y", "left", "right", "up", "down" }) do
    local d = love.pad.isDown(b)
    local e = d and not prevDown[b]
    if e and (frameCount - (lastEdge[b] or -100)) < DEBOUNCE then e = false end
    if e then lastEdge[b] = frameCount; padUsed = true end
    edges[b] = e
    prevDown[b] = d
  end
end

-- Touch is an equal path: poll ALL ten pointer slots, since a mouse-only
-- read silently ignores every finger on a phone.
local prevPtr, click, held = {}, nil, nil
local function readPointers()
  click, held = nil, nil
  local ptr = rawget(_G, "wc") and wc.pointer
  if not ptr then return end
  for slot = 0, 9 do
    local x, y, buttons, active = ptr(slot)
    local down = (active and buttons ~= 0) or false
    if down then held = { x = x, y = y } end
    if down and not prevPtr[slot] and not click then click = { x = x, y = y } end
    prevPtr[slot] = down
  end
end

local function throw()
  -- THE LOCKED POWER, not the live pull. Power is chosen in its own step
  -- now, and the drag that set it has long since ended -- reading aimPull
  -- here made the throw depend on whatever the finger happened to leave
  -- behind, which was usually zero, and the shot silently never fired.
  local frac = powerSet and powerVal or (aimPull / MAX_PULL)
  local sp = frac * MAX_SPEED
  if sp < 200 then return end
  aimPull = frac * MAX_PULL
  -- Down the lane is +z. The aim angle tilts that, and the sideways part
  -- of the drag becomes SPIN -- a hook, which is the whole craft of the
  -- game and the reason a straight ball is not the only option.
  b3.body_set_velocity(ballBody, math.sin(aimAngle) * sp, 0,
                       math.cos(aimAngle) * sp)
  -- Side rotation about the DIRECTION OF TRAVEL (z), not about the
  -- vertical. This is what a real release imparts, and it is what the
  -- lateral hook force in love.update is the consequence of. Setting it
  -- about y span the ball like a top and did nothing at all.
  b3.body_set_angular_velocity(ballBody, 0, 0, -aimSpin * MAX_SPIN)
  throwSpin = aimSpin
  state = "rolling"
  settleT = 0
  -- The roll runs under the whole shot. Pitched slightly by how hard it was
  -- thrown, so a gentle ball sounds like a gentle ball.
  sounds.play("roll", 0.55, 0.88 + (sp / MAX_SPEED) * 0.22)
  rollingSound = true
  hitRack, inGutter = false, false
end

-- ── love callbacks ────────────────────────────────────────────────────

function love.load()
  dream.canvases:setMode("direct")
  dream:init()
  -- THE BACKDROP. Not a sky -- this is indoors. A dark warm haze that is
  -- dimmest at the top (the unlit ceiling of a big room) and lifts slightly
  -- toward the floor, where the alley's own lights spill. Warm rather than
  -- blue, because every other surface in the room is warm and a blue void
  -- behind them reads as outdoors at dusk.
  -- THE BACKDROP. Not a sky -- this is indoors.
  --
  -- A DIM ROOM WITH LIGHTS OVER THE LANE. The first version was a flat
  -- near-black wash, which is honest about a bowling alley being dark and
  -- dull as a picture: two thirds of the frame was one colour.
  --
  -- Now the room has a source. A warm pool sits behind and above the lane
  -- where the house lights would be, falling off into a cooler dark at the
  -- corners -- so the eye is drawn along the lane toward the pins, and the
  -- empty space reads as depth rather than as nothing.
  dream:setSky(function()
    local g = love.graphics
    g.setDepthMode()
    local ROWS, COLS = 36, 24
    local rh, cw = 1080 / ROWS, 1920 / COLS
    for r = 0, ROWS - 1 do
      local v = (r + 0.5) / ROWS
      for c = 0, COLS - 1 do
        local u = (c + 0.5) / COLS
        -- distance from the warm pool, which sits high and slightly right
        -- (over the pin deck, which is where a real alley is brightest)
        local dx, dy = (u - 0.62) * 1.15, (v - 0.30) * 1.55
        local d = math.sqrt(dx * dx + dy * dy)
        local warm = math.max(0, 1 - d * 1.22) ^ 2
        -- a second, weaker pool low and left, over the approach
        local ax, ay = (u - 0.18) * 1.3, (v - 0.86) * 1.7
        local ad = math.sqrt(ax * ax + ay * ay)
        local warm2 = math.max(0, 1 - ad * 1.5) ^ 2 * 0.55
        local w = warm + warm2
        g.setColor(0.052 + w * 0.30, 0.043 + w * 0.20, 0.075 + w * 0.13)
        g.rectangle("fill", c * cw, r * rh, cw + 1, rh + 1)
      end
    end
    g.setColor(1, 1, 1, 1)
  end)

  b3.set_meter(PPM)
  dbg.init(dream, U)
  dbg.setEnabled(true)          -- the default renderer IS the graphics here

  -- AFTER dbg.init: a skin builds a material, which needs the 3D lib the
  -- renderer is holding. Before buildAlley, because a shape looks its skin
  -- up by name at creation time and an unknown name silently falls back to
  -- the debug palette.
  defineSkins()

  sounds.loadAll()
  buildAlley()
  placeBall()

  _G.BOWL_STATE = setmetatable({}, { __index = function(_, k)
    if k == "frame" then return frameNo end
    if k == "ball" then return ballNo end
    if k == "state" then return state end
    if k == "score" then return (scoreGame(rolls)) end
    return nil
  end })

  publishState()
end

-- How many pins are down? A pin is down when it has tipped past about 45
-- degrees or has left its spot -- reading the BODY, not a flag we set.
local function countDown()
  local n = 0
  for _, p in ipairs(pins) do
    local px, py, pz = b3.body_position(p.body)
    local qx, qy, qz, qw = b3.body_rotation(p.body)
    -- the pin's own up vector, rotated by its quaternion
    local uy = 1 - 2 * (qx * qx + qz * qz)
    local moved = math.abs(px - p.x) > PIN_R or math.abs(pz - p.z) > PIN_R
    if uy < 0.72 or py < PIN_H * 0.3 or moved then
      p.down = true
    end
    if p.down then n = n + 1 end
  end
  return n
end

local function clearDeadwood()
  for _, p in ipairs(pins) do
    if p.down then
      b3.body_set_transform(p.body, p.x, -900, p.z, 0, 1, 0, 0)
      b3.body_set_velocity(p.body, 0, 0, 0)
      -- Parked under the deck is not the same as gone: the default renderer
      -- draws every body it tracks, so without this the swept pins hang
      -- visibly below the lane. The longer lane made that obvious.
      dbg.setBodyVisible(p.body, false)
    end
  end
end

local function resetPins()
  for _, p in ipairs(pins) do
    p.down = false
    b3.body_set_transform(p.body, p.x, PIN_H / 2, p.z, 0, 1, 0, 0)
    b3.body_set_velocity(p.body, 0, 0, 0)
    b3.body_set_angular_velocity(p.body, 0, 0, 0)
    dbg.setBodyVisible(p.body, true)   -- undo clearDeadwood
  end
end

local function endOfBall()
  local down = countDown()
  local knockedThisBall = down - (10 - standingAtFrameStart)
  rolls[#rolls + 1] = knockedThisBall

  -- whatever is left of the shot's audio stops here
  sounds.stop("roll")
  rollingSound = false

  local tenth = frameNo == 10
  if knockedThisBall == 10 and ballNo == 1 then
    setMsg("STRIKE", 2.4)
    sounds.play("strike", 0.85)
    burstSparks(true)
  elseif down == 10 then
    local strike = ballNo == 1
    setMsg(strike and "STRIKE" or "SPARE", 2.2)
    sounds.play(strike and "strike" or "spare", 0.8)
    burstSparks(strike)
  end

  if tenth then
    -- the tenth frame runs on its own rules; fill balls reset the rack
    local a = rolls[#rolls - 1]
    if down == 10 then resetPins(); standingAtFrameStart = 10
    else clearDeadwood(); standingAtFrameStart = 10 - down end
    ballNo = ballNo + 1
    local strikeOrSpare = (rolls[#rolls] == 10) or (a and a + rolls[#rolls] == 10)
    if ballNo > (strikeOrSpare and 3 or 2) then state = "done" ; return end
  elseif ballNo == 1 and down < 10 then
    ballNo = 2
    standingAtFrameStart = 10 - down
    clearDeadwood()
  else
    frameNo = frameNo + 1
    ballNo = 1
    standingAtFrameStart = 10
    resetPins()
  end

  placeBall()
  state = "aim"
end

function love.update(dt)
  t = t + dt
  readEdges()
  readPointers()
  if msgT > 0 then msgT = msgT - dt; if msgT <= 0 then msg = nil end end

  if state == "aim" then
    -- THE SPIN METER. The marker sweeps until it is stopped; once stopped
    -- it stays put and its position is the spin for this ball.
    -- The marker only sweeps once the power is in. Before that there is
    -- nothing to tap and nothing moving to distract from the pull.
    if powerSet and not spinSet then
      spinPos = spinPos + spinDir * (dt / SPIN_SWEEP) * 2
      if spinPos >= 1 then spinPos = 1; spinDir = -1
      elseif spinPos <= -1 then spinPos = -1; spinDir = 1 end
    end

    -- A WIDE DEAD ZONE in the middle. Anywhere near centre is a straight
    -- ball, so a player who taps without watching gets the simple game --
    -- the meter only rewards attention, it never punishes inattention.
    local s = spinPos
    if math.abs(s) < SPIN_DEAD then
      s = 0
    else
      s = (math.abs(s) - SPIN_DEAD) / (1 - SPIN_DEAD) * (s < 0 and -1 or 1)
    end
    aimSpin = spinSet and aimSpinVal or s

    -- ONE TAP STOPS THE MARKER. Anywhere on the meter's band, which is a
    -- 1080x176 target -- there is nothing to hit precisely, only a moment
    -- to choose. A gamepad press does the same thing, so the timing is
    -- reachable without a touchscreen.
    if powerSet and not spinSet then
      -- The meter claims ITS OWN BAND and no more. It used to take 60px
      -- of margin above and below, which ate into the space a throw drag
      -- has to start in -- and the throw is the more important gesture.
      -- ANY TAP STOPS IT, not just one inside the bar. Once the power is
      -- locked there is nothing else on screen to touch, so a small target
      -- is a target that can only be missed -- and docs/DESIGN.md's whole
      -- point is removing precision from the input. The meter is still
      -- where you LOOK; it just is not where you have to hit.
      local tapped = (click ~= nil)
      if tapped or edges.x then
        spinSet = true
        aimSpinVal = s
        sounds.play("clack", 0.4, 1.25)
        if tapped then click = nil end     -- consumed; not also a throw
        -- THE TAP IS THE THROW. Power is already set, so once the curve is
        -- chosen there is nothing left to decide -- asking for a further
        -- confirm would be a third press that says nothing new.
        throw()
      end
    end

    if padUsed then
      -- X and Y step the spin dial on a pad, so the whole game is
      -- reachable without a touchscreen.
      -- (X stops the spin meter; handled above with the touch tap so both
      -- paths do exactly the same thing.)
      -- The pad sweeps the same range as a drag, in about two seconds, and
      -- is CLAMPED to it. It ran at 0.5 rad/sec unclamped, which crosses
      -- the entire useful aim of a bowling lane in sixty milliseconds and
      -- then keeps going until the ball is thrown at the side wall.
      local rate = MAX_AIM / 1.0
      -- ON A PAD the same one decision is two axes of the SAME stage:
      -- left/right is the line, down/up is how hard. Both stay live until
      -- confirm locks the shot -- the pad equivalent of holding a drag.
      if not powerSet then
        if love.pad.isDown("left")  then aimAngle = math.max(-MAX_AIM, aimAngle - dt * rate) end
        if love.pad.isDown("right") then aimAngle = math.min( MAX_AIM, aimAngle + dt * rate) end
      end
      -- A full second from empty to full, derived from MAX_PULL rather
      -- than a literal 300 that happened to match it once.
      -- Same two steps as the drag: set the power, confirm it, then stop
      -- the curve meter. On a pad both confirms are the same button, which
      -- keeps the whole game on d-pad + one button.
      if not powerSet then
        -- Down pulls the ball back, up eases it off.
        if love.pad.isDown("down")  then aimPull = math.min(MAX_PULL, aimPull + dt * MAX_PULL) end
        if love.pad.isDown("up")    then aimPull = math.max(0, aimPull - dt * MAX_PULL) end
        -- CONFIRM WITH NOTHING PULLED IS A MEDIUM BALL, not a dead press.
        -- A pad user who just presses A -- which is what someone does when
        -- they do not yet know the controls -- would otherwise get no
        -- response at all and no clue why. Half power rolls a perfectly
        -- decent ball, so the naive press plays the game.
        if edges.a or edges.b then
          powerSet = true
          powerVal = aimPull > 0 and (aimPull / MAX_PULL) or 0.5
          aimPull = powerVal * MAX_PULL
          sounds.play("clack", 0.35, 0.9)
        end
      elseif powerSet and not spinSet then
        -- Then the CURVE: confirm stops the marker and rolls the ball.
        if edges.a or edges.b then
          spinSet = true
          aimSpinVal = s
          sounds.play("clack", 0.4, 1.25)
          throw()
        end
      end
      -- (Y used to toggle the physics view. The default renderer IS the
      -- graphics in this game, so that toggle only ever blanked the
      -- screen; the button is better spent on the spin dial.)
    end

    -- Touch: press, drag BACK to load, release to throw. Sideways drag is
    -- the hook. Measured from where the finger went down, never from the
    -- ball -- measuring from the ball makes the power random, since the
    -- distance to it counts as pull the instant you touch anywhere.
    -- ONE PULLBACK SETS DIRECTION AND POWER, exactly like the pool games.
    -- The drag is a VECTOR: its angle is the line you will roll and its
    -- length is how hard. The ball goes OPPOSITE the drag, the way a cue
    -- does -- pull back and to the side, and it rolls forward and the other
    -- way.
    --
    -- These were briefly two separate steps (aim, then load) and that was
    -- wrong: it is one motion in every cue sport and in every other game in
    -- this collection, and splitting it made the player do twice the work
    -- for a shot they already knew how to describe.
    -- THE POOL GESTURE, ported rather than reinvented.
    --
    -- The pull is measured FROM THE BALL to the finger, in WORLD space, and
    -- the shot is simply its opposite: `atan(-dz, -dx)`. Distance from the
    -- ball is the power. That is all Eight Ball does, and it is what makes
    -- a cue feel like a cue -- the stick lands under your thumb and
    -- stretches back as you drag away.
    --
    -- Two earlier attempts here measured the drag from WHERE THE FINGER
    -- WENT DOWN and derived the angle from a sideways pixel distance over a
    -- fixed constant. Both aimed almost not at all, because a lane is long
    -- and narrow: the usable swing is about 8 degrees, so a screen-space
    -- approximation either did nothing or slammed to one edge. Working in
    -- world space removes the guesswork entirely.
    if held and not powerSet then
      -- THE SCREEN DRAG, RESOLVED ONTO THE LANE'S OWN AXES.
      --
      -- This is the thing three earlier attempts got wrong. The drag is a
      -- 2D gesture and the launch is a 3D direction, and the lane is NOT
      -- axis-aligned on screen. Measured with the game's own projection:
      --
      --     down-lane (+z) runs at    0.0 deg on screen (horizontal)
      --     across    (+x) runs at  -67.6 deg on screen (up and right)
      --
      -- So across-lane is NOT screen-vertical -- it is skewed by more than
      -- twenty degrees. Treating screen-y as "across" (which every earlier
      -- version did) mixes a large amount of down-lane into what should be
      -- pure sideways, and the aim comes out wrong in a way that is hard to
      -- see and impossible to tune away.
      --
      -- The fix is to stop guessing: project the drag onto the two lane
      -- directions AS THEY APPEAR ON SCREEN, and read off how much of each
      -- it contains. Those two numbers are lane coordinates, and the launch
      -- angle is just atan of them.
      if not dragFrom then dragFrom = { x = held.x, y = held.y } end
      local dx = held.x - dragFrom.x
      local dy = held.y - dragFrom.y

      -- The lane's axes as screen vectors, taken from the live projection
      -- so they stay correct if the camera is ever reframed.
      local b0x, b0y = toScreen(0, BALL_R, FOUL_Z + BALL_R)
      local zx, zy   = toScreen(0, BALL_R, FOUL_Z + BALL_R + 900)
      local ax, ay   = toScreen(200, BALL_R, FOUL_Z + BALL_R)
      local zux, zuy = zx - b0x, zy - b0y
      local aux, auy = ax - b0x, ay - b0y
      local zl = math.sqrt(zux * zux + zuy * zuy)
      local al = math.sqrt(aux * aux + auy * auy)
      if zl > 0.001 and al > 0.001 then
        zux, zuy = zux / zl, zuy / zl
        aux, auy = aux / al, auy / al

        -- How much of the drag lies along each lane axis.
        -- SOLVE, DON'T PROJECT. The two lane axes are NOT perpendicular on
        -- screen -- down-lane sits at 0 degrees and across-lane at -67.6 --
        -- so a dot product against each one is not a coordinate, it is a
        -- shadow. Measured: a perfectly horizontal "straight back" drag
        -- came out as 17.1 degrees of aim, which threw the ball into the
        -- gutter before the hook had any lane left to act on. That is why
        -- the curve looked dead no matter how it was tuned.
        --
        -- Inverting the 2x2 basis gives the true components: how much
        -- down-lane and how much across-lane the drag ACTUALLY contains.
        local det = zux * auy - zuy * aux
        -- A degenerate basis (camera edge-on) skips the AIM, never the
        -- frame: a bare `return` here would abort love.update and with it
        -- the physics step.
        local alongZ, alongX = 0, 0
        if math.abs(det) > 1e-6 then
          alongZ = ( dx * auy - dy * aux) / det   -- +ve = toward the pins
          alongX = (-dx * zuy + dy * zux) / det   -- +ve = across the lane
        end

        -- PULLING BACK is negative down-lane. Only that counts as power;
        -- dragging toward the pins is not a stroke and reads as zero.
        local back = -alongZ
        if back > 6 then
          aimPull = math.min(MAX_PULL, back)
          -- The ball leaves OPPOSITE the pull, so the sideways component
          -- flips too: pull back-and-left, roll forward-and-right.
          aimAngle = math.max(-MAX_AIM, math.min(MAX_AIM, math.atan(-alongX, back)))
        else
          aimPull = 0
        end
      end
    elseif not powerSet then
      -- RELEASE LOCKS DIRECTION AND POWER TOGETHER; it does not throw. The throw waits for the
      -- curve meter, so letting go is the end of step one rather than the
      -- end of the shot.
      -- A RELEASE WITH NO BACKWARD PULL IS NOT A SHOT. Dragging toward the
      -- pins, or letting go without moving, leaves the power at zero -- and
      -- locking that in would strand the player at a curve meter for a ball
      -- that can never roll (throw() refuses anything under its minimum
      -- speed). So the stage simply does not advance: the arrow stays away
      -- and they can pull again.
      if aimPull > 0 and not padUsed then
        powerSet = true
        powerVal = aimPull / MAX_PULL
        sounds.play("clack", 0.35, 0.9)
      end
      dragFrom = nil
    end
  end

  if state == "rolling" or state == "settling" then
    -- SUBSTEPS 4 -> 8. Ten pins in a tight rack is a dense contact island:
    -- a pin is touching the deck and two or three neighbours at once, and
    -- the whole rack has to resolve as one system. Four substeps leaves
    -- that under-solved, which shows up as impacts that get swallowed at
    -- the moment several pins are in contact -- exactly when the chain
    -- reaction should be happening. Eight is cheap here: this is ten
    -- dynamic bodies, not a thousand.
    -- THE HOOK BITES. Applied before the step, every step, while the ball
    -- is still on the boards and still moving down the lane. The ramp is
    -- what makes the curve read as a hook rather than as a banana: the
    -- ball tracks straight through the oil and turns over the back end.
    if throwSpin ~= 0 and ballBody then
      local hx, hy, hz = b3.body_position(ballBody)
      local f = (hz - FOUL_Z) / (PIN_ROW_Z - FOUL_Z)
      if f > HOOK_START and f < 1.15 and hy > -40 then
        -- 0 at the start of the bite, 1 by the time it reaches the pins
        local bite = math.min(1, (f - HOOK_START) / (1 - HOOK_START))
        local mass = b3.body_mass(ballBody)
        -- NEGATED: a ">>" (right) setting has to send the ball right. The
        -- first pass hooked a right-spin ball to the LEFT, straight off
        -- the edge of the lane, because the sign was never checked against
        -- the screen.
        -- DERIVED FROM THE BALL'S ACTUAL ROTATION, not from the value the
        -- meter was set to.
        --
        -- The curve IS the spin: a ball released with side roll grips the
        -- dry back end of the lane and that rotation becomes sideways
        -- travel. So read the live angular velocity out of Box3D and turn
        -- THAT into force, which means the hook decays as the roll decays
        -- -- exactly like a real ball -- instead of shoving with a constant
        -- that has nothing to do with what the solver is doing.
        --
        -- THE SPIN HAS TO BE KEPT ALIVE TO DRIVE ANYTHING.
        --
        -- Measured: the release sets 3.2 rad/s about the travel axis and
        -- Box3D has it down to 0.04 within a few frames -- the lane contact
        -- plus angular damping bleed side roll off almost immediately. So
        -- reading the live angular velocity and deriving force from it gave
        -- a force of -2, and the ball travelled straight. That is the real
        -- reason the curve "barely affected the ball" whatever HOOK_FORCE
        -- was set to.
        --
        -- A real ball keeps its side roll because it is 7kg of resin whose
        -- core resists exactly this. Rather than model that, the throw's
        -- spin is RE-ASSERTED each step while the ball is on the boards,
        -- decaying on its own schedule -- so the rotation you SEE is the
        -- rotation doing the work, and the hook is the consequence of it.
        -- DECAYS TO NOTHING BY THE PINS. Holding 45% of the release spin
        -- all the way down was the actual over-curve: the force constant
        -- barely mattered next to it, and dropping HOOK_FORCE from 0.80 to
        -- 0.38 still gutter-balled a full-spin shot. A real ball's side
        -- roll is spent by the time it arrives; so is this one.
        -- Measured: a quadratic decay left only 38px of lateral travel on a
        -- full-spin shot -- the ball may as well have been straight. A
        -- gentle linear taper keeps the roll working across the whole bite
        -- instead of spending it in the first few frames.
        local spinLeft = throwSpin * (1 - bite * 0.35)
        local _, _, wz = b3.body_angular_velocity(ballBody)
        b3.body_set_angular_velocity(ballBody, 0, 0, -spinLeft * MAX_SPIN)
        local force = -spinLeft * HOOK_FORCE * mass * math.abs(GRAVITY) * bite
        b3.body_apply_force(ballBody, force, 0, 0)
      end
    end

    b3.world_step(world, 1 / 60, 8)

    local vx, vy, vz = b3.body_velocity(ballBody)
    local speed = math.sqrt(vx * vx + vy * vy + vz * vz)
    local bx, by, bz = b3.body_position(ballBody)

    -- ── the sound of the shot ──────────────────────────────────────
    --
    -- THE GUTTER, first: the ball has left the boards. Read from the
    -- BALL'S OWN POSITION rather than from a collision callback, which is
    -- the same principle the rest of this game follows -- the simulation is
    -- the source of truth and the presentation reads it.
    if not inGutter and math.abs(bx) > LANE_W / 2 + 12 and by < 0 then
      inGutter = true
      sounds.stop("roll"); rollingSound = false
      sounds.play("gutter", 0.6)
    end

    -- THE CRASH, once, when the ball reaches the rack with pins still up.
    if not hitRack and not inGutter and bz > PIN_ROW_Z - PIN_SPACING then
      hitRack = true
      sounds.stop("roll"); rollingSound = false
      -- louder for a faster ball; a slow trickle into the rack should not
      -- sound like a strike
      local power = math.min(1, speed / (MAX_SPEED * 0.7))
      sounds.play("pinhit", 0.45 + power * 0.45, 0.94 + power * 0.12)
    end

    -- INDIVIDUAL PINS toppling after the crash. Counting the standing pins
    -- and clacking on each change gives the scatter its own sound without
    -- needing per-contact callbacks.
    local standing = 0
    for _, p in ipairs(pins) do
      local _, py, _ = b3.body_position(p.body)
      local qx, qy, qz, qw = b3.body_rotation(p.body)
      local uy = 1 - 2 * (qx * qx + qz * qz)
      if uy >= 0.72 and py > PIN_H * 0.3 then standing = standing + 1 end
    end
    if standing < prevStanding and hitRack then
      -- pitch varies per pin so a rack going down is not a metronome
      sounds.play("pinclack", 0.5, 0.86 + (standing % 5) * 0.07)
    end
    prevStanding = standing

    -- The roll fades out when the ball has stopped being a rolling ball.
    if rollingSound and speed < 120 then
      sounds.stop("roll"); rollingSound = false
    end

    -- everything has stopped, or the ball is past the pins and slow
    local moving = speed > 40
    if not moving then
      for _, p in ipairs(pins) do
        -- A pin knocked clean off the deck is out of play. It is also in
        -- FREE FALL, so its speed grows without bound -- and a settle test
        -- that watches every pin's velocity then never fires: measured
        -- 128 -> 227 -> 1024 -> 1471 over 900 frames while the ball sat
        -- still at 0, and the roll never ended. Ignore anything that has
        -- left the world.
        local _, py, _ = b3.body_position(p.body)
        if py > -400 then
          local pvx, pvy, pvz = b3.body_velocity(p.body)
          if math.sqrt(pvx * pvx + pvy * pvy + pvz * pvz) > 30 then
            moving = true; break
          end
        end
      end
    end

    if moving then
      settleT = 0
    else
      settleT = settleT + dt
      -- a beat of stillness, so a pin teetering back upright is not
      -- counted as down
      if settleT > 1.1 then endOfBall() end
    end

    if bz > LANE_LEN + 20 or by < -600 then
      settleT = settleT + dt * 2
    end
  end

  if state == "done" and (edges.a or edges.b or click) then
    rolls = {}
    frameNo, ballNo, standingAtFrameStart = 1, 1, 10
    resetPins()
    placeBall()
    state = "aim"
  end

  -- LAST, so the host always reads settled state rather than something
  -- mid-transition.
  publishState()
end

-- ── drawing ───────────────────────────────────────────────────────────

-- ── effects ───────────────────────────────────────────────────────────
--
-- These are 2D, drawn over the finished 3D pass and projected through the
-- same toScreen the aim line uses, so they land exactly where the geometry
-- is. That is a deliberate choice over more 3D bodies: a contact shadow is
-- not a solid, and adding collision geometry for something that is
-- conceptually a smudge of darkness would be the minigolf mistake in a new
-- costume.

-- THE CONTACT SHADOW. The single biggest thing separating a ball that sits
-- ON the lane from one that hovers above it -- the eye reads contact from
-- the shadow, not from the gap.
--
-- Drawn as a flattened ellipse at the ball's own x/z but at the lane's
-- surface, so it stays put under the ball however the camera moves. It
-- tightens and darkens as the ball nears the boards, which is what sells
-- the ball actually resting on them.
local function drawContactShadow()
  if not ballBody then return end
  local bx, by, bz = b3.body_position(ballBody)
  -- Nothing to catch a shadow once the ball has left the boards.
  if math.abs(bx) > LANE_W / 2 + 4 or by < -40 then return end

  local sx, sy = toScreen(bx, LANE_Y + 2, bz)
  if sx < -900 then return end
  -- how far above the lane the ball is riding, 0 at rest
  local lift = math.max(0, (by - BALL_R) / (BALL_R * 3))
  local tight = 1 - math.min(0.6, lift)

  -- Radius in SCREEN pixels, from the ball's own projected size, so it
  -- scales with the camera instead of being a fixed blob.
  local ex, _ = toScreen(bx + BALL_R, LANE_Y + 2, bz)
  local rad = math.max(4, math.abs(ex - sx))

  local g = love.graphics
  -- A few stacked ellipses instead of one: a soft edge without needing a
  -- texture or a blend mode the 2D path may not have.
  for i = 3, 1, -1 do
    local k = i / 3
    g.setColor(0, 0, 0, 0.30 * tight * (1.15 - k * 0.55))
    -- squashed hard in y: the lane is seen at 45 degrees, so a circle on
    -- it projects to a shallow ellipse
    g.ellipse("fill", sx, sy, rad * k * 1.05 * tight, rad * k * 0.40 * tight)
  end
  g.setColor(1, 1, 1, 1)
end

-- THE BALL'S SPECULAR. A polished ball catches the house lights, and that
-- highlight is what says "polished" rather than "matte plastic". Drawn
-- offset toward the key light, and it does NOT rotate with the ball --
-- a highlight is a reflection of a fixed light, so it stays put while the
-- marbling turns underneath it, which is exactly what reads as gloss.
local function drawBallSheen()
  if not ballBody then return end
  local bx, by, bz = b3.body_position(ballBody)
  local sx, sy = toScreen(bx, by, bz)
  if sx < -900 then return end
  local ex, _ = toScreen(bx + BALL_R, by, bz)
  local rad = math.abs(ex - sx)
  if rad < 3 then return end

  local g = love.graphics
  -- up and to the left, where the key light is
  local hx, hy = sx - rad * 0.34, sy - rad * 0.40
  g.setColor(1, 0.98, 0.94, 0.30)
  g.circle("fill", hx, hy, rad * 0.26)
  g.setColor(1, 1, 1, 0.42)
  g.circle("fill", hx, hy, rad * 0.13)
  g.setColor(1, 1, 1, 1)
end

-- THE CELEBRATION. A strike is the whole point of the game and it used to
-- pass with a word on screen. A slow warm shower of sparks over the deck
-- gives it a moment.
--
-- SLOW AND WARM ON PURPOSE. This game is for someone who should never feel
-- hurried or startled: no flash, no shake, no strobe. The sparks drift up
-- and fade, and they never obscure the pins.
local sparks = {}

-- ASSIGNS the forward-declared local above. Not `local function` (that
-- would shadow it with a new local) and not a bare `function` (that would
-- make a global and leave the declared local nil).
burstSparks = function(big)
  local n = big and 34 or 16
  local px, py = toScreen(0, PIN_H * 0.6, PIN_ROW_Z + PIN_SPACING)
  if px < -900 then return end
  for i = 1, n do
    local a = (i / n) * math.pi * 2
    local sp = (big and 120 or 80) * (0.45 + ((i * 37) % 100) / 100 * 0.8)
    sparks[#sparks + 1] = {
      x = px + math.cos(a) * 12,
      y = py + math.sin(a) * 12,
      vx = math.cos(a) * sp,
      vy = math.sin(a) * sp - (big and 90 or 60),
      life = (big and 1.5 or 1.1) * (0.7 + ((i * 53) % 100) / 100 * 0.6),
      age = 0,
      r = (big and 5 or 4) + ((i * 29) % 30) / 10,
    }
  end
end

local function updateSparks(dt)
  for i = #sparks, 1, -1 do
    local s = sparks[i]
    s.age = s.age + dt
    if s.age >= s.life then
      table.remove(sparks, i)
    else
      s.x = s.x + s.vx * dt
      s.y = s.y + s.vy * dt
      s.vy = s.vy + 150 * dt        -- gentle gravity, so they arc over
      s.vx = s.vx * (1 - dt * 0.9)  -- and slow down
    end
  end
end

local function drawSparkle()
  if #sparks == 0 then return end
  local g = love.graphics
  for _, s in ipairs(sparks) do
    local k = 1 - s.age / s.life
    -- warm gold, fading to a deeper amber as it dies
    g.setColor(1, 0.80 + k * 0.18, 0.35 + k * 0.30, k * 0.85)
    g.circle("fill", s.x, s.y, s.r * (0.35 + k * 0.75))
  end
  g.setColor(1, 1, 1, 1)
end

local function drawAim()
  if state ~= "aim" or aimPull < 6 then return end
  local g = love.graphics
  local bx, by, bz = b3.body_position(ballBody)
  local power = aimPull / MAX_PULL

  local sx, sy = toScreen(bx, by, bz)
  -- the line runs FORWARD, down the lane, showing where the ball will go
  local ex, ey = toScreen(bx + math.sin(aimAngle) * 900, by,
                          bz + math.cos(aimAngle) * 900)
  g.setLineWidth(6)
  g.setColor(1, 0.92 - power * 0.5, 0.4, 0.85)
  g.line(sx, sy, ex, ey)

  -- the hook, drawn as a curve so the spin is visible before it is thrown
  if math.abs(aimSpin) > 0.05 then
    g.setColor(0.45, 0.85, 1.0, 0.8)
    local px, py = sx, sy
    for i = 1, 12 do
      local f = i / 12
      local dz = f * 1400
      local dx = math.sin(aimAngle) * dz + aimSpin * 190 * f * f
      local qx, qy = toScreen(bx + dx, by, bz + dz)
      g.line(px, py, qx, qy)
      px, py = qx, qy
    end
  end
end

-- THE SCOREBOARD LIVES AT THE TOP, and it is big.
--
-- The alley is a wide, shallow band across the middle of the frame, which
-- leaves a great deal of empty room above and below it -- and the score
-- was down in the corner at 56px, competing with the bottom edge and the
-- hint line. Up here it has the space to be read from across a room, which
-- is the whole design brief for this family of games.
local SCORE_SIZE = 132
local STRIP_Y    = 40

-- A HOOKING ARROW: the path a hooked ball takes, as a curve with a head.
--
-- Drawn rather than typed. `dir` is -1 for a left hook and +1 for a right
-- one, and the curve is a quadratic that runs straight for the first
-- third and bends hard over the last -- the same late break the physics
-- actually applies, so the picture is a description of the shot rather
-- than a decoration.
-- The curve runs ACROSS the bar, not up it: this is a plan view of the
-- lane, so the ball travels left-to-right (or right-to-left) and bends
-- toward the end it is pointing at. Drawn thick, because a hairline
-- squiggle at the end of a 1080px bar is not a signpost.
local function drawHookArrow(cx, cy, len, dir, colour)
  local g = love.graphics
  local N = 18
  local px, py
  for i = 0, N do
    local t = i / N
    -- along the bar, and bending late -- t^2.6 keeps the first half
    -- visibly straight, the same late break the physics applies
    local x = cx + dir * t * len
    local y = cy - (t ^ 2.6) * len * 0.46
    if px then
      g.setLineWidth(5 + t * 6)                     -- thickens into the head
      g.setColor(colour[1], colour[2], colour[3], 0.42 + t * 0.55)
      g.line(px, py, x, y)
    end
    px, py = x, y
  end
  -- The head, pointing along the curve's actual tangent at the end.
  local hx, hy = px, py
  local t = 1 - 1 / N
  local bx = cx + dir * t * len
  local by = cy - (t ^ 2.6) * len * 0.46
  local a = math.atan(hy - by, hx - bx)
  local s = 26
  g.setColor(colour[1], colour[2], colour[3], 1)
  g.polygon("fill",
    hx + math.cos(a) * s * 0.6, hy + math.sin(a) * s * 0.6,
    hx + math.cos(a + 2.5) * s, hy + math.sin(a + 2.5) * s,
    hx + math.cos(a - 2.5) * s, hy + math.sin(a - 2.5) * s)
end

-- ── THE SCORESHEET ────────────────────────────────────────────────────
--
-- What every frame's little boxes should say, exactly as an alley monitor
-- shows it. Returns ten entries of { marks = {"X"}, total = 30 or nil }.
--
--   X   strike        /   spare
--   -   a miss: bowled, knocked nothing down
--   ""  not bowled yet -- BLANK, which is a different thing from a dash,
--       and the distinction is the whole reason this is a table of strings
--       rather than a table of numbers
--
-- Frames 1-9 have two boxes, the tenth has three.
--
-- A STRIKE GOES IN THE FIRST BOX. The sources genuinely disagree here --
-- USBC puts it in the upper-right (second) box, a holdover from the paper
-- sheet's single notched corner, while the International Bowling
-- Federation puts it upper-LEFT. Left-to-right wins because it is what
-- every modern automatic scorer does, and it is the only rule that
-- survives the tenth frame: "X X X" has to read left to right.
--
-- Totals stay BLANK until they can be known. A strike's frame is not
-- scored until two more balls are thrown, and a real scorer shows an empty
-- box that back-fills in a cascade -- which is worth reproducing, because
-- watching the earlier frames fill in after a strike is half the pleasure
-- of a good frame.
local function scoreSheet(rs)
  local out = {}
  for f = 1, 10 do out[f] = { marks = { "", "", "" } } end

  local i, total = 1, 0
  for f = 1, 10 do
    local a = rs[i]
    if a == nil then break end
    local e = out[f]

    if f < 10 then
      if a == 10 then
        e.marks[1] = "X"
        local b, c = rs[i + 1], rs[i + 2]
        total = total + 10 + (b or 0) + (c or 0)
        if b and c then e.total = total end
        i = i + 1
      else
        local b = rs[i + 1]
        e.marks[1] = a == 0 and "-" or tostring(a)
        if b == nil then break end
        if a + b == 10 then
          e.marks[2] = "/"
          local c = rs[i + 2]
          total = total + 10 + (c or 0)
          if c then e.total = total end
        else
          e.marks[2] = b == 0 and "-" or tostring(b)
          total = total + a + b
          e.total = total
        end
        i = i + 2
      end
    else
      -- THE TENTH. Three boxes, filled in delivery order, and each ball is
      -- shown for what it was: a strike is an X wherever it lands, and a
      -- spare is a / against whatever preceded it in that pair.
      local b, c = rs[i + 1], rs[i + 2]
      e.marks[1] = (a == 10) and "X" or (a == 0 and "-" or tostring(a))
      if b then
        if a == 10 then
          e.marks[2] = (b == 10) and "X" or (b == 0 and "-" or tostring(b))
        elseif a + b == 10 then
          e.marks[2] = "/"
        else
          e.marks[2] = b == 0 and "-" or tostring(b)
        end
      end
      if c then
        if c == 10 then e.marks[3] = "X"
        elseif a == 10 and b and b < 10 and b + c == 10 then e.marks[3] = "/"
        else e.marks[3] = c == 0 and "-" or tostring(c) end
      end
      -- the tenth scores once every ball it has earned has been thrown
      local sum = (a or 0) + (b or 0) + (c or 0)
      local needs = (a == 10 or (b and a + b == 10)) and 3 or 2
      local have = (a and 1 or 0) + (b and 1 or 0) + (c and 1 or 0)
      if have >= needs then
        total = total + sum
        e.total = total
      end
    end
  end
  return out
end

local function drawHUD()
  local g = love.graphics
  local total, frames = scoreGame(rolls)

  -- (the running total is the last filled frame's, drawn in the strip
  -- below rather than in a separate corner panel -- see the scoreboard)

  -- ── THE SCOREBOARD ──────────────────────────────────────────────────
  --
  -- A REAL ONE. Frames 1-9 carry two small roll boxes and the tenth
  -- carries three, each showing the mark for that ball -- X, /, a number,
  -- or a dash for a miss -- with the RUNNING TOTAL beneath in a much
  -- larger face. That is what an alley monitor shows, and it is a strictly
  -- better instrument than the strip of frame totals this replaced: it
  -- says what he actually threw, not merely what it added up to.
  --
  -- A BLANK BOX AND A DASH ARE DIFFERENT THINGS. Blank means not bowled
  -- yet; "-" means bowled and knocked nothing down. Same for the total: it
  -- stays empty until it CAN be known, so the frames after a strike sit
  -- blank and then back-fill in a cascade when the bonus balls land, which
  -- is half the pleasure of a good frame.
  --
  -- Full width and 200px tall, because the old strip was 96px in a corner
  -- and this is the instrument he reads the game from.
  local SB_Y, SB_H = 0, 200
  local SB_X, SB_W = 0, 1920
  local NAME_W  = 250
  local F10_EXTRA = 82                      -- the tenth is visibly wider
  local FW = (SB_W - NAME_W - F10_EXTRA) / 10
  local F10_W = FW + F10_EXTRA

  local sheet = scoreSheet(rolls)

  -- solid ground: the room behind is patterned carpet now
  g.setColor(0.05, 0.045, 0.075, 0.93)
  g.rectangle("fill", SB_X, SB_Y, SB_W, SB_H)
  g.setColor(theme.gold[1], theme.gold[2], theme.gold[3], 0.30)
  g.setLineWidth(3)
  g.line(SB_X, SB_Y + SB_H, SB_X + SB_W, SB_Y + SB_H)

  -- the bowler's panel, which is what a real board puts at the left
  g.setFont(ui.font(theme.fontMid))
  g.setColor(theme.lane)
  g.print("YOU", 34, SB_Y + 54)
  g.setFont(ui.font(theme.fontSmall - 6))
  g.setColor(theme.quiet)
  if state == "done" then
    g.print("GAME OVER", 34, SB_Y + 112)
  else
    g.print(("FRAME %d  BALL %d"):format(frameNo, ballNo), 34, SB_Y + 112)
  end

  for f = 1, 10 do
    local w = (f == 10) and F10_W or FW
    local x = NAME_W + (f - 1) * FW
    local e = sheet[f]
    local live = (f == frameNo and state ~= "done")

    -- THE CURRENT FRAME IS A FILL, not just an outline. A thin border
    -- vanishes at a distance and at an angle; a filled backing does not,
    -- which is the same reason real boards tint the active bowler's whole
    -- row rather than ringing it.
    if live then
      g.setColor(0.16, 0.26, 0.44, 0.95)
      g.rectangle("fill", x, SB_Y, w, SB_H)
    end

    -- grid: structure, so subordinate to the numbers it separates
    g.setColor(0.24, 0.26, 0.33, 0.9)
    g.setLineWidth(2)
    g.line(x, SB_Y + 6, x, SB_Y + SB_H - 6)

    -- frame number, along the top
    g.setFont(ui.font(theme.fontSmall - 8))
    g.setColor(1, 1, 1, live and 0.85 or 0.45)
    g.printf(tostring(f), x, SB_Y + 8, w, "center")

    -- THE ROLL BOXES, top-right, which is where a scoresheet has always
    -- put them -- the open space to their left is the notched corner the
    -- paper original leaves.
    local nb = (f == 10) and 3 or 2
    local BS = 52
    local bx0 = x + w - 10 - nb * BS
    for r = 1, nb do
      local bx = bx0 + (r - 1) * BS
      g.setColor(0.10, 0.11, 0.15, 0.92)
      g.rectangle("fill", bx, SB_Y + 34, BS - 4, BS - 4)
      g.setColor(0.30, 0.33, 0.40, 0.9)
      g.setLineWidth(2)
      g.rectangle("line", bx, SB_Y + 34, BS - 4, BS - 4)

      local m = e.marks[r]
      if m ~= "" then
        -- Colour is not canonical on real boards -- the X and / do the
        -- work there -- but for an eighty-five-year-old on a tablet the
        -- extra channel is worth more than strict fidelity.
        g.setFont(ui.font(theme.fontMid))
        if m == "X" then g.setColor(theme.strike)
        elseif m == "/" then g.setColor(theme.spare)
        elseif m == "-" then g.setColor(1, 1, 1, 0.42)
        else g.setColor(1, 1, 1, 0.92) end
        g.printf(m, bx, SB_Y + 38, BS - 4, "center")
      end
    end

    -- THE RUNNING TOTAL, big, low, and centred -- the number people
    -- actually scan for, so it is the largest thing on the board.
    if e.total then
      g.setFont(ui.font(72))
      g.setColor(1, 1, 1)
      g.printf(tostring(e.total), x, SB_Y + 104, w, "center")
    end
  end

  -- the tenth's extra width gets its own closing line
  g.setColor(0.24, 0.26, 0.33, 0.9)
  g.setLineWidth(2)
  g.line(SB_X + SB_W - 2, SB_Y + 6, SB_X + SB_W - 2, SB_Y + SB_H - 6)

  -- THE SPIN DIAL. Only while aiming -- it is a choice about the next
  -- throw, and leaving it on screen during the roll implies it can still
  -- be changed.
  -- POWER IS THE BALL DRAWN BACK, not a bar. Eight Ball says it outright:
  -- "No power meter and no shoot button: the cue stick already shows the
  -- power as both a length and a colour." A bar under the lane is a second
  -- description of a number the gesture already shows, and it is the thing
  -- the eye has to leave the ball to read.
  --
  -- A THICK ARROW, not a hairline. The first version drew a 6px line and it
  -- read as a scratch on the screen rather than as the shot -- at TV
  -- distance a thin stroke is nearly invisible and carries no weight. This
  -- is a wide tapered shaft with a real arrowhead pointing DOWN THE LANE
  -- (the way the ball is about to go), fading cream -> red with power. It
  -- does not have to look like a cue; it has to read from the couch.
  if state == "aim" then
    local frac = powerSet and powerVal or (aimPull / MAX_PULL)
    if frac > 0.001 then
      local bx, by = toScreen(0, BALL_R, FOUL_Z + BALL_R)
      -- THE TAIL FOLLOWS THE AIM. This was `x = 0` -- a fixed point straight
      -- back up the lane -- so the arrow could only ever point along the
      -- lane's axis no matter what the aim angle was. It looked like aiming
      -- did nothing, because the one thing on screen that shows the shot
      -- was nailed to the centre line.
      --
      -- The tail now sits OPPOSITE the shot direction, the way a drawn cue
      -- does: the ball leaves along +aimAngle, so the pull comes from
      -- -aimAngle. Same sin/cos convention as the velocity in throw().
      local back = frac * PULL_WORLD
      local px, py = toScreen(-math.sin(aimAngle) * back, BALL_R,
                              FOUL_Z + BALL_R - math.cos(aimAngle) * back)
      if bx and px then
        local cr = 1
        local cg = 0.97 - 0.62 * frac
        local cb = 0.82 - 0.72 * frac

        -- Direction from the drawn-back point toward the ball: that is the
        -- way it will travel, so that is the way the head points.
        local ux, uy = bx - px, by - py
        local ul = math.sqrt(ux * ux + uy * uy)
        if ul > 1 then
          ux, uy = ux / ul, uy / ul
          local nx, ny = -uy, ux                    -- perpendicular

          local headL = math.min(ul * 0.34, 78)     -- arrowhead length
          local headW = 30                          -- half-width at the barbs
          local shaftW = 13                         -- half-width of the shaft
          local jx, jy = bx - ux * headL, by - uy * headL   -- shaft/head join

          g.setColor(cr, cg, cb, powerSet and 0.95 or 0.85)
          -- shaft, as a quad so the width is real (setLineWidth is capped
          -- by the GL path -- the same trap the pool cue documents)
          g.polygon("fill",
            px + nx * shaftW, py + ny * shaftW,
            jx + nx * shaftW, jy + ny * shaftW,
            jx - nx * shaftW, jy - ny * shaftW,
            px - nx * shaftW, py - ny * shaftW)
          -- head
          g.polygon("fill",
            bx, by,
            jx + nx * headW, jy + ny * headW,
            jx - nx * headW, jy - ny * headW)

          -- a dark outline so it survives against pale lane wood
          g.setColor(0, 0, 0, 0.55)
          g.setLineWidth(3)
          g.polygon("line",
            bx, by,
            jx + nx * headW, jy + ny * headW,
            jx - nx * headW, jy - ny * headW)
        end
      end
    end
  end

  -- THE CURVE METER, only once the power is in. Before that there is
  -- nothing to tap, and showing a dead meter invites a tap that does
  -- nothing -- which reads as the game ignoring you.
  if state == "aim" and powerSet then
    local X, Y, W, H = SPIN_UI_X, SPIN_UI_Y, SPIN_UI_W, SPIN_UI_H
    -- and solid ground under the meter, so the coloured track is read
    -- against black rather than against carpet
    g.setColor(0.05, 0.04, 0.07, 0.88)
    g.rectangle("fill", X - 26, Y - 58, W + 52, H + 92)
    g.setFont(ui.font(theme.fontSmall - 2))
    g.setColor(theme.quiet)
    g.printf(spinSet and "SPIN SET" or "TAP TO SET SPIN",
             X, Y - 46, W, "center")

    -- THE TRACK, tinted from hook-left through neutral to hook-right, so
    -- the bar itself says which end does what before the arrows are read.
    local SEG = 40
    for i = 0, SEG - 1 do
      local t = i / (SEG - 1) * 2 - 1              -- -1..1 across the bar
      local c = t < 0 and theme.hookLeft or theme.hookRight
      local k = math.abs(t)
      g.setColor(c[1] * k + theme.meterTrack[1] * (1 - k),
                 c[2] * k + theme.meterTrack[2] * (1 - k),
                 c[3] * k + theme.meterTrack[3] * (1 - k),
                 0.30 + k * 0.30)
      g.rectangle("fill", X + i * (W / SEG), Y, W / SEG + 1, H)
    end

    -- THE DEAD ZONE, drawn. A visible band in the middle that says "this
    -- much is straight" -- so the wide tolerance is a promise the player
    -- can see rather than a kindness hidden in the code.
    local dw = W * SPIN_DEAD
    g.setColor(0.82, 0.84, 0.90, 0.22)
    g.rectangle("fill", X + W / 2 - dw, Y, dw * 2, H)
    g.setColor(1, 1, 1, 0.30)
    g.setLineWidth(2)
    g.rectangle("line", X + W / 2 - dw, Y, dw * 2, H)

    -- HOOK DIRECTION, DRAWN AS THE PATH THE BALL WILL TAKE.
    --
    -- "<<" and ">>" are a programmer's shorthand for "more of this way".
    -- A curving arrow is the actual thing: it shows the ball going down
    -- the lane and bending, which is what the setting does, and it needs
    -- no reading at all. Mirrored either side of centre so the two hooks
    -- are visibly opposites.
    -- INSIDE the bar and pointing outward, one per hook direction. They
    -- start just outside the dead zone and run toward their own end, so
    -- the bar reads as "straight here, and more hook the further you go".
    local dz = W * SPIN_DEAD
    drawHookArrow(X + W / 2 - dz - 30, Y + H / 2 + 16, 176, -1, theme.hookLeft)
    drawHookArrow(X + W / 2 + dz + 30, Y + H / 2 + 16, 176,  1, theme.hookRight)

    g.setFont(ui.font(theme.fontSmall - 4))
    g.setColor(1, 1, 1, 0.42)
    g.printf("STRAIGHT", X + W / 2 - 120, Y + H / 2 - 18, 240, "center")

    -- THE MARKER. Fat, so it is easy to track: this is the thing his eye
    -- follows and his hand answers.
    local mx = X + (spinPos * 0.5 + 0.5) * W
    -- a soft glow under it, so a moving white bar on a coloured track
    -- still reads as the thing to watch
    -- Scaled up with the taller track: a marker that was right for a 96px
    -- bar is a sliver in a 150px one.
    g.setColor(1, 1, 1, 0.18)
    g.rectangle("fill", mx - 30, Y - 18, 60, H + 36)
    g.setColor(spinSet and theme.gold or { 1, 1, 1 })
    g.rectangle("fill", mx - 15, Y - 14, 30, H + 28)
    if spinSet then
      g.setColor(theme.gold)
      g.setLineWidth(4)
      g.rectangle("line", X, Y, W, H)
    end
  end

  if msg then
    -- BELOW the alley, not above it. The scoreboard owns the top of the
    -- frame now, and STRIKE at y=300 would land on the frame strip; the
    -- room under the lane is empty and the banner reads fine there.
    -- ABOVE the meter, not on it. At y=830 the banner landed straight
    -- across the spin bar and both became unreadable at exactly the moment
    -- STRIKE is the nicest thing on screen.
    g.setFont(ui.font(theme.fontHuge or theme.fontBig))
    g.setColor(1, 0.95, 0.6, math.min(1, msgT))
    g.printf(msg, 0, 706, 1920, "center")
  elseif state == "aim" then
    g.setFont(ui.font(theme.fontSmall))
    g.setColor(theme.quiet)
    -- The line says the CURRENT step, not the whole sequence. One
    -- instruction at a time is the point of doing power before curve.
    -- The line names the CURRENT stage only. Three steps means three
    -- instructions, one at a time, never a paragraph of all of them.
    -- Two steps, not three: the pullback IS the aim and the power, so it
    -- gets one line, and the curve gets the other.
    local line
    if not powerSet then
      line = "pull back from the ball: angle aims, distance is power"
    else
      line = "curve: tap when the marker is where you want it"
    end
    g.printf(line, 0, 1044, 1920, "center")
  elseif state == "done" then
    g.setFont(ui.font(theme.fontMid))
    g.setColor(theme.quiet)
    g.printf("press A to play again", 0, 380, 1920, "center")
  end
end

function love.draw()
  love.graphics.clear(0.05, 0.06, 0.10, 1)

  -- THE CAMERA sits off to the side of the lane and looks across it, so the
  -- ball's travel reads as motion across the screen rather than as a dot
  -- growing smaller. It tracks the ball down the lane but hangs back near
  -- the rack once the ball is close, so the pin action stays framed.
  local bx, by, bz = 0, BALL_R, FOUL_Z + BALL_R
  if ballBody then bx, by, bz = b3.body_position(ballBody) end
  -- Look PERPENDICULAR to the lane. Aiming the camera down-lane at all
  -- turns the alley into a diagonal wedge running off the corner of the
  -- screen; square-on keeps the lane a level band and the pins upright.
  --
  -- The camera centres on the MIDPOINT of ball and rack and stands back far
  -- enough to hold that whole span. Tracking the ball's own z instead puts
  -- the pins off the right edge for the entire roll, which is the one thing
  -- a side view exists to show.
  --
  -- Frame against the BACK of the rack, not the headpin. The triangle runs
  -- three more rows past PIN_ROW_Z, and fitting only to the headpin pushes
  -- the back six pins off the right edge.
  local backZ = PIN_ROW_Z + 3 * PIN_SPACING * 0.87
  -- HOW MUCH APPROACH IS IN SHOT.
  --
  -- The fit spans ball-to-rack, so without this the boards behind the foul
  -- line fall outside the frame entirely -- 632px of a 780px approach was
  -- off screen, which is why lengthening it alone changed nothing.
  --
  -- Measured from the FOUL LINE rather than from the ball, so the amount of
  -- approach on screen stays put as the ball travels rather than swinging
  -- with it.
  local APPROACH_SHOWN = 620
  local nearZ = math.min(bz - 200, FOUL_Z - APPROACH_SHOWN)
  local midZ  = (nearZ + backZ) * 0.5
  -- CAM_FIT_SLACK is the framing margin. An exact fit puts the ball and the
  -- back of the rack ON the frame edges; tools/framing.mjs measures the gap
  -- and fails below 14px, which is how this number was chosen rather than
  -- guessed at.
  local spanZ = ((backZ - nearZ) + 260) * CAM_FIT_SLACK
  -- The fit needs the SLANT distance -- how far the camera actually is from
  -- the lane -- not its horizontal offset. Tilting moves the eye up and back
  -- along the slant, so fitting on the horizontal run alone pushes the whole
  -- alley further away and shrinks it (measured: right margin 71px -> 359px
  -- the moment the tilt went in). Dividing by cos(tilt) holds the apparent
  -- size fixed as the angle changes.
  local slant = spanZ * 0.5 / math.tan(CAM_HALF_H)
  local dist  = math.max(SIDE_CAM_MIN_X, slant * math.cos(CAM_TILT))
  -- TILTED DOWN toward the bowler. Level with the deck, the lane is a thin
  -- band seen edge-on and the pin triangle collapses into a single row --
  -- the depth of the rack, which is what tells a strike from a split, is
  -- exactly what a level camera throws away. Riding above it opens the deck
  -- out so the four rows read as four rows.
  --
  -- The height is derived from the distance, not set independently: rise
  -- over run IS the tilt angle, so a fixed height would mean the angle
  -- drifted every time the fit moved the camera in or out.
  local tgtY = PIN_H * 0.5
  -- THE ALLEY SITS LOW IN THE FRAME.
  --
  -- Aiming the camera exactly at the lane centres it, and centred is not
  -- what this composition wants: the scoreboard now owns the top of the
  -- screen, and a centred alley crowds it while leaving dead room below.
  --
  -- Done by AIMING ABOVE the lane rather than by moving the eye. The eye's
  -- height is what defines the tilt angle (rise over run), so nudging it
  -- would change how far the deck is turned toward the viewer -- coupling
  -- two things that should stay independent. Lifting only the look-at
  -- point slides the subject down the frame and leaves the angle alone.
  -- 300, not 620. At 620 the lane was shoved down onto the hint line with
  -- the whole upper two thirds of the frame empty carpet -- overcorrecting
  -- a centred composition into a bottom-heavy one. This drops it clear of
  -- the scoreboard and no further.
  local LOOK_LIFT = 300
  local eye = dream.vec3(-dist / U,
                         (tgtY + dist * math.tan(CAM_TILT)) / U,
                         midZ / U)
  local tgt = dream.vec3(0, (tgtY + LOOK_LIFT) / U, midZ / U)

  local cam = dream:newCamera(camWorld(eye, tgt))
  cam:setFov(CAM_FOV)
  setProjection(eye, tgt, CAM_FOV)

  dream:prepare()
  dbg.draw()
  dream:present(cam)

  love.graphics.setDepthMode()
  -- Shadow first, under everything; then the sheen on the ball; then the
  -- aim line, which must sit on top of both.
  drawContactShadow()
  drawBallSheen()
  drawAim()
  -- Sparks are advanced HERE rather than in love.update purely because the
  -- effects live below it in this file and a local declared later is not
  -- in scope above. They are decoration with no bearing on the simulation,
  -- so stepping them on the draw clock costs nothing.
  updateSparks(love.timer and love.timer.getDelta and love.timer.getDelta() or 1 / 60)
  drawSparkle()
  drawHUD()
end
