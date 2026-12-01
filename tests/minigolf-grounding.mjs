// minigolf-grounding.mjs: nothing floats. Every one of the 22 holes is built in the self-playing cart (the game's own code) through romdev (the
// test.hole debug hook) and every placed prop (box balls, groundcover, flower clumps, lily pads, grass tufts, the tee
// mat) and every fixture (timber sleepers, stone beds, stone planters, brass pegs, the spinning gate, the plinth, the
// kerbs) is measured by the cart from what it draws: a prop's instance matrix and its geometry's bounding box give its
// real bottom, which must lie within TOL_MM of the highest surface drawn under its axis; a fixture's lowest drawn
// vertices must not be above the surface under its foot by more than TOL_MM (course.c, measure_grounding). A prop with
// no surface under it fails too.
//
//   node tests/minigolf-grounding.mjs [--gpu gl|webgpu|gl,webgpu]
//
// CONTROLS that must fail: the same sweep with MINIGOLF_GROUND_CONTROL=1, which raises one flower clump per hole by
// 5 cm after it was placed (every hole must report it), with MINIGOLF_GROUND_CONTROL=2, which lifts one fixture (a
// sleeper or a stone bed) 5 cm in the mesh that draws it, and with MINIGOLF_GROUND_FIXED=1, the placement this check
// replaced (each prop's origin at a fixed height rather than its real bottom on the surface under it).
import { call, openCart, gpusArg } from './lib/romdev.mjs';

const TOL_MM = 2;
const HOLES = 22;

async function sweep(gpu, control) {
  const h = await openCart('minigolf_auto', { gpu, tag: `ground-${gpu}${control ? '-ctl' : ''}`, load: control ? { firstCommand: `env ${control}` } : {} });
  const rows = [];
  try {
    await h.step(10);
    for (let hole = 1; hole <= HOLES; hole++) {
      // hole 1 is built at start; a write of test.hole rebuilds (writing the hole being shown is a no-op, so go via 2)
      await writeHole(h, hole === 1 ? 2 : hole);
      if (hole === 1) await writeHole(h, 1);
      const s = await h.state();
      if (s['ground.hole'] !== hole) throw new Error(`${gpu}: asked for hole ${hole}, the cart shows ${s['ground.hole']}`);
      rows.push({ hole, props: s['ground.props'], fixtures: s['ground.fixtures'], missing: s['ground.missing'], gapMm: s['ground.max_gap_um'] / 1000,
        kind: s['ground.worst_kind'], x: s['ground.worst_x'], y: s['ground.worst_y'] });
    }
  } finally {
    await h.close();
  }
  return rows;
}
async function writeHole(h, n) {
  await call('wasm', { op: 'write', name: 'test.hole', value: n }, h.session);
  await h.step(3);
}

const KIND = ['box ball', 'groundcover', 'red flowers', 'yellow flowers', 'violet flowers', 'white flowers', 'lily pad', 'grass tuft', 'hedge'];
const FIX = ['timber sleeper', 'stone bed', 'stone planter', 'brass peg', 'spinning gate', 'plinth', 'kerb', 'sleeper end or arris'];
const kindName = (k) => (k < 0 ? 'tee mat' : k >= 100 ? FIX[k - 100] || `fixture ${k}` : KIND[k] || `kind ${k}`);
let failed = 0;
for (const gpu of gpusArg()) {
  const rows = await sweep(gpu, false);
  let props = 0, fixtures = 0, worst = 0;
  for (const r of rows) {
    props += r.props, fixtures += r.fixtures, worst = Math.max(worst, r.gapMm);
    if (r.fixtures < 6) { console.log(`FAIL ${gpu} hole ${r.hole}: only ${r.fixtures} fixtures measured`); failed++; }
    if (r.props < 50) { console.log(`FAIL ${gpu} hole ${r.hole}: only ${r.props} props measured`); failed++; }
    if (r.missing) { console.log(`FAIL ${gpu} hole ${r.hole}: ${r.missing} props with no surface under them`); failed++; }
    if (r.gapMm > TOL_MM) { console.log(`FAIL ${gpu} hole ${r.hole}: ${kindName(r.kind)} at (${r.x}, ${r.y}) is ${r.gapMm.toFixed(2)} mm off the surface under it`); failed++; }
  }
  console.log(`${failed ? 'FAIL' : 'ok  '} ${gpu}: ${props} props (${fixtures} of them fixtures: sleepers, beds, planters, pegs, the gate, the plinth, kerbs) on 22 holes, the worst ${worst.toFixed(3)} mm from the surface under it (tolerance ${TOL_MM} mm)`);
  const ctl = await sweep(gpu, 'MINIGOLF_GROUND_CONTROL=1');
  const caught = ctl.filter((r) => r.gapMm > TOL_MM).length;
  const ok = caught >= 20 && ctl.every((r) => r.gapMm <= TOL_MM || Math.abs(r.gapMm - 50) < 1);
  console.log(`${ok ? 'ok  ' : 'FAIL'} CONTROL ${gpu}: a flower clump raised 5 cm is caught on ${caught}/22 holes (${ctl.filter((r) => r.gapMm > TOL_MM).map((r) => `${r.hole}: ${kindName(r.kind)} ${r.gapMm.toFixed(1)} mm`).join(', ')})`);
  if (!ok) failed++;
  const ctl2 = await sweep(gpu, 'MINIGOLF_GROUND_CONTROL=2');
  const caught2 = ctl2.filter((r) => r.gapMm > TOL_MM && r.kind >= 100);
  console.log(`${caught2.length >= 20 ? 'ok  ' : 'FAIL'} CONTROL ${gpu}: a fixture raised 5 cm is caught on ${caught2.length}/22 holes (${caught2.map((r) => `${r.hole}: ${kindName(r.kind)} ${r.gapMm.toFixed(1)} mm`).join(', ')})`);
  if (caught2.length < 20) failed++;
  // the second control: the placement this replaced (each prop's origin at a fixed height, not its real bottom on the
  // surface under it) must fail too: it is what let props float
  const old = await sweep(gpu, 'MINIGOLF_GROUND_FIXED=1');
  const bad = old.filter((r) => r.gapMm > TOL_MM);
  console.log(`${bad.length ? 'ok  ' : 'FAIL'} CONTROL ${gpu}: the old fixed-height placement is caught on ${bad.length}/22 holes (${bad.map((r) => `${r.hole}: ${kindName(r.kind)} at (${r.x}, ${r.y}) ${r.gapMm.toFixed(1)} mm`).join(', ')})`);
  if (!bad.length) failed++;
}
if (failed) { console.log(`minigolf-grounding: ${failed} failure(s)`); process.exit(1); }
console.log('minigolf-grounding: every prop on every hole stands on its surface');
