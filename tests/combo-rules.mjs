// combo rules gate: the C rules score and weigh the table exactly as the original Lua game's merge.lua (NuSan's design
// from Combo Pool: tiers, values, the inverted life costs and the cubic life curve). Each trace in tests/combo-rules/
// is generated tables with the original's own answers (tests/combo-rules-driver.lua): the life cost, the life, the
// warning and merge scores. build/native/games/combo/combo_rules_check replays them through games/combo/src and must
// match every line. Then the physics and match checks (combo_rules_check_sim), each with its own control.
// Controls (CB_RULES_BREAK): the life curve made linear, every tier costing the same. Each must fail at least one trace.
//
//   node tests/combo-rules.mjs                         check the committed traces, then combo_rules_check_sim
//   node tests/combo-rules.mjs --lua <combo/app dir> [--lua-bin <lua 5.4>]
//                                                          write the traces again from the original
import { spawnSync } from 'node:child_process';
import { readdirSync, writeFileSync, mkdirSync } from 'node:fs';
import { join, resolve, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';

const ROOT = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const DIR = join(ROOT, 'tests', 'combo-rules');
const exe = join(ROOT, 'build/native/games/combo/combo_rules_check');
const test = join(ROOT, 'build/native/games/combo/combo_rules_check_sim');
const SEEDS = [12345, 7, 20261201];
const COUNT = 2000;
const arg = (name) => (process.argv.includes(name) ? process.argv[process.argv.indexOf(name) + 1] : null);

const luaDir = arg('--lua');
if (luaDir) {
  const lua = arg('--lua-bin') || 'lua';
  mkdirSync(DIR, { recursive: true });
  for (const seed of SEEDS) {
    const r = spawnSync(lua, [join(ROOT, 'tests', 'combo-rules-driver.lua'), luaDir, String(seed), String(COUNT)], { encoding: 'utf8', maxBuffer: 1 << 28 });
    if (r.status !== 0) { console.log(`FAIL the Lua driver (seed ${seed}): ${r.stderr}`); process.exit(1); }
    writeFileSync(join(DIR, `${seed}.txt`), r.stdout);
    console.log(`wrote tests/combo-rules/${seed}.txt (${r.stdout.trim().split('\n').length} lines)`);
  }
}

const traces = readdirSync(DIR).filter((f) => f.endsWith('.txt')).sort();
if (!traces.length) { console.log('FAIL no traces in tests/combo-rules'); process.exit(1); }
let bad = 0;
const check = (trace, env = {}) => spawnSync(exe, [join(DIR, trace)], { encoding: 'utf8', env: { ...process.env, ...env } });
for (const t of traces) {
  const r = check(t);
  if (r.error) { console.log(`FAIL ${exe}: ${r.error.message} (build it: TARGETS=native scripts/build.sh combo_rules_check)`); process.exit(1); }
  const out = (r.stdout || '').trim();
  if (r.status === 0) console.log(out.replace(join(DIR, ''), ''));
  else { bad++; console.log(`FAIL ${t}\n${out}${r.stderr || ''}`); }
}
for (const brk of ['linear', 'cost']) {
  const failed = traces.filter((t) => check(t, { CB_RULES_BREAK: brk }).status === 1);
  if (failed.length) console.log(`ok   control "${brk}" fails as it must (${failed.length} of ${traces.length} traces)`);
  else { bad++; console.log(`CONTROL PASSED (a failure): "${brk}" matched every trace`); }
}
const t = spawnSync(test, [], { encoding: 'utf8' });
if (t.error) { console.log(`FAIL ${test}: ${t.error.message} (build it: TARGETS=native scripts/build.sh combo_rules_check_sim)`); process.exit(1); }
process.stdout.write(t.stdout || '');
if (t.status !== 0) { bad++; console.log(`FAIL combo_rules_check_sim\n${t.stderr || ''}`); }
process.exit(bad ? 1 : 0);
