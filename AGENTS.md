# Working in games-for-dad2

The ten [games-for-dad](https://github.com/monteslu/games-for-dad) games (wasmcart Lua carts) ported to
[cartwheel-engine](https://github.com/monteslu/cartwheel-engine) and rebuilt with far richer graphics. One directory
each under `games/`. They build against the prebuilt engine SDKs pinned in `scripts/deps.lock` and ship as dual
GL + WebGPU carts (`.wasc`) and as one Android APK per game.

## The player and the rules every game keeps

The games are played from a couch with a gamepad, the TV across the room. The original repository's
`docs/DESIGN.md` and each game's own docs and `main.lua` header comments are the rule book; this is the summary.

- **Same game, better looks.** Keep every original rule, control and tuning value unless the original's own comments
  say it was wrong. Each port has a rules check against the original (traces of the Lua game, as
  `tests/jewels-rules.mjs` does) with controls that must fail.
- **Huge readable type, nothing timed, no button chords.** Nothing punishes what the player could not see coming.
  Results stay on screen until the player moves on. Losses are quiet, wins are loud; the bankroll never busts.
- **Gamepad first.** Every screen plays on a pad alone: the d-pad and one confirm, south and east both confirming.
  Navigation follows the geometry on screen (a button drawn below the cards is reached with down). Big actions are
  release-gated (a held button never deals hand after hand).
- **Touch and mouse second.** Every action is also a tap or a drag. The keyboard is a fallback only; no gate
  depends on it.
- **Text contrast at least 4.5:1** against what it sits on (3:1 from 42 px at 1080 lines). Games on the kit draw
  coloured text through `bk_ink_on` and check it with `node tests/contrast.mjs <game>`.
- **16:9**, 1920x1080.
- **One meaning per colour** where the original sets one (the card games: gold is the cursor, blue the cards that
  won, and so on).
- **No strobe** (flashes swell and fade) and **no screen shake** (rumble the pad instead).
- **No commercial game names** anywhere (code, docs, commits, file names, art, in-game text). Credits the originals
  carry (Combo's merge mechanic, Minigolf's hole layouts and sounds) carry over into the game's `CREDITS` and README
  section with their licences.
- Fail fast: never swallow an error. Every check has a control that must fail.
- No Python: tools are JavaScript (ESM), game code is C.

## The visual bar

Jewels (`games/jewels`) is the reference: faceted stones ray traced with refraction, dispersion and glints, a lit
tray, transient lights from clears, effects that swell and fade. Every game reaches that level for its own subject:

- Real 3D through three.c with PBR materials. Cloth is matte (felt, baize, carpet); only leather, vinyl, rubber,
  metal, polished wood and lacquer shine.
- Proper lighting and shadows, and a rich environment for the game: a card room, a pool hall, a bowling alley, a
  garden course.
- Props at real proportions and grounded: nothing floats (check contact with the surface under each prop).
- Satisfying motion: cards fly from a visible deck, balls roll, pins topple from the physics.
- Graphics never go down to hit performance (no lower render resolution, no upscaling): redesign instead.

## Repository layout

```
games/<codename>/CMakeLists.txt   the game's apps (cw_add_app, or bk_add_app with the kit)
games/<codename>/project.cwproj   release builds: title, app_id org.cartwheel.<codename>, export presets, art
games/<codename>/src/             C sources
games/<codename>/assets/          packed into the cart (roots.txt lists them; scenes, fonts)
games/<codename>/programs/        the three.c program table (programs/<codename>.txt)
games/<codename>/art/             launcher art (art.json), made by games/<codename>/tools/make-art.sh
games/<codename>/CREDITS          every licence, every credit the original carries
games/common/boardkit/            the shared table-game kit (docs/boardkit.md)
games.txt                         the one game list: CI, cart-smoke, the prompt check and the release read it
tests/                            repository checks and each game's tests (tests/<codename>-*.mjs)
```

## The table-game kit

`games/common/boardkit` (guide: `docs/boardkit.md`) is the kit from the cartwheel-boardgames repository: rules as a
`bk_game`, a match sequencer, CPU seats that press the same actions a pad does (`bk_cpu`), cards drawn into render
targets and worn in 3D (`bk_card`), pad and pointer selection, the lobby with CPU seats, the title's How to play and
Credits pages, tooltips and the readable-text rules. The five card games use it for their CPU seats, turns, cards,
menus and contrast. Games that are not turn-based (Jewels, the cue games, Bowling, Minigolf) use plain
`cw_add_app` and may still include single headers (for example `bk_contrast.h`). The kit's demo game, the layout to
copy, is `games/kitdemo` in the cartwheel-boardgames repository. Change the kit only with its tests
(`node tests/boardkit.mjs`) green, and tell the other game agents.

## Adding a game

1. `games/<codename>/CMakeLists.txt` declaring its apps: the game, and `<codename>_auto`, the self-playing cart
   cart-smoke runs (a bot or CPU seats playing through the same actions a player presses). Give every app of the
   game the game's one program table (`set(CW_PROGRAMS ${CMAKE_CURRENT_SOURCE_DIR}/programs/<codename>.txt)` before
   `cw_add_app`, or `PROGRAMS ...` in `bk_add_app`).
2. `games/<codename>/project.cwproj` beside the CMakeLists.txt (copy Jewels'): `name`, `app`, `title`,
   `app_id = "org.cartwheel.<codename>"`, the export presets (`export.android-arm64.platform = "android-arm64"` is
   what the release's APK uses), `art`, a `description` of 300 characters or less, `author`, `controls`.
   `assets/project.cwproj` holds the input bindings and the render size.
3. The program table: run `node deps/cartwheel-sdk/linux-x64/tools/programs.mjs <codename> <codename>_auto --build
   build/native` under the GPU lock with `CW_PROJECT_ROOT` set to this repository, then again with `--carts`;
   rebuild and commit the table and its generated C.
4. Append the codename to `games.txt` once it builds (with the word `dev` until its launcher art exists).
5. Tests in `tests/<codename>-*.mjs` and `tests/<codename>-gates.json` (the engine's gate runner, `tests/gate.mjs`),
   each with a control that must fail. A headless rules test is `tests/<codename>-rules.mjs`: CI runs it when it
   exists.
6. A README section with a mid-game screenshot from romdev (`docs/screenshots/<codename>.jpg`) and its row in the
   games table, and `games/<codename>/CREDITS`.

## Build and test

| Command | Does |
|---|---|
| `scripts/fetch-deps.sh` | fetches the pinned SDKs and the engine source at the same commit (its test tools) into `deps/` |
| `CW_SDK_TARGETS=android-arm64 CW_TOOLCHAINS=1 scripts/fetch-deps.sh` | also the Android SDK and its toolchain |
| `scripts/build.sh [app ...]` | builds `build/native` and `build/cart-wgpu` (the cart that ships); `TARGETS=native` for one tree; `RELEASE=1` links carts as releases ship them |
| `TARGETS=android-arm64 scripts/build.sh <game>` | the Android build (needs `ANDROID_NDK_HOME`, NDK 27.2) |
| `scripts/apk.sh [game ...]` | the Android build packaged as one APK per game into `out/apk/` (cwexport's android-arm64 preset) |
| `scripts/games.sh [targets\|release]` | the game list (`games.txt`), the ninja targets CI builds, or the games a release ships |
| `node tests/cart-smoke.mjs [game ...]` | a short headless run of each game's `_auto` cart in wasmcart's Node host (WebGPU) |
| `node tests/cart-art.mjs [game ...]` | every release cart carries its launcher art, with a control |
| `node tests/cart-version.mjs [game ...]` | every cart's manifest carries this build's version, with a control |
| `node deps/cartwheel-engine/tools/check-prompts.mjs games/<game>` | the button prompt check (below) |
| `node tests/boardkit.mjs` | the kit's headless tests, each with a control that must fail |
| `node tests/contrast.mjs [game ...] [--gpu gl\|webgpu]` | every HUD text of a kit game measured on its own frames through romdev |
| `node tests/gate.mjs --gates-file <game>-gates.json [gate ...]` | a game's gates (the engine's gate runner) |
| `node tests/tricks-play.mjs [spades\|pinochle] [--gpu gl\|webgpu]` | the trick games played whole hands through romdev (pad, tap, click; legality, grounding, HUD contrast, program states), with three controls |
| `node tests/tricks-ground.mjs [--gpu gl\|webgpu]` | the card room's props on their supports and low-angle shadow-contact crops at prop bases (out/tricks-ground/), with two controls |
| `node tests/cue-grounding.mjs [--gpu gl\|webgpu] [eightball\|combo]` | the cue games' props on their supports and low-angle shadow-contact crops at ball feet (out/grounding/), with two controls |
| `node tests/cue-states.mjs [--gpu gl\|webgpu] [combo\|eightball]` | the cue games' release carts through every screen (title, aim, merge or ball in hand, game over) with no draw state lacking a program; control: `BG_CART_DIR` at carts built before their table caught up |
| `node tests/combo-tiers.mjs [--gpu gl\|webgpu]` | Combo's neighbouring tier colours as rendered differ by CIEDE2000 20 or more (out/combo-tiers/); control: the original ramp (`CB_OLD_RAMP=1`) |

Anything that uses the GPU goes through the engine's GPU lock, headless:
`node deps/cartwheel-engine/tools/with-gpu-suite.mjs <name> <command>`. Split long suites into short lock holds.
Verify a game through the romdev MCP server on 127.0.0.1:7331 (loadMedia the cart, step frame ranges with an input
schedule in one call, screenshot) on GL and on WebGPU, and look at the pictures at native scale.

In a worktree run `scripts/fetch-deps.sh` (deps are per worktree). If a download fails, copy `deps/` from the main
checkout with `cp -a` (never a symlink: a linked deps/ follows the other checkout's pin), then run fetch-deps again
so it checks every sha256. Delete extra builds, frames and screenshots as you go: the disk is shared.

The repository pins one engine release. When you move the pin, change the engine commit and every SDK line (with
its sha256) in `scripts/deps.lock`, run `scripts/fetch-deps.sh`, and re-run every game's gates.

## Launcher art and the README screenshot

Every release game (games.txt without `dev`) ships launcher art, checked by `node tests/cart-art.mjs` (CI runs it):
`games/<game>/art/` holds `icon.png`, `cover.jpg` (box art with the name across the top: `scripts/cover-name.sh`),
`background.jpg`, `logo.png`, `title.jpg` and 3 to 6 screenshots named by `art/art.json` with a label each. All of
it is made by a committed script, `games/<game>/tools/make-art.sh`, from frames captured through romdev
(`scripts/romdev-shot.mjs`, under the GPU lock) and composed with ImageMagick. Look at every image: the cover's name
must read at a launcher grid's size. The README screenshot is `docs/screenshots/<game>.jpg`, a real mid-game frame.

## CI and releases

`.github/workflows/ci.yml` (push to main, pull requests) builds every game in `games.txt` as a cart (and its
`_auto`), runs the prompt check, the kit tests, each game's rules test, cart-art, cart-version and cart-smoke, and
builds every game for android-arm64 and packages its APK. `.github/workflows/release.yml` (a `v*` tag) waits for the
commit's green run on main, builds the release carts and the APKs, launches each APK on an Android emulator, and
attaches every `<game>.wasc` and `<game>-<version>-android-arm64.apk` to the tag's GitHub release with the version's
`CHANGELOG.md` section as notes. CHANGELOG.md holds releases only (no Unreleased section).

## Showing controls

Prompts use the engine's button prompts (`cartwheel/prompt.h`): text names the action, and the engine draws the
glyph for the device each player holds.

- Never write a button's name or colour in text or art: `{pick}: pick up`, not a letter or "the green button".
  The word "Start" is the one exception.
- Draw text that holds prompts with `cw_prompt_text` (markup: `{action}`, `{left|right}` for a pair), single glyphs
  with `cw_prompt_action` or `cw_prompt_binding`.
- Confirm is south (and east, as the originals accept both) on every pad.
- Anything a game needs has a binding on a button or the d-pad (sticks and analog triggers are not always there).

`check-prompts.mjs` fails on the usual slips in string literals ("A: deal", "(B)", "press X", "LB / RB"). A line
that really means it carries `prompt-ok: <reason>` on it or on the line above.

## Repository rules

- Never post anything on anyone's behalf (no pull requests, issues, comments) and never create repositories.
  Local branches and commits, and pushes to this repository's own remote, are the only outward actions.
- No em-dashes in anything written here.
- Game agents work in a git worktree on branch `<codename>`, rebase on main, run their gates, fast-forward main
  themselves, push main when a remote exists, check main's CI after the push, then remove the worktree and the
  merged branch.
