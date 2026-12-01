# The card kit

`games/common/cardkit` is what the poker games (Jacks or Better, Five Card Stud, Seven Card Stud) share: the
originals' deck, shuffle, input idiom and hand evaluator in pure C, and the card room they are played in. A game
declares its apps with `ck_add_app` (`bk_add_app` plus the kit's sources, `games/common/cardkit/cardkit.cmake`) and
includes `"cardkit/<header>.h"`. Its `assets/roots.txt` packs the kit's assets from `games/common/cardkit/assets`.

## Rules (pure C, no engine calls)

| Header | What it gives |
|---|---|
| `ck_cards.h` | a card in one byte, the 52-card deck built and shuffled as the originals did (their xorshift, stirred with the frame of every press), dealt from the end |
| `ck_input.h` | the originals' `readEdges` / `readTaps`: press edges from the raw down state with a 9-frame debounce, taps as their own edges, both stirring the shuffle; and their `anim.lua` tweens, which gate the state machines |
| `ck_poker.h` | the originals' `poker.lua`: a hand's kind and the cards that make it (the mask the view rings), showdowns with kickers, the best five of seven, the 9/6 paytable |

`games/common/stud/stud.c` (both stud games) and `games/jacksorbetter/src/rules.c` are the originals' state machines on
top of these. `tests/poker-rules.mjs` replays traces of the original Lua carts through them frame by frame, with
controls that must fail (each game's `tests/<game>-rules.mjs` runs its part in CI).

## The room

| Header | What it gives |
|---|---|
| `ck_room.h` | the card room built in code: an oval table at real size (baize, a mahogany racetrack, a padded vinyl rail, an apron, pedestals), a patterned carpet, damask walls over mahogany wainscoting, a painting, sconces, a pendant lamp; the deck on the felt; a printed betting circle. Units of 10 cm, the baize at y = 0, the player toward +z. The lights, camera and post chain are `assets/scenes/cardroom.cwscene` |
| `ck_tex.h` | the room's surfaces painted in code (colour and normal maps from one height field) |
| `ck_card.h` | cards: the table-game kit's `bk_card` slabs at a real card's size (63 x 88 mm), mipmapped faces from the one face painter every card game here shares (`games/common/tricktable/tt_faces.c`: Byron Knoll's public-domain faces as the original carts drew them; the poker deck's red back); poses (flat, flights from the deck that turn over on the way, lerps); glowing frames on the felt round a card (gold the cursor, blue the winning cards) |
| `ck_faces.h` | the font: Atkinson Hyperlegible Bold |
| `ck_ground.h` | grounding: every placed prop registered with its bounds and the surface under it, measured each frame (`ground.bad`); shadow probes for the low-angle contact check (`tests/poker-grounding.mjs`) |
| `ck_chips.h` | clay chips as stacks (one mesh a stack) and piles that show an amount in $100, $25 and $5 chips |
| `ck_hud.h` | the HUD over the room: Atkinson Hyperlegible Bold, dark panels every colour reads on, the gold buttons, the money row, the dealer's portrait |
| `ck_sound.h` | the originals' card and chip sounds |
| `ck_app.h` | the frame's input as the rules read it (actions `move_left`, `move_right`, `move_up`, `move_down`, `confirm`; the pointer), the camera rig (the room on the title, the table in play), cards' rectangles on screen for taps, the `_auto` apps' bot queue (it plays through the raw input) |

## Art and looking

`tools/make-art.sh <game> ...` (called by each game's `tools/make-art.sh`) makes the launcher art and the README
screenshot from frames of the game's `_auto` cart through romdev. `node tests/poker-shot.mjs <app> <gl|webgpu> <dir>
<frames>` takes frames of any app through romdev with its debug state, for looking at the game.
