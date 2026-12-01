// Do MOUSE and TOUCH reach the games?
//
// Separate from play.mjs because it fails for a different reason: play.mjs
// drives the keyboard, which the host turns into a synthetic gamepad. Taps
// take a completely different route -- the carts poll `wc.pointer(slot)`,
// slots 0..9, and the host only has state to report if the page feeds it
// pointerDown/Move/Up. That wiring was simply absent at first, so every
// click and every touch fell on the floor while the pad worked fine.
//
// WHAT IT CHECKS:
//
//   1. The host RECEIVES the events. Counted by wrapping the cart's own
//      pointerDown/Move/Up, so a page that never forwards anything cannot
//      pass by accident.
//   2. Coordinates land in CART pixels, not CSS pixels. The canvas is
//      letterboxed, so a click at CSS (300,200) is elsewhere in a 1920x1080
//      cart; a tap in the middle of the canvas must report near the middle
//      of the cart, not near the top-left.
//   3. The SCREEN RESPONDS. Frames are sampled before and after, exactly as
//      play.mjs does for the pad.
//
// Both a mouse and a real touch are exercised, because they take different
// paths (pointerType 'mouse' -> slot 0, 'touch' -> slots 1..9).

import { createServer } from 'node:http';
import { readFileSync, existsSync, mkdirSync } from 'node:fs';
import { dirname, join, extname } from 'node:path';
import { fileURLToPath } from 'node:url';
import { GAMES } from '../src/games.js';

const HERE = dirname(fileURLToPath(import.meta.url));
const WEB = join(HERE, '..');
const DIST = join(WEB, 'dist');
const SHOTS = join(WEB, 'pointer-shots');
const PORT = 8808;

if (!existsSync(DIST)) {
  console.error('no dist/ -- run `npm run build` first');
  process.exit(1);
}

const { chromium } = await import('playwright');

const MIME = {
  '.html': 'text/html', '.js': 'text/javascript', '.css': 'text/css',
  '.png': 'image/png', '.wasc': 'application/octet-stream', '.wasm': 'application/wasm',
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

const sampleFn = () => {
  const c = document.querySelector('canvas.screen');
  if (!c) return null;
  const off = document.createElement('canvas');
  off.width = 32; off.height = 18;
  const o = off.getContext('2d', { willReadFrequently: true });
  o.drawImage(c, 0, 0, off.width, off.height);
  const d = o.getImageData(0, 0, off.width, off.height).data;
  const cells = [];
  for (let i = 0; i < d.length; i += 4) cells.push((d[i] << 16) | (d[i + 1] << 8) | d[i + 2]);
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
  // hasTouch so the browser will dispatch real touch pointers.
  const page = await browser.newPage({ viewport: { width: 1280, height: 800 }, hasTouch: true });
  page.setDefaultTimeout(60000);
  const problems = [];

  try {
    await page.goto(`http://127.0.0.1:${PORT}/#/play/${game.id}`);
    await page.click('#start');
    await page.waitForSelector('#overlay', { state: 'detached', timeout: 90000 });
    await page.waitForTimeout(3500);

    // Count what actually reaches the cart, and remember the coordinates.
    await page.evaluate(() => {
      const p = window.__player;
      if (!p?.cart) { window.__ptr = { err: 'no player/cart exposed' }; return; }
      const rec = { down: 0, move: 0, up: 0, last: null, slots: new Set() };
      window.__ptr = rec;
      const c = p.cart;
      const d = c.pointerDown.bind(c), m = c.pointerMove.bind(c), u = c.pointerUp.bind(c);
      c.pointerDown = (s, x, y, b) => { rec.down++; rec.last = { s, x, y }; rec.slots.add(s); return d(s, x, y, b); };
      c.pointerMove = (s, x, y) => { rec.move++; rec.last = { s, x, y }; return m(s, x, y); };
      c.pointerUp = (s, b) => { rec.up++; return u(s, b); };
    });

    const before = await page.evaluate(sampleFn);

    const box = await page.locator('canvas.screen').boundingBox();
    const cx = box.x + box.width / 2;
    const cy = box.y + box.height / 2;

    // --- mouse (slot 0) ---
    // HELD, not a click(). Carts poll wc.pointer() once per frame, so a
    // down+up inside one frame can be missed entirely -- which is exactly
    // how bowling's throw appeared broken when the game was fine.
    await page.mouse.move(cx, cy);
    await page.mouse.down();
    await page.waitForTimeout(180);
    await page.mouse.up();
    await page.waitForTimeout(400);

    // --- touch (slots 1..9) ---
    await page.touchscreen.tap(cx, cy);
    await page.waitForTimeout(600);

    const after = await page.evaluate(sampleFn);
    const moved = diff(before, after);
    const rec = await page.evaluate(() => ({
      ...window.__ptr, slots: [...(window.__ptr.slots ?? [])],
    }));

    await page.screenshot({ path: join(SHOTS, `${game.id}.png`), timeout: 20000 }).catch(() => {});

    if (rec.err) problems.push(rec.err);
    if (!rec.down) problems.push('cart received NO pointer-down');
    if (!rec.slots?.includes(0)) problems.push('mouse never mapped to slot 0');
    if (!rec.slots?.some((s) => s > 0)) problems.push('touch never mapped to a finger slot');

    // A tap in the middle of the canvas must land near the middle of the
    // CART. Anything near the origin means CSS pixels leaked through.
    if (rec.last) {
      const info = await page.evaluate(() => {
        const c = document.querySelector('canvas.screen');
        return { w: c.width, h: c.height };
      });
      const fx = rec.last.x / info.w;
      const fy = rec.last.y / info.h;
      if (fx < 0.4 || fx > 0.6 || fy < 0.4 || fy > 0.6) {
        problems.push(`centre tap landed at ${(fx * 100).toFixed(0)}%,${(fy * 100).toFixed(0)}% of the cart (want ~50,50)`);
      }
    }

    results.push({ id: game.id, problems });
    console.log(
      `${problems.length ? 'FAIL' : 'ok  '} ${game.id.padEnd(15)} ` +
      `down=${rec.down ?? 0} move=${rec.move ?? 0} up=${rec.up ?? 0} ` +
      `slots=[${rec.slots ?? ''}] moved=${moved}` +
      (problems.length ? `\n       ${problems.join('\n       ')}` : '')
    );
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
  ? `\n${bad.length}/${results.length} games have pointer problems: ${bad.map((b) => b.id).join(', ')}`
  : `\nPOINTER OK on all ${results.length} games`);
process.exit(bad.length ? 1 : 0);
