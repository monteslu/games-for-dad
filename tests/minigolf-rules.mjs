// minigolf-rules.mjs: the port's putting physics against the original Lua cart, headless.
//
//   node tests/minigolf-rules.mjs
//
// Builds tests/minigolf-sim.c with games/minigolf/src/{sim.c,holes_data.c} against the SDK's Box3D and replays
// every putt in tests/minigolf-reference.json (recorded from the original cart through romdev by
// games/minigolf/tools/capture-reference.mjs) in the original's own collider mode. A putt passes when:
//   - it drops in the cup in both, or in neither;
//   - it comes to rest within REST_TOL cart px of where the original's ball stopped;
//   - every sampled point of the original's path lies within PATH_TOL px of the port's path (same route).
// Then the shipped mode's deliberate fixes (games/minigolf/src/sim.c header) are checked on putts that meet them.
// CONTROLS that must fail: the same replay with MG_PERTURB=1.2 (the ball's linear damping x1.2) must miss on
// most putts, and a deliberate-fix putt replayed in the original's mode must NOT show the fix.
import { execFileSync, spawnSync } from 'node:child_process';
import { mkdirSync, readFileSync, existsSync } from 'node:fs';
import { dirname, join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';

const ROOT = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const SDK = join(ROOT, 'deps/cartwheel-sdk/linux-x64');
const BOX3D_INC = join(SDK, 'deps/box3d/include');
const BOX3D_LIB = join(SDK, 'lib/libbox3d.a');
for (const p of [BOX3D_INC, BOX3D_LIB]) if (!existsSync(p)) { console.error(`missing ${p}: run scripts/fetch-deps.sh`); process.exit(2); }
const OUT = join(ROOT, 'build/minigolf-sim');
mkdirSync(OUT, { recursive: true });
const BIN = join(OUT, 'minigolf-sim');
const SRC = join(ROOT, 'games/minigolf/src');
execFileSync('cc', ['-O2', '-std=c11', '-I', SRC, '-I', BOX3D_INC, join(ROOT, 'tests/minigolf-sim.c'), join(SRC, 'sim.c'),
  join(SRC, 'holes_data.c'), BOX3D_LIB, '-lm', '-lpthread', '-o', BIN], { stdio: 'inherit' });

const ref = JSON.parse(readFileSync(join(ROOT, 'tests/minigolf-reference.json'), 'utf8')).shots;
const REST_TOL = 3, PATH_TOL = 3; // the recording is screen pixels unprojected: about a pixel of noise

function run(lines, env = {}) {
  const r = spawnSync(BIN, [], { input: lines.join('\n') + '\n', env: { ...process.env, ...env }, encoding: 'utf8', maxBuffer: 1 << 28 });
  if (r.status !== 0) throw new Error(`minigolf-sim exited ${r.status}: ${r.stderr}`);
  return r.stdout.trim().split('\n').map((l) => {
    const v = l.split(' ').map(Number);
    const n = v[9];
    const path = [];
    for (let i = 0; i < n; i++) path.push([v[10 + i * 2], v[11 + i * 2]]);
    return { hole: v[0], sunk: v[1] === 1, water: v[2], x: v[3], y: v[4], strike: [v[5], v[6]], afterWater: [v[7], v[8]], path };
  });
}
function distToPath(p, path) {
  let best = Infinity;
  for (let i = 0; i + 1 < path.length; i++) {
    const [ax, ay] = path[i], [bx, by] = path[i + 1];
    const ex = bx - ax, ey = by - ay, l2 = ex * ex + ey * ey;
    const t = l2 > 0 ? Math.max(0, Math.min(1, ((p[0] - ax) * ex + (p[1] - ay) * ey) / l2)) : 0;
    best = Math.min(best, Math.hypot(ax + ex * t - p[0], ay + ey * t - p[1]));
  }
  if (path.length === 1) best = Math.hypot(path[0][0] - p[0], path[0][1] - p[1]);
  return best;
}
function compare(r, s) {
  const last = r.path[r.path.length - 1];
  const sunkRef = r.sunkAt >= 0;
  const why = [];
  if (sunkRef !== s.sunk) why.push(`cup: original ${sunkRef ? 'sank' : 'missed'}, port ${s.sunk ? 'sank' : 'missed'}`);
  const rest = Math.hypot(last[0] - s.x, last[1] - s.y);
  if (!sunkRef && !s.sunk && rest > REST_TOL) why.push(`rests ${rest.toFixed(1)}px from the original (${last} vs ${s.x},${s.y})`);
  const full = [[...s.path[0]], ...s.path, [s.x, s.y]];
  let worst = 0;
  for (const p of r.path.slice(0, sunkRef ? -1 : undefined)) worst = Math.max(worst, distToPath(p, full));
  if (worst > PATH_TOL) why.push(`path strays ${worst.toFixed(1)}px from the original's`);
  return { ok: why.length === 0, why, rest, worst };
}

let failed = 0;
const check = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; };

// ── 1. every recorded putt, in the original's collider mode ──
const lines = ref.map((r) => `${r.hole} ${r.angle} ${r.pull} 0`);
const got = run(lines);
let pass = 0;
const misses = [];
let worstRest = 0, worstPath = 0;
for (let i = 0; i < ref.length; i++) {
  const c = compare(ref[i], got[i]);
  if (c.ok) pass++;
  else misses.push(`hole ${ref[i].hole} ${ref[i].shot}: ${c.why.join('; ')}`);
  if (!(ref[i].sunkAt >= 0)) worstRest = Math.max(worstRest, c.rest);
  worstPath = Math.max(worstPath, c.worst);
}
for (const m of misses) console.log(`     ${m}`);
const sunk = ref.filter((r) => r.sunkAt >= 0).length;
check(misses.length === 0, `${pass}/${ref.length} recorded putts land where the original's land (${sunk} of them in the cup; worst rest ${worstRest.toFixed(1)}px, worst path ${worstPath.toFixed(1)}px; limits ${REST_TOL}/${PATH_TOL}px)`);

// ── 2. CONTROL: a ball with 20% more drag must not match ──
const pert = run(lines, { MG_PERTURB: '1.2' });
let pertPass = 0;
for (let i = 0; i < ref.length; i++) if (compare(ref[i], pert[i]).ok) pertPass++;
check(pertPass < ref.length * 0.5, `CONTROL: with the ball's damping x1.2 only ${pertPass}/${ref.length} putts still match (must be under half)`);

// ── 3. the shipped mode's fixes, each on putts that meet them, with the original's mode as the control ──
const shipped = run(ref.map((r) => `${r.hole} ${r.angle} ${r.pull} 1`));
const same = shipped.filter((s, i) => Math.hypot(s.x - got[i].x, s.y - got[i].y) < 1 && s.sunk === got[i].sunk).length;
check(same > ref.length * 0.4, `shipped: ${same}/${ref.length} recorded putts land as in the original's mode (the fixes change only putts that meet them)`);

// the layouts, read back from the generated C (role, kind, x, y, ..., p0, pn)
const csrc = readFileSync(join(SRC, 'holes_data.c'), 'utf8');
const pts = csrc.slice(csrc.indexOf('golf_points[] = {'), csrc.indexOf('};')).match(/-?\d+(\.\d+)?(e-?\d+)?f/g).map(parseFloat);
const holes = [...csrc.matchAll(/\{ (\d+), (\d+) \},/g)].map((m) => [+m[1], +m[2]]);
const ents = [...csrc.matchAll(/\{ (GE_\w+), (GK_\w+), ([^}]*) \}/g)].map((m) => {
  const v = m[3].split(',').map((x) => parseFloat(x));
  return { role: m[1], kind: m[2], x: v[0], y: v[1], p0: v[5], pn: v[6] };
});
check(holes.length === 22 && ents.length === holes.reduce((a, h) => a + h[1], 0), `read back 22 holes and ${ents.length} pieces from holes_data.c`);
const teeOf = (h) => ents.slice(holes[h - 1][0], holes[h - 1][0] + holes[h - 1][1]).find((e) => e.role === 'GE_TEE');

// polygon ponds: putts from the tee straight at each one's middle
const pondShots = [];
for (let h = 1; h <= 22; h++) {
  const tee = teeOf(h);
  for (const e of ents.slice(holes[h - 1][0], holes[h - 1][0] + holes[h - 1][1])) {
    if (e.role !== 'GE_WATER' || e.kind !== 'GK_POLY') continue;
    let cx = 0, cy = 0;
    for (let k = 0; k < e.pn; k++) cx += pts[2 * (e.p0 + k)] / e.pn, cy += pts[2 * (e.p0 + k) + 1] / e.pn;
    const ang = Math.atan2(e.y + cy - tee.y, e.x + cx - tee.x);
    for (const pull of [140, 220, 300]) pondShots.push(`${h} ${ang} ${pull}`);
  }
}
const pondF = run(pondShots.map((l) => l + ' 0')), pondS = run(pondShots.map((l) => l + ' 1'));
const splashNow = pondS.filter((s, i) => s.water > 0 && pondF[i].water === 0).length;
const lostSplash = pondS.filter((s, i) => s.water === 0 && pondF[i].water > 0).length;
check(splashNow > 0 && lostSplash === 0, `shipped: ${splashNow}/${pondShots.length} putts at polygon ponds splash that rolled across in the original's mode (CONTROL: the original's mode lets them across); none splashes less`);

// water replays from where the putt was struck: a short first putt, then one into the water from there
let replay = null;
for (let i = 0; i < ref.length && !replay; i++) {
  if (shipped[i].water === 0) continue;
  for (const pre of [40, 60, 80]) {
    const line = `${ref[i].hole} ${ref[i].angle} ${ref[i].pull} 1 ${ref[i].angle} ${pre}`;
    const [s] = run([line]);
    if (s.water > 0 && Math.hypot(s.strike[0] - teeOf(ref[i].hole).x, s.strike[1] - teeOf(ref[i].hole).y) > 20) {
      replay = { i, line, s, f: run([line.replace(' 1 ', ' 0 ')])[0] };
      break;
    }
  }
}
if (!replay) check(false, 'found a putt into water from off the tee');
else {
  const { s, f, i } = replay;
  const tee = teeOf(ref[i].hole);
  // after the splash the ball rests where it was struck (the first frame after the water event holds it there)
  const restAt = s.path[s.path.findIndex((p, k) => k > 0 && Math.hypot(p[0] - s.strike[0], p[1] - s.strike[1]) < 0.5)];
  check(!!restAt, `shipped: hole ${ref[i].hole}, water replays from where the putt was struck (${s.strike.map((v) => v.toFixed(0))}), not the tee (${tee.x},${tee.y})`);
  const atTee = f.water > 0 && f.path.some((p) => Math.hypot(p[0] - tee.x, p[1] - tee.y) < 0.5);
  check(atTee, `CONTROL: the original's mode puts that ball back on the tee`);
}

console.log(failed ? `\n${failed} check(s) failed` : '\nall minigolf sim checks passed');
process.exit(failed ? 1 : 0);
