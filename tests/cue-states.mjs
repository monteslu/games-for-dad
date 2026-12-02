// The cue games draw every state they ask for: each cart run through romdev (GL and WebGPU) past every screen a
// player sees, and the cart's own count of draw states its program table lacks (debug fields cw.three.missing and
// cw.three.missing_states, kept for the whole run) must be zero at the end. A missing state is a red banner and a
// node that is not drawn.
//
//   combo      the title (the game cart, as it boots); aiming, a struck shot and two merges (combo_auto, CB_STAGE=shot);
//              a table filling to game over (CB_STAGE=over); the bot playing on (combo_auto)
//   eightball  the title; the break, aiming, ball in hand after a scratch and game over (eightball_auto, played on until
//              each phase has been seen)
//
// Run against the RELEASE carts (RELEASE=1 scripts/build.sh), the ones that ship. Every phase named is asserted as
// reached, so a run that never gets there fails rather than passing on the states it did see. Control, must fail:
// BG_CART_DIR=<carts built before their program table caught up> (the carts this repository shipped before the lamp
// change, say) reports their missing states.
//
//   node tests/cue-states.mjs/cue-states.mjs [--gpu gl|webgpu] [combo|eightball ...]
import { openCart, gpusArg } from './lib/romdev.mjs';

const args = process.argv.slice(2).filter((a, i, all) => !a.startsWith('--') && all[i - 1] !== '--gpu');
const games = args.length ? args : ['combo', 'eightball'];
let failed = 0;
const say = (ok, what) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${what}`); if (!ok) failed++; };

// one run: load, optional env, step in ranges until `until(state, seen)` or `cap` frames; returns the phases seen and
// the missing states at the end
async function run(app, gpu, { env = '', cap = 600, until = () => false, every = 120 } = {}) {
  const h = await openCart(app, { gpu, seed: null, tag: `states-${app}-${gpu}` });
  const seen = new Set();
  try {
    await h.step(2);
    if (env) await h.command(`env ${env}`);
    let st = await h.state();
    while (h.frame < cap) {
      await h.step(every);
      st = await h.state();
      if (st['game.playing'] === 1) seen.add(st['game.phase']);
      if (until(st, seen)) break;
    }
    return { seen, missing: st['cw.three.missing'], states: String(st['cw.three.missing_states'] || '').trim(), frame: h.frame, st };
  } finally {
    await h.close();
  }
}

const report = (r, what) => {
  say(r.missing === 0 && !r.states, `${what}: no draw state without a program (cw.three.missing ${r.missing}) after ${r.frame} frames`);
  if (r.states) console.log(r.states.split('\n').slice(0, 12).map((l) => `     ${l}`).join('\n'));
};

for (const gpu of gpusArg()) {
  if (games.includes('combo')) {
    // phases: 0 aim, 1 roll, 2 over
    report(await run('combo', gpu, { cap: 240 }), `combo ${gpu} title`);
    const shot = await run('combo_auto', gpu, { env: 'CB_STAGE=shot', cap: 240, every: 20 });
    say(shot.seen.has(0) && shot.seen.has(1) && shot.st['game.merges'] >= 1, `combo ${gpu}: aimed, struck and merged (merges ${shot.st['game.merges']})`);
    report(shot, `combo ${gpu} aim, shot and merge`);
    const over = await run('combo_auto', gpu, { env: 'CB_STAGE=over', cap: 900, until: (s, seen) => seen.has(2) });
    say(over.seen.has(2), `combo ${gpu}: reached game over (table full)`);
    report(over, `combo ${gpu} game over`);
    report(await run('combo_auto', gpu, { cap: 2400, every: 300 }), `combo ${gpu} the bot playing`);
  }
  if (games.includes('eightball')) {
    // phases: 0 aim, 1 roll, 2 ball in hand, 3 over
    report(await run('eightball', gpu, { cap: 240 }), `eightball ${gpu} title`);
    const r = await run('eightball_auto', gpu, { cap: 30000, every: 60, until: (s, seen) => [0, 1, 2, 3].every((p) => seen.has(p)) });
    for (const [p, name] of [[0, 'aiming (the break first)'], [1, 'balls rolling'], [2, 'ball in hand'], [3, 'game over']])
      say(r.seen.has(p), `eightball ${gpu}: reached ${name}`);
    report(r, `eightball ${gpu} break, aim, ball in hand and game over`);
  }
}
console.log(failed ? `${failed} check(s) failed` : 'all program-state checks passed');
process.exit(failed ? 1 : 0);
