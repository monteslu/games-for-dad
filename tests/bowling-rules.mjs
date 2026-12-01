#!/usr/bin/env node
// bowling's scoring and the order of balls, against a scorer written here from the rules (not from the game's code).
//
// Checking the cart's score against the cart's score proves nothing, so this file keeps its own scorer, and that
// scorer is itself checked against the canonical games (300, 150, 0, 90 and the classic sheets) before it judges
// anything: an oracle that is wrong fails correct code and passes broken code with nothing to say which.
//
// Then the C rules (games/bowling/tools/rules_check.c over src/rules.c) score the canonical games and 2000 random
// games played ball by ball (the frame and ball order, fill balls in the tenth, the rack the pinsetter is told to
// set), and every total, frame total and sheet mark must match.
//
// Control: bowling_rules_check_broken (a strike's bonus forgets its second ball) must fail.
//
//   node tests/bowling-rules.mjs [--bin <dir with bowling_rules_check>]
import { execFileSync } from 'node:child_process';
import { existsSync, readdirSync, statSync } from 'node:fs';
import { join, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';

const ROOT = join(dirname(fileURLToPath(import.meta.url)), '..');

function findBin(name) {
  const i = process.argv.indexOf('--bin');
  if (i > 0) return join(process.argv[i + 1], name);
  for (const c of [join(ROOT, 'build/native/games/bowling', name), join(ROOT, 'build/native/bowling', name)]) if (existsSync(c)) return c;
  // anywhere under build/native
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

// ── the oracle: ten-pin scoring from the rules ──────────────────────────
function oracle(rolls) {
  const frames = Array(10).fill(-1);
  const marks = Array.from({ length: 10 }, () => ['', '', '']);
  let total = 0, i = 0;
  const m = (v) => (v === 10 ? 'X' : v === 0 ? '-' : String(v));
  for (let f = 0; f < 10 && i < rolls.length; f++) {
    const a = rolls[i], b = rolls[i + 1], c = rolls[i + 2];
    if (f < 9) {
      if (a === 10) {
        marks[f][0] = 'X';
        total += 10 + (b ?? 0) + (c ?? 0);
        if (b !== undefined && c !== undefined) frames[f] = total;
        i += 1;
      } else {
        marks[f][0] = m(a);
        if (b === undefined) break;
        if (a + b === 10) {
          marks[f][1] = '/';
          total += 10 + (c ?? 0);
          if (c !== undefined) frames[f] = total;
        } else {
          marks[f][1] = m(b);
          total += a + b;
          frames[f] = total;
        }
        i += 2;
      }
    } else {
      marks[f][0] = m(a);
      if (b !== undefined) marks[f][1] = a !== 10 && a + b === 10 ? '/' : m(b);
      if (c !== undefined) {
        // the third box: a spare against the second ball when the first was a strike and the second was not
        if (a === 10 && b !== 10 && b + c === 10) marks[f][2] = '/';
        else if (a !== 10 && a + b === 10) marks[f][2] = m(c); // a fresh rack after a spare
        else marks[f][2] = m(c);
      }
      const needs = a === 10 || (b !== undefined && a + b === 10) ? 3 : 2;
      const have = [a, b, c].filter((v) => v !== undefined).length;
      // the running total counts a frame's balls as soon as it would in frames 1-9 (a lone first ball waits for its pair, a
      // strike counts at once); the frame's own box waits until it is known
      if (a !== 10 && b === undefined) break;
      total += a + (b ?? 0) + (c ?? 0);
      if (have >= needs) frames[f] = total;
      i += 3;
    }
  }
  return { total, frames, marks };
}

// how many balls a game of these first-ball/second-ball choices takes, and the rolls, generated as pins would fall
function randomGame(rand) {
  const rolls = [];
  for (let f = 0; f < 10; f++) {
    const pick = (n) => {
      const r = rand();
      // weighted toward strikes, spares and gutters so the edge cases come up often
      if (r < 0.25) return n;
      if (r < 0.35) return 0;
      return Math.floor(rand() * (n + 1));
    };
    const a = pick(10);
    rolls.push(a);
    if (f < 9) {
      if (a < 10) rolls.push(pick(10 - a));
    } else {
      const b = pick(a === 10 ? 10 : 10 - a);
      rolls.push(b);
      if (a === 10) rolls.push(pick(b === 10 ? 10 : 10 - b));
      else if (a + b === 10) rolls.push(pick(10));
    }
  }
  return rolls;
}

function mulberry(seed) {
  return () => {
    seed |= 0; seed = (seed + 0x6d2b79f5) | 0;
    let t = Math.imul(seed ^ (seed >>> 15), 1 | seed);
    t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t;
    return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
  };
}

// ── the oracle against the canonical games first ───────────────────────
const CANON = [
  { name: 'perfect game', rolls: Array(12).fill(10), total: 300 },
  { name: 'all fives (spares)', rolls: Array(21).fill(5), total: 150 },
  { name: 'gutter game', rolls: Array(20).fill(0), total: 0 },
  { name: 'nine and a miss', rolls: Array(10).fill([9, 0]).flat(), total: 90 },
  // the classic worked sheet: X 7/ 9- X -8 8/ -6 X X X81
  { name: 'worked sheet', rolls: [10, 7, 3, 9, 0, 10, 0, 8, 8, 2, 0, 6, 10, 10, 10, 8, 1], total: 167,
    frames: [20, 39, 48, 66, 74, 84, 90, 120, 148, 167] },
  { name: 'strike then short in the tenth', rolls: [...Array(18).fill(0), 10, 5, 3], total: 18 },
  { name: 'strike, miss, spare in the tenth', rolls: [...Array(18).fill(0), 10, 0, 10], total: 20, mark10: ['X', '-', '/'] },
  { name: 'spare then strike in the tenth', rolls: [...Array(18).fill(0), 7, 3, 10], total: 20, mark10: ['7', '/', 'X'] },
];
const fails = [];
for (const c of CANON) {
  const o = oracle(c.rolls);
  if (o.total !== c.total) fails.push(`oracle: ${c.name}: ${o.total}, the rules say ${c.total}`);
  if (c.frames && o.frames.join() !== c.frames.join()) fails.push(`oracle: ${c.name}: frames ${o.frames}, expected ${c.frames}`);
  if (c.mark10 && o.marks[9].join() !== c.mark10.join()) fails.push(`oracle: ${c.name}: tenth ${o.marks[9]}, expected ${c.mark10}`);
}
if (fails.length) {
  console.error('the oracle itself is wrong; nothing below would mean anything:\n  ' + fails.join('\n  '));
  process.exit(1);
}

// ── the C rules against the oracle ─────────────────────────────────────
function runC(bin, games) {
  const out = execFileSync(bin, { input: games.map((g) => g.join(' ')).join('\n') + '\n', encoding: 'utf8' });
  return out.trim().split('\n').map((line) => {
    const t = line.split(' ');
    const at = (k) => t.indexOf(k);
    return {
      total: +t[at('score') + 1],
      frames: t.slice(at('frames') + 1, at('frames') + 11).map(Number),
      marks: t[at('marks') + 1].split('|').map((s) => (s === '_' ? '' : s)),
      sheet: t.slice(at('sheet') + 1, at('sheet') + 11).map(Number),
      played: +t[at('played') + 1],
      done: +t[at('done') + 1],
      ends: t[at('ends') + 1],
    };
  });
}

function judge(bin) {
  const rand = mulberry(20261201);
  const games = [...CANON.map((c) => c.rolls)];
  for (let k = 0; k < 2000; k++) games.push(randomGame(rand));
  // partial games too: the totals that cannot be known yet must stay blank
  for (let k = 0; k < 300; k++) { const g = randomGame(rand); games.push(g.slice(0, 1 + Math.floor(rand() * g.length))); }
  const res = runC(bin, games);
  const bad = [];
  res.forEach((r, k) => {
    const rolls = games[k];
    const o = oracle(rolls);
    const complete = k < 2000 + CANON.length;
    const id = `game ${k} [${rolls.join(' ')}]`;
    if (complete && r.played !== rolls.length) bad.push(`${id}: the game took ${r.played} balls of ${rolls.length}`);
    if (complete && !r.done) bad.push(`${id}: the game did not end`);
    if (!complete && r.played !== rolls.length) bad.push(`${id}: stopped after ${r.played} balls`);
    if (r.total !== o.total) bad.push(`${id}: total ${r.total}, oracle ${o.total}`);
    if (r.frames.join() !== o.frames.join()) bad.push(`${id}: frames ${r.frames}, oracle ${o.frames}`);
    if (r.sheet.join() !== o.frames.join()) bad.push(`${id}: sheet totals ${r.sheet}, oracle ${o.frames}`);
    const om = o.marks.flat();
    if (r.marks.join('|') !== om.join('|')) bad.push(`${id}: marks ${r.marks.join('|')}, oracle ${om.join('|')}`);
  });
  return { bad, n: res.length };
}

const good = judge(findBin('bowling_rules_check'));
const control = judge(findBin('bowling_rules_check_broken'));
let ok = true;
if (good.bad.length) {
  ok = false;
  console.error(`FAIL: ${good.bad.length} of ${good.n} games disagree with the oracle:\n  ` + good.bad.slice(0, 12).join('\n  '));
} else console.log(`ok: ${good.n} games (${CANON.length} canonical, 2000 random, 300 unfinished) score as the oracle does`);
if (!control.bad.length) {
  ok = false;
  console.error('FAIL: the control (a strike forgets its second bonus ball) passed: this check cannot see a scoring bug');
} else console.log(`ok: the control fails as it must (${control.bad.length} games disagree)`);
process.exit(ok ? 0 : 1);
