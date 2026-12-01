// The contrast check: every game's HUD text, measured on its own rendered frames through romdev, holds the kit's rule
// (games/common/boardkit/bk_contrast.h): 4.5:1 against what it sits on, 3:1 for large text (42 px and up at 1080
// lines: 24 CSS px at the couch).
//
//   node tests/contrast.mjs [game ...] [--gpu gl|webgpu] [--frames 600,1800] [--out out/contrast] [--carts DIR] [--env K=V,...] [--app APP] [--expect-fail]
//   (--env: more test switches for the run, with --app the game's own cart, whose menu reads them before its match
//   starts: --app lampline --env LAMPLINE_MAP=6,LAMPLINE_FAST=1 measures one of a game's maps)
//   node tests/contrast.mjs --selftest      (the self-test alone: no GPU)
//
// Each game's self-playing cart (<game>_auto, else the game's cart) runs with four CPU seats where the game takes
// them (its <GAME>_SEATS switch; two where it seats two), so every seat colour shows. At each frame of --frames the
// check takes the frame (romdev screenshot) and, without stepping, the kit's audit of that same frame (the debug
// field bk.contrast, bk_audit.h): where each text was drawn, in which colour and outline, at which size, and by
// which file and line. tests/lib/contrast.mjs finds each text's ground in the frame and its contrast ratio. A game
// fails on any text under the rule, and on a run where no text could be judged (a check that sees nothing).
// Pictures: <out>/<gpu>-<game>-f<frame>.png (with the HUD) and -scene.png (without); findings: <out>/<gpu>-<game>.json.
//
// Self-test (always, no GPU): a drawn frame with the blue seat's old ink on a dark band must fail, the same text in
// the kit's readable ink (bk_seat_ink) must pass. CONTROL on real frames: --expect-fail with --carts set to carts
// built before the fix (the blue seat's name on Kitamae's band) exits 0 only when the check fails them.
import { mkdirSync, readFileSync, existsSync, readdirSync, writeFileSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, cartPath, ROOT } from './lib/romdev.mjs';
import { hex, measureFrame, measureText, measureScene, sceneControls, TEXT_CONTRAST, SCENE } from './lib/contrast.mjs';
import { readImage } from '../deps/cartwheel-engine/tools/lib/png.mjs';

const argv = process.argv.slice(2);
const VALUED = new Set(['--gpu', '--frames', '--out', '--carts', '--env', '--app']);
const opt = (k, d) => { const i = argv.indexOf(k); return i >= 0 ? argv[i + 1] : d; };
const GPU = opt('--gpu', 'gl');
const FRAMES = opt('--frames', '600,1800').split(',').map(Number);
const OUT = resolve(ROOT, opt('--out', 'out/contrast'));
const EXPECT_FAIL = argv.includes('--expect-fail');
// --carts DIR: another build's carts (the old carts of the control): the same as BG_CART_DIR, which a remote job may not carry
if (argv.includes('--carts')) process.env.BG_CART_DIR = opt('--carts');
const ALL = readFileSync(join(ROOT, 'games.txt'), 'utf8').split('\n').map((l) => l.trim().split(/\s+/)[0]).filter((l) => l && !l.startsWith('#'));
// scenes being reworked by another hand right now: measured and reported, not judged
const SCENE_SKIP = new Set((process.env.CONTRAST_SCENE_SKIP || '').split(',').filter(Boolean));
const games = argv.filter((a, i) => !a.startsWith('--') && !VALUED.has(argv[i - 1]));

// ---- self-test: the measurement on a frame drawn here ----
function selftest() {
  const W = 240, H = 48, rgba = new Uint8Array(W * H * 4);
  const paint = (ink) => {
    for (let i = 0; i < W * H; i++) rgba.set([30, 23, 17, 255], i * 4);           // the dark band
    for (let x = 12; x < 228; x += 9) for (let y = 12; y < 36; y++)                 // strokes of letters
      for (let k = 0; k < 3; k++) rgba.set([...ink.map((v) => Math.round(v * 255)), 255], (y * W + x + k) * 4);
    return { w: W, h: H, rgba };
  };
  const rec = (c) => ({ box: [0, 0, 1, 1], px: 32, c: [...c, 1], o: [0, 0, 0, 0], ow: 0, t: 'Indigo builds a house', at: 'selftest' });
  const old = [0x3a / 255, 0x6a / 255, 0xd8 / 255], lifted = [0x4c / 255, 0x88 / 255, 0xe2 / 255]; // bk_seat_ink on this band
  const a = measureText(paint(old), rec(old)), b = measureText(paint(lifted), rec(lifted));
  const okA = a.ok === false, okB = b.ok === true;
  console.log(`${okA ? 'CONTROL' : 'FAIL'} self-test: the old blue ink on the dark band measures ${a.ratio?.toFixed(2)}:1 (under ${TEXT_CONTRAST})${okA ? ': caught' : ': NOT caught'}`);
  console.log(`${okB ? 'ok  ' : 'FAIL'} self-test: the readable blue ink measures ${b.ratio?.toFixed(2)}:1`);
  // the scene: a drawn table (a warm board, light and dark pieces on it) passes; darkened and flattened it must fail
  const SW = 480, SH = 270, t = new Uint8Array(SW * SH * 4);
  for (let y = 0; y < SH; y++) for (let x = 0; x < SW; x++) {
    const grain = 12 * Math.sin(y * 0.7 + Math.sin(x * 0.05) * 3);
    let c = [150 + grain, 110 + grain, 70 + grain];
    const px = x % 60, py = y % 54;
    if ((px - 30) ** 2 + (py - 27) ** 2 < 14 ** 2) c = ((x / 60 + y / 54) | 0) % 2 ? [235, 228, 210] : [40, 34, 30];
    t.set([...c.map((v) => Math.max(0, Math.min(255, Math.round(v)))), 255], (y * SW + x) * 4);
  }
  const table = { w: SW, h: SH, rgba: t }, good = measureScene(table), ctl = sceneControls(table);
  const okS = good.ok, okD = !ctl.dark.ok, okF = !ctl.flat.ok;
  console.log(`${okS ? 'ok  ' : 'FAIL'} self-test: a drawn table passes the scene check (L* ${good.meanL.toFixed(1)}, range ${good.range.toFixed(1)}, standout ${(good.standout * 100).toFixed(1)}%)`);
  console.log(`${okD ? 'CONTROL' : 'FAIL'} self-test: the table darkened fails (${ctl.dark.fails.join(', ') || 'passed'})${okD ? ': caught' : ''}`);
  console.log(`${okF ? 'CONTROL' : 'FAIL'} self-test: the table flattened (pieces blending in) fails (${ctl.flat.fails.join(', ') || 'passed'})${okF ? ': caught' : ''}`);
  return okA && okB && okS && okD && okF;
}
if (!selftest()) process.exit(1);
if (argv.includes('--selftest')) process.exit(0);

if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'contrast', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
mkdirSync(OUT, { recursive: true });

// the game's seats switch and how many it seats
function seatsFor(game) {
  const dir = join(ROOT, 'games', game, 'src');
  let name = null;
  for (const f of readdirSync(dir).filter((f) => f.endsWith('.c'))) {
    const m = /"([A-Z][A-Z0-9_]*_SEATS)"/.exec(readFileSync(join(dir, f), 'utf8'));
    if (m) { name = m[1]; break; }
  }
  const two = new Set(['kitdemo', 'tramontane']);
  return name ? `${name}=${two.has(game) ? 'c1,c1' : 'c1,c1,c1,c1'}` : '';
}

function decodeField(v) {
  if (v == null) return null;
  let s = v;
  if (Array.isArray(v)) s = Buffer.from(v).toString('utf8');
  else if (typeof v === 'object' && typeof v.hex === 'string') s = Buffer.from(v.hex, 'hex').toString('utf8'); // romdev's raw bytes (text it cannot show as a string)
  else if (typeof v === 'object') s = v.text ?? v.string ?? JSON.stringify(v);
  if (typeof s === 'string' && /^[0-9a-f]+$/i.test(s) && s.length % 2 === 0 && !s.startsWith('{')) s = Buffer.from(s, 'hex').toString('utf8');
  s = String(s);
  const z = s.indexOf('\0');
  return JSON.parse(z >= 0 ? s.slice(0, z) : s);
}

let failedGames = 0;
const summary = [];
for (const game of games.length ? games : ALL) {
  const app = opt('--app', existsSync(cartPath(`${game}_auto`)) ? `${game}_auto` : game);
  const found = new Map();
  let judged = 0, hidden = 0, minRatio = Infinity, minAt = '', faces = null;
  const scenes = [], sceneBroken = [];
  let h;
  try {
    h = await openCart(app, { gpu: GPU, tag: `contrast-${game}` });
    const seats = seatsFor(game);
    const extra = opt('--env', '').split(',').filter(Boolean).join(' ');
    await h.command(`env BK_CONTRAST_AUDIT=1${seats ? ' ' + seats : ''}${extra ? ' ' + extra : ''}`);
    for (const f of FRAMES) {
      if (f > h.frame) await h.step(f - h.frame);
      const png = join(OUT, `${GPU}-${game}-f${f}.png`);
      await h.shot(png);
      const audit = decodeField(await h.read('bk.contrast'));
      if (!audit || !Array.isArray(audit.texts)) throw new Error(`no bk.contrast audit at frame ${f} (a cart built before the kit's audit?)`);
      const rows = measureFrame(readImage(png), audit);
      for (const r of rows) {
        if (r.skip) { if (r.skip === 'hidden') hidden++; continue; }
        judged++;
        if (r.ratio < minRatio) minRatio = r.ratio, minAt = `${r.text} (${r.at})`;
        const key = `${r.at}|${r.fill}|${r.ground}`;
        if (!r.ok && (!found.has(key) || found.get(key).ratio > r.ratio)) found.set(key, { ...r, frame: f });
      }
      // the scene: the same moment with the HUD hidden (two frames on)
      await h.command('env BK_NO_HUD=1');
      await h.step(1);
      const spng = join(OUT, `${GPU}-${game}-f${f}-scene.png`);
      await h.shot(spng);
      await h.command('env BK_NO_HUD=0');
      const simg = readImage(spng), sc = measureScene(simg), ctl = sceneControls(simg);
      scenes.push({ frame: f, meanL: +sc.meanL.toFixed(1), range: +sc.range.toFixed(1), standout: +(sc.standout * 100).toFixed(1), fails: sc.fails });
      if (ctl.dark.ok || ctl.flat.ok) sceneBroken.push(`frame ${f}: the ${ctl.dark.ok ? 'darkened' : 'flattened'} control passed`);
    }
    // (a cart built before the face audit has no such field: its faces are not judged)
    const faceAudit = await h.read('bk.faces').then(decodeField, (e) => { if (/not found/.test(e.message)) return null; throw e; });
    if (faceAudit) faces = faceAudit;
  } catch (e) {
    console.log(`FAIL ${game}: ${e.message}`);
    failedGames++;
    summary.push({ game, error: e.message });
    if (h) await h.close();
    continue;
  }
  await h.close();
  const fails = [...found.values()].sort((a, b) => a.ratio - b.ratio);
  const row = { game, app, gpu: GPU, frames: FRAMES, judged, hidden, minRatio: +minRatio.toFixed(2), minAt, fails, scenes, faces };
  summary.push(row);
  writeFileSync(join(OUT, `${GPU}-${game}.json`), JSON.stringify(row, null, 1));
  if (!judged) { failedGames++; console.log(`FAIL ${game}: no HUD text could be judged on ${FRAMES.join(', ')} (${hidden} hidden)`); continue; }
  const sceneLine = scenes.map((x) => `f${x.frame} L*${x.meanL} range ${x.range} standout ${x.standout}%`).join('; ');
  const sceneFails = scenes.filter((x) => x.fails.length);
  if (sceneBroken.length) { failedGames++; console.log(`FAIL ${game}: the scene check cannot fail here: ${sceneBroken.join('; ')}`); }
  if (sceneFails.length && !SCENE_SKIP.has(game)) { failedGames++; console.log(`FAIL ${game} scene: ${sceneFails.map((x) => `frame ${x.frame}: ${x.fails.join(', ')}`).join('; ')}`); }
  console.log(`     scene ${sceneLine}${SCENE_SKIP.has(game) ? ' (reported, not judged)' : ''}`);
  const faceFails = faces?.fails || [];
  if (faceFails.length) {
    failedGames++;
    console.log(`FAIL ${game} faces: ${faceFails.length} face text(s) under the rule (${faces.judged} judged, ${faces.unknown} on art)`);
    for (const e of faceFails.slice(0, 12)) console.log(`     ${e.ratio.toFixed(2)}:1 < ${e.need} "${e.t}" ${hex(e.fg)} on ${hex(e.bg)} at ${e.at}`);
  } else if (faces) console.log(`     faces: ${faces.judged} face texts judged, all reach the rule (${faces.unknown} on art, not judged)`);
  if (fails.length) {
    failedGames++;
    console.log(`FAIL ${game}: ${fails.length} text colour(s) under the rule (${judged} judged); lowest ${minRatio.toFixed(2)}:1`);
    for (const r of fails.slice(0, 20)) console.log(`     ${r.ratio.toFixed(2)}:1 < ${r.need} "${r.text}" ${r.fill} on ${r.ground}${r.outlined ? ' (outline)' : ''} ${r.px.toFixed(0)} px at ${r.at}, frame ${r.frame}`);
  } else console.log(`ok   ${game}: ${judged} texts judged, lowest ${minRatio.toFixed(2)}:1 ("${minAt}")`);
}
writeFileSync(join(OUT, `${GPU}-summary.json`), JSON.stringify(summary, null, 1));
if (EXPECT_FAIL) {
  const caught = failedGames > 0 && summary.some((s) => s.fails && s.fails.length);
  console.log(caught ? `CONTROL contrast on the old carts: caught (${failedGames} game(s) failed)` : 'FAIL CONTROL not caught: the old carts passed the contrast check');
  process.exit(caught ? 0 : 1);
}
process.exit(failedGames ? 1 : 0);
