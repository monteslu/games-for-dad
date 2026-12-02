# Changelog

Releases only: one section per version tag, its notes the GitHub release carries.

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
