// Combo's tier colours as a player sees them: telling the tiers apart IS the game, so every pair of neighbouring tiers
// (1-2, 2-3, ... 6-7) must differ by a CIEDE2000 colour difference of at least 20 as RENDERED: the self-playing cart
// through romdev at the gameplay camera, one marble of every tier in a row on the cloth (CB_STAGE=tiers), each
// marble's colour the mean of the pixels inside 70% of its drawn radius less the brightest tenth (the lamp's highlight).
// On GL and on WebGPU, under the GPU lock (node deps/cartwheel-engine/tools/with-gpu-suite.mjs ...).
//
// Control, must fail: the original's ramp (CB_OLD_RAMP=1), whose lavender and light grey sit close together.
// The frames are kept in out/combo-tiers/ for a person to look at.
//
//   node tests/combo-tiers.mjs [--gpu gl|webgpu]
import { mkdirSync } from 'node:fs';
import { join } from 'node:path';
import { openCart, ROOT, gpusArg } from './lib/romdev.mjs';
import { readPng } from './lib/read-png.mjs';

const OUT = join(ROOT, 'out/combo-tiers');
mkdirSync(OUT, { recursive: true });
const MIN_DE = 20;
// the field's px to metres (src/cb_view.c: 0.6 / CB_PPM), the marble's radius and the row CB_STAGE=tiers lays out
const M = (px) => (px * 0.6) / 520, R = 52;
const ROW = Array.from({ length: 7 }, (_, k) => -420 + 125 * k);

let failed = 0;
const say = (ok, what) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${what}`); if (!ok) failed++; };

// sRGB 0..255 to CIE Lab (D65)
function lab([r, g, b]) {
  const lin = (c) => { c /= 255; return c <= 0.04045 ? c / 12.92 : ((c + 0.055) / 1.055) ** 2.4; };
  const [R_, G_, B_] = [lin(r), lin(g), lin(b)];
  const X = (0.4124 * R_ + 0.3576 * G_ + 0.1805 * B_) / 0.95047, Y = 0.2126 * R_ + 0.7152 * G_ + 0.0722 * B_, Z = (0.0193 * R_ + 0.1192 * G_ + 0.9505 * B_) / 1.08883;
  const f = (t) => (t > 216 / 24389 ? Math.cbrt(t) : (24389 / 27 * t + 16) / 116);
  return [116 * f(Y) - 16, 500 * (f(X) - f(Y)), 200 * (f(Y) - f(Z))];
}
// CIEDE2000 (Sharma, Wu and Dalal 2005)
export function de2000([L1, a1, b1], [L2, a2, b2]) {
  const rad = Math.PI / 180, deg = 180 / Math.PI;
  const C1 = Math.hypot(a1, b1), C2 = Math.hypot(a2, b2), Cm = (C1 + C2) / 2;
  const G = 0.5 * (1 - Math.sqrt(Cm ** 7 / (Cm ** 7 + 25 ** 7)));
  const ap1 = a1 * (1 + G), ap2 = a2 * (1 + G);
  const Cp1 = Math.hypot(ap1, b1), Cp2 = Math.hypot(ap2, b2);
  const h = (b, a) => { if (b === 0 && a === 0) return 0; const v = Math.atan2(b, a) * deg; return v < 0 ? v + 360 : v; };
  const hp1 = h(b1, ap1), hp2 = h(b2, ap2);
  const dL = L2 - L1, dC = Cp2 - Cp1;
  let dh = 0;
  if (Cp1 * Cp2 !== 0) { dh = hp2 - hp1; if (dh > 180) dh -= 360; else if (dh < -180) dh += 360; }
  const dH = 2 * Math.sqrt(Cp1 * Cp2) * Math.sin((dh / 2) * rad);
  const Lm = (L1 + L2) / 2, Cpm = (Cp1 + Cp2) / 2;
  let hm = hp1 + hp2;
  if (Cp1 * Cp2 !== 0) { if (Math.abs(hp1 - hp2) > 180) hm += hm < 360 ? 360 : -360; hm /= 2; }
  const T = 1 - 0.17 * Math.cos((hm - 30) * rad) + 0.24 * Math.cos(2 * hm * rad) + 0.32 * Math.cos((3 * hm + 6) * rad) - 0.2 * Math.cos((4 * hm - 63) * rad);
  const dTheta = 30 * Math.exp(-(((hm - 275) / 25) ** 2));
  const Rc = 2 * Math.sqrt(Cpm ** 7 / (Cpm ** 7 + 25 ** 7));
  const Sl = 1 + (0.015 * (Lm - 50) ** 2) / Math.sqrt(20 + (Lm - 50) ** 2), Sc = 1 + 0.045 * Cpm, Sh = 1 + 0.015 * Cpm * T;
  const Rt = -Math.sin(2 * dTheta * rad) * Rc;
  return Math.sqrt((dL / Sl) ** 2 + (dC / Sc) ** 2 + (dH / Sh) ** 2 + Rt * (dC / Sc) * (dH / Sh));
}
// the published test pair (Sharma et al., pair 1): 2.0425
const check = de2000([50, 2.6772, -79.7751], [50, 0, -82.7485]);
if (Math.abs(check - 2.0425) > 1e-3) throw new Error(`CIEDE2000 self-test: ${check}`);

async function measure(gpu, old) {
  const tag = old ? 'original' : 'ramp';
  const h = await openCart('combo_auto', { gpu, seed: null, tag: `tiers-${gpu}-${tag}` });
  try {
    await h.step(2);
    await h.command(`env CB_STAGE=tiers CB_NO_HUD=1${old ? ' CB_OLD_RAMP=1' : ''}`);
    await h.step(90);
    const st = await h.state();
    if (st['game.balls'] !== 7) throw new Error(`${gpu} ${tag}: the staged row has ${st['game.balls']} marbles, not 7`);
    const file = join(OUT, `combo-${gpu}-${tag}.png`);
    await h.shot(file);
    const img = readPng(file);
    const cols = [];
    for (const x of ROW) {
      const c = await h.command(`project ${M(x)} ${M(R)} 0`), e = await h.command(`project ${M(x + R)} ${M(R)} 0`);
      const rr = Math.hypot(e.x - c.x, e.y - c.y) * 0.7, px = [];
      for (let j = Math.floor(c.y - rr); j <= Math.ceil(c.y + rr); j++)
        for (let i = Math.floor(c.x - rr); i <= Math.ceil(c.x + rr); i++) {
          if ((i - c.x) ** 2 + (j - c.y) ** 2 > rr * rr) continue;
          const p = (j * img.w + i) * 3;
          px.push([img.px[p], img.px[p + 1], img.px[p + 2]]);
        }
      const L = (q) => 0.2126 * q[0] + 0.7152 * q[1] + 0.0722 * q[2];
      px.sort((a, b) => L(a) - L(b));
      const keep = px.slice(0, Math.floor(px.length * 0.9));
      const mean = [0, 1, 2].map((k) => keep.reduce((s, q) => s + q[k], 0) / keep.length);
      cols.push(mean);
    }
    const des = [];
    for (let k = 0; k + 1 < cols.length; k++) des.push(de2000(lab(cols[k]), lab(cols[k + 1])));
    console.log(`     ${gpu} ${tag}: rendered ${cols.map((c, k) => `${k + 1} rgb(${c.map((v) => v.toFixed(0)).join(',')})`).join('  ')}`);
    console.log(`     ${gpu} ${tag}: CIEDE2000 ${des.map((d, k) => `${k + 1}-${k + 2} ${d.toFixed(1)}`).join('  ')}  (${file})`);
    return des;
  } finally {
    await h.close();
  }
}

for (const gpu of gpusArg()) {
  const des = await measure(gpu, false);
  const worst = Math.min(...des);
  say(worst >= MIN_DE, `${gpu}: every neighbouring tier pair differs by CIEDE2000 >= ${MIN_DE}: the closest ${worst.toFixed(1)} (tiers ${des.indexOf(worst) + 1}-${des.indexOf(worst) + 2})`);
  const ctl = await measure(gpu, true);
  const cw = Math.min(...ctl);
  say(cw < MIN_DE, `${gpu}: control (the original ramp) fails as it must: closest pair ${cw.toFixed(1)} (tiers ${ctl.indexOf(cw) + 1}-${ctl.indexOf(cw) + 2})`);
}
console.log(failed ? `${failed} check(s) failed` : 'all tier colour checks passed');
process.exit(failed ? 1 : 0);
