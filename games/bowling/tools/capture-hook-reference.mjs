#!/usr/bin/env node
// capture-hook-reference.mjs: record how the ORIGINAL Lua cart's ball rolls and hooks, so the port can be held to it.
//
//   node games/bowling/tools/capture-hook-reference.mjs <a trace build of the original bowling.wasc>
//
// The trace build: the original game (games-for-dad, branch local-wip-2026-08-16, the newest tuning: HOOK_FORCE 0.34,
// MAX_PULL 300) with games/bowling/tools/orig-trace.patch applied to bowling/app/main.lua, packed with its own
// bowling/build.sh. The patch only logs (the throw, the ball after each physics step, the outcome) and racks ten fresh
// pins after every ball; nothing it adds touches the throw, the hook or the physics.
//
// Each shot of tests/lib/bowling-shots.mjs is thrown on the pad from a fresh load of the cart in romdev
// (127.0.0.1:7331), and its trace is written to tests/bowling-hook-reference.json.
import { writeFileSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { call, ROOT } from '../../../tests/lib/romdev.mjs';
import { SHOTS, shotSteps, readTrace, stations } from '../../../tests/lib/bowling-shots.mjs';

const cart = process.argv[2] && resolve(process.argv[2]);
if (!cart) { console.error('usage: capture-hook-reference.mjs <trace build of the original bowling.wasc>'); process.exit(1); }

const out = { source: 'games-for-dad bowling (local-wip-2026-08-16) Lua cart, trace build, through romdev', shots: [] };
for (const s of SHOTS) {
  const session = `bw-hookref-${process.pid}-${s.name}`;
  try {
    await call('loadMedia', { platform: 'wasmcart', path: cart, deterministicSeed: 1 }, session);
    await call('frame', { op: 'step', frames: 120 }, session);
    await call('wasm', { op: 'events' }, session); // the boot's lines
    await call('input', { op: 'sequence', steps: shotSteps(s) }, session, { timeoutMs: 900000 });
    const tr = readTrace((await call('wasm', { op: 'events' }, session)).log || []);
    if (!tr.bt) throw new Error(`${s.name}: the original never threw`);
    const st = stations(tr.path);
    out.shots.push({ ...s, bt: tr.bt, end: tr.end, stations: st.at, gutterZ: st.gutterZ, gutterSide: st.gutterSide,
      path: tr.path.filter((p) => p.n % 4 === 1).map((p) => [p.n, p.x, p.y, p.z]) });
    console.log(`${s.name.padEnd(18)} spin ${tr.bt.spin.toFixed(3)} power ${tr.bt.power.toFixed(3)} x@3600 ${st.at.find((a) => a.z === 3600)?.x ?? '-'} gutter@${st.gutterZ ?? '-'} down ${tr.end ? tr.end.down : 'no rest'}`);
  } finally { await call('host', { op: 'shutdown' }, session).catch(() => {}); }
}
writeFileSync(join(ROOT, 'tests/bowling-hook-reference.json'), JSON.stringify(out, null, 0).replace(/\{"name"/g, '\n{"name"') + '\n');
console.log(`wrote ${out.shots.length} shots to tests/bowling-hook-reference.json`);
