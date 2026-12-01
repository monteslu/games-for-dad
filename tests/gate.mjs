// The games' gates (tests/gates.json), run by cartwheel-engine's gate runner
// (deps/cartwheel-engine/tests/gate.mjs) against this repository's builds.
// Arguments pass through:
//
//   node tests/gate.mjs [gate-name ...] [--hosts native,romdev,chromium,wcnative] [--gpu gl|webgpu]
//
// Each gate runs its app on every host it names with the same frame count and
// input script and compares each run with the native one: frames within a
// pixel bound, named debug state exactly. A control run (one frame short, or
// another input) must fail, or the gate could not tell runs apart.
//
// Before the runner starts: a gate whose hosts are romdev alone (the tooltip gates) needs its app's dual cart
// (build/cart-wgpu/carts/<app>.wasc). Without it the engine runner (v0.93.1) is left no host for that gate and dies
// reading its missing reference run, so every later gate goes unrun. This wrapper fails first, naming each such gate
// and the build to run (scripts/build.sh). BG_GATE_NO_CART_CHECK=1 skips the check (its control);
// BG_GATE_CHECK_ONLY=1 stops after the check (exit 0: every cart is there), running no gate.
import { spawn } from 'node:child_process';
import { existsSync, readFileSync } from 'node:fs';
import { join, resolve, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';

const ROOT = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const runner = join(ROOT, 'deps/cartwheel-engine/tests/gate.mjs');
const args = process.argv.slice(2);

if (process.env.BG_GATE_NO_CART_CHECK !== '1') {
  const valued = new Set(['--hosts', '--gpu', '--gates-file']);
  const opt = (k) => { const i = args.indexOf(k); return i >= 0 ? args[i + 1] : undefined; };
  const files = (opt('--gates-file') || process.env.CW_GATES_FILE || 'gates.json').split(',');
  const only = args.filter((a, i) => !a.startsWith('--') && !valued.has(args[i - 1]));
  const hostsArg = opt('--hosts');
  const missing = [];
  for (const f of files) {
    const p = join(ROOT, 'tests', f);
    if (!existsSync(p)) continue; // the engine runner names a missing gates file itself
    const list = JSON.parse(readFileSync(p, 'utf8'));
    for (const g of Array.isArray(list) ? list : list.gates || []) {
      if (g.script || !g.app || (only.length && !only.includes(g.name))) continue;
      const hosts = (g.hosts || ['native', 'romdev', 'chromium']).filter((h) => !(g.skip || []).includes(h));
      const romdevOnly = hosts.length === 1 && hosts[0] === 'romdev';
      if ((romdevOnly || hostsArg === 'romdev') && !existsSync(join(ROOT, 'build', 'cart-wgpu', 'carts', `${g.app}.wasc`)))
        missing.push(`${g.name} (${f}): no build/cart-wgpu/carts/${g.app}.wasc`);
    }
  }
  if (missing.length) {
    console.log(`FAIL ${missing.length} romdev gate(s) have no cart to run; build the carts first (scripts/build.sh):\n  ${missing.join('\n  ')}`);
    process.exit(1);
  }
}
if (process.env.BG_GATE_CHECK_ONLY === '1') { console.log('ok   every romdev gate has its cart'); process.exit(0); }

const p = spawn('node', [runner, ...args], { stdio: 'inherit', env: { ...process.env, CW_PROJECT_ROOT: ROOT } });
p.on('close', (code) => process.exit(code ?? 1));
