// Build every game's cart from source, then stage it into the site.
//
// THIS IS THE ONE COMMAND NETLIFY RUNS. `stage-carts.mjs` only COPIES carts
// that already exist, which is fine on a dev box where you have been running
// ./build.sh by hand -- and useless on a clean runner, where six of the ten
// games have never been packed and the site would deploy with four.
//
// Six games have a build.sh (they are built from source and their .wasc is
// gitignored). Four card games have no build.sh and ship a committed cart;
// those are copied as-is. Same split the release workflow uses.
//
// WHAT IT NEEDS:
//   WASMCART_LUA   a wasmcart-lua checkout, for the prebuilt engine.wasm.
//                  Nothing compiles -- packing a cart is zipping the engine
//                  together with the game's Lua, about 0.13s each.
//   WASMCART_PACK  the packer, resolved from the npm `wasmcart` package.
//
// Both are exported here rather than left to build.sh's own fallbacks,
// because those resolve node_modules upward from the GAME's directory and
// find nothing on a clean runner.

import { spawnSync } from 'node:child_process';
import { existsSync } from 'node:fs';
import { dirname, join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { createRequire } from 'node:module';
import { GAMES } from '../src/games.js';

const require = createRequire(import.meta.url);
const HERE = dirname(fileURLToPath(import.meta.url));
const WEB = join(HERE, '..');
const REPO = join(WEB, '..');

// The engine checkout. Netlify sets WASMCART_LUA; a dev box falls back to a
// sibling clone, which is where it lives locally.
//
// RESOLVED TO AN ABSOLUTE PATH before anything else uses it. Each build.sh
// runs with cwd set to its own game directory, so a relative WASMCART_LUA
// (which is the natural thing to write in netlify.toml) would resolve
// differently for every game and find the engine for none of them.
const WASMCART_LUA = resolve(process.env.WASMCART_LUA || join(REPO, '..', 'wasmcart-lua'));
if (!existsSync(join(WASMCART_LUA, 'build', 'engine.wasm'))) {
  console.error(
    `no engine at ${WASMCART_LUA}/build/engine.wasm\n` +
    `set WASMCART_LUA to a wasmcart-lua checkout (it carries the prebuilt engine).`
  );
  process.exit(1);
}

// The packer, from the npm package this site already depends on.
//
// wasmcart's `exports` map lists only "." and "./web", and an exports map
// makes EVERY unlisted subpath unresolvable -- including ./package.json --
// so require.resolve cannot reach bin/ even though the file is right there
// on disk. Resolve the main entry (which IS exported) and walk up from it.
let WASMCART_PACK = process.env.WASMCART_PACK;
if (!WASMCART_PACK) {
  const candidates = [];
  try {
    // .../node_modules/wasmcart/index.js -> .../node_modules/wasmcart
    candidates.push(join(dirname(require.resolve('wasmcart')), 'bin', 'wasmcart-pack.js'));
  } catch {
    // not installed; fall through to the plain node_modules path
  }
  candidates.push(join(WEB, 'node_modules', 'wasmcart', 'bin', 'wasmcart-pack.js'));

  WASMCART_PACK = candidates.find((p) => existsSync(p)) || '';
  if (!WASMCART_PACK) {
    console.error('cannot find the wasmcart packer -- run `npm install` first');
    process.exit(1);
  }
}

const env = { ...process.env, WASMCART_LUA, WASMCART_PACK };
let built = 0;
let skipped = 0;
let failed = 0;

for (const game of GAMES) {
  const dir = join(REPO, game.id);
  const script = join(dir, 'build.sh');

  if (!existsSync(script)) {
    // No build.sh: the cart is committed. Nothing to do here; stage-carts
    // picks it up from the game directory.
    skipped++;
    continue;
  }

  const res = spawnSync('bash', [script], { cwd: dir, env, stdio: 'inherit' });
  if (res.status !== 0) {
    console.error(`FAILED to build ${game.id}`);
    failed++;
  } else {
    built++;
  }
}

console.log(`\nbuilt ${built}, ${skipped} pre-packed, ${failed} failed`);
if (failed) process.exit(1);
