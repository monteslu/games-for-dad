#!/usr/bin/env node
// bowling's hook against the original's: the port's cart (build/cart-wgpu/carts/bowling.wasc, BOWLING_TRACE set) is
// thrown the same shots on the pad, in romdev, as the original Lua cart was (tests/bowling-hook-reference.json,
// recorded by games/bowling/tools/capture-hook-reference.mjs): straight, mid and full curves both ways, at three
// powers, and two aimed shots. For each shot:
//
//   throw     the aim, power and curve the pad script chose are the original's (the same controls, the same meter)
//   path      at every station down the lane (each 100 px, foul line to the rack) the ball is within TOL_X px across
//             the lane of where the original's was (8 px is an inch on this lane: a board is 8.5 px), and got there
//             within TOL_N physics steps
//   gutter    a ball that left the boards in the original leaves them on the same side, within TOL_GZ px down the lane
//   outcome   the first ball's pins down are within TOL_PINS of the original's
//             (pin action is chaotic; the hook check is the path)
//
// Control: BOWLING_HOOK=force020, the hook the port first shipped with (a sideways push alone at 0.20 of the ball's
// weight, no side roll), on the curved shots. It must fail the path rule.
//
//   node tests/bowling-hook.mjs [--gpu gl|webgpu|gl,webgpu] [--shots name,name]
import { readFileSync } from 'node:fs';
import { join } from 'node:path';
import { openCart, call, gpusArg, ROOT } from './lib/romdev.mjs';
import { shotSteps, readTrace, stations } from './lib/bowling-shots.mjs';

export const TOL_X = 4, TOL_N = 2, TOL_GZ = 100, TOL_PINS = 3;
const ref = JSON.parse(readFileSync(join(ROOT, 'tests/bowling-hook-reference.json'), 'utf8')).shots;
const si = process.argv.indexOf('--shots');
const only = si > 0 ? new Set(process.argv[si + 1].split(',')) : null;
let failures = 0;
const fail = (m) => { console.log(`FAIL: ${m}`); failures++; };
const ok = (m) => console.log(`ok: ${m}`);

async function throwShot(gpu, s, env) {
  const h = await openCart('bowling', { gpu, seed: 1, tag: `hook-${s.name}`, load: { firstCommand: `env BOWLING_TRACE=1 ${env}`.trim() } });
  try {
    await h.step(300); // the title, straight into a game (BOWLING_TRACE starts it), the rack settles
    const st = await h.state();
    if (!st['game.playing'] || st['game.state'] !== 1) throw new Error(`${gpu} ${s.name}: no game waiting for a ball`);
    await h.events();
    await call('input', { op: 'sequence', steps: shotSteps(s) }, h.session, { timeoutMs: 900000 });
    return readTrace((await h.events()).log || []);
  } finally { await h.close(); }
}

// one shot's differences from the original's
function compare(r, tr) {
  const bad = [];
  if (!tr.bt) return { bad: ['never thrown'], worstX: Infinity, worstN: Infinity };
  if (Math.abs(tr.bt.aim - r.bt.aim) > 1e-3 || Math.abs(tr.bt.power - r.bt.power) > 2e-3 || Math.abs(tr.bt.spin - r.bt.spin) > 2e-3)
    bad.push(`throw aim ${tr.bt.aim.toFixed(4)} power ${tr.bt.power.toFixed(3)} spin ${tr.bt.spin.toFixed(3)}, original ${r.bt.aim.toFixed(4)} ${r.bt.power.toFixed(3)} ${r.bt.spin.toFixed(3)}`);
  const st = stations(tr.path);
  let worstX = 0, worstN = 0, at = null;
  for (const a of r.stations) {
    const b = st.at.find((p) => p.z === a.z);
    if (!b) { if (st.gutterZ === null) bad.push(`never reached z ${a.z} (the original did)`); continue; }
    const dx = Math.abs(b.x - a.x), dn = Math.abs(b.n - a.n);
    if (dx > worstX) worstX = dx, at = a.z;
    worstN = Math.max(worstN, dn);
  }
  if (worstX > TOL_X) bad.push(`path ${worstX.toFixed(1)} px off the original's at z ${at}`);
  if (worstN > TOL_N) bad.push(`${worstN.toFixed(1)} steps off the original's timing`);
  if ((r.gutterZ === null) !== (st.gutterZ === null) || (r.gutterZ !== null && (r.gutterSide !== st.gutterSide || Math.abs(r.gutterZ - st.gutterZ) > TOL_GZ)))
    bad.push(`gutter at ${st.gutterZ ?? 'none'} side ${st.gutterSide}, original ${r.gutterZ ?? 'none'} side ${r.gutterSide}`);
  if (r.end && tr.end) {
    if (Math.abs(r.end.down - tr.end.down) > TOL_PINS) bad.push(`${tr.end.down} pins down, original ${r.end.down}`);
  }
  return { bad, worstX, worstN, st };
}

const shots = ref.filter((s) => !only || only.has(s.name));
for (const gpu of gpusArg()) {
  console.log(`  ${gpu}: shot                spin    x@3600 orig/port   gutter orig/port   down orig/port   worst dx  dn`);
  for (const r of shots) {
    const tr = await throwShot(gpu, r, '');
    const c = compare(r, tr);
    const x36 = (st, z) => { const p = st.find((a) => a.z === z); return p ? p.x.toFixed(1) : '-'; };
    console.log(`  ${r.name.padEnd(26)} ${r.bt.spin.toFixed(2).padStart(6)}  ${x36(r.stations, 3600).padStart(8)} ${(c.st ? x36(c.st.at, 3600) : '-').padStart(8)}   ${String(r.gutterZ ?? '-').padStart(6)} ${String(c.st?.gutterZ ?? '-').padStart(6)}   ${String(r.end?.down ?? '-').padStart(6)} ${String(tr.end?.down ?? '-').padStart(4)}   ${c.worstX.toFixed(1).padStart(6)} ${c.worstN.toFixed(1).padStart(4)}`);
    if (c.bad.length) fail(`${gpu} ${r.name}: ${c.bad.join('; ')}`);
  }
  if (!failures) ok(`${gpu}: ${shots.length} shots follow the original's paths (within ${TOL_X} px and ${TOL_N} steps), gutters and outcomes`);
}

// the control: the push-only hook, on the shots that curve
const curved = shots.filter((s) => s.bt.spin !== 0).slice(0, 4);
let caught = 0;
for (const r of curved) {
  const c = compare(r, await throwShot('gl', r, 'BOWLING_HOOK=force020'));
  if (c.bad.length) caught++;
  console.log(`  control ${r.name}: ${c.bad.length ? c.bad[0] : 'matched'}`);
}
if (curved.length && caught === curved.length) ok(`control (the push-only hook at 0.20) fails on all ${caught} curved shots as it must`);
else if (curved.length) fail(`control (the push-only hook at 0.20) matched the original on ${curved.length - caught} of ${curved.length} curved shots: the check cannot see the hook`);

if (failures) { console.log(`${failures} failure(s)`); process.exit(1); }
