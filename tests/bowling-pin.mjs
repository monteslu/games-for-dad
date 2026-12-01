#!/usr/bin/env node
// bowling's pins wear their stripes round the neck: through romdev, on the shipping cart, on GL and WebGPU.
//
// A regulation pin is 15 in tall and narrowest at its neck (about 1.8 in across, 10 in up); its two red stripes wrap
// that narrow band, between about 9.5 and 10.75 in up, with a gap between them. BOWLING_GROUND_CAM=3 puts the camera
// level with the head pin, in front of it, close; the game names the pin's foot and crown on screen (ground.bases).
// Down the pin's axis in that picture every red row must lie between 9.5 and 10.75 in up (0.633 to 0.717 of the
// height), there must be two red bands with pin white between them, and the neck must be the narrowest part of the pin
// between its belly and its head (the stripes are on the narrow part, not the shoulder).
// Control: BOWLING_PIN_STRIPES_LOW=1, the stripes as the port first drew them (round the belly): it must fail.
//
//   node tests/bowling-pin.mjs [--gpu gl|webgpu|gl,webgpu] [--keep <dir>]
import { mkdirSync } from 'node:fs';
import { join } from 'node:path';
import { openCart, gpusArg, ROOT } from './lib/romdev.mjs';
import { readPng } from './lib/read-png.mjs';

const ki = process.argv.indexOf('--keep');
const OUT = ki > 0 ? process.argv[ki + 1] : join(ROOT, 'out', 'pin');
mkdirSync(OUT, { recursive: true });
const BAND = [9.5 / 15, 10.75 / 15];
let failures = 0;
const fail = (m) => { console.log(`FAIL: ${m}`); failures++; };
const ok = (m) => console.log(`ok: ${m}`);

async function measure(gpu, env, tag) {
  const h = await openCart('bowling', { gpu, seed: 5, tag: `pin-${tag}`, load: { firstCommand: `env BOWLING_GROUND_CAM=3 ${env}`.trim() } });
  try {
    await h.step(260);
    const file = join(OUT, `${gpu}-${tag}.png`);
    await h.shot(file);
    const st = await h.state();
    if (!st['game.playing']) throw new Error(`${gpu} ${tag}: no game started`);
    const b = st['ground.bases'];
    const cx = Math.round(b[0]), yb = b[1], yt = b[4];
    if (!(yb - yt > 300)) throw new Error(`${gpu} ${tag}: the pin is ${yb - yt} px tall on screen (the close camera did not frame it)`);
    const { w, px } = readPng(file);
    const at = (x, y) => { const i = (y * w + x) * 3; return [px[i], px[i + 1], px[i + 2]]; };
    const red = ([r, g, bb]) => r > 80 && r > 1.5 * g && r > 1.5 * bb;
    const white = ([r, g, bb]) => r > 95 && g > 90 && bb > 85 && Math.abs(r - bb) < 45;
    const rows = [];
    for (let y = Math.ceil(yt); y <= Math.floor(yb); y++) {
      let n = 0;
      for (let x = cx - 2; x <= cx + 2; x++) if (red(at(x, y))) n++;
      if (n >= 3) rows.push(y);
    }
    // the pin's width at each height: the run of pin (white or red) pixels through the axis
    const width = (y) => {
      let l = cx, r = cx;
      const pin = (x) => { const c = at(x, y); return white(c) || red(c); };
      if (!pin(cx)) return 0;
      while (l > 0 && pin(l - 1)) l--;
      while (r < w - 1 && pin(r + 1)) r++;
      return r - l + 1;
    };
    const frac = (y) => (yb - y) / (yb - yt);
    const yAt = (f) => Math.round(yb - f * (yb - yt));
    const bands = [];
    for (const y of rows) { const last = bands[bands.length - 1]; if (last && y - last[1] <= 2) last[1] = y; else bands.push([y, y]); }
    const neckW = Math.min(...[0.64, 0.66, 0.68, 0.70].map((f) => width(yAt(f))));
    const bellyW = width(yAt(0.3)), shoulderW = width(yAt(0.55)), headW = width(yAt(0.9));
    return { file, rows, bands: bands.map(([a, c]) => [frac(c), frac(a)]), neckW, bellyW, shoulderW, headW };
  } finally { await h.close(); }
}

function judge(m) {
  const bad = [];
  if (!m.rows.length) bad.push('no red on the pin\'s axis');
  else {
    const lo = Math.min(...m.bands.map((b) => b[0])), hi = Math.max(...m.bands.map((b) => b[1]));
    if (lo < BAND[0] - 0.004 || hi > BAND[1] + 0.004) bad.push(`red from ${(lo * 15).toFixed(2)} to ${(hi * 15).toFixed(2)} in up (the neck band is 9.5 to 10.75)`);
    if (m.bands.length !== 2) bad.push(`${m.bands.length} red bands (two stripes with white between)`);
  }
  if (!(m.neckW < m.shoulderW && m.neckW < m.headW && m.neckW < m.bellyW)) bad.push(`the striped band is ${m.neckW} px wide against shoulder ${m.shoulderW}, head ${m.headW}, belly ${m.bellyW}: not the neck`);
  return bad;
}

const show = (m) => `stripes ${m.bands.map(([a, b]) => `${(a * 15).toFixed(2)}-${(b * 15).toFixed(2)} in`).join(' and ')}; widths belly ${m.bellyW}, shoulder ${m.shoulderW}, neck ${m.neckW}, head ${m.headW} px`;
for (const gpu of gpusArg()) {
  const m = await measure(gpu, '', 'pin');
  const bad = judge(m);
  if (bad.length) fail(`${gpu}: ${bad.join('; ')} (${show(m)}) ${m.file}`); else ok(`${gpu}: ${show(m)} (${m.file})`);
  const c = await measure(gpu, 'BOWLING_PIN_STRIPES_LOW=1', 'pin-control');
  const cb = judge(c);
  if (cb.length) ok(`${gpu} control (the stripes round the belly) fails as it must: ${cb[0]}`); else fail(`${gpu} control passed: the check cannot see where the stripes are`);
}
if (failures) { console.log(`${failures} failure(s)`); process.exit(1); }
