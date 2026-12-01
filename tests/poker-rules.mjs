// poker rules gate: the C rules of the three poker games (games/jacksorbetter/src/rules.c, games/common/stud/stud.c,
// games/common/cardkit/ck_poker.c and ck_input.c) play exactly as the original Lua carts. Each trace in
// tests/poker-rules/ is an original cart's own main.lua and lib/*.lua driven by tests/poker-rules-driver.lua with a
// seeded random input schedule (pad presses, holds and taps on the cards and buttons, 30000 frames): the input and
// every change of the game's state, frame by frame. eval-1 is 6000 hands through the original evaluator and the best
// five of seven. build/native/games/jacksorbetter/poker_rules_check replays them through the C and must match every
// frame. Controls (POKER_RULES_BREAK), each must fail at least one trace of its game: "wheel" (A-2-3-4-5 is no
// straight), "kickers" (ties ignore kickers), "raise" (the dealer never raises), "charge" (a dealer raise charges the
// player at once), "debounce" (no 9-frame debounce), "kickfix" (seven card's showdown on all five cards, where the
// original compared only the cards that make each hand).
//
//   node tests/poker-rules.mjs [jacks|stud5|stud7|eval ...]     check the committed traces (all games by default)
//   node tests/poker-rules.mjs --lua <games-for-dad checkout> [--lua-bin <lua 5.4>]
//                                                             write the traces again from the original carts
import { spawnSync } from 'node:child_process';
import { readdirSync, writeFileSync, mkdirSync } from 'node:fs';
import { join, resolve, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';

const ROOT = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const DIR = join(ROOT, 'tests', 'poker-rules');
const exe = join(ROOT, 'build/native/games/jacksorbetter/poker_rules_check');
const SEEDS = [1, 2, 3];
const FRAMES = 30000;
const APPS = { jacks: 'jacksorbetter', stud5: 'fivecardstud', stud7: 'sevencardstud' };
const CONTROLS = { wheel: ['eval'], kickers: ['eval', 'stud5'], raise: ['stud5', 'stud7'], charge: ['stud5', 'stud7'],
  debounce: ['jacks', 'stud5', 'stud7'], kickfix: ['stud7'] };
const args = process.argv.slice(2);
const arg = (name) => (args.includes(name) ? args[args.indexOf(name) + 1] : null);

const orig = arg('--lua');
if (orig) {
  const lua = arg('--lua-bin') || 'lua';
  mkdirSync(DIR, { recursive: true });
  const runs = [['eval', 'jacksorbetter', 1], ...Object.entries(APPS).flatMap(([g, app]) => SEEDS.map((s) => [g, app, s]))];
  for (const [g, app, seed] of runs) {
    const r = spawnSync(lua, [join(ROOT, 'tests', 'poker-rules-driver.lua'), join(orig, app, 'app'), g, String(seed), String(FRAMES)],
      { encoding: 'utf8', maxBuffer: 1 << 28 });
    if (r.status !== 0) { console.log(`FAIL the Lua driver (${g} ${seed}): ${r.stderr}`); process.exit(1); }
    writeFileSync(join(DIR, `${g}-${seed}.txt`), r.stdout);
    console.log(`wrote tests/poker-rules/${g}-${seed}.txt`);
  }
}

const games = args.filter((a) => ['jacks', 'stud5', 'stud7', 'eval'].includes(a));
const want = games.length ? games : ['eval', 'jacks', 'stud5', 'stud7'];
const traces = readdirSync(DIR).filter((f) => f.endsWith('.txt') && want.includes(f.split('-')[0])).sort();
if (!traces.length) { console.log(`FAIL no traces for ${want.join(', ')} in tests/poker-rules`); process.exit(1); }
let bad = 0;
const check = (trace, env = {}) => spawnSync(exe, [join(DIR, trace)], { encoding: 'utf8', env: { ...process.env, ...env } });
for (const t of traces) {
  const r = check(t);
  if (r.error) { console.log(`FAIL ${exe}: ${r.error.message} (build it: TARGETS=native scripts/build.sh poker_rules_check)`); process.exit(1); }
  const out = (r.stdout || '').trim();
  if (r.status === 0) console.log(out.replace(DIR + '/', ''));
  else { bad++; console.log(`FAIL ${t}\n${out}${r.stderr || ''}`); }
}
for (const [brk, of] of Object.entries(CONTROLS)) {
  const mine = traces.filter((t) => of.includes(t.split('-')[0]));
  if (!mine.length) continue;
  const failed = mine.filter((t) => check(t, { POKER_RULES_BREAK: brk }).status === 1);
  if (failed.length) console.log(`ok   control "${brk}" fails as it must (${failed.length} of ${mine.length} traces)`);
  else { bad++; console.log(`CONTROL PASSED (a failure): "${brk}" matched every trace of ${of.join(', ')}`); }
}
process.exit(bad ? 1 : 0);
