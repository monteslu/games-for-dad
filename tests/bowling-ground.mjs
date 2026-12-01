#!/usr/bin/env node
// bowling's grounding gate: nothing floats, and every shadow starts at its prop's base. Through romdev, on the shipping
// cart (build/cart-wgpu/carts/bowling.wasc), on GL and WebGPU.
//
//   gaps     the game reports every placed prop's gap to what it stands on (debug fields ground.n, ground.worst_x1000:
//            the ten pins on the deck, the ball at the foul line, the neighbours' racks, each ball return's base on
//            the approach, its rails on the base, the house balls on the rails). The worst must be under half a px
//            (5.6 mm in render units). Control: BOWLING_GROUND_RAISE=1 draws our props 5 cm up; it must fail.
//   contact  two low cameras at native scale (BOWLING_GROUND_CAM=1 behind the rack along the deck, 2 low on the lane
//            looking back at the ball and the ball return). For each base the game names on screen (ground.bases), the
//            ground right at the base toward the camera is measured in the picture and in the same picture with the
//            props left out (BOWLING_GROUND_HIDE=1). With the props it must be darker (their shadow and occlusion
//            reach the base: under 80% of the open ground's light), and no pixel there may be lit (none at half the
//            open ground or brighter). Control: the lamps' shadows with the normal bias the game shipped with at first
//            (BOWLING_SHADOW_BIAS=-0.0002 with a 0.004 normal bias, which left a lit hole under the ball): it must fail.
//
//   node tests/bowling-ground.mjs [--gpu gl|webgpu|gl,webgpu] [--keep <dir>]   (keeps the crops there)
import { mkdirSync } from 'node:fs';
import { join } from 'node:path';
import { openCart, gpusArg, ROOT } from './lib/romdev.mjs';
import { readPng } from './lib/read-png.mjs';

const ki = process.argv.indexOf('--keep');
const OUT = ki > 0 ? process.argv[ki + 1] : join(ROOT, 'out', 'ground');
mkdirSync(OUT, { recursive: true });
let failures = 0;
const fail = (m) => { console.log(`FAIL: ${m}`); failures++; };
const ok = (m) => console.log(`ok: ${m}`);

async function run(gpu, cam, env, tag) {
  const h = await openCart('bowling', { gpu, seed: 5, tag: `ground-${tag}`, load: { firstCommand: `env BOWLING_GROUND_CAM=${cam} ${env}`.trim() } });
  try {
    await h.step(260); // the title, straight into a game; the rack and the ball settle
    const file = join(OUT, `${gpu}-cam${cam}-${tag}.png`);
    await h.shot(file);
    const st = await h.state();
    if (!st['game.playing']) throw new Error(`${gpu} cam ${cam} ${tag}: no game started`);
    return { file, st };
  } finally { await h.close(); }
}

const lum = (px, w, x, y) => { const i = (y * w + x) * 3; return 0.2126 * px[i] + 0.7152 * px[i + 1] + 0.0722 * px[i + 2]; };

// the strip of ground at each base, toward the camera: the base's nearest point on screen, half its width either side,
// from 1 px below it down 0.3 of its radius (3 px at least)
function contact(withRun, hiddenRun, label) {
  const a = readPng(withRun.file), b = readPng(hiddenRun.file);
  const bases = withRun.st['ground.bases'];
  const problems = [], lines = [];
  let measured = 0;
  for (let i = 0; i + 2 < bases.length; i += 3) {
    const [sx, sy, rs] = bases.slice(i, i + 3);
    if (!rs) continue;
    const r = Math.abs(rs), flat = rs < 0; // a flat base hides the ground under it: only the darkening beside it counts
    // a base behind a nearer prop (lower on screen) whose body covers it is not measured: what shows there is that prop
    let hidden = false;
    for (let j = 0; j + 2 < bases.length; j += 3) if (j !== i && bases[j + 2] && bases[j + 1] > sy + 4 && Math.abs(bases[j] - sx) < Math.abs(bases[j + 2]) * 2.6) hidden = true;
    if (hidden) { lines.push(`base ${i / 3}: behind a nearer prop, not measured`); continue; }
    measured++;
    const x0 = Math.round(sx - r * 0.3), x1 = Math.round(sx + r * 0.3), y0 = Math.round(sy + 1), y1 = Math.round(sy + 1 + Math.max(3, r * 0.3));
    let sa = 0, sb = 0, n = 0, lit = 0;
    const open = [];
    for (let y = y0; y <= y1; y++) for (let x = x0; x <= x1; x++) open.push(lum(b.px, b.w, x, y));
    const openMean = open.reduce((s, v) => s + v, 0) / open.length;
    for (let y = y0; y <= y1; y++)
      for (let x = x0; x <= x1; x++) {
        const la = lum(a.px, a.w, x, y), lb = lum(b.px, b.w, x, y);
        sa += la, sb += lb, n++;
        if (la >= 0.5 * openMean) lit++;
      }
    const ratio = sa / Math.max(1, sb);
    lines.push(`base ${i / 3}${flat ? " (flat)" : ""}: ${(ratio * 100).toFixed(0)}% of open ground, ${lit} lit px of ${n}`);
    if (ratio >= 0.8) problems.push(`${label} base ${i / 3} at (${sx.toFixed(0)}, ${sy.toFixed(0)}): the ground at it is ${(ratio * 100).toFixed(0)}% of the open ground's light`);
    if (lit > 0 && !flat) problems.push(`${label} base ${i / 3} at (${sx.toFixed(0)}, ${sy.toFixed(0)}): ${lit} lit px of ${n} at the base`);
  }
  if (measured < 2) problems.push(`${label}: only ${measured} base(s) in view to measure`);
  return { problems, lines, measured };
}

for (const gpu of gpusArg()) {
  // the gaps, and their control
  const base = await run(gpu, 1, '', 'props');
  const worst = Math.abs(base.st['ground.worst_x1000']) / 1000;
  if (!(base.st['ground.n'] >= 70)) fail(`${gpu}: only ${base.st['ground.n']} props reported`);
  if (worst < 0.5) ok(`${gpu} gaps: ${base.st['ground.n']} props, the worst ${worst.toFixed(3)} px from what it stands on`);
  else fail(`${gpu} gaps: a prop ${worst.toFixed(3)} px off what it stands on`);
  const raised = await run(gpu, 1, 'BOWLING_GROUND_RAISE=1', 'raised');
  const rw = Math.abs(raised.st['ground.worst_x1000']) / 1000;
  if (rw >= 0.5) ok(`${gpu} gaps control fails as it must (props raised 5 cm: ${rw.toFixed(2)} px off)`);
  else fail(`${gpu} gaps control passed (raised props ${rw.toFixed(3)} px off): the check cannot fail`);
  // the shadows at the bases, on both cameras, and their control
  for (const cam of [1, 2]) {
    const withRun = cam === 1 ? base : await run(gpu, cam, '', 'props');
    const hidden = await run(gpu, cam, 'BOWLING_GROUND_HIDE=1', 'hidden');
    const c = contact(withRun, hidden, `${gpu} cam ${cam}`);
    console.log(`   ${gpu} cam ${cam}: ${c.lines.join('; ')}`);
    if (c.problems.length) fail(c.problems.join('; '));
    else ok(`${gpu} cam ${cam} contact: ${c.lines.join('; ')} (${withRun.file})`);
    const biased = await run(gpu, cam, 'BOWLING_SHADOW_BIAS=-0.0002 BOWLING_SHADOW_NORMAL_BIAS=0.004', 'biased');
    const cc = contact(biased, hidden, `${gpu} cam ${cam} control`);
    if (cam === 2) {
      if (cc.problems.length) ok(`${gpu} cam 2 contact control fails as it must (${cc.problems[0]})`);
      else fail(`${gpu} cam 2 contact control passed: the check cannot fail`);
    } else console.log(`   ${gpu} cam 1 with the large bias: ${cc.problems.length ? cc.problems.length + ' base(s) caught' : 'no base caught'}`);
  }
}
if (failures) { console.log(`${failures} failure(s)`); process.exit(1); }
