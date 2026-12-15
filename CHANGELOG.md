# Changelog

Releases only: one section per version tag, its notes the GitHub release carries.

## 2.5.1

- Every game moves to cartwheel-engine v0.129.3 (from v0.129.2), which lets a debug build of a game close without
  stopping over the models and materials the game still holds, and compiles text drawn with a style written in the
  call in a debug build. Release builds and carts draw and play as before; rules, physics and controls are unchanged.

## 2.5.0

- Every game has a Display resolution setting in the Graphics page: Auto (the size the player's host asks for, as
  before), 720p, 1080p, 1440p or 2160p. On play.wasmcart.org, which asks every game for 720p, a player can pick 1080p
  or 1440p in the game itself. The page asks before it keeps a larger size and goes back after ten seconds without an
  answer; menus, HUD and text keep their layout and get sharper, and the choice is saved with the other graphics
  settings.
- Every game moves to cartwheel-engine v0.129.2 (from v0.127.4), which also fixes a stop some frames after the picture
  was made larger on Low or Very Low in a scene with many lights. Rules, physics and controls are unchanged.

## 2.4.1

- Every game moves to cartwheel-engine v0.127.4 (from v0.127.3). On a WebGPU host the engine now sends large buffers
  to the GPU in parts of 4 MiB, where one very large write on a scene change could stop a game. Rules, physics and
  controls are unchanged.

Checks run for this release: every game and self-playing cart built natively and as dual carts; the prompt check, the
kit tests, the contrast self-test, every game's rules test, cart-art, check-art and cart-version; cart-smoke of all
ten games on WebGPU.

## 2.4.0

- **Show controls: On / Off** in every game's Settings: Off hides the reminder of the buttons drawn during play
  (Jewels' how to play, the aiming lines of Eight Ball, Combo Pool, Bowling and Minigolf, the choose and play lines of
  Spades and Pinochle, the hold line of Jacks or Better, the choose line of the two stud games). On by default, kept in
  the save. Prompts that ask for something now (DEAL, the pass's send, Bowling's curve meter, play again) and the
  on-screen buttons always show.
- Every game moves to cartwheel-engine v0.127.3 (from v0.126.5). Rules, physics and controls are unchanged.

Checks run for this release: every game and self-playing cart built natively and as release dual carts; the prompt
check, the kit tests, the contrast self-test, every game's rules test, the bowling alley check, cart-art, check-art
and cart-version; cart-smoke of all ten games on WebGPU; Show controls turned Off through the menus on the release
carts through romdev (Jewels on GL, Eight Ball on WebGPU): the row reads Off, the reminder is gone from play and
nothing else on screen changes.

## 2.3.0

Every game moves to cartwheel-engine v0.126.5 (from v0.93.1).

- Graphics start on Auto: on a slower device the games step their graphics down by themselves to keep play smooth (a
  fast one stays at High, as before), and a player's host can ask for a fixed quality. A choice made on the graphics
  page still wins.
- Each game's program tables regenerated for the new engine and surveyed on the dual carts and natively through every
  graphics preset and Auto's steps between them, so no draw goes missing when the quality changes in play (Bowling
  was missing programs for its reflections on the new engine before the survey).
- The loading screen shows progress that never stands still.
- Rules, physics and controls are unchanged: the same inputs give the same game state as 2.2.0 (Jewels, Combo Pool and
  Eight Ball compared run for run), and the card games' and Minigolf's frames match 2.2.0's to within 0.02%. Bowling's
  metal gutters reflect the lanes a little differently.

Checks run for this release: every game and self-playing cart built as dual carts, and natively; the prompt check,
the kit tests, the contrast self-test, every game's rules test, the bowling alley check (pin action, hook, meter,
pinsetter), cart-art, check-art and cart-version; on a Steam Machine's GPU: cart-smoke of all ten games, the Combo
Pool, Eight Ball, Minigolf and Jacks or Better gates (pad, touch, play, grounding, shadows, flower beds), Bowling's
hook against the original and its self-playing game, Minigolf's inputs, and the cue games' draw states; frames of
every game through romdev on GL and WebGPU against 2.2.0's carts, with a bowling roll, a break, a cue shot and a putt
played as frame bursts.

## 2.2.0

- Combo is now Combo Pool, credited as inspired by NuSan's PICO-8 game Combo Pool in its description, on its title
  screen and in the README.
- Five Card Stud and Seven Card Stud spell their names out on the table too.

## 2.1.0

- Bowling: the curve always follows the meter. In v1 any curve thrown below full power broke toward the opposite
  gutter; now a slower ball bends the way the meter shows, a little less than at full power, and full-power shots are
  unchanged.

## 2.0.0

The ten games rebuilt on cartwheel-engine, replacing the v1 Lua carts (still in the history, last released as 1.2.1).
The rules and controls are the originals', checked against recordings of the v1 games; the looks are new: a card
room, a pool hall, a bowling alley and a garden course in lit 3D. Each game ships as a `.wasc` cart (GL and WebGPU in
one cart, launcher art inside) and an Android APK. Until this release the rebuild lived in a separate repository
(games-for-dad2, releases 0.2.1 to 0.3.3); its history is merged here.

- Combo: the cue keeps its pull from shot to shot, so a pad player sets the power once and only adjusts it.

## 0.3.3

- Bowling: solid lacquered pins (no ghosted neck), crisp highlights without halos, pins that reflect the alley,
  brushed aluminium gutters in jointed sections, and a self-playing game that bowls like a person.

## 0.3.2

- Minigolf: flower beds in full bloom (tulips, marigolds, violas, daisies) that read from the putting camera, a hedge
  that reads as clipped leaves at any distance, and a late-afternoon sky with soft clouds and a distant tree line.

## 0.3.1

- Combo: the seven marble colours pulled apart so every tier reads at a glance from the couch (same order as before);
  one soft lamp highlight and one shadow per marble.
- Eight Ball: a lower camera that shows the rails and legs while keeping all six pockets in view; one soft lamp
  highlight on each ball.
- Both: every draw state checked on the release carts; new covers and screenshots.

## 0.3.0

- Props sit on the surfaces under them and shadows meet their bases in the card, pool, bowling and minigolf scenes.
- Bowling: the original pad controls (left and right steer, down pulls back) and the original hook, matched shot for shot
  against the original game; the red stripes on the pin necks; a camera that follows the ball into the rack; brighter
  alley lighting.
- Minigolf: real garden flowers, clipped box and hedge, timber walls with real-scale grain, clearer ponds; the putter
  no longer reaches into the rails.
- Jacks or Better, Five Card Stud, Seven Card Stud: every card, chip and deck whole on screen, the table rail in view,
  result banners clear of the cards.
- Spades and Pinochle: a wood-panelled card room, white cards, one cursor ring, and two memory fixes (a material freed
  twice, seat names read past their array).

## 0.2.1

The first release: all ten games on cartwheel-engine, each a `.wasc` cart (GL and WebGPU in one cart, launcher art
inside) and an Android APK.

- Jewels: the match-three of six cut stones, ray traced with refraction, dispersion and glints.
- Jacks or Better, Five Card Stud and Seven Card Stud: video poker and heads-up stud in a 3D card room, rules matching
  the original games frame for frame.
- Spades and Pinochle: partnership trick games at a card table, rules matching the original games hand for hand.
- Eight Ball and Combo: a pool hall with real table physics; Combo's marbles merge two of a colour into the next.
- Bowling: ten frames on a polished alley with lacquered pins, reflections and shadows.
- Minigolf: the 22 holes as a garden course, putting physics matching the original's recorded putts.
