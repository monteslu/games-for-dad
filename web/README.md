# The website

The ten games, playable in a browser. A catalog page, a player page, and
nothing else -- no accounts, no scores, no backend.

```sh
npm install
npm run dev            # http://localhost:5173
npm run build          # pack every cart, stage them, build the site -> dist/
npm run smoke          # drive every game in a real browser
```

## The scripts

| script | what it does |
|---|---|
| `carts:build` | runs each game's `./build.sh` to pack its `.wasc` |
| `carts:stage` | copies packed carts into `public/carts/<game>/<version>/` |
| `carts` | both of the above |
| **`build`** | **`carts` + `vite build` — this is what Netlify runs** |
| `build:site` | stage + bundle, *without* repacking. Fast iteration on the UI |
| `smoke` | build a page per game in Chromium, assert each one renders |
| `control` | break the render on purpose, assert `smoke` notices |

**`build` is the whole pipeline in one command**, and it has to be: six of
the ten carts are gitignored build artifacts, so a deploy that only bundled
the site would ship four games. It packs 6 from source, copies 4 committed
ones, stages all 10, then builds.

Nothing here touches Android. The APKs are built by
`.github/workflows/release.yml` on a tag, with Gradle and the NDK; that job
and this build share no code and never run together.

## How it fits together

| file | what it is |
|---|---|
| `src/games.js` | the catalog: title, blurb, version, and `CART_BASE` |
| `src/player.js` | one cart, one canvas, one rAF loop |
| `src/main.js` | the two views and the hash routing between them |
| `src/mapper.js` | the gamepad remapping UI (from `wasmcart-web-test`) |
| `src/vendor/gamepad-utils/` | input normalisation, **vendored** |
| `tools/stage-carts.mjs` | copies built `.wasc` files into `public/carts/` |
| `tools/smoke.mjs` | loads every game in Chromium and proves it renders |
| `tools/control.mjs` | breaks the render on purpose, to prove smoke works |

**`gamepad-utils` is vendored, not a dependency.** It is not published to
npm, so a bare specifier resolves on a dev box and fails on a clean CI
runner. The three files in `src/vendor/gamepad-utils/` are copies; re-copy
them from `../../gamepad-utils/src/` if that library changes.

## Carts

`npm run build` packs them and stages them:

```
../pinochle/pinochle.wasc  ->  public/carts/pinochle/1.0.0/pinochle.wasc
```

Packing needs **`WASMCART_LUA`** pointing at a `wasmcart-lua` checkout,
which carries the prebuilt `engine.wasm`. Nothing compiles -- a `.wasc` is
the engine zipped together with the game's Lua, about 0.13s each. Locally
it defaults to a sibling clone; on Netlify it is set in `netlify.toml`,
which also clones the repo. A relative value is fine: it is resolved to an
absolute path before any `build.sh` sees it, since each of those runs with
its own game directory as the cwd.

A missing cart is a warning, not a build failure -- the site still lists
the game and reports the 404 if you click it.

**Paths are version-stamped on purpose.** A URL that carries its version
can never change its bytes, so it is served `immutable` and a browser that
has it never asks again. Publishing a new build means a NEW path, never
overwriting the old one -- overwriting would make that header a lie.

## Moving the carts to their own host

`CART_BASE` in `src/games.js` is the only line that has to change:

```js
export const CART_BASE = '/carts';                    // now: same origin
export const CART_BASE = 'https://carts.example.com'; // later: object storage
```

Nothing else moves. The paths, the caching and the player stay as they are.
Worth doing once the carts outgrow metered bandwidth -- `stage-carts.mjs`
prints a warning past 50 MB. Today they total about 27 MB.

Cross-origin needs only ordinary CORS (an `Access-Control-Allow-Origin` for
this site's domain). It does **not** need `Cross-Origin-Resource-Policy`,
because a CORS-mode `fetch()` is exempt from the COEP check -- and there is
no COEP here anyway, because none of these carts is threaded.

## Testing

```sh
npm test          # everything: build, browser play, pointer, controls, romdev
npm run play      # keyboard/pad in Chromium; GL errors are failures
npm run pointer   # mouse + touch actually reach the carts
npm run romdev    # the same games through the Node host on :7331
npm run control   # break things on purpose, prove the harness notices
npm run longplay  # 40s of real play per game, against the dev server
```

**Two hosts, two suites, on purpose.** `play`/`pointer` drive the browser
through Playwright; `romdev` drives the Node host. A fix for one can break
the other, and only running both catches that.

**GL errors are failures, not noise.** A `GL_INVALID_OPERATION` means the
driver rejected a draw -- the frame can still look plausible while being
wrong. Three real bugs hid behind a passing suite this way:

- Jewels drew an **empty board**. A cart canvas was bound to a sampler while
  being the render target; WebGL2 refuses that draw and renders nothing,
  where desktop GL allows it.
- Eight Ball and Combo set `uniform float a[16]` and `uniform int` through
  `glUniform1f`. WebGL2 rejects both and keeps the old value, so the
  lighting silently used stale numbers.

All three were host bugs in `wasmcart/src/webgl_imports.js`, found by
comparing the browser against romdev running the same cart.

**The earlier version of this suite was worthless.** It asserted "the canvas
has more than one colour", which passes any game that draws anything at all
-- including all three above. The lesson is in `control.mjs`: a test that
cannot fail is worse than no test, so the controls deliberately break the
render and assert the harness catches it.

**It runs on the real GPU and refuses to run on anything else.** Headless
Chromium falls back to SwiftShader, a CPU rasteriser, and these are GL
carts. `with-display.mjs` finds the display (including the randomly-named
Xwayland auth cookie that `$XAUTHORITY` often does not point at) and the
run aborts if the renderer still reports as software.

**Pointer input needed wiring that was missing.** Carts poll
`wc.pointer(slot)` for slots 0..9 -- 0 is the mouse, 1..9 are fingers -- so
the page has to forward pointer events or every tap is swallowed. Jewels'
own help text says "Tap a jewel", and it could not be tapped at all. The
test asserts the events arrive AND that a centre tap lands at the centre of
the cart, since the canvas is letterboxed and CSS pixels are not cart
pixels.
