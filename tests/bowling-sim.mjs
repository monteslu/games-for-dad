#!/usr/bin/env node
// bowling's alley without a window: the rack fits the boards, pin action works, aim matters, the hook curves the way
// the meter says by about the amount the original asked for, and the pinsetter leaves what stood where it stood.
//
//   rack        arithmetic on games/bowling/src/bowl.h: the corner pins stand on the boards (the original once had
//               them 16px over the gutter). Control: the same arithmetic at the original's old LANE_W 300 must fail.
//   pin action  bowling_simcheck rolls eight full-power straight balls across the rack. A ball can touch three or four
//               pins; a pocket hit must take 7+, an edge hit 3+, and not every aim may strike (aim that cannot miss
//               is aim that does not matter). Control: bowling_simcheck_nopins (pins pass through each other) must
//               fail the same rule.
//   hook        a full curve from a centre line at full power lands 90-130px off at the head pin (the original's
//               stated aim: about 110, a big arc that finishes on the boards), right goes right (-x), left goes +x,
//               mirror images, and a straight ball stays straight.
//   pinsetter   after a ball that leaves pins standing: every standing pin is back where it stood (within 4px,
//               upright), every fallen one swept away; after a fresh rack all ten stand on their spots.
//   determinism two runs give the same world hash.
//
//   node tests/bowling-sim.mjs [--bin <dir with bowling_simcheck>]
import { execFileSync } from 'node:child_process';
import { readFileSync, existsSync, readdirSync, statSync } from 'node:fs';
import { join, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';

const ROOT = join(dirname(fileURLToPath(import.meta.url)), '..');
function findBin(name) {
  const i = process.argv.indexOf('--bin');
  if (i > 0) return join(process.argv[i + 1], name);
  const walk = (d, depth) => {
    if (depth > 4 || !existsSync(d)) return null;
    for (const e of readdirSync(d)) {
      const p = join(d, e);
      if (e === name && statSync(p).isFile()) return p;
      if (statSync(p).isDirectory()) { const r = walk(p, depth + 1); if (r) return r; }
    }
    return null;
  };
  const r = walk(join(ROOT, 'build/native'), 0);
  if (!r) throw new Error(`${name} not found: build it (scripts/build.sh ${name}) or pass --bin`);
  return r;
}

const fails = [];
const ok = (m) => console.log('ok: ' + m);

// ── the rack, from the game's own numbers ───────────────────────────────
const H = readFileSync(join(ROOT, 'games/bowling/src/bowl.h'), 'utf8');
const def = (n) => {
  const m = H.match(new RegExp(`^#define\\s+${n}\\s+\\(?([0-9.]+)f?`, 'm'));
  if (!m) throw new Error(`${n} not found in bowl.h`);
  return parseFloat(m[1]);
};
const rackFits = (laneW) => {
  const outer = 1.5 * def('BW_PIN_SPACING') + def('BW_PIN_R');
  return { outer, half: laneW / 2, fits: outer < laneW / 2 };
};
const rack = rackFits(def('BW_LANE_W'));
if (!rack.fits) fails.push(`rack: the corner pins reach ${rack.outer}px against a half-width of ${rack.half}`);
else ok(`rack: the corner pins' outer edge at ${rack.outer}px, inside the lane's ${rack.half}`);
if (rackFits(300).fits) fails.push('rack control: LANE_W 300 (corner pins over the gutter) passed');
else ok('rack control: LANE_W 300 fails as it must');

// ── the simulation ──────────────────────────────────────────────────────
const run = (bin) => execFileSync(bin, { encoding: 'utf8' }).trim().split('\n').map((l) => JSON.parse(l));
const pinRule = (rows) => {
  const aims = rows.filter((r) => r.kind === 'aim');
  const bad = [];
  for (const r of aims.filter((r) => /pocket|slight/.test(r.label))) if (r.down < 7) bad.push(`${r.label}: ${r.down} pins (a pocket hit should take 7+)`);
  for (const r of aims.filter((r) => /edge/.test(r.label))) if (r.down < 3) bad.push(`${r.label}: ${r.down} pins (an edge hit should take 3+)`);
  if (aims.every((r) => r.down === 10)) bad.push('every aim struck: aim does not matter');
  return { aims, bad };
};
const bin = findBin('bowling_simcheck');
const rows = run(bin);
const pa = pinRule(rows);
console.log('  aim             at pins  down');
for (const r of pa.aims) console.log(`  ${r.label.padEnd(15)} ${String(r.x_at_pins).padStart(7)}  ${String(r.down).padStart(4)}`);
if (pa.bad.length) fails.push(...pa.bad.map((b) => 'pin action: ' + b));
else ok('pin action: pocket hits take 7+, edge hits 3+, and aim matters');
const ctl = pinRule(run(findBin('bowling_simcheck_nopins')));
if (!ctl.bad.length) fails.push('pin action control (pins pass through each other) passed: the rule cannot see pin action');
else ok(`pin action control fails as it must (${ctl.bad.length} rules broken)`);

const hooks = rows.filter((r) => r.kind === 'hook' && r.power === undefined);
const h = (s) => hooks.find((r) => r.spin === s);
const right = h(1), left = h(-1), straight = h(0);
if (!(right.x_at_pins <= -90 && right.x_at_pins >= -130)) fails.push(`hook: a full right curve landed ${right.x_at_pins}px (wanted -90..-130)`);
else ok(`hook: a full right curve lands ${right.x_at_pins}px at the head pin`);
if (Math.abs(left.x_at_pins + right.x_at_pins) > 2) fails.push(`hook: left (${left.x_at_pins}) and right (${right.x_at_pins}) are not mirror images`);
else ok(`hook: the left curve mirrors it (${left.x_at_pins}px)`);
if (right.gutter || left.gutter) fails.push('hook: a full curve from the centre went into the gutter');
if (Math.abs(straight.x_at_pins) > 1) fails.push(`hook: a straight ball drifted ${straight.x_at_pins}px`);
else ok('hook: a straight ball stays straight');

const dw = rows.find((r) => r.kind === 'cycle' && r.rack === 'deadwood');
if (dw.stood === 0 || dw.down === 10) fails.push('pinsetter: the check ball left nothing standing; aim it wider');
if (dw.still !== dw.stood || dw.moved) fails.push(`pinsetter: ${dw.moved} of ${dw.stood} standing pins were moved (worst ${dw.worst_px}px)`);
else ok(`pinsetter: all ${dw.stood} standing pins set back where they stood (worst ${dw.worst_px}px), lifted ${dw.max_lift}px clear of the rake`);
if (dw.gone !== dw.down || dw.left) fails.push(`pinsetter: ${dw.gone} of ${dw.down} fallen pins swept (${dw.left} left on the deck)`);
else ok(`pinsetter: all ${dw.down} fallen pins swept away`);
const nr = rows.find((r) => r.kind === 'cycle' && r.rack === 'new');
if (nr.spotted !== 10) fails.push(`pinsetter: a fresh rack has ${nr.spotted} of 10 pins on their spots`);
else ok('pinsetter: a fresh rack stands all ten on their spots');

const again = run(bin).find((r) => r.kind === 'hash');
const first = rows.find((r) => r.kind === 'hash');
if (again.hash !== first.hash) fails.push(`determinism: two runs hashed ${first.hash} and ${again.hash}`);
else ok(`determinism: the same world hash twice (${first.hash})`);

if (fails.length) {
  console.error('FAIL:\n  ' + fails.join('\n  '));
  process.exit(1);
}
