// Grounding gate for the poker games: nothing floats and every shadow starts at its prop's base.
//
// 1. Geometry: every placed prop (the table's feet and columns, the wainscot and skirting, the deck, each chip stack,
//    every card at rest) is registered with its bounds and the surface it stands on (games/common/cardkit/ck_ground.h).
//    The self-playing cart runs 1500 frames and the game's own measure (ground.bad, ground.worst_um) is read every 150:
//    no prop may stand more than 0.2 mm off its surface, and something must have been checked (ground.checked > 0).
//    Control: CK_TEST_LIFT=Deck raises the deck 5 cm; ground.bad must be at least 1.
// 2. Shadow contact: for each shadow probe (0 the deck, 1 a chip stack) the camera goes low beside it on its shadow side
//    (CK_GROUND_VIEW) and the frame is measured at native scale: the felt just past the base, away from the lamp
//    (ground.probe's contact point), must be darker than bare felt at the same distance from the lamp (its open point):
//    contact / open luminance at most 0.3 (grounded, about 0.05). A native-scale crop round each probe is kept for
//    looking. Control, which must fail: a large shadow bias (CK_TEST_SHADOW_BIAS=1.0, 10 cm), the shadow pulled off the
//    base. (A raised prop is the geometry part's control: under the lamp, which hangs almost straight above, its shadow still covers the
//    felt at its base, so the picture cannot tell; the measure can.)
//
//   node tests/poker-grounding.mjs [game ...] [--gpu gl|webgpu|gl,webgpu] [--out <dir>]
import { mkdirSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { openCart, call, gpusArg, ROOT } from './lib/romdev.mjs';
import { readPng } from './lib/read-png.mjs';

const argv = process.argv.slice(2);
const opt = (k, d) => { const i = argv.indexOf(k); return i >= 0 ? argv[i + 1] : d; };
const games = argv.filter((a, i) => !a.startsWith('--') && !['--gpu', '--out'].includes(argv[i - 1]));
const GAMES = games.length ? games : ['jacksorbetter', 'fivecardstud', 'sevencardstud'];
const OUT = resolve(opt('--out', join(ROOT, 'out/grounding')));
const RATIO = 0.3;
mkdirSync(OUT, { recursive: true });
let bad = 0;
const fail = (m) => { bad++; console.log(`FAIL ${m}`); };

const lum = (png, x, y, r = 2) => {
  let s = 0, n = 0;
  for (let j = -r; j <= r; j++)
    for (let i = -r; i <= r; i++) {
      const px = Math.round(x + i), py = Math.round(y + j);
      if (px < 0 || py < 0 || px >= png.w || py >= png.h) continue;
      const o = (py * png.w + px) * 3, lin = (v) => Math.pow(v / 255, 2.2);
      s += 0.2126 * lin(png.px[o]) + 0.7152 * lin(png.px[o + 1]) + 0.0722 * lin(png.px[o + 2]);
      n++;
    }
  if (!n) throw new Error(`probe point ${x},${y} is off the frame`);
  return s / n;
};
const env = (vars) => ({ firstCommand: `env ${Object.entries(vars).map(([k, v]) => `${k}=${v}`).join(' ')}` });

async function geometry(game, gpu, vars) {
  const h = await openCart(`${game}_auto`, { gpu, seed: 1, tag: 'ground', load: Object.keys(vars).length ? env(vars) : {} });
  let worstBad = 0, worstUm = 0, checked = 0;
  try {
    for (let f = 150; f <= 1500; f += 150) {
      await h.step(f - h.frame);
      const st = await h.state();
      worstBad = Math.max(worstBad, st['ground.bad']);
      worstUm = Math.max(worstUm, st['ground.worst_um']);
      checked = Math.max(checked, st['ground.checked']);
    }
  } finally { await h.close(); }
  return { worstBad, worstUm, checked };
}

async function shadow(game, gpu, probe, vars, tag) {
  const h = await openCart(`${game}_auto`, { gpu, seed: 1, tag: 'shadow', load: env({ CK_GROUND_VIEW: probe, ...vars }) });
  try {
    await h.step(240 - h.frame);
    const file = join(OUT, `${game}-${gpu}-probe${probe}-${tag}.png`);
    await h.shot(file);
    const p = (await h.state())['ground.probe'].slice(probe * 4, probe * 4 + 4);
    const png = readPng(file);
    const c = lum(png, p[0], p[1]), o = lum(png, p[2], p[3]);
    // a native-scale crop round the probe's base for looking (contact point in its lower middle)
    const crop = { x: Math.max(0, Math.min(1920 - 640, p[0] - 320)), y: Math.max(0, Math.min(1080 - 400, p[1] - 280)), w: 640, h: 400 };
    const cropFile = join(OUT, `${game}-${gpu}-probe${probe}-${tag}-crop.png`);
    await call('frame', { op: 'screenshot', path: cropFile, crop }, h.session);
    return { ratio: c / o, contact: c, open: o, points: p, cropFile };
  } finally { await h.close(); }
}

for (const game of GAMES) {
  for (const gpu of gpusArg(argv)) {
    const g = await geometry(game, gpu, {});
    if (g.checked < 1) fail(`${game} ${gpu}: no prop was checked`);
    else if (g.worstBad) fail(`${game} ${gpu}: ${g.worstBad} prop(s) off their surface (worst ${g.worstUm} um)`);
    else console.log(`ok   ${game} ${gpu}: ${g.checked} props grounded (worst gap ${g.worstUm} um)`);
    const gc = await geometry(game, gpu, { CK_TEST_LIFT: 'Deck' });
    if (gc.worstBad >= 1) console.log(`ok   control: the deck raised 5 cm is caught (${gc.worstBad} off, ${gc.worstUm} um)`);
    else fail(`CONTROL PASSED: ${game} ${gpu} with the deck raised 5 cm reports nothing off its surface`);
    for (const [probe, name] of [[0, 'deck'], [1, 'chip stack']]) {
      const s = await shadow(game, gpu, probe, {}, 'ok');
      if (s.ratio <= RATIO) console.log(`ok   ${game} ${gpu} probe ${probe} (${name}): contact/open ${s.ratio.toFixed(3)} at ${s.points} (${s.cropFile})`);
      else fail(`${game} ${gpu} probe ${probe} (${name}): the felt at its base is not in shadow: contact/open ${s.ratio.toFixed(3)} > ${RATIO} at ${s.points} (${s.cropFile})`);
      for (const [vars, tag] of [[{ CK_TEST_SHADOW_BIAS: '1.0' }, 'bias']]) {
        const k = await shadow(game, gpu, probe, vars, tag);
        if (k.ratio > RATIO) console.log(`ok   control ${tag}: probe ${probe} contact/open ${k.ratio.toFixed(3)} fails as it must (${k.cropFile})`);
        else fail(`CONTROL PASSED: ${game} ${gpu} probe ${probe} ${tag}: contact/open ${k.ratio.toFixed(3)} still looks grounded (${k.cropFile})`);
      }
    }
  }
}
process.exit(bad ? 1 : 0);
