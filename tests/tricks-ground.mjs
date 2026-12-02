// Grounding and shadow contact in the card room (games/common/tricktable), through romdev on GL and WebGPU.
//
// 1. Every placed prop is registered with what holds it up (tt_room.c: the floor, the table's legs, the sideboard's
//    top, the north wall, the ceiling); the cart measures each one every frame and publishes tt.props_bad (props off
//    their support by more than 2 mm) and tt.props_worst. Cards resting on the baize are measured the same way
//    (tt.ground_bad, which tests/tricks-play.mjs judges over whole hands).
// 2. The picture: the camera goes low beside a prop's base (TT_VIEW=k: 0 a chair leg, 1 a table leg, 2 the sideboard's
//    foot, 3 the deck on the baize) and the frame is read at native scale round the point where the base meets its
//    surface (tt.probe): the base must fill the column just above that point (no lit floor under it). The probe view
//    moves the lamp, with its own shadow settings, to light the base from the side, and turns ambient occlusion off
//    (it darkens the ground beside a base whatever the shadow map does): the base's own shadow must start at its
//    edge, the surface right beside it and the band beyond darker than the lit side at the same distances. Each crop
//    is written to out/tricks-ground/ to look at.
//
// Controls, each must fail at EVERY probe: TT_TEST_RAISE=1 (the probed props lifted 5 cm), TT_TEST_BIAS=1 (the lamp's
// shadow bias and normal bias at 4 cm, so the shadows start away from the bases).
//
//   node tests/tricks-ground.mjs [--gpu gl|webgpu] [--no-controls]
import { mkdirSync } from 'node:fs';
import { join } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, gpusArg, ROOT } from './lib/romdev.mjs';
import { readPng } from './lib/read-png.mjs';

const argv = process.argv.slice(2);
const OUT = join(ROOT, 'out/tricks-ground');
mkdirSync(OUT, { recursive: true });
const PROBES = ['chair leg', 'table leg', 'sideboard foot', 'deck on the baize'];

function box(img, x0, x1, y0, y1) {
  let r = 0, g = 0, b = 0, n = 0;
  for (let y = Math.round(y0); y <= Math.round(y1); y++)
    for (let x = Math.round(x0); x <= Math.round(x1); x++) {
      if (x < 0 || y < 0 || x >= img.w || y >= img.h) continue;
      const i = (y * img.w + x) * 3;
      r += img.px[i], g += img.px[i + 1], b += img.px[i + 2], n++;
    }
  return n ? [r / n, g / n, b / n] : [0, 0, 0];
}
const lum = (c) => 0.2126 * c[0] + 0.7152 * c[1] + 0.0722 * c[2];
const dist = (a, b) => Math.hypot(a[0] - b[0], a[1] - b[1], a[2] - b[2]);

// one probe's picture: [failures], numbers
function judgePicture(img, bx, by, hw) {
  const bad = [];
  // the base fills the column just above where it meets its surface
  const occ = box(img, bx - 0.4 * hw, bx + 0.4 * hw, by - 14, by - 6);
  const floorL = box(img, bx - hw - 50, bx - hw - 30, by - 14, by - 6), floorR = box(img, bx + hw + 30, bx + hw + 50, by - 14, by - 6);
  const fill = Math.min(dist(occ, floorL), dist(occ, floorR));
  if (fill < 18) bad.push(`surface shows under the base (the column above the contact is ${fill.toFixed(1)} from the open surface's colour)`);
  // the lamp shines on the base from one side (tt_table.c probe_view), so its shadow runs along the surface from the
  // base's other edge: right beside the base (1 to 9 px) that side is darker than the lit side at the same distance,
  // and so is the band beyond it (10 to 35 px out). A shadow pushed off its caster starts further out and leaves both lit.
  const side = (x0, x1, s) => lum(box(img, s < 0 ? bx - hw - x1 : bx + hw + x0, s < 0 ? bx - hw - x0 : bx + hw + x1, by - 2, by + 2));
  const nearL = side(1, 9, -1), nearR = side(1, 9, 1), bandL = side(10, 35, -1), bandR = side(10, 35, 1);
  const left = nearL + bandL < nearR + bandR; // the shadow's side
  const ratio = left ? nearL / Math.max(nearR, 1) : nearR / Math.max(nearL, 1);
  if (!(ratio < 0.75)) bad.push(`no contact shadow: beside the base the shadow side is ${(ratio * 100).toFixed(0)}% of the lit side (must be under 75%)`);
  const band = left ? bandL / Math.max(bandR, 1) : bandR / Math.max(bandL, 1);
  if (!(band < 0.75)) bad.push(`the shadow does not carry on from the base: 10 to 35 px out the shadow side is ${(band * 100).toFixed(0)}% of the lit side (must be under 75%)`);
  return { bad, fill, ratio, band };
}

async function probe(gpu, k, env) {
  const h = await openCart('spades_auto', { gpu, tag: `ground-${gpu}-${k}`, load: { firstCommand: `env TT_VIEW=${k} BK_NO_HUD=1 TT_BOT_OFF=1 ${env}`.trim() } });
  try {
    await h.step(120);
    const st = await h.state();
    const [bx, by, hw] = st['tt.probe'];
    const tag = `${gpu}-k${k}${env ? '-' + env.split('=')[0].toLowerCase() : ''}`;
    const full = join(OUT, `${tag}-full.png`), crop = join(OUT, `${tag}.png`);
    await h.shot(full);
    const cw = Math.max(240, 2 * hw + 200), ch = 180;
    const r = spawnSync('convert', [full, '-crop', `${cw}x${ch}+${Math.max(0, bx - cw / 2)}+${Math.max(0, by - 120)}`, '+repage', crop]);
    if (r.status) throw new Error(`convert: ${r.stderr}`);
    const pic = judgePicture(readPng(full), bx, by, hw);
    const bad = [...pic.bad];
    if (st['tt.props_bad'] !== 0) bad.push(`${st['tt.props_bad']} props off their support (worst: ${st['tt.props_worst']})`);
    if (!(st['tt.props'] >= 20)) bad.push(`only ${st['tt.props']} props registered`);
    return { bad, pic, crop, props: st['tt.props'] };
  } finally {
    await h.close();
  }
}

let failed = 0;
for (const gpu of gpusArg()) {
  for (let k = 0; k < PROBES.length; k++) {
    const r = await probe(gpu, k, '');
    console.log(`${r.bad.length ? 'FAIL' : 'ok  '} ${gpu} ${PROBES[k]}: base fills its column (${r.pic.fill.toFixed(1)}), beside it ${(r.pic.ratio * 100).toFixed(0)}% and beyond ${(r.pic.band * 100).toFixed(0)}% of the lit side, ${r.props} props on their supports; crop ${r.crop}`);
    for (const b of r.bad) console.log(`       ${b}`);
    if (r.bad.length) failed++;
  }
}
if (!argv.includes('--no-controls')) {
  const gpu = gpusArg()[0];
  for (const env of ['TT_TEST_RAISE=1', 'TT_TEST_BIAS=1']) {
    const caught = [], missed = [];
    for (let k = 0; k < PROBES.length; k++) {
      const r = await probe(gpu, k, env);
      if (r.bad.length) caught.push(`${PROBES[k]}: ${r.bad[0]}`);
      else missed.push(`${PROBES[k]} (beside ${(r.pic.ratio * 100).toFixed(0)}%, beyond ${(r.pic.band * 100).toFixed(0)}%)`);
    }
    const all = caught.length === PROBES.length;
    console.log(`${all ? 'ok  ' : 'FAIL'} control ${env}: caught at ${caught.length} of ${PROBES.length} probes${missed.length ? `, NOT at ${missed.join(', ')}` : ''}`);
    for (const c of caught) console.log(`       ${c}`);
    if (!all) failed++;
  }
}
console.log(failed ? `FAIL ${failed}` : 'ok   every prop grounded, every probed base in its shadow, both controls caught at every probe');
process.exit(failed ? 1 : 0);
