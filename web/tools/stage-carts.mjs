// Copy each game's .wasc into the site's public tree at its version-stamped
// path, so `vite build` emits them as ordinary static files.
//
//   ../pinochle/pinochle.wasc  ->  public/carts/pinochle/1.0.0/pinochle.wasc
//
// The carts are BUILD ARTIFACTS and gitignored, so this stages whatever is
// on disk. Run each game's ./build.sh first (CI's release workflow already
// does exactly that, in about a second for all ten).
//
// A MISSING CART IS A WARNING, NOT AN ERROR. Six of the ten are built from
// source, so a fresh clone has only four -- and a site that refuses to build
// until every cart exists would make "try the web UI" a ten-build chore. The
// gallery still lists a missing game; loading it 404s with a message. What
// is NOT acceptable is silence, so the summary says exactly what is absent.

import { mkdir, copyFile, stat, rm } from 'node:fs/promises';
import { existsSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { GAMES } from '../src/games.js';

const HERE = dirname(fileURLToPath(import.meta.url));
const WEB = join(HERE, '..');
const REPO = join(WEB, '..');
const OUT = join(WEB, 'public', 'carts');

// Start clean so a renamed or re-versioned cart cannot leave a stale copy
// behind that the site would happily keep serving.
await rm(OUT, { recursive: true, force: true });

const missing = [];
let staged = 0;
let bytes = 0;

for (const game of GAMES) {
  const src = join(REPO, game.id, `${game.id}.wasc`);
  if (!existsSync(src)) {
    missing.push(game.id);
    continue;
  }
  const destDir = join(OUT, game.id, game.version);
  await mkdir(destDir, { recursive: true });
  const dest = join(destDir, `${game.id}.wasc`);
  await copyFile(src, dest);
  bytes += (await stat(dest)).size;
  staged++;
}

const mb = (bytes / 1048576).toFixed(1);
console.log(`staged ${staged}/${GAMES.length} carts (${mb} MB)`);

if (missing.length) {
  console.warn(
    `NOT staged (run ./build.sh in each): ${missing.join(', ')}`
  );
}

// The threshold from the hosting plan: past this, the carts want their own
// origin with free egress rather than metered site bandwidth.
if (bytes > 50 * 1048576) {
  console.warn(
    `\ncarts are ${mb} MB, past the 50 MB mark -- time to move them to their\n` +
    `own host and repoint CART_BASE in src/games.js.`
  );
}
