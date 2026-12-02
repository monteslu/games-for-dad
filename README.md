# Games for Dad

[![CI](https://github.com/monteslu/games-for-dad/actions/workflows/ci.yml/badge.svg)](https://github.com/monteslu/games-for-dad/actions/workflows/ci.yml)

Ten couch games, version 2: the original Lua carts (still in this repository's history, last released as
[v1.2.1](https://github.com/monteslu/games-for-dad/releases/tag/v1.2.1)) rebuilt on
[cartwheel-engine](https://github.com/monteslu/cartwheel-engine), with the same rules and controls and far richer
graphics. Each game ships as a `.wasc` cart (one cart, WebGPU where the host has it and GL otherwise) and as an
Android APK.

Every game is made for a couch and a TV: huge readable type, nothing timed, no button chords, and every screen
playable on a gamepad alone (touch and mouse work too).

## The games

| Game | Directory | What it is | Status |
|---|---|---|---|
| Jewels | `games/jewels` | A calm, untimed match-three of six cut stones, light traced through their facets | ported |
| Jacks or Better | `games/jacksorbetter` | Video poker: hold, draw, win on a pair of jacks or better | ported |
| Five Card Stud | `games/fivecardstud` | Heads-up stud against the dealer, one hole card, bet street by street | ported |
| Seven Card Stud | `games/sevencardstud` | Two down, four up, one more down, best five of seven | ported |
| Spades | `games/spades` | Partnership spades with a CPU partner against two CPUs, first team to 500 | ported |
| Pinochle | `games/pinochle` | Four-handed partnership pinochle: bid, trump, the pass, meld, twelve tricks | ported |
| Eight Ball | `games/eightball` | Eight-ball against the CPU on a 9-foot table in a pool hall | ported |
| Combo Pool | `games/combo` | Shoot glass marbles; two of a colour merge into the next colour up (inspired by NuSan's PICO-8 Combo Pool) | ported |
| Bowling | `games/bowling` | Ten frames of ten-pin on a polished alley, pins knocking each other down | ported |
| Minigolf | `games/minigolf` | Twenty-two holes of mini golf on a garden course | ported |

### Jewels

Swap two neighbouring stones to line up three of a kind; they burst, the ones above fall in, and cascades follow on
their own. There is no clock: an illegal swap springs back and costs nothing, the hint is free and unlimited, and a
board with no moves left reshuffles itself. Each of the six stones is a different cut as well as a different colour,
ray traced with refraction, dispersion and glints. Pad (d-pad or stick to move, pick up, push toward a neighbour),
touch or mouse (tap two stones, or drag one).

<img src="games/jewels/art/shot-1.jpg" alt="Jewels: a board of faceted red, green, blue, amber, violet and clear stones in a gold-rimmed tray, the score panel on the right" width="640">

### Spades

Partnership spades in a warm, wood-panelled card room: you sit south with your partner across the table against West and East, a
lamp over the green baize and three empty chairs pulled up. Bid your books (nil if you dare) with every other bid
already on the table, then play: the cursor only stops on cards you may play, your cards fly from your hand to the
middle, each trick's winner rings blue and the book slides to the taker's pile. Bags count, nothing is timed, first
team to 500. Pad (left and right, either confirm button), touch or mouse (tap a card, then PLAY).

<img src="docs/screenshots/spades.jpg" alt="Spades: a hand of thirteen cards held at the bottom of the picture, the trick on the green baize, the other hands face down before their chairs, the scores in the top corners" width="640">

### Pinochle

Four-handed partnership pinochle, shaped after spades so it feels like the game already known: bid from 250 in tens
(you bid last), name trump, the pass (four cards across and four back), then the meld is found and named for you and
twelve tricks follow. Cards you may not play are dimmed, never hidden. First team to 1500. Same controls as spades; in
the pass, confirm picks a card and up sends the four.

<img src="docs/screenshots/pinochle.jpg" alt="Pinochle: your hand with the card under the gold cursor lifted, a card led on the wine-red baize, trump and the bid under the score" width="640">

### Bowling

Ten frames of ten-pin on a polished alley, seen from beside the lane so the ball rolls left to right with the rack in
view; the camera rides along with the ball and closes in on the rack as it arrives, so the pin action reads big. Pull back from the ball and let go: the angle aims, the distance is power. Then a curve meter sweeps; stop it
with a tap (its wide middle rolls straight, either end hooks late into the pins). On a pad, as in the original game, left
and right steer the line, down draws the ball back (up eases it off) and the throw button locks it in and stops the
meter. Nothing is timed, the pins knock
each other down in real physics, and a pinsetter sweeps the deadwood and resets the rack while the next ball is
aimed. The rules, throw and hook keep the original game's tuning, with one deliberate change: the curve always
follows the meter. In the original only a full-power curve did; anything softer skidded to a crawl mid-lane and its
side roll carried it into the opposite gutter. Here a ball too slow to skid all the way to the pins rolls instead, and
its curve bends the way the meter shows, a little less than a full-power one. Full-power shots hook exactly as before.

<img src="docs/screenshots/bowling.jpg" alt="Bowling: the camera closed in on the rack as the ball meets the pins, red stripes round their necks, the score sheet across the top" width="640">

### Minigolf

Twenty-two holes laid out in a garden in the late afternoon sun, under a clear sky with fair-weather clouds: carpet
greens edged with oiled timber sleepers, raised stone beds full of tulips, marigolds, violas and daisies round clipped
box, a box hedge, ponds with stone copings and lily pads, bunkers, chevron carpet that
pushes the ball along, brass pegs and a spinning gate. The ball is a real sphere rolling on the original game's
physics. There is no clock, no stroke limit and no way to lose: par is shown, water costs a stroke and the putt is
played again from where it was struck. Pad (turn the putter, draw it back for power, putt), touch or mouse (press
anywhere, drag back, let go). The hole layouts and the three sounds are
[frozenjs/minigolf](https://github.com/frozenjs/minigolf)'s (MIT, Iced Development LLC).

<img src="docs/screenshots/minigolf.jpg" alt="Minigolf: a carpet green between timber sleepers with a spinning gate, the putter drawn back behind the ball, planted beds in the corners" width="640">

### Jacks or Better

Video poker at a card table: $5 a hand on full-pay 9/6 Jacks or Better, a $1000 stack that quietly refills if it
ever runs short. Five cards fly from the deck to their places on the baize under a green glass lamp; hold the ones
you like (a held card slides toward you with a gold HELD band across it) and draw. The cards that made the hand ring
blue and the paytable lights the row. Pad (left and right along the cards, down to DEAL or DRAW, confirm), touch or
mouse (tap a card, tap the button).

<img src="docs/screenshots/jacksorbetter.jpg" alt="Jacks or Better: five cards on green baize below the table's mahogany racetrack and rail, the paytable above, the deck and discards beside the cards, chips and the betting circle below" width="640">

### Five Card Stud

Heads-up stud against the dealer, whose portrait shows how he feels about your hand. One hole card, then street by
street: check, bet, call, raise (once a street each way) or fold, $5 at a time, chips sliding into the pot between
you. The best showing hand opens each street; at the showdown his hole card turns over where it lies and the
winning cards ring blue. Pad (up and down the buttons, confirm), touch or mouse.

<img src="docs/screenshots/fivecardstud.jpg" alt="Five Card Stud: the dealer's row under the table's racetrack and rail, yours below, the deck, chips and pot between, the dealer's portrait and the action buttons at the right" width="640">

### Seven Card Stud

The full game against the same dealer: two down, four up, one more down, best five of seven, with the same betting
and the same table. Your own down cards sit a little nearer you, turned a touch, as you would keep them.

<img src="docs/screenshots/sevencardstud.jpg" alt="Seven Card Stud: seven cards a side on the baize under the table's racetrack and rail, the dealer's down cards face down, the deck, chips and pot between" width="640">

### Eight Ball

Eight-ball against a CPU opponent on a 9-foot table under three lamps in a pool hall: worsted cloth, lacquered
mahogany rails with mother-of-pearl diamonds, leather drop pockets that keep the balls that fall, and lacquered balls
that roll as the physics turns them. Pull the cue back to set the power (the shaft fades from bare maple to red as it
is drawn) and strike; nothing is timed. The rules bend for the couch: no called pockets, the break cannot lose, and
the only foul is a scratch. Pad (left and right aim, down and up draw the cue, one button strikes), touch or mouse
(drag back from the cue ball and let go).

<img src="docs/screenshots/eightball.jpg" alt="Eight Ball: the whole table seen from the player's side, the cue over the cloth and the balls spread from the break, the YOU and CPU panels above" width="640">

### Combo Pool

Inspired by NuSan's PICO-8 game [Combo Pool](https://www.lexaloffle.com/bbs/?tid=3467) (p8jam2, 2019): the merge
mechanic, the clutter bar and the seven-colour ramp are its design, rebuilt here in 3D with no code, art or sound
taken from it (see `games/combo/CREDITS`).

Shoot a marble from the right into a pocketless table; two marbles of a colour that touch fuse into one of the next
colour up, seven colours in all, and fusing the top colour clears the table. There is no clock: the bar measures how
full the table is, and merging is both how you score and how you make room. Banks off the cushions raise a marble's
multiplier. Same controls as Eight Ball.

<img src="docs/screenshots/combo.jpg" alt="Combo Pool: marbles of six colours on green cloth, two violet marbles fusing into a pearl one in a bloom of light, the cue following through from the right" width="640">

## Playing

Download a game's `.wasc` from the [releases](https://github.com/monteslu/games-for-dad/releases) and run it in any
wasmcart host:

```
npx wasmcart play jewels.wasc
```

On Android, install the game's APK (each game is its own app).

## Building

```
scripts/fetch-deps.sh        # the pinned cartwheel-engine SDKs (scripts/deps.lock)
scripts/build.sh             # build/native and build/cart-wgpu (the carts: build/cart-wgpu/carts/<game>.wasc)
scripts/apk.sh               # an APK per game into out/apk (needs the Android SDK, NDK 27.2 and the android-arm64 SDK:
                             #   CW_SDK_TARGETS=android-arm64 CW_TOOLCHAINS=1 scripts/fetch-deps.sh)
```

See [AGENTS.md](AGENTS.md) for the layout, the tests and how to add a game.

## Credits

Every game's `games/<game>/CREDITS` lists its fonts, art, sounds and licences. The code is MIT (see LICENSE).
