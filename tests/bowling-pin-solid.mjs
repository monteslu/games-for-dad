#!/usr/bin/env node
// bowling's pins read as solid lacquered maple: nothing shows through a pin or is mirrored in it but the alley, and
// its own head does not throw a dark ghost over its neck. Through romdev, on the shipping cart, on GL and WebGPU.
//
// BOWLING_GROUND_CAM=3 puts the camera level with the head pin, in front of it, close; the eight pins behind it stand in
// the same picture. The check renders that close-up twice as it is (the two differ only by the renderer's noise: the
// floor) and twice changed, and compares the head pin's silhouette (found in the picture where it stands alone, shrunk
// by a few pixels from its outline) with the first picture:
//   solo        every pin but the head pin hidden (BOWLING_PIN_SOLO=1: our other nine and the racks beside ours): a
//               pin behind can neither show through it nor be mirrored in it;
//   uncaptured  no reflection probe captures a pin (BOWLING_PIN_UNCAPTURED=1): the pin mirrors the alley only, never
//               itself or another pin out of a capture.
// Each must match the first within the floor: the mean difference at most the floor's plus 0.5 of 255, and at most 0.5 %
// of the pin's pixels more than 6 apart beyond the floor's own share.
// Then the neck: lit from the pin light in front of the rack, the narrow neck above the stripes (0.73 to 0.85 of the
// pin's height) and the white band between the two stripes must be at least 0.8 as bright as the belly (0.25 to 0.40),
// down the pin's axis. A pin lit from straight over the deck has its own head's shadow on its neck: a grey ghost.
// Control: BOWLING_PIN_LOOK_OLD=1, the pins as the port drew them before (the pin light straight over the deck, the pins
// in the capture of a lane probe whose box reached over the rack: the head pin mirrored itself, a dark streak down its
// neck, and its head's shadow lay over the neck and the upper stripe); it must fail.
//
//   node tests/bowling-pin-solid.mjs [--gpu gl|webgpu|gl,webgpu] [--keep <dir>]
import { mkdirSync } from 'node:fs';
import { join } from 'node:path';
import { openCart, gpusArg, ROOT } from './lib/romdev.mjs';
import { readPng } from './lib/read-png.mjs';
import { readFileSync } from 'node:fs';

// the stripes' heights, from the game's own header
const TEX_H = readFileSync(join(ROOT, 'games/bowling/src/tex.h'), 'utf8');
const stripe = (n) => { const m = new RegExp(`#define BW_PIN_STRIPE_${n} ([0-9.]+)f`).exec(TEX_H); if (!m) throw new Error(`tex.h has no BW_PIN_STRIPE_${n}`); return +m[1]; };
const BW_PIN_STRIPE = { A1: stripe('A1'), B0: stripe('B0') };

const ki = process.argv.indexOf('--keep');
const OUT = ki > 0 ? process.argv[ki + 1] : join(ROOT, 'out', 'pin-solid');
mkdirSync(OUT, { recursive: true });
const INSET = 4, MEAN_MARGIN = 0.5, BIG = 6, BIG_SHARE = 0.005, NECK_MIN = 0.8;
let failures = 0;
const fail = (m) => { console.log(`FAIL: ${m}`); failures++; };
const ok = (m) => console.log(`ok: ${m}`);

async function render(gpu, env, tag) {
  const h = await openCart('bowling', { gpu, seed: 5, tag: `solid-${tag}`, load: { firstCommand: `env BOWLING_GROUND_CAM=3 ${env}`.trim() } });
  try {
    await h.step(260);
    const file = join(OUT, `${gpu}-${tag}.png`);
    await h.shot(file);
    const st = await h.state();
    if (!st['game.playing']) throw new Error(`${gpu} ${tag}: no game started`);
    const b = st['ground.bases'];
    return { file, img: readPng(file), cx: Math.round(b[0]), yb: b[1], yt: b[4] };
  } finally { await h.close(); }
}

// pin pixels: near-neutral lacquer, lit or shaded (the maple deck is far from neutral, the curtain behind is dark), or
// a red stripe
function isPin(img, x, y) {
  const i = (y * img.w + x) * 3, r = img.px[i], g = img.px[i + 1], b = img.px[i + 2];
  const lacquer = Math.min(r, g, b) > 85 && Math.max(r, g, b) - Math.min(r, g, b) < 40;
  const red = r > 120 && r > 1.4 * g && r > 1.4 * b;
  return lacquer || red;
}

// the head pin's silhouette: on each row between its crown and its foot, the run of pin pixels through its axis, less
// INSET pixels at either end and at the crown and the foot
function silhouette(r) {
  const mask = [];
  for (let y = Math.ceil(r.yt) + INSET; y <= Math.floor(r.yb) - INSET; y++) {
    if (!isPin(r.img, r.cx, y)) continue;
    let l = r.cx, rr = r.cx;
    while (l > 0 && isPin(r.img, l - 1, y)) l--;
    while (rr < r.img.w - 1 && isPin(r.img, rr + 1, y)) rr++;
    for (let x = l + INSET; x <= rr - INSET; x++) mask.push([x, y]);
  }
  return mask;
}

function diff(a, b, mask) {
  const w = a.img.w;
  let sum = 0, big = 0, max = 0;
  for (const [x, y] of mask) {
    const i = (y * w + x) * 3;
    const d = Math.max(Math.abs(a.img.px[i] - b.img.px[i]), Math.abs(a.img.px[i + 1] - b.img.px[i + 1]), Math.abs(a.img.px[i + 2] - b.img.px[i + 2]));
    sum += d, max = Math.max(max, d);
    if (d > BIG) big++;
  }
  return { mean: sum / mask.length, big: big / mask.length, max };
}

// the mean brightness down the axis (5 px either side) between two heights, as fractions of the pin's height
function band(r, f0, f1) {
  const { w, px } = r.img;
  let s = 0, n = 0;
  for (let y = Math.round(r.yb - f1 * (r.yb - r.yt)); y <= Math.round(r.yb - f0 * (r.yb - r.yt)); y++)
    for (let x = r.cx - 5; x <= r.cx + 5; x++) {
      const i = (y * w + x) * 3;
      s += 0.2126 * px[i] + 0.7152 * px[i + 1] + 0.0722 * px[i + 2], n++;
    }
  return s / n;
}

async function measure(gpu, env, tag) {
  const full = await render(gpu, env, `${tag}-full`);
  const again = await render(gpu, env, `${tag}-full2`);
  const solo = await render(gpu, `${env} BOWLING_PIN_SOLO=1`, `${tag}-solo`);
  const unc = await render(gpu, `${env} BOWLING_PIN_UNCAPTURED=1`, `${tag}-uncaptured`);
  for (const o of [again, solo, unc]) if (o.cx !== full.cx || Math.abs(o.yb - full.yb) > 0.5) throw new Error(`${gpu} ${tag}: the head pin moved between the runs`);
  const mask = silhouette(solo);
  if (mask.length < 20000) throw new Error(`${gpu} ${tag}: the head pin's silhouette is ${mask.length} px (the close camera did not frame it)`);
  const belly = band(full, 0.25, 0.40);
  return {
    n: mask.length, files: [full.file, solo.file, unc.file], floor: diff(full, again, mask), solo: diff(full, solo, mask), unc: diff(full, unc, mask),
    neck: band(full, 0.73, 0.85) / belly, gap: band(full, BW_PIN_STRIPE.A1 + 0.004, BW_PIN_STRIPE.B0 - 0.004) / belly,
  };
}

function judge(m) {
  const bad = [];
  for (const k of ['solo', 'unc']) {
    const d = m[k], what = k === 'solo' ? 'the other pins hidden' : 'no probe capturing a pin';
    if (d.mean > m.floor.mean + MEAN_MARGIN) bad.push(`with ${what} the pin changes by mean ${d.mean.toFixed(2)} (the floor ${m.floor.mean.toFixed(2)} + ${MEAN_MARGIN})`);
    if (d.big > m.floor.big + BIG_SHARE) bad.push(`with ${what} ${(d.big * 100).toFixed(2)} % of the pin changes by more than ${BIG} (the floor ${(m.floor.big * 100).toFixed(2)} %)`);
  }
  if (m.neck < NECK_MIN) bad.push(`the neck is ${m.neck.toFixed(2)} as bright as the belly (at least ${NECK_MIN})`);
  if (m.gap < NECK_MIN) bad.push(`the white between the stripes is ${m.gap.toFixed(2)} as bright as the belly (at least ${NECK_MIN})`);
  return bad;
}
const d3 = (d) => `mean ${d.mean.toFixed(2)}, ${(d.big * 100).toFixed(2)} % over ${BIG}, max ${d.max}`;
const show = (m) => `${m.n} px of the head pin; floor ${d3(m.floor)}; others hidden ${d3(m.solo)}; uncaptured ${d3(m.unc)}; neck/belly ${m.neck.toFixed(2)}, stripe gap/belly ${m.gap.toFixed(2)}`;

for (const gpu of gpusArg()) {
  const m = await measure(gpu, '', 'pin');
  const bad = judge(m);
  if (bad.length) fail(`${gpu}: ${bad.join('; ')} (${show(m)}) ${m.files.join(' ')}`); else ok(`${gpu}: ${show(m)}`);
  const c = await measure(gpu, 'BOWLING_PIN_LOOK_OLD=1', 'control');
  const cb = judge(c);
  if (cb.length) ok(`${gpu} control (the pins as they were drawn before) fails as it must: ${cb.join('; ')} (${show(c)})`);
  else fail(`${gpu} control passed: the check cannot see a ghosted pin (${show(c)})`);
}
if (failures) { console.log(`${failures} failure(s)`); process.exit(1); }
