// minigolf-shadows.mjs: the fixtures stand on the ground in the picture. For several fixtures on several holes the
// shipped game's own code (minigolf_auto through romdev, MINIGOLF_PROBE) puts a low camera across the fixture's foot
// and reports where its foot meets the ground on the picture: the point furthest from the sun (the shaded side), the
// point nearest it (the lit side) and the point facing the camera (debug field probe.px). On each native-scale frame:
//   (a) nothing shows under the foot: 3 px above the ground at the camera-facing point the picture is the fixture's
//       own colour (nearer the fixture's colour half way up than the ground's in front of it);
//   (b) the shadow starts at the foot: the ground 2 to 3 px outside the foot on the side away from the sun is darker
//       than the ground the same distance outside the lit side (at most SHADE of its luminance).
// Every frame is written to OUT and each foot also as a crop (the paths are printed): look at them.
//
//   node tests/minigolf-shadows.mjs [--gpu gl|webgpu|gl,webgpu] [--before]
//
// CONTROLS that must fail: a fixture lifted 5 cm in the mesh that draws it (MINIGOLF_GROUND_CONTROL=2 lifts the probed
// fixture) and the sun's shadow bias set large (shadow_bias -0.05: the shadow parts from the foot).
// --before also renders the build's earlier settings (fixtures standing at the surface's height, MINIGOLF_OLD_FIXTURES,
// and the scene's old shadow settings: bias -0.0002, the shadow camera's far plane at 500 m), reported beside the
// current frames (the before pictures of the fix).
import { mkdirSync } from 'node:fs';
import { join } from 'node:path';
import { call, openCart, gpusArg } from './lib/romdev.mjs';
import { readPng } from './lib/read-png.mjs';
import { cropImage, ringsImage, writePng } from './lib/write-png.mjs';

const OUT = process.env.MG_SHADOW_OUT || join(process.cwd(), 'out', 'minigolf-shadows');
mkdirSync(OUT, { recursive: true });
const SHADE = 0.7; /* the grounded frames measure 0.22 to 0.64 (the sky fill of the scene's WorldEnvironment lifts the shade); the
                      * detached shadows of the controls 0.78 and up; ambient occlusion alone at a lit foot leaves about 0.8 */
// [hole, fixture type (course.h mg_course_probe), nth, name]
const CASES = [ /* free-standing fixtures: a foot that meets another wall has no lit side of its own to compare
  (the stone beds all meet the rails; tests/minigolf-grounding.mjs measures them and the look crops show them) */
  [11, 0, 5, 'hole 11, a timber sleeper'],
  [12, 0, 4, 'hole 12, the timber sleeper in the middle'],
  [3, 2, 0, 'hole 3, a round stone planter'],
  [3, 2, 1, 'hole 3, the other stone planter'],
  [15, 3, 4, 'hole 15, a brass peg'],
  [15, 3, 20, 'hole 15, another brass peg'],
];

const lum = (c) => 0.2126 * c[0] + 0.7152 * c[1] + 0.0722 * c[2];
function avg(img, x, y) {
  const s = [0, 0, 0];
  let n = 0;
  for (let dy = -1; dy <= 1; dy++)
    for (let dx = -1; dx <= 1; dx++) {
      const px = Math.round(x) + dx, py = Math.round(y) + dy;
      if (px < 0 || py < 0 || px >= img.w || py >= img.h) continue;
      const i = (py * img.w + px) * 3;
      s[0] += img.px[i], s[1] += img.px[i + 1], s[2] += img.px[i + 2], n++;
    }
  return s.map((v) => v / Math.max(1, n));
}
const dist = (a, b) => Math.hypot(a[0] - b[0], a[1] - b[1], a[2] - b[2]);
// the ground k px out from foot point p along the picture direction to q
function outside(img, p, q, k) {
  const dx = q[0] - p[0], dy = q[1] - p[1], l = Math.hypot(dx, dy) || 1;
  return avg(img, p[0] + (dx / l) * k, p[1] + (dy / l) * k);
}

async function shoot(gpu, c, variant) {
  const [hole, type, nth] = c;
  const env = [`MINIGOLF_PROBE=${type},${nth}`, 'MINIGOLF_NO_HUD=1', ...(variant.env || [])].join(' ');
  const h = await openCart('minigolf_auto', { gpu, tag: `shadow-${gpu}-${variant.tag}`, load: { firstCommand: `env ${env}` } });
  try {
    await h.step(5);
    for (const cmd of variant.cmds || []) await h.command(cmd);
    await call('wasm', { op: 'write', name: 'test.hole', value: hole === 1 ? 2 : hole }, h.session);
    await h.step(3);
    if (hole === 1) await call('wasm', { op: 'write', name: 'test.hole', value: 1 }, h.session);
    await h.step(20);
    const s = await h.state();
    if (s['probe.found'] !== 1) throw new Error(`${gpu} ${c[3]}: the probe found no such fixture`);
    if (s['ground.hole'] !== hole) throw new Error(`${gpu} ${c[3]}: the cart shows hole ${s['ground.hole']}`);
    const file = join(OUT, `h${hole}-t${type}-n${nth}-${gpu}-${variant.tag}.png`);
    await h.shot(file);
    return { file, px: s['probe.px'] };
  } finally {
    await h.close();
  }
}

function judge(img, px) {
  const P = (i) => [px[i * 2], px[i * 2 + 1]];
  const B = P(0), BO = P(1), L = P(2), LO = P(3), FU = P(4), FM = P(5), FG = P(6);
  const shade = (lum(outside(img, B, BO, 2)) + lum(outside(img, B, BO, 3))) / 2;
  const lit = (lum(outside(img, L, LO, 2)) + lum(outside(img, L, LO, 3))) / 2;
  const fu = avg(img, ...FU), fm = avg(img, ...FM), fg = avg(img, ...FG), gs = outside(img, B, BO, 3);
  /* under a lifted fixture the picture shows ground: lit in front of it, or shaded beneath it */
  const dg = Math.min(dist(fu, fg), dist(fu, gs));
  const a = dist(fu, fm) < dg, b = shade < lit * SHADE;
  return { a, b, shade, lit, aNote: `${dist(fu, fm).toFixed(0)} from the fixture, ${dg.toFixed(0)} from the ground`, B, FU };
}

function crop(file, img, p, tag) {
  const out = file.replace(/\.png$/, `-${tag}.png`);
  writePng(out, cropImage(img, Math.max(0, p[0] - 80), Math.max(0, p[1] - 60), 160, 100));
  return out;
}

const VARIANTS = [
  { tag: 'now', expect: true },
  { tag: 'lifted', env: ['MINIGOLF_GROUND_CONTROL=2'], expect: false,  },
  { tag: 'bias', cmds: ['set Garden/Sun shadow_bias -0.05'], expect: false },
];
if (process.argv.includes('--before'))
  VARIANTS.push({ tag: 'before', env: ['MINIGOLF_OLD_FIXTURES=1'], cmds: ['set Garden/Sun shadow_bias -0.0002', 'set Garden/Sun shadow_far 500'], expect: 'info' });

let failed = 0;
for (const gpu of gpusArg()) {
  for (const v of VARIANTS) {
    let caught = 0, runs = 0;
    for (const c of CASES) {
      if (v.only && !v.only(c)) continue;
      const { file, px } = await shoot(gpu, c, v);
      const img = readPng(file);
      const r = judge(img, px);
      const ok = r.a && r.b;
      runs++;
      const crops = `${crop(file, img, r.B, 'shade')} ${crop(file, img, r.FU, 'foot')}`;
      // the probe points marked (red: shaded side, yellow: lit side, cyan: 3 px up the camera-facing foot, magenta: half way up, blue: ground in front)
      const mark = (i, rgb) => ({ x: px[i * 2], y: px[i * 2 + 1], r: 4, rgb });
      writePng(file.replace(/\.png$/, '-marked.png'), ringsImage(img, [mark(0, [255, 0, 0]), mark(2, [255, 255, 0]), mark(4, [0, 255, 255]), mark(5, [255, 0, 255]), mark(6, [0, 0, 255])]));
      if (v.expect === true) {
        console.log(`${ok ? 'ok  ' : 'FAIL'} ${gpu} ${c[3]}: (a) ${r.a ? 'no gap' : 'a gap'} under the foot (${r.aNote}); (b) shaded side ${r.shade.toFixed(0)} against lit side ${r.lit.toFixed(0)}  ${crops}`);
        if (!ok) failed++;
      } else {
        if (!ok) caught++;
        console.log(`     ${gpu} ${v.tag} ${c[3]}: (a) ${r.a ? 'no gap' : 'GAP'} (${r.aNote}); (b) ${r.b ? 'attached' : 'DETACHED'} (${r.shade.toFixed(0)} vs ${r.lit.toFixed(0)})  ${crops}`);
      }
    }
    if (v.expect === false) {
      const okc = caught === runs;
      console.log(`${okc ? 'ok  ' : 'FAIL'} CONTROL ${gpu} ${v.tag}: caught on ${caught}/${runs}`);
      if (!okc) failed++;
    }
  }
}
if (failed) { console.log(`minigolf-shadows: ${failed} failure(s)`); process.exit(1); }
console.log('minigolf-shadows: every probed fixture stands on the ground with its shadow at its foot');
