#!/usr/bin/env node
// bowling_auto bowls a believable game: through romdev, the self-playing cart (build/cart-wgpu/carts/bowling_auto.wasc)
// on a fixed seed plays its first game to the end through the same controls a player uses (the pad, a finger and the
// mouse in turn). It aims each ball (the first into the pocket, a spare ball at what still stands) and stops the curve
// meter in its straight middle, so the game must score at least 120 with at most one gutter ball. The cart is what
// cart-smoke and the attract runs play; the player's game is unchanged.
// Control: BOWLING_AUTO_BLIND=1, the bot as it first played (a random line, the meter stopped after a random wait, so
// the original's late hook sends many balls into the gutter): it must fail.
//
//   node tests/bowling-auto.mjs [--gpu gl|webgpu|gl,webgpu]
import { openCart, gpusArg, call } from './lib/romdev.mjs';

const MIN_SCORE = 120, MAX_GUTTERS = 1, MAX_FRAMES = 30000;
let failures = 0;
const fail = (m) => { console.log(`FAIL: ${m}`); failures++; };
const ok = (m) => console.log(`ok: ${m}`);

async function play(gpu, env) {
  const h = await openCart('bowling_auto', { gpu, seed: 7, tag: 'auto', load: env ? { firstCommand: `env ${env}` } : {} });
  try {
    // one range: the frames run until the game is done (romdev stops the sequence on the debug field)
    const r = await call('input', { op: 'sequence', steps: [{ input: { ports: [{}] }, frames: MAX_FRAMES }], stopWhen: { field: 'game.done', equals: 1, every: 10 } },
      h.session, { timeoutMs: 1800000 });
    const st = await h.state();
    if (!r.stopped || !st['game.done']) throw new Error(`${gpu}: no finished game in ${MAX_FRAMES} frames (frame ${st['game.frame']}, score ${st['game.score']})`);
    return { score: st['game.score'], frames: st['game.frames'], gutters: st['game.gutters'], strikes: st['game.strikes'], spares: st['game.spares'],
      throws: [st['game.pad_throws'], st['game.touch_throws'], st['game.mouse_throws']], at: r.stopped.frameCount };
  } finally { await h.close(); }
}
const judge = (g) => {
  const bad = [];
  if (!(g.score >= MIN_SCORE)) bad.push(`scored ${g.score} (at least ${MIN_SCORE})`);
  if (!(g.gutters <= MAX_GUTTERS)) bad.push(`${g.gutters} gutter balls (at most ${MAX_GUTTERS})`);
  if (g.throws.some((n) => !(n > 0))) bad.push(`throws by pad, touch, mouse ${g.throws.join('/')} (each method used)`);
  return bad;
};
const show = (g) => `score ${g.score}, frames ${g.frames.join(' ')}, ${g.strikes} strikes, ${g.spares} spares, ${g.gutters} gutters, throws pad/touch/mouse ${g.throws.join('/')} (by frame ${g.at})`;

for (const gpu of gpusArg()) {
  const g = await play(gpu, '');
  const bad = judge(g);
  if (bad.length) fail(`${gpu}: ${bad.join('; ')} (${show(g)})`); else ok(`${gpu}: ${show(g)}`);
  const c = await play(gpu, 'BOWLING_AUTO_BLIND=1');
  const cb = judge(c);
  if (cb.length) ok(`${gpu} control (the blind bot) fails as it must: ${cb.join('; ')} (${show(c)})`);
  else fail(`${gpu} control passed: the check cannot tell an aimed game from a blind one (${show(c)})`);
}
if (failures) { console.log(`${failures} failure(s)`); process.exit(1); }
