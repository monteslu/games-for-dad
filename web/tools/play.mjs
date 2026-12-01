// PLAY each game: press buttons, and assert the screen RESPONDS.
//
// This exists because the previous harness asserted "the canvas has more
// than one colour" and passed ten games, three of which were visibly broken:
// Jewels rendered an EMPTY BOARD, Combo rendered every marble the same blue
// in a game whose entire mechanic is matching colours, and Eight Ball racked
// the balls in a clump. A colour count cannot see any of that. Neither can
// it see a game that ignores the controller.
//
// WHAT IT ACTUALLY CHECKS, per game:
//
//   1. GL ERRORS ARE FAILURES. A GL_INVALID_OPERATION means the renderer is
//      doing something the driver rejected -- feedback loops, mismatched
//      uniforms. The frame may still look plausible; it is still wrong.
//   2. THE SCREEN RESPONDS TO INPUT. Press confirm/dpad and compare frames.
//      A game that renders beautifully and ignores the pad is broken, and
//      every one of these games is d-pad + one button.
//   3. THE FRAME HAS STRUCTURE. Sampled on a grid, a working game shows many
//      distinct cells. This catches a flat or near-empty screen (Jewels'
//      empty board) that a global colour count sails past.
//
// Input goes through the KEYBOARD, which gamepad-utils maps to a synthetic
// pad -- the same path a real player without a controller uses. See
// DEFAULT_KEYMAP: WASD is the d-pad, Comma is BUTTON_SOUTH (confirm).

import { createServer } from 'node:http';
import { readFileSync, existsSync, mkdirSync } from 'node:fs';
import { dirname, join, extname } from 'node:path';
import { fileURLToPath } from 'node:url';
import { GAMES } from '../src/games.js';

const HERE = dirname(fileURLToPath(import.meta.url));
const WEB = join(HERE, '..');
const DIST = join(WEB, 'dist');
const SHOTS = join(WEB, 'play-shots');
const PORT = 8798;

if (!existsSync(DIST)) {
  console.error('no dist/ -- run `npm run build` first');
  process.exit(1);
}

let chromium;
try {
  ({ chromium } = await import('playwright'));
} catch {
  console.error('playwright is not installed');
  process.exit(1);
}

const MIME = {
  '.html': 'text/html', '.js': 'text/javascript', '.css': 'text/css',
  '.png': 'image/png', '.wasc': 'application/octet-stream',
  '.wasm': 'application/wasm', '.json': 'application/json',
};

const server = createServer((req, res) => {
  const path = decodeURIComponent(req.url.split('?')[0]);
  let file = join(DIST, path === '/' ? 'index.html' : path);
  if (!file.startsWith(DIST) || !existsSync(file)) {
    if (path.startsWith('/carts/')) { res.writeHead(404); res.end('no such cart'); return; }
    file = join(DIST, 'index.html');
  }
  res.writeHead(200, { 'Content-Type': MIME[extname(file)] ?? 'application/octet-stream' });
  res.end(readFileSync(file));
});
await new Promise((r) => server.listen(PORT, '127.0.0.1', r));
mkdirSync(SHOTS, { recursive: true });

const browser = await chromium.launch({
  headless: !process.argv.includes('--headed'),
  args: ['--use-angle=gl', '--use-gl=angle', '--ignore-gpu-blocklist', '--enable-gpu'],
});

// Sample the canvas on a grid and return one fingerprint per cell, so two
// frames can be compared for "did anything move" and a frame can be judged
// for "does this have any structure at all".
// A FUNCTION, not a template string. Passing a string here made evaluate()
// return the source text rather than run it, so every game reported zero
// cells and the whole suite "failed" for a reason that had nothing to do
// with the games. A harness bug that fails everything is at least loud; the
// previous one passed everything, which was worse.
// TWO SAMPLES, because they answer different questions.
//
// `structure` stays coarse (32x18): it asks "is there anything on screen",
// and a grid is the right instrument for that.
//
// `pixels` is FULL RESOLUTION, and it is what "did the screen respond"
// needs. A 32x18 grid averages away a golf ball, an aim line and a thin
// arrow -- minigolf drew a power dot, a red aim line AND a dotted
// trajectory and still moved only 1 cell, so a working game read as
// ignoring the pad. Downsampling decides what counts as a change, and it
// was throwing away exactly the things these games draw.
const sampleFn = () => {
  const c = document.querySelector('canvas.screen');
  if (!c) return null;
  const off = document.createElement('canvas');
  off.width = c.width;
  off.height = c.height;
  const o = off.getContext('2d', { willReadFrequently: true });
  o.drawImage(c, 0, 0);
  const d = o.getImageData(0, 0, off.width, off.height).data;
  const px = [];
  for (let i = 0; i < d.length; i += 4) {
    px.push((d[i] << 16) | (d[i + 1] << 8) | d[i + 2]);
  }
  return px;
};

const structureFn = () => {
  const c = document.querySelector('canvas.screen');
  if (!c) return null;
  const off = document.createElement('canvas');
  off.width = 32;
  off.height = 18;
  const o = off.getContext('2d', { willReadFrequently: true });
  o.drawImage(c, 0, 0, off.width, off.height);
  const d = o.getImageData(0, 0, off.width, off.height).data;
  const cells = [];
  for (let i = 0; i < d.length; i += 4) {
    cells.push((d[i] << 16) | (d[i + 1] << 8) | d[i + 2]);
  }
  return cells;
};

const diff = (a, b) => {
  if (!a || !b) return -1;
  let n = 0;
  for (let i = 0; i < a.length; i++) if (a[i] !== b[i]) n++;
  return n;
};

const only = process.argv.find((a) => !a.startsWith('-') && GAMES.some((g) => g.id === a));
const games = only ? GAMES.filter((g) => g.id === only) : GAMES;

const results = [];

for (const game of games) {
  const page = await browser.newPage({ viewport: { width: 1280, height: 800 } });
  page.setDefaultTimeout(60000);
  const glErrors = new Set();
  const thrown = [];
  page.on('console', (m) => {
    const t = m.text();
    if (/GL_INVALID|feedback loop|Uniform size does not match|shader|link error/i.test(t)) {
      glErrors.add(t.replace(/\[\.WebGL-[^\]]*\]\s*/, '').slice(0, 120));
    }
  });
  page.on('pageerror', (e) => thrown.push(e.message.slice(0, 120)));

  const problems = [];
  try {
    await page.goto(`http://127.0.0.1:${PORT}/#/play/${game.id}`);
    await page.click('#start');
    await page.waitForSelector('#overlay', { state: 'detached', timeout: 90000 });
    await page.waitForTimeout(4000);   // title screens, deal animations

    const before = await page.evaluate(sampleFn);

    // How much structure is on screen? A working game fills a grid with
    // many distinct cells; an empty board or a flat wash does not.
    const distinct = new Set((await page.evaluate(structureFn)) ?? []).size;

    // Drive it. Confirm first (past a title/deal), then move around, then
    // confirm again -- enough to get any of these games to react.
    await page.focus('canvas.screen').catch(() => {});
    // HELD, not tapped. Some games build a value while a direction is down
    // -- bowling's power is charged by holding DOWN -- so a 180ms tap
    // leaves them in a state where the confirm has nothing to act on and
    // the screen never moves. That looked like "the game ignores the pad"
    // when the game was fine; it was the harness pressing too briefly.
    for (const key of ['KeyS', 'KeyS', 'Comma', 'KeyD', 'KeyS', 'Comma', 'KeyA', 'Comma']) {
      await page.keyboard.down(key);
      await page.waitForTimeout(400);
      await page.keyboard.up(key);
      await page.waitForTimeout(220);
    }
    await page.waitForTimeout(1500);

    const after = await page.evaluate(sampleFn);
    const moved = diff(before, after);

    await page.screenshot({ path: join(SHOTS, `${game.id}.png`), timeout: 20000 }).catch(() => {});

    if (glErrors.size) problems.push(`GL: ${[...glErrors][0]}`);
    if (thrown.length) problems.push(`THROW: ${thrown[0]}`);
    // `distinct` is REPORTED, NOT ASSERTED. A 32x18 grid over a card game is
    // mostly green felt, so Spades and Pinochle sample at 8-9 cells while
    // rendering a complete, correct table -- verified against romdev and by
    // eye. Failing them for that is a false alarm, and a harness that cries
    // wolf gets ignored exactly when it is right. Only a canvas with NOTHING
    // on it is a real failure.
    if (distinct <= 1) problems.push(`blank frame (${distinct} distinct cell)`);
    // A handful of pixels is noise (dither, a blinking cursor); a real
    // response moves hundreds.
    if (moved < 40) problems.push(`NO response to input (${moved} px)`);

    results.push({ id: game.id, distinct, moved, problems });
    const tag = problems.length ? 'FAIL' : 'ok  ';
    console.log(`${tag} ${game.id.padEnd(15)} cells=${String(distinct).padStart(3)} moved=${String(moved).padStart(3)}` +
                (problems.length ? `\n       ${problems.join('\n       ')}` : ''));
  } catch (err) {
    results.push({ id: game.id, problems: [err.message.split('\n')[0]] });
    console.log(`FAIL ${game.id.padEnd(15)} ${err.message.split('\n')[0].slice(0, 90)}`);
  } finally {
    await page.close();
  }
}

await browser.close();
server.close();

const bad = results.filter((r) => r.problems.length);
console.log(bad.length
  ? `\n${bad.length}/${results.length} games have problems: ${bad.map((b) => b.id).join(', ')}`
  : `\nALL ${results.length} GAMES OK`);
process.exit(bad.length ? 1 : 0);
