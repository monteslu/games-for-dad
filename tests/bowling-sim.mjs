#!/usr/bin/env node
// bowling's alley without a window: the rack fits the boards, pin action works, aim matters, the hook curves the way
// the meter says at every power, and the pinsetter leaves what stood where it stood.
//
//   rack        arithmetic on games/bowling/src/bowl.h: the corner pins stand on the boards (the original once had
//               them 16px over the gutter). Control: the same arithmetic at the original's old LANE_W 300 must fail.
//   pin action  bowling_simcheck rolls eight full-power straight balls across the rack. A ball can touch three or four
//               pins; a pocket hit must take 7+, an edge hit 3+, and not every aim may strike (aim that cannot miss
//               is aim that does not matter). Control: bowling_simcheck_nopins (pins pass through each other) must
//               fail the same rule.
//   hook        the original's hook at full power (tests/bowling-hook.mjs holds it to the original cart's paths; this
//               is the quick check without a window): a full curve from a centre line swings hard the way the meter
//               says (right to -x, left to +x, more than 120 px by the head pin), mirror images; a straight ball stays
//               straight. Control: BOWLING_HOOK=force020 (the push-only hook) must fail it.
//   meter       the curve always follows the meter (bowl.h): centred curves of every strength both ways, at powers
//               from 0.35 to 0.95, each go sideways the meter's way from the release to the pins, never into the far
//               gutter, and reach the pins; at 0.75 and 0.5 no further than the same curve at full power; a throw too
//               weak to reach the pins (0.15 to 0.3) drifts less than 1 px the wrong way. Control:
//               BOWLING_HOOK_ORIGINAL_LOW=1 (the original's hook at every power, whose slower curves run into the far
//               gutter) must fail it.
//   pinsetter   after a ball that leaves pins standing: every standing pin is back where it stood (within 4px,
//               upright), every fallen one swept away; after a fresh rack all ten stand on their spots.
//   determinism two runs give the same world hash.
//
//   node tests/bowling-sim.mjs [--bin <dir with bowling_simcheck>]
import { execFileSync } from 'node:child_process';
import { readFileSync, existsSync, readdirSync, statSync } from 'node:fs';
import { join, dirname } from 'node:path';
import { hookTravel, meterRule } from './lib/bowling-shots.mjs';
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

const hookRule = (rows) => {
  const hooks = rows.filter((r) => r.kind === 'hook' && r.power === undefined);
  const h = (s) => hooks.find((r) => r.spin === s);
  const right = h(1), left = h(-1), straight = h(0);
  const bad = [], good = [];
  const rx = right.x_at_pins, lx = left.x_at_pins;
  if (!(rx < -120)) bad.push(`a full right curve reached ${rx}px (wanted beyond -120)`); else good.push(`a full right curve swings to ${rx}px`);
  if (Math.abs(lx + rx) > 2) bad.push(`left (${lx}) and right (${rx}) are not mirror images`); else good.push(`the left mirrors it (${lx}px)`);
  if (Math.abs(straight.x_at_pins) > 1) bad.push(`a straight ball drifted ${straight.x_at_pins}px`); else good.push('a straight ball stays straight');
  return { bad, good };
};
const hr = hookRule(rows);
if (hr.bad.length) fails.push(...hr.bad.map((b) => 'hook: ' + b)); else hr.good.forEach((g) => ok('hook: ' + g));
const hctl = hookRule(execFileSync(bin, { encoding: 'utf8', env: { ...process.env, BOWLING_HOOK: 'force020' } }).trim().split('\n').map((l) => JSON.parse(l)));
if (!hctl.bad.length) fails.push('hook control (the push-only hook) passed: the rule cannot see the hook');
else ok(`hook control (the push-only hook) fails as it must (${hctl.bad[0]})`);

// ── the curve follows the meter, at every power ─────────────────────────
const throwPath = (power, spin, env = {}) => {
  const out = execFileSync(bin, ['path', '0', String(power), String(spin)], { encoding: 'utf8', env: { ...process.env, ...env } });
  const path = [];
  for (const l of out.trim().split('\n')) {
    const w = l.split(' ');
    if (w[0] === 'BP') path.push({ n: +w[1], x: +w[2], y: +w[3], z: +w[4] });
  }
  return hookTravel(path, 0);
};
const SPINS = [1, 0.5, 0.2, -0.2, -0.5, -1];
const meterCheck = (env) => {
  const bad = [], table = [];
  const full = Object.fromEntries(SPINS.map((sp) => [sp, throwPath(1, sp, env)]));
  for (let p = 0.15; p <= 0.951; p += 0.05) {
    const power = +p.toFixed(2), row = [];
    for (const sp of SPINS) {
      const t = throwPath(power, sp, env);
      row.push(t);
      const tag = `power ${power} curve ${sp}`;
      if (power < 0.35) {
        if (-Math.sign(sp) * t.dx < -1) bad.push(`${tag}: drifted ${t.dx} px against the meter`);
        bad.push(...meterRule(t, sp).filter((m) => /far gutter/.test(m)).map((m) => `${tag}: ${m}`));
        continue;
      }
      bad.push(...meterRule(t, sp).map((m) => `${tag}: ${m}`));
      if (t.ends === 'stopped') bad.push(`${tag}: stopped at z ${t.z}, short of the pins`);
      if ((power === 0.75 || power === 0.5) && Math.abs(t.dx) > Math.abs(full[sp].dx) + 1)
        bad.push(`${tag}: ${t.dx} px, further than the same curve at full power (${full[sp].dx} px)`);
    }
    table.push({ power, row });
  }
  return { bad, table };
};
const mc = meterCheck();
console.log('  meter: sideways px from the release to the pins (G: into the gutter, s: stopped short), by curve ' + SPINS.join(' '));
for (const { power, row } of mc.table)
  console.log(`  ${power.toFixed(2)}  ` + row.map((t) => `${t.dx.toFixed(0)}${t.ends === 'gutter' ? 'G' : t.ends === 'stopped' ? 's' : ''}`.padStart(7)).join(''));
if (mc.bad.length) fails.push(...mc.bad.map((b) => 'meter: ' + b));
else ok(`meter: ${mc.table.length * SPINS.length} centred curves from 0.15 to 0.95 power follow the meter, never into the far gutter`);
const mctl = meterCheck({ BOWLING_HOOK_ORIGINAL_LOW: '1' });
if (!mctl.bad.length) fails.push('meter control (the original hook at every power) passed: the rule cannot see a curve against the meter');
else ok(`meter control (the original hook at every power) fails as it must (${mctl.bad.length} failures, e.g. ${mctl.bad[0]})`);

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
