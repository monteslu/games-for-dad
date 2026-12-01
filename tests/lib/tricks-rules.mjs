// The trick-taking games' rules check (spades, pinochle): the C port against the original Lua game.
//
// tests/<game>-rules/deals.txt holds seeded deals (written by the C test's --dump) and tests/<game>-rules/lua.log
// what the ORIGINAL Lua cart's rules, meld, scoring and CPU did with them, line for line (every bid, trump, pass,
// meld, card, book and score), as games/<game>/tests/oracle.lua plays them. The check:
//   1. builds <game>_test_rules (native) and runs its own suite: unit checks, thousands of games' invariants, each
//      family with a control that must fail (CONTROL ... caught);
//   2. plays the same deals through the C port and requires the log to match the Lua log exactly;
//   3. the comparison's control: --mutate nudges one seat's bidding, and the logs must then differ.
//
//   node tests/<game>-rules.mjs
//   node tests/<game>-rules.mjs --lua <original <game>/app dir> [--lua-bin <lua 5.4>] [--deals N]
//                                  writes deals.txt and lua.log again from the original
import { spawnSync } from 'node:child_process';
import { existsSync, readFileSync, writeFileSync, mkdirSync } from 'node:fs';
import { join, resolve, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';

const ROOT = resolve(dirname(fileURLToPath(import.meta.url)), '..', '..');

export function runTricksRules({ game, seed, deals, minControls }) {
  const fail = (m) => { console.log(`FAIL ${m}`); process.exit(1); };
  const arg = (name) => (process.argv.includes(name) ? process.argv[process.argv.indexOf(name) + 1] : null);
  const b = spawnSync(join(ROOT, 'scripts/build.sh'), [`${game}_test_rules`], { env: { ...process.env, TARGETS: 'native' }, encoding: 'utf8' });
  if (b.status !== 0) fail(`build\n${b.stdout}${b.stderr}`);
  const exe = join(ROOT, `build/native/games/${game}/${game}_test_rules`);
  if (!existsSync(exe)) fail(`no ${exe}`);

  const dir = join(ROOT, 'tests', `${game}-rules`);
  const dealsFile = join(dir, 'deals.txt'), luaLog = join(dir, 'lua.log');
  const luaDir = arg('--lua');
  if (luaDir) {
    mkdirSync(dir, { recursive: true });
    const n = Number(arg('--deals') || deals);
    const d = spawnSync(exe, ['--dump', String(n), String(seed)], { encoding: 'utf8', maxBuffer: 1 << 28 });
    if (d.status !== 0) fail(`--dump: ${d.stderr}`);
    writeFileSync(dealsFile, d.stdout);
    const lua = arg('--lua-bin') || 'lua';
    const r = spawnSync(lua, [join(ROOT, 'games', game, 'tests', 'oracle.lua'), luaDir, dealsFile], { encoding: 'utf8', maxBuffer: 1 << 28 });
    if (r.status !== 0) fail(`the Lua oracle: ${r.stderr}`);
    writeFileSync(luaLog, r.stdout);
    console.log(`wrote tests/${game}-rules/deals.txt (${n} deals) and lua.log (${r.stdout.split('\n').length - 1} lines)`);
  }

  // 1. the C suite
  const s = spawnSync(exe, [], { encoding: 'utf8', timeout: 600000 });
  const out = `${s.stdout || ''}${s.stderr || ''}`;
  process.stdout.write(out);
  if (s.status !== 0) fail(`${game} rules suite (exit ${s.status ?? s.signal})`);
  const controls = (out.match(/^CONTROL .* caught$/gm) || []).length;
  if (controls < minControls) fail(`${game} rules: ${controls} controls caught, expected ${minControls}`);

  // 2. the port against the original's games
  if (!existsSync(dealsFile) || !existsSync(luaLog)) fail(`no traces in tests/${game}-rules (write them with --lua)`);
  const want = readFileSync(luaLog, 'utf8').trim().split('\n');
  const play = (extra) => spawnSync(exe, ['--play', dealsFile, ...extra], { encoding: 'utf8', maxBuffer: 1 << 28 });
  const p = play([]);
  if (p.status !== 0) fail(`--play: ${p.stdout.slice(-2000)}${p.stderr}`);
  const got = p.stdout.trim().split('\n');
  const firstDiff = (a) => { for (let i = 0; i < Math.max(a.length, want.length); i++) if (a[i] !== want[i]) return i; return -1; };
  const d0 = firstDiff(got);
  if (d0 >= 0) fail(`the C game left the original's at line ${d0 + 1}: C "${got[d0]}" vs Lua "${want[d0]}"`);
  const hands = want.filter((l) => l.startsWith('S ')).length, games = want.filter((l) => l.startsWith('G ')).length;
  console.log(`ok   ${game}: the C port plays the original's ${hands} hands (${games} whole games) line for line (${want.length} lines)`);

  // 3. its control
  const m = play(['--mutate']);
  const d1 = firstDiff(m.stdout.trim().split('\n'));
  if (d1 < 0) fail(`CONTROL PASSED (a failure): a nudged bidder still matched the original's log`);
  console.log(`CONTROL a nudged bidder caught (left the original's log at line ${d1 + 1})`);
  console.log(`ok   ${game} rules (${controls + 1} controls caught)`);
}
