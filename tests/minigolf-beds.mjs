// minigolf-beds.mjs: the planted beds read as a bright, colourful garden from the gameplay camera. The self-playing
// cart (minigolf_auto through romdev, the HUD off) draws hole 22 (the garden maze of six raised beds) and hole 13 (two
// raised beds and the far border); over the inside of every bed on the native-scale frame (BEDS: rectangles inside
// the copings and the far border's kerb, on the 1920x1080 frame of the fixed gameplay camera):
//   (a) the mean saturation is at least MIN_SAT and the mean luminance (Rec. 709 weights on the sRGB code values,
//       0..1) at least MIN_LUM. Saturation here is chroma, the largest code value less the smallest (HSV saturation
//       times value): what reads as colour on the screen. HSV saturation alone calls near-black soil and shade fully
//       saturated (the old beds measure 0.53 to 0.55 on it), so it cannot tell a drab bed from a bright one. The old
//       beds (dark box over dark soil in deep shade) measured chroma 0.068 to 0.096 and luminance 0.12 to 0.16;
//   (b) at least MIN_FLOWER of the bed's pixels are flower colours: a saturated non-green hue that is lit (red,
//       orange, yellow, pink, violet, blue blooms), or a near-white (white blooms).
// Every frame is written to OUT and each bed as a crop: look at them.
//
//   node tests/minigolf-beds.mjs [--gpu gl|webgpu|gl,webgpu]
//
// CONTROL that must fail: MINIGOLF_NO_FLOWERS=1 (the beds planted without their flowers).
import { execFileSync } from 'node:child_process';
import { mkdirSync } from 'node:fs';
import { join } from 'node:path';
import { openCart, gpusArg } from './lib/romdev.mjs';
import { readPng } from './lib/read-png.mjs';

const OUT = process.env.MG_BEDS_OUT || join(process.cwd(), 'out', 'minigolf-beds');
mkdirSync(OUT, { recursive: true });
const MIN_SAT = 0.18, MIN_LUM = 0.28, MIN_FLOWER = 0.25;
// [hole, [[x0, y0, x1, y1], ...]]: the beds' insides on the gameplay frame
const BEDS = [
  [22, [[410, 255, 740, 490], [840, 255, 1090, 490], [1190, 255, 1515, 395], [1190, 400, 1515, 490],
        [305, 570, 720, 860], [825, 570, 1100, 860], [1205, 570, 1610, 860]]],
  [13, [[240, 260, 1070, 435], [1495, 260, 1725, 430], [85, 810, 1095, 890], [0, 140, 1920, 200]]],
];

/** saturation (chroma), Rec. 709 luminance and whether the pixel is a flower colour, of sRGB bytes */
export function classify(r8, g8, b8) {
  const r = r8 / 255, g = g8 / 255, b = b8 / 255, mx = Math.max(r, g, b), mn = Math.min(r, g, b);
  const hsv = mx > 0 ? (mx - mn) / mx : 0, sat = mx - mn, lum = 0.2126 * r + 0.7152 * g + 0.0722 * b;
  let hue = 0;
  if (mx > mn) {
    if (mx === r) hue = 60 * (((g - b) / (mx - mn) + 6) % 6);
    else if (mx === g) hue = 60 * ((b - r) / (mx - mn) + 2);
    else hue = 60 * ((r - g) / (mx - mn) + 4);
  }
  // a bloom: saturated and lit, its hue outside the leaves' greens (70 to 170 degrees) and, for the oranges and
  // reds, brighter than the soil and timber browns (a brown is a dark orange); or a near-white
  const green = hue >= 70 && hue <= 170;
  const warm = hue < 70 || hue > 330;
  const coloured = !green && hsv > 0.45 && mx > (warm ? 0.55 : 0.35);
  const white = mx > 0.70 && hsv < 0.22;
  return { sat, lum, flower: coloured || white };
}

/** the beds' numbers on a frame */
export function measure(png, rects) {
  let n = 0, sat = 0, lum = 0, fl = 0;
  for (const [x0, y0, x1, y1] of rects)
    for (let y = y0; y < y1; y++)
      for (let x = x0; x < x1; x++) {
        const i = (y * png.w + x) * 3, c = classify(png.px[i], png.px[i + 1], png.px[i + 2]);
        n++, sat += c.sat, lum += c.lum, fl += c.flower ? 1 : 0;
      }
  return { sat: sat / n, lum: lum / n, flower: fl / n, pixels: n };
}

async function frameOf(gpu, hole, extra, file) {
  const h = await openCart('minigolf_auto', { gpu, seed: null, tag: `beds-${gpu}-${hole}`, load: { firstCommand: `env MINIGOLF_HOLE=${hole} MINIGOLF_NO_HUD=1 ${extra}` } });
  try {
    await h.step(150);
    await h.shot(file);
  } finally {
    await h.close();
  }
  const png = readPng(file);
  if (png.w !== 1920 || png.h !== 1080) throw new Error(`${file}: ${png.w}x${png.h}, the bed rectangles are for 1920x1080`);
  return png;
}

function verdict(m) {
  const fails = [];
  if (m.sat < MIN_SAT) fails.push(`saturation ${m.sat.toFixed(3)} < ${MIN_SAT}`);
  if (m.lum < MIN_LUM) fails.push(`luminance ${m.lum.toFixed(3)} < ${MIN_LUM}`);
  if (m.flower < MIN_FLOWER) fails.push(`flower cover ${(m.flower * 100).toFixed(1)}% < ${MIN_FLOWER * 100}%`);
  return fails;
}

if (process.argv[1] && process.argv[1].endsWith('minigolf-beds.mjs')) {
  let bad = 0;
  for (const gpu of gpusArg()) {
    for (const [control, extra] of [[false, ''], [true, 'MINIGOLF_NO_FLOWERS=1']]) {
      for (const [hole, rects] of BEDS) {
        const file = join(OUT, `h${hole}-${gpu}${control ? '-control' : ''}.png`);
        const png = await frameOf(gpu, hole, extra, file);
        const m = measure(png, rects);
        rects.forEach(([x0, y0, x1, y1], k) =>
          execFileSync('convert', [file, '-crop', `${x1 - x0}x${y1 - y0}+${x0}+${y0}`, '+repage', file.replace(/\.png$/, `-bed${k}.png`)]));
        const fails = verdict(m);
        const line = `${gpu} hole ${hole}${control ? ' CONTROL (no flowers)' : ''}: saturation ${m.sat.toFixed(3)}, luminance ${m.lum.toFixed(3)}, flower cover ${(m.flower * 100).toFixed(1)}% (${m.pixels} px) -> ${file}`;
        if (control) {
          if (!fails.length) bad++, console.log(`FAIL ${line}: the control passed`);
          else console.log(`ok   ${line}: fails as it must (${fails.join(', ')})`);
        } else if (fails.length) bad++, console.log(`FAIL ${line}: ${fails.join(', ')}`);
        else console.log(`ok   ${line}`);
      }
    }
  }
  process.exit(bad ? 1 : 0);
}
