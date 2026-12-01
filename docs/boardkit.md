> In games-for-dad2 the kit sits beside games that do not use it (Jewels, the cue and ball games). The kit's demo
> game, `games/kitdemo`, which the guide below refers to, lives in the cartwheel-boardgames repository.

# The board-game kit

`games/common/boardkit` is the code every game in this repository shares. It sits on top of the engine's own
board-game modules (picking, cursors, hex grids, seat actions, CPU and hot seats in the shell, game-tree search)
and adds what the games would otherwise each write again. `games/kitdemo` uses every part and is the layout to
copy.

A game declares its apps with `bk_add_app` (`cw_add_app` plus the kit's sources) and includes
`"boardkit/<header>.h"`.

## The shape of a game

```
games/<codename>/src/rules.c   pure rules: a bk_game (the engine's cw_search_game), no engine calls but cw_rng / cw_hash
games/<codename>/src/game.c    the match: seats, bk_match, bk_cpu per CPU seat, actions turned into moves
games/<codename>/src/main.c    the shell, the 3D table, animation, the HUD
```

Rules read actions only, for every seat, plus the pointer through the engine's recorded pointer channel. A CPU
presses the same actions a pad does and a click or tap goes into the recording with them (`cw_input_pointer_channel`),
so the engine's input recording, a replay and the input hash carry every move whoever made it. kitdemo's `replay` debug command proves it for a match (`kd.replay_match`, `kd.replay_hash_match`).

## Headers

| Header | What it gives | Main calls |
|---|---|---|
| `bk_game.h` | the rules interface: `bk_game` = `cw_search_game`, `bk_move` = `cw_search_move`, `BK_CHANCE`, `BK_WIN` / `BK_LOSS`; the state rules | `bk_hash`, `bk_is_legal`, `bk_apply_copy`, `bk_settle`, `bk_seed_mix`, `bk_move_pack` / `bk_move_field` |
| `bk_match.h` | the turn and phase sequencer: plays moves, resolves chance with its own seeded rng, undo within a seat's own turn (never past a roll or into another turn), a log for the view | `bk_match_new`, `_play`, `_undo`, `_can_undo`, `_seal`, `_turn`, `_over`, `_hash`, `_log`, `_set_legal` |
| `bk_cpu.h` | CPU seats: the engine's search over ticks, then the move entered by pressing the pad's actions | `bk_cpu_new`, `bk_cpu_tick` (to `cw_input_set_actions`), `bk_cpu_press_toward`, `bk_cpu_intent` |
| `bk_pieces.h` | decks (a draw is a uniform pick when it happens), market rows, draw bags, dice, and each as weighted outcomes for search | `bk_deck_draw`, `bk_deck_outcomes`, `bk_market_refill`, `bk_bag_draw`, `bk_bag_outcomes`, `bk_die_roll`, `bk_die_outcomes`, `bk_shuffle` |
| `bk_select.h` | choosing among targets on the table with a pad, a mouse or a finger, on the engine's cursors: legal targets only, pointer taps resolved in the tick from the recorded pointer, tap to look and tap again to play, eased highlights | `bk_select_new`, `_set_enabled`, `_pointer` (per frame), `_feed` and `_tick` (per tick), `_glow` |
| `bk_view.h` | counters that count to their new value, "+3" score deltas that rise and fade, ghost previews (the mesh nodes' opacity), a die that tumbles onto the rolled face | `bk_counter_*`, `bk_deltas_*`, `bk_ghost_set`, `bk_die_throw_make`, `bk_die_pose`, `bk_die_node` |
| `bk_card.h` | cards: faces drawn once by the game's painter into 2D render targets worn in 3D (`cw_target_texture3d`), rounded slabs as procedural meshes, flip and fan poses | `bk_cards_init`, `bk_card_new`, `bk_card_set_front`, `bk_card_flip_pose`, `bk_card_fan`, `bk_pose_approach` |
| `bk_tip.h` | tooltips: whatever the pad cursor is on or the pointer rests on shows its words (title, lines) in a box beside it, a large close-up of a card's or tile's face above them, and a held look closer that enlarges it in the middle of the screen; the per-game sweep check | `bk_tip_new`, `bk_tip_region`, `bk_tip_keepout`, `bk_tip_draw`, `bk_tip_title` / `_line` / `_card`, `bk_card_paint_big` |
| `bk_contrast.h` | readable text: the contrast rule (4.5:1 on what the text sits on, 3:1 from 42 px at 1080 lines), a colour made readable on a ground keeping its hue, the seats' colours made readable together and kept apart for colour blindness | `bk_ink_on`, `bk_ink_here`, `bk_seat_ink`, `bk_palette_ink`, `bk_readable`, `bk_contrast` |
| `bk_rules.h` | the how-to-play card grows out of the button hint that opens it (eased, about 0.3 s), its words joining once it is mostly open, and closes back into it; the dim behind it swells and fades | `bk_rules_begin`, `bk_rules_end`, `bk_rules_glyph_rect` |
| `bk_shell.h` | the lobby (seats as a pad, a hot seat, or a CPU at three levels, on the shell's join screen), the title's How to play and Credits pages, the test start in the menu tick | `bk_lobby_desc`, `bk_title_desc`, `bk_lobby_seats`, `bk_lobby_test_start`, `bk_seat_color`, `bk_credits_page` |

## Rules: a bk_game

Write the rules as the engine's `cw_search_game` (read `cartwheel/search.h` and the engine's
`docs/guides/game-search.md`). The kit's rules on top:

- **A flat state.** No pointers, padding zeroed (`memset` before filling), fixed size. The match copies it for
  undo and the search for its nodes; the hash is over its bytes unless the game gives `hash`.
- **Chance is a node, not a hidden order.** A roll or a draw is `turn() == BK_CHANCE` with `outcomes()` (and/or
  `chance()`). Decks are unordered piles drawn at random when drawn (`bk_deck_draw`, `bk_deck_outcomes`), so a
  CPU never knows the next card. The match resolves chance before a CPU thinks.
- **One decision per move.** A turn of several choices is several moves by the same seat; `turn()` says who.
  Undo works decision by decision inside a turn.
- **Terminal values** in the `BK_WIN` / `BK_LOSS` bands, a win less the moves played.
- **Never a clock or a global rng** in rules.

## The match

```c
kd_state s0; kd_setup(&s0);
bk_match *m = bk_match_new(&KD_RULES, &s0, seed);   /* opening chance resolved */
bk_match_play(m, move);                              /* false when illegal; chance after it resolved */
if (bk_match_can_undo(m)) bk_match_undo(m);          /* a person's own decisions this turn */
```

A continuous move (a flick's angle and power) cannot be listed by `moves()`: `bk_match_set_legal(m, legal, user)`
gives the match a kit-side check to accept it instead (the CPU still searches over a sample the game lists).

`bk_match_log` lists moves, chance outcomes (the outcome code when the game resolves through `outcomes()`) and
undos with the state hash after each; the view keeps the index it has shown and animates what is new (kitdemo
throws the die from a roll's log entry).

## CPU seats

```c
cpu = bk_cpu_new(&RULES, &(bk_cpu_desc){ .level = lv, .next_press = enter_move, .user = g, .seed = s });
/* fixed_update, before the rules read input, every tick for every CPU seat: */
int n = bk_cpu_tick(cpu, match, seat, v, 4);
cw_input_set_actions(seat, v, n);
```

`cw_input_set_actions` sets the whole seat: each tick it releases everything the seat's devices hold, then sets the
listed actions. A test bot that shares a seat with a pad (so a person's presses still count) must use
`cw_input_set_action` per action instead, or it releases the pad every tick.

`next_press` turns the chosen move into the next press: for a cursor game it is one call to
`bk_cpu_press_toward`, which tries the eight stick ways through the engine's hop and walks the cursor there,
then confirms. When the cursors refuse some targets (`cw_cursors_set_allow`, or `bk_select_set_enabled` through
`bk_select_enabled`), use `bk_cpu_press_toward_allow` with the same callback, so the CPU predicts the hops a pad
really makes and never plans a step onto a refused target. Levels come from `cw_search_level_options` (Easy: depth 2 and seeded mistakes, Normal: depth 4,
Hard: the full search); a game tunes with `bk_cpu_desc.options`. An MCTS game sets `reward_scale` in its options: the
default reward is the margin (a logistic of the seat's lead over the best other seat), and the scale is the lead, in
the game's evaluate units, worth 0.73; set it to about a fifth of a typical winning margin in that game. Each decision's search is seeded from the
match seed, the seat and the state hash. A CPU thinks at least `think_ticks` and waits `press_gap` between
presses so people can follow it. A move that never lands stops the game (`CW_FATAL`) after 400 presses.

## Selecting with a pad and a pointer

```c
/* init */  sel = bk_select_new(&(bk_select_desc){ .left = L, .right = R, .up = U, .down = D, .confirm = OK, .back = BACK });
            cw_cursors_set_nodes(bk_select_cursors(sel), targets, n);
/* tick */  bk_select_set_enabled(sel, t, legal);     /* only legal choices */
            bk_select_feed(sel, seat);                  /* this tick's click or tap (cw_input_pointer) on a target */
            bk_sel_event e = bk_select_tick(sel, seat); /* MOVED, CONFIRM, BACK or POINTED */
/* frame */ bk_select_pointer(sel, seat, tree);         /* the hover mark (drawing only) */
```

Reset every seat's cursor when a match starts (`bk_select_place(sel, seat, start)` for each seat, or `-1` for no
target), before the first tick. The cursor is not part of the rules' state, but the hops it makes are: a cursor left
where the last match ended makes the next match, or a replay of a recording, press differently from the first run,
and the replay diverges.

The d-pad hops as the engine's cursors do (the target most nearly the way pressed, within about 60 degrees either
side). A game may opt in to one addition with `bk_select_desc.wide_cone` (`BK_SELECT_WIDE_CONE`, about 80 degrees):
a straight press (one d-pad arm) that finds nothing in the engine's cone hops to the nearest target in the wider one
(`bk_select_hop_select`), so a target lying more across the press than along it is reached with the d-pad alone.
It is off by default: with it, a press toward an edge that did nothing lands on something across it (a tool card
beside a grid of panes), which a confirm then takes. Diagonals and presses that find a target in the engine's cone hop
as before either way.

A first tap on a target moves the cursor there (show a ghost of the move); a tap on the target already chosen
confirms it. `bk_select_new` switches the engine's pointer channel on, so make it in init, before the match's
recording begins: the channel records each tick's pointer (where a press landed) with the actions, and
`bk_select_feed` resolves it to a target in the tick, so a replay picks exactly what the match picked. The engine's
gate control `CW_TEST_POINTER_UNRECORDED=1` leaves the pointer out of a recording (its replay must then differ).

## Animation and drawing

- Counters: `bk_counter_set` when the rules change a number; `bk_counter_value` while drawing.
- Score deltas: `bk_deltas_add` at the canvas point where the change happened (`cw_camera3d_world_to_screen`
  for a 3D spot), drawn inside a 2D pass. They fade in and out, never flash.
- Ghosts: build a copy of the piece, `bk_ghost_set(root, opacity)` it (any frame: it sets each MeshInstance3D's
  `opacity` and turns its shadow off), move it where the move would put it and show it while the player is
  choosing. A ghosted card keeps its see-through look when `bk_card_set_front` changes its face (kitdemo's ghost
  shows whichever market card the cursor is on). The opacity has no tint: a ghost is the piece, see-through.
- Seat areas: fewer seats, bigger tableaus. `bk_seat_areas(&layout, players, areas)` lays the seats present out in the
  room every seat's tableau shares (the screen or table minus the shared board, map or market, which keeps its place and
  size) and gives each a rectangle and a scale: at two or three seats the players take the room the missing seats
  would have used, never empty table. `w`/`h` is one tableau at its four-seat size; `arrange` (AUTO picks the grid
  whose smallest seat is biggest), `cols`, `gap`, `max_scale`, `align_x/y`, and `weight[seat]` above 1 for a seat that
  should get more room (the person against CPUs). Draw each tableau at its rectangle and scale everything on it
  with it: cards, pieces and the text on them (the legibility rule). Units are the caller's: canvas pixels, or table
  units with y read as z. `bk_seat_areas_cover` says how much of the room the areas use. A tableau whose content reflows
  (a hand in two columns or four) names up to three other shapes at the same content size (`shape[]`, `nshapes`): the
  kit tries each and `out[i].shape` says which won, so a strip under a board that cannot grow taller still grows its
  content by laying it out wider.
- Dice: `bk_die_throw_make(from, to, face, seed)` and `bk_die_pose(throw, t, ...)` each frame; the die tumbles
  and lands on the face the rules rolled. Seed the throw from the log entry's hash so a replay throws alike.
- Cards: `bk_cards_init(tree, paint, user)` once; the painter draws a face id with `cw_r2d_*` in face pixels and
  runs once per face, in the frame's update (a kit node that runs on every screen), into a 2D render target that
  three.c wears through `cw_target_texture3d`; `bk_card_face_refresh` paints a face again. `bk_card_new` makes a slab with a front, a back and an edge. Poses ease with
  `bk_pose_approach`; `bk_card_flip_pose` and `bk_card_fan` give flips and hands.
- Program tables: one per game, shared by its apps (`PROGRAMS ${CMAKE_CURRENT_SOURCE_DIR}/programs/<game>.txt` on
  `<game>_auto`, see kitdemo's CMakeLists.txt). Ghosts and card faces are material states of their own. Run the programs survey with them on
  screen (kitdemo uses `--scenes KITDEMO_SEATS=p:c1` so a person's ghost shows) and then `--carts`.

## Tooltips and the close look

Every icon-bearing thing a game shows (cards, tiles, spaces, pieces, market slots, tracks, HUD icons and chips, seat
panels) carries its full meaning in words: whatever a person's pad cursor is on, or the pointer rests on, shows a
tooltip beside it (`bk_tip.h`). It names the thing, says what it does or is worth, its cost and its state (whose, how
many). A card or a tile also shows its face big above the words, and a held "look closer" (the action `look`, the
pointer's second button, or a finger held still) enlarges it in the middle of the screen until it is let go.

- The inventory: `bk_tip_desc.kinds` lists every kind of thing the game shows ("card", "space", "score"...),
  `face_kinds` the ones with a face to show big. One `describe(thing, text, user)` gives each thing its words
  (`bk_tip_title`, `bk_tip_line`), its kind, and its face (`bk_tip_card(text, face)` for a `bk_card` face, which
  the kit draws big with the game's own painter, crisp at any size; or `text->face`, a function that draws it
  into a rectangle). Plain words for players: no internal names, no coordinates.
  A game whose things differ by mode or map (a board with a sea and one without) swaps the list with
  `bk_tip_set_kinds(tip, kinds)` when the mode changes; the sweep's "every kind seen" starts over for the new list.
- Things are the select targets (thing = target index, every target, legal now or not; `absent` for one not on
  the table now) and HUD regions the game names each frame with `bk_tip_region(tip, id, rect)` (thing =
  `BK_TIP_REGION + id`, up to `BK_TIP_REGIONS_MAX` (512) a frame), which only the pointer reaches.
- Each frame, in the HUD's 2D pass, last: the regions, `bk_tip_keepout` for the person's own key information (their
  seat panel or hand), then `bk_tip_draw(tip, sel, seat, dt)` with the person's seat (-1 on a CPU's turn: the
  pointer alone). The pad cursor or the pointer, whichever moved last, picks the thing; the box shows at once and
  fades gently, sits beside the thing with a little pointer toward it, flips side to stay on screen, never covers
  the thing and keeps off the keep-outs where it can. Of the places left (each side centred, then slid along it) it
  takes the one that hides least of the other things on screen (the other targets and regions: the next card of a
  row, another seat's panel); a keep-out counts far above them, so it covers other things before the person's own
  (`bk_tip_place_among`); a card's close-up shrinks when that hides clearly less (the look closer still shows it big),
  and a canvas corner is used only to spare a keep-out. While it fades out it shows the thing's words as they are
  now (a computer's move may have changed them), and a thing gone from the table takes its box at once. Its ink is
  13:1 or better on its paper.
- `bk_tip_new` adds the action `look` (`pad:west, key:v` unless `look_bind` names another button, for a game
  whose west button is taken). Prompts name it as `{look}`. The box's "look closer" line draws the control for
  whoever pointed: the look action on the seat's device for the pad cursor (the pad's button when the seat has no
  device yet), the mouse's right button for the pointer. A game that binds the right button to its own action (a back)
  keeps it: the kit sees the binding, the right button never looks closer there, and the line shows the look key
  instead, so one click never does two things. A game whose things read at the table camera (or whose second button
  is its own) sets `no_look`: no look action, and the second button and a held finger do nothing.
- The check: a gate on the game's self-playing cart with `BK_TIP_SWEEP=1` describes every target and region every
  frame, checks the pointer can rest on each, and publishes `bk.tip_ok` (1: no thing without words, no face kind
  without its close-up, every kind of the inventory seen). Controls: `BK_TIP_DROP=<kind>` removes a kind's words
  and `BK_TIP_DROP_ZOOM=<kind>` a face kind's close-up; each must fail. `tests/kitdemo-gates.json` is the pattern.
- The rules in words: a card, tile, plaque or piece whose face is iconography for a rule says that rule in words in
  its tooltip and close look, built from the data the rules read. Each game checks it: with `BK_TIP_RULES=1` it builds
  every such item's words and calls `bk_tip_rule_expect(&t, item, "4 crate")` for each rule (a line must hold every
  token, a number as a whole number), published as `bk.tip_rules`, `bk.tip_rules_missing` and `bk.tip_rules_ok`;
  the control `BK_TIP_DROP_RULE=<item>` leaves that item's rule words out (`bk_tip_rule_dropped`) and must fail.
- Pictures: `node tests/tips-shots.mjs <app> <frames> <dir> --pointer x,y --look <GAME>_SEATS=p:c1` (through the GPU
  pool) takes the pad's tooltip, a mouse resting at each point (`BK_TIP_POINTER`) and the close look
  (`BK_TIP_LOOK`) on GL and WebGPU.

## Lobby, title and credits

`bk_lobby_desc(&shell_desc, players, names, colours)` sets the shell up for one to four seats, each a person on a
pad, a hot seat or a CPU. After the shell's `start` hook, `bk_lobby_seats` says which.

`bk_title_desc(&shell_desc, &title)` (after `bk_lobby_desc`, with a static `bk_title`) puts "How to play" and
"Credits" on the title between Play and Settings. Each opens a page (the shell's `CW_SHELL_PAGE`): How to play is
drawn by the game's `how_to_play(canvas, user)` over its backdrop, Credits by the kit (`bk_credits_page`). Back,
accept or a tap returns to the title. It also wires the shell's menu tick (`cw_shell_desc.menu_update`): with
`test_env = "<GAME>_SEATS"` it starts the match from that test switch (`p`, `h`, `c0`..`c2`, comma or colon
separated; `bk_lobby_started_by_test` says it did), then calls the game's own `menu_update` (a self-playing cart's
start). The menu tick runs on every screen the menus own, also in a scene app, whose tree (and the game's
`fixed_update`) is paused outside play. The credits card is the one place a real game is named:
`inspired_by = "inspired by <game> (<designer>)"`. A game may still open it over play from a pause item
(`bk_credits_open`, `bk_credits_tick`, `bk_credits_draw`).

### The how-to-play card over play

Draw the card through the kit so it grows out of the button hint that opens it:

    if (bk_rules_begin(help)) draw_help(sz, true), bk_rules_end();

`bk_rules_begin` is true while the card is open and while it is still closing (draw it then though `help` is false).
The kit finds the hint itself: every `cw_prompt_text` of a game goes through the kit, and a line holding a rules
token (`{how_to_play}` or `{help}`; `bk_rules_tokens` names others) has its glyph's screen rect worked out with
`cw_prompt_text_size`, the measure the engine draws with (`bk_rules_glyph_rect` answers it for any line). When the
card opens with that glyph drawn in the last frames, it grows from the glyph; opened from a pause item it grows
from the middle of the screen, where the menu stood; opened as a match begins, from the bottom middle, where prompt
lines sit. It closes back into the rules glyph when one is on screen, else into where it came from. Between the two
calls a fill over the whole canvas is the game's dim (eased with the card: it swells and fades, never blinks), the
first other fill is the card's panel (`bk_rules_card` names the rect when it is not), and the rest is its contents,
which join once the card is about 70% open (words too small for the text floor at the scale of the moment wait until it is big enough). At rest the card is drawn exactly as the game draws it, words at full
size. `bk_rules_whole` says the card is open and at rest (a game may skip what it covers). Debug fields:
`bk.rules_from` (1 the hint, 2 the pause menu, 3 the start), `bk.rules_opens` and `bk.rules` (origin, the last
glyph, the card, t); `tests/rules-grow.mjs` checks the glyph rects against the pixels and each game's card against
its hint, with pictures mid-way. Test switches: `BK_RULES_IGNORE_HINT=1` (the control), `BK_RULES_CYCLE=<frames>`
(the card opens and closes on its own: a photosensitivity run), `BK_RULES_PROBE=1` (the probe lines).

## Readable text

Every text a HUD draws, in a seat's colour above all, reaches 4.5:1 contrast (WCAG 2) against the panel, band or table
it sits on, 3:1 for large text: 42 px and up at 1080 lines, which is the WCAG large size (24 CSS px) seen from the
couch. Text with its own outline (at least 8% of its size, mostly opaque) is read against the outline.

The kit keeps the rule for every text where it knows the ground: `bk_add_app` includes `bk_audit.h` in every source,
so each `cw_r2d_text` and `cw_prompt_text` goes through the kit, which makes the colour readable on the text's own
outline, or on what the same 2D pass painted under it (a panel, a chip, a card face being painted). Under a
see-through panel the 3D table shows: `bk_hud_ground(table_colour, seat_colours, n)`, called before the HUD, says what
colour the table is where the panels sit and which colours are the seats'. Text straight on the table, where the kit
knows no ground, gets an outline of its own (`bk_text_outline`: dark round light letters, light round dark ones).
Where a game knows its ground better, its text helper passes each colour through `bk_ink_on(colour, ground,
seat_colours, n)` with the colour of what the text sits on: a seat colour becomes that seat's ink (the same hue, lightened on a dark ground or darkened on a light one just far
enough, and moved further where two seats would look alike with protanopia, deuteranopia or tritanopia), any other
colour `bk_readable`; a colour that already reads is unchanged. Where the ground is something the same 2D pass
painted (a chip under a number, a card face being painted), `bk_ink_here(colour, centre)` finds it itself: the kit
sees the pass's fills, so a white number on a gold chip comes out dark.

`node tests/contrast.mjs [game ...] [--gpu gl|webgpu]` checks it on rendered frames: each game's self-playing cart runs
with four CPU seats through romdev, and at each sampled frame the kit's audit (`bk_audit.h`: `bk_add_app` includes it
in every source, so each `cw_r2d_text` and `cw_prompt_text` notes its box, colour, outline and size in the debug
field `bk.contrast` while the test switch `BK_CONTRAST_AUDIT=1` is set) says where each text was drawn; the frame says
what it sits on. It fails on any text under the rule, naming the file and line that drew it. Text painted into a
card or tile face (a render target) is judged where it is painted, against the fills under it (debug field
`bk.faces`; a face text over painted art is counted, not judged). The scene is judged too, on the same moment with
the HUD hidden (`BK_NO_HUD`), at native scale: the frame's mean CIE L* at least 30 (darker, a table and its pieces go
murky), its 2nd to 98th percentile span of L* at least 45 (less, everything is one tone: grey on grey, brown on brown;
45 L* is about what two colours 3:1 apart span at mid tones), and, of the 24 px tiles (at 1080 lines) where something
meets its surround, at least 15% reaching 3:1, WCAG's contrast for graphical objects (fewer, the pieces blend into the
board; counted among the edges, so a sparse board on a plain cloth is not penalised). Each sampled frame is also
judged darkened and flattened toward its mean colour, and both of those must fail. Its self-test and
`node tests/boardkit.mjs contrast` hold the controls that must fail (the blue seat's old ink on a dark band; a red
and a green one colour for deuteranopia); `--expect-fail` with `--carts` set to carts built before a fix is the
control on real frames.

## Verifying a game through romdev

`tests/kitdemo-play.mjs` is the pattern: `tests/lib/romdev.mjs` opens the cart on the romdev server (GL or WebGPU),
sends test switches with the `env` request, drives the pad with one input timeline a span and the pointer with
`input({op:'pointer'})`, reads the game's debug fields, screenshots, and replays the match from its recording.
The game publishes where its targets sit on the canvas (`kd.target_px`) so a test can tap them.

## Tests

`node tests/boardkit.mjs` builds and runs `games/common/boardkit/tests/test_*.c` headless. Each prints a line
per check and at least one `CONTROL ... caught` for a control that must fail; the runner fails a test without
one. Add a test with each new part.
