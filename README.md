# Games for Dad 2

The ten [games-for-dad](https://github.com/monteslu/games-for-dad) games rebuilt on
[cartwheel-engine](https://github.com/monteslu/cartwheel-engine), with the same rules and controls and far richer
graphics. Each game ships as a `.wasc` cart (one cart, WebGPU where the host has it and GL otherwise) and as an
Android APK.

Every game is made for a couch and a TV: huge readable type, nothing timed, no button chords, and every screen
playable on a gamepad alone (touch and mouse work too).

## The games

| Game | Directory | What it is | Status |
|---|---|---|---|
| Jewels | `games/jewels` | A calm, untimed match-three of six cut stones, light traced through their facets | ported |
| Jacks or Better | `games/jacksorbetter` | Video poker: hold, draw, win on a pair of jacks or better | in progress |
| Five Card Stud | `games/fivecardstud` | Heads-up stud against the dealer, one hole card, bet street by street | in progress |
| Seven Card Stud | `games/sevencardstud` | Two down, four up, one more down, best five of seven | in progress |
| Spades | `games/spades` | Partnership spades with a CPU partner against two CPUs, first team to 500 | in progress |
| Pinochle | `games/pinochle` | Four-handed partnership pinochle: bid, trump, the pass, meld, twelve tricks | in progress |
| Eight Ball | `games/eightball` | Eight-ball against the house on a real-physics table | in progress |
| Combo | `games/combo` | Shoot marbles; two of a colour merge into the next colour up | in progress |
| Bowling | `games/bowling` | Ten frames of ten-pin, pins knocking each other down | in progress |
| Minigolf | `games/minigolf` | Twenty-two holes of 3D mini golf | in progress |

### Jewels

Swap two neighbouring stones to line up three of a kind; they burst, the ones above fall in, and cascades follow on
their own. There is no clock: an illegal swap springs back and costs nothing, the hint is free and unlimited, and a
board with no moves left reshuffles itself. Each of the six stones is a different cut as well as a different colour,
ray traced with refraction, dispersion and glints. Pad (d-pad or stick to move, pick up, push toward a neighbour),
touch or mouse (tap two stones, or drag one).

<img src="games/jewels/art/shot-1.jpg" alt="Jewels: a board of faceted red, green, blue, amber, violet and clear stones in a gold-rimmed tray, the score panel on the right" width="640">

## Playing

Download a game's `.wasc` from the [releases](https://github.com/monteslu/games-for-dad2/releases) and run it in any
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
