#!/usr/bin/env node
// capture-reference.mjs: record where putts land in the ORIGINAL Lua cart, so the C port can be held to it.
//
//   node games/minigolf/tools/capture-reference.mjs <games-for-dad>/minigolf [--holes 1,2,3]
//
// For each hole and each shot in SHOTS it loads the original cart in romdev (127.0.0.1:7331), jumps to the hole
// through the cart's own `aux` test channel, putts with a pointer drag (press, drag back, release: the original's
// touch path, whose angle and power are exact functions of the drag vector), and samples the ball every 20 frames
// for 600 frames. The cart publishes the ball's SCREEN position through its `score` debug field (even frames;
// odd frames carry the cup, negative-encoded), projected with the hole's own camera; this script inverts that
// projection back to cart pixels on the plane of the ball's centre.
//
// Writes tests/minigolf-reference.json: per shot, the drag (dx, dy), the angle and pull the cart derives from it,
// and the sampled path in cart pixels. tests/minigolf-sim.c replays every shot through the port's physics.

import { readFileSync, writeFileSync } from 'node:fs';
import { dirname, join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { parseLua } from './lua-table.mjs';

const HERE = dirname(fileURLToPath(import.meta.url));
const REPO = resolve(HERE, '..', '..', '..');
const orig = process.argv[2];
if (!orig) { console.error('usage: capture-reference.mjs <original minigolf dir> [--holes 1,2]'); process.exit(1); }
const CART = join(orig, 'minigolf.wasc');
const levels = parseLua(readFileSync(join(orig, 'app', 'levels.lua'), 'utf8'));
const hi = process.argv.indexOf('--holes');
const HOLES = hi > 0 ? process.argv[hi + 1].split(',').map(Number) : levels.map((_, i) => i + 1);

const URL = 'http://127.0.0.1:7331';
const session = 'mg-ref-' + Math.random().toString(36).slice(2, 8);
async function tool(name, body) {
  const r = await fetch(`${URL}/tool/${name}`, {
    method: 'POST',
    headers: { 'Content-Type': 'application/json', 'x-romdev-session': session },
    body: JSON.stringify(body),
  });
  const t = await r.text();
  let j;
  try { j = JSON.parse(t); } catch { throw new Error(`${name}: not JSON: ${t.slice(0, 200)}`); }
  if (j.error) throw new Error(`${name}: ${j.error}`);
  return j;
}
async function score() {
  const d = await tool('wasm', { op: 'debugState' });
  const f = (d.fields || []).find((x) => x.name === 'score');
  if (!f) throw new Error('no score debug field');
  return f.value;
}

// ── the original's camera (main.lua love.draw + course.lua M.build) ──
const U = 120, BALL_R = 11.5, VERGE = 26, FOV = 52;
function holeFrame(lv) {
  let minx = Infinity, maxx = -Infinity, miny = Infinity, maxy = -Infinity;
  for (const e of lv.entities) {
    if (e.id === 'ball' || e.id === 'goal' || e.water || e.sand || e.impulse || e.sensor) continue;
    let b;
    if (e.kind === 'rect') b = [e.x - e.hw, e.x + e.hw, e.y - e.hh, e.y + e.hh];
    else if (e.kind === 'circle') b = [e.x - e.r, e.x + e.r, e.y - e.r, e.y + e.r];
    else if (e.kind === 'poly') {
      b = [Infinity, -Infinity, Infinity, -Infinity];
      for (let i = 0; i < e.points.length; i += 2) {
        const px = e.x + e.points[i], pz = e.y + e.points[i + 1];
        b = [Math.min(b[0], px), Math.max(b[1], px), Math.min(b[2], pz), Math.max(b[3], pz)];
      }
    }
    if (b) { minx = Math.min(minx, b[0]); maxx = Math.max(maxx, b[1]); miny = Math.min(miny, b[2]); maxy = Math.max(maxy, b[3]); }
  }
  if (minx > maxx) [minx, maxx, miny, maxy] = [210, 1710, 40, 1040];
  const W = maxx - minx + VERGE * 2, H = maxy - miny + VERGE * 2;
  const cx = minx - VERGE + W / 2, cy = miny - VERGE + H / 2;
  const tanv = Math.tan((FOV / 2) * Math.PI / 180);
  const eyeH = Math.max((W * 0.52) / (tanv * (1920 / 1080)), (H * 0.70) / tanv);
  const eye = [cx / U, eyeH / U, (cy + eyeH * 0.40) / U];
  const tgt = [cx / U, 0, cy / U];
  const sub = (a, b) => [a[0] - b[0], a[1] - b[1], a[2] - b[2]];
  const norm = (a) => { const l = Math.hypot(...a); return a.map((v) => v / l); };
  const cross = (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]];
  const f = norm(sub(tgt, eye));
  const r = norm(cross(f, [0, 1, 0]));
  const u = norm(cross(r, f));
  return { eye, f, r, u, tanY: tanv, tanX: tanv * (1920 / 1080) };
}
// screen pixels -> cart pixels on the plane y = BALL_R (the height the cart projects the ball at)
function unproject(cam, sx, sy) {
  const a = ((sx + 0.5 - 960) / 960) * cam.tanX, b = (-(sy + 0.5 - 540) / 540) * cam.tanY;
  const d = [0, 1, 2].map((k) => cam.f[k] + cam.r[k] * a + cam.u[k] * b);
  const t = (BALL_R / U - cam.eye[1]) / d[1];
  return { x: (cam.eye[0] + d[0] * t) * U, y: (cam.eye[2] + d[2] * t) * U };
}

// ── the shots: toward the cup at three powers, and two off-line shots that find the rails ──
const SHOTS = [
  { name: 'cup-full', turn: 0, power: 1.0 },
  { name: 'cup-half', turn: 0, power: 0.5 },
  { name: 'cup-soft', turn: 0, power: 0.25 },
  { name: 'left-firm', turn: -0.7, power: 0.8 },
  { name: 'right-firm', turn: 0.7, power: 0.8 },
];
const MAX_PULL = 300;
const SAMPLE = 20, FRAMES = 600, SETTLE_BEFORE = 25;

const out = [];
for (const hole of HOLES) {
  const lv = levels[hole - 1];
  const tee = lv.entities.find((e) => e.id === 'ball');
  const cup = lv.entities.find((e) => e.id === 'goal');
  const cam = holeFrame(lv);
  for (const s of SHOTS) {
    await tool('loadMedia', { platform: 'wasmcart', path: CART });
    await tool('frame', { op: 'step', frames: 5 });
    if (hole !== 1) await tool('wasm', { op: 'write', name: 'aux', value: hole });
    await tool('frame', { op: 'step', frames: SETTLE_BEFORE });
    const base = Math.atan2(cup.y - tee.y, cup.x - tee.x) + s.turn;
    // the pull goes AWAY from where the ball should travel; integer pixels, so the cart's angle and pull are
    // recomputed from the exact drag it saw
    const dx = Math.round(-Math.cos(base) * MAX_PULL * s.power), dy = Math.round(-Math.sin(base) * MAX_PULL * s.power);
    const P = { x: 960, y: 540 };
    await tool('input', { op: 'pointer', id: 0, x: P.x, y: P.y, left: true });
    await tool('frame', { op: 'step', frames: 2 });
    await tool('input', { op: 'pointer', id: 0, x: P.x + dx, y: P.y + dy, left: true });
    await tool('frame', { op: 'step', frames: 2 });
    await tool('input', { op: 'pointer', id: 0, x: P.x + dx, y: P.y + dy, active: false });
    const path = [];
    let sunkAt = -1;
    for (let fr = 0; fr <= FRAMES; fr += SAMPLE) {
      if (fr > 0) await tool('frame', { op: 'step', frames: SAMPLE - 1 });
      let v = await score();
      if (v < 0) { await tool('frame', { op: 'step', frames: 1 }); v = await score(); }
      else await tool('frame', { op: 'step', frames: 1 });
      if (v < 0) throw new Error('two odd frames in a row');
      const p = unproject(cam, Math.floor(v / 4096), v % 4096);
      path.push([+p.x.toFixed(1), +p.y.toFixed(1)]);
      if (Math.hypot(p.x - cup.x, p.y - cup.y) < 4) { sunkAt = fr; break; }
    }
    const pull = Math.min(MAX_PULL, Math.hypot(dx, dy));
    const angle = Math.atan2(-dy, -dx);
    out.push({ hole, shot: s.name, dx, dy, angle, pull, sample: SAMPLE, sunkAt, path });
    const last = path[path.length - 1];
    console.log(`hole ${hole} ${s.name}: ${sunkAt >= 0 ? `SUNK at ~${sunkAt}f` : `rest ${last[0]},${last[1]}`}`);
  }
}
const file = join(REPO, 'tests', 'minigolf-reference.json');
let all = [];
try { all = JSON.parse(readFileSync(file, 'utf8')).shots; } catch { all = []; }
all = all.filter((r) => !HOLES.includes(r.hole)).concat(out).sort((a, b) => a.hole - b.hole);
writeFileSync(file, JSON.stringify({ source: 'games-for-dad minigolf Lua cart through romdev', shots: all }, null, 0)
  .replace(/\{"hole"/g, '\n{"hole"') + '\n');
console.log(`wrote ${all.length} shots to ${file}`);
