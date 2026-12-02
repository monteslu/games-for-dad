// The cue games' grounding gate: nothing floats. Each game's self-playing cart runs through romdev on GL and on WebGPU
// (one host at a time, under the GPU lock: node deps/cartwheel-engine/tools/with-gpu-suite.mjs ...), and:
//
//   1. every placed prop (the table's legs and body, the rug, the wainscot and skirting, the cues standing in the rack,
//      every ball or marble resting on the cloth or in a pocket) reports its lowest point against the surface it
//      stands on (the cart's `ground` request: games/common/cuekit/ck_view.c). A gap over 1 mm is a prop hovering.
//   2. shadow contact: the game is paused with the balls at rest, the camera parked low (about 13 degrees over the
//      cloth) beside resting balls, and the cloth measured in the frame: just in front of a ball's contact point (the
//      lamps above put it in the ball's own shadow) it must be darker than the open cloth a few radii
//      nearer the camera. A shadow bias big enough to lift the shadow off the base makes the cloth by the base as bright as open
//      cloth. The frames are kept (out/grounding/<game>-<gpu>-<n>.png, and a crop of each base) for a person to look at.
//
// Controls, each must fail: `raise Leg 0.05` (one leg 5 cm off the floor) fails step 1; every lamp's shadow_bias set to
// -0.05 (the shadows pushed off the bases) fails step 2.
//
//   node tests/cue-grounding.mjs [--gpu gl|webgpu] [game ...]      (eightball, combo; default both)
import { mkdirSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { openCart, ROOT, gpusArg } from './lib/romdev.mjs';
import { readPng } from './lib/read-png.mjs';
import { writePng, cropImage } from './lib/write-png.mjs';

// combo's launcher marble sits in a brass ring let into the cloth: the ring, not cloth, is by its foot, so it is left out
// field: the playing surface's half extents (metres), where the open cloth beside a ball is sampled
const GAMES = { eightball: { lamps: ['LampL', 'LampC', 'LampR'], field: [760 / 598, 380 / 598] }, combo: { lamps: ['Lamp'], field: [540 * 0.6 / 520, 405 * 0.6 / 520], skip: (b) => Math.abs(b.x - 0.527) < 0.01 && Math.abs(b.z) < 0.01 } };
const args = process.argv.slice(2).filter((a, i, all) => !a.startsWith('--') && all[i - 1] !== '--gpu');
const games = args.length ? args : Object.keys(GAMES);
const OUT = join(ROOT, 'out/grounding');
mkdirSync(OUT, { recursive: true });
let failed = 0;
const say = (ok, what) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${what}`); if (!ok) failed++; };

const lum = (img, x, y, half = 3) => {
  let s = 0, n = 0;
  for (let j = Math.round(y) - half; j <= Math.round(y) + half; j++)
    for (let i = Math.round(x) - half; i <= Math.round(x) + half; i++) {
      if (i < 0 || j < 0 || i >= img.w || j >= img.h) continue;
      const p = (j * img.w + i) * 3;
      s += 0.2126 * img.px[p] + 0.7152 * img.px[p + 1] + 0.0722 * img.px[p + 2], n++;
    }
  return n ? s / n : NaN;
};

async function atRest(h) {
  // the player's aim (phase 0) or the CPU's think: every ball asleep; stepped in ranges, never a frame a call
  for (let k = 0; k < 40; k++) {
    const st = await h.state();
    if (st['game.phase'] === 0 && st['game.playing'] === 1) return true;
    await h.step(60);
  }
  return false;
}

// the shadow contact of up to three resting balls in one paused frame each; returns the worst ratio (in / open)
async function contact(h, game, gpu, tag) {
  const g = await h.command('ground');
  const skip = GAMES[game].skip || (() => false);
  const onCloth = g.items.filter((i) => i.r > 0 && !skip(i) && Math.abs(i.support - g.items.find((k) => k.r > 0).support) < 1e-4);
  // a clear view of a ball's foot: the low camera 9 radii away along a direction with no other ball by the foot (it
  // would be measured instead of the cloth) or in the strip between the ball and the camera, and the open cloth
  // sampled there (up to 5 radii out, 3 to the side) on the playing surface. Directions are tried from the table's
  // middle round; a ball with none is left out (a crowded table: Combo's marbles are big).
  const [hx, hz] = GAMES[game].field;
  const view = (b) => {
    const a0 = Math.atan2(-b.z, -b.x);
    for (let k = 0; k < 16; k++) {
      const a = a0 + (k % 2 ? 1 : -1) * Math.ceil(k / 2) * (Math.PI / 8), dx = Math.cos(a), dz = Math.sin(a);
      const onField = [[5, -3], [5, 3]].every(([f, l]) => Math.abs(b.x + (dx * f - dz * l) * b.r) < hx - b.r && Math.abs(b.z + (dz * f + dx * l) * b.r) < hz - b.r);
      const open = onCloth.every((o) => {
        if (o === b) return true;
        const ox = o.x - b.x, oz = o.z - b.z, t = ox * dx + oz * dz, side = Math.abs(ox * dz - oz * dx);
        return Math.hypot(ox, oz) > b.r * 3 && !(t > -b.r && t < b.r * 10 && side < b.r * 4.5);
      });
      if (onField && open) return [dx, dz];
    }
    return null;
  };
  const balls = onCloth.map((b) => ({ b, d: view(b) })).filter((v) => v.d).slice(0, 3);
  let worst = 0, n = 0;
  for (const { b, d } of balls) {
    const [dx, dz] = d;
    const eye = [b.x + dx * b.r * 9, b.support + b.r * 2.2, b.z + dz * b.r * 9];
    await h.command(`cam ${eye.join(' ')} ${b.x} ${b.support + b.r * 0.4} ${b.z}`);
    await h.step(3);
    const file = join(OUT, `${game}-${gpu}-${tag}-${n}.png`);
    await h.shot(file);
    const img = readPng(file);
    const sx = -dz, sz = dx; // across the view on the cloth
    const P = async (x, z) => h.command(`project ${x} ${b.support + 0.0005} ${z}`);
    const front = await P(b.x + dx * b.r * 0.55, b.z + dz * b.r * 0.55);
    // open cloth: nearer the camera than the ball, off to either side (nothing stands there at rest but cloth)
    const open = [];
    for (const [f, l] of [[3.5, -3], [3.5, -1.5], [3.5, 1.5], [3.5, 3], [5, 0], [5, -2], [5, 2]]) open.push(await P(b.x + dx * b.r * f + sx * b.r * l, b.z + dz * b.r * f + sz * b.r * l));
    const lfront = lum(img, front.x, front.y);
    // the brightest of them that is cloth (green the strongest channel): another ball or its shadow there only darkens
    const green = (p) => { const i = (Math.round(p.y) * img.w + Math.round(p.x)) * 3; return img.px[i + 1] > img.px[i] && img.px[i + 1] > img.px[i + 2]; };
    const lopen = Math.max(...open.filter((p) => p.x >= 0 && p.y >= 0 && p.x < img.w && p.y < img.h && green(p)).map((p) => lum(img, p.x, p.y)));
    const ratio = Number.isFinite(lopen) && lopen > 0 ? lfront / lopen : Infinity; /* no open cloth found: a failure, never a pass */
    // a native-scale crop of the base for the person reading the report
    const cx = Math.round(front.x) - 160, cy = Math.round(front.y) - 120;
    writePng(file.replace('.png', '-base.png'), cropImage(img, Math.max(0, cx), Math.max(0, cy), 320, 200));
    console.log(`     ${game} ${gpu} ${tag} ball at (${b.x.toFixed(3)}, ${b.z.toFixed(3)}): front ${lfront.toFixed(1)} open ${lopen.toFixed(1)} ratio ${ratio.toFixed(2)}  ${file.replace('.png', '-base.png')}`);
    worst = Math.max(worst, ratio), n++;
  }
  await h.command('cam off');
  return { worst, n };
}

for (const game of games) {
  for (const gpu of gpusArg()) {
    const h = await openCart(`${game}_auto`, { gpu, seed: null, tag: `ground-${game}-${gpu}` });
    try {
      await h.step(240);
      say(await atRest(h), `${game} ${gpu}: reached a table at rest`);
      // 1. the props
      const g = await h.command('ground');
      say(g.props >= 20 && g.items.length >= 20, `${game} ${gpu}: ${g.items.length} props in the check (of ${g.props})`);
      say(g.max_hover_mm <= 1.0, `${game} ${gpu}: nothing hovers: worst gap ${g.max_hover_mm.toFixed(2)} mm (${g.worst})`);
      writeFileSync(join(OUT, `${game}-${gpu}-ground.json`), JSON.stringify(g, null, 1));
      // 2. shadow contact, paused
      await h.command('pause 1');
      const c = await contact(h, game, gpu, 'contact');
      say(c.n >= 1 && c.worst < 0.6, `${game} ${gpu}: shadows touch the bases: ${c.n} ball(s), brightest by a base ${(c.worst * 100).toFixed(0)}% of open cloth (must be under 60%)`);
      // controls
      await h.command('raise Leg 0.05');
      const gr = await h.command('ground');
      say(gr.max_hover_mm > 1.0, `${game} ${gpu}: control (a leg raised 5 cm) fails as it must: worst gap ${gr.max_hover_mm.toFixed(1)} mm (${gr.worst})`);
      await h.command('raise Leg -0.05');
      for (const l of GAMES[game].lamps) await h.command(`set /root/Main/${l} shadow_bias -0.05`);
      const cb = await contact(h, game, gpu, 'control-bias');
      say(cb.worst >= 0.6, `${game} ${gpu}: control (shadow bias -0.05: shadows lifted off the bases) fails as it must: by a base ${(cb.worst * 100).toFixed(0)}% of open cloth`);
    } finally {
      await h.close();
    }
  }
}
console.log(failed ? `${failed} check(s) failed` : 'all grounding checks passed');
process.exit(failed ? 1 : 0);
