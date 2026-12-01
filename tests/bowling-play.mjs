#!/usr/bin/env node
// bowling played as a person plays it, through romdev, on the shipping cart (build/cart-wgpu/carts/bowling.wasc):
//
//   pad      a whole game on the pad alone: from the title (the throw button on Play), every ball drawn back with the
//            d-pad's down, the line nudged with left or right (the original game's pad), locked with the throw button, the curve meter
//            watched as it sweeps and stopped in its straight middle with the throw button. The game must finish (ten frames, 11 to 21 balls), every
//            ball thrown on the pad, pins must fall, the score must be the sum of its frames, and the roll and the
//            crash must sound. Control: the same script without the lock press (the meter never starts, no ball goes):
//            it must fail.
//   mapping  the original's pad, held for a moment each: right turns the line toward +x, left toward -x, down draws the
//            ball back, up eases it off. Control: the remapped pad the port shipped with first (up and down steering,
//            left pulling) read through the same rule: it must fail.
//   touch    three balls by touch: a drag back from anywhere along the lane as it lies on screen (to the left), let
//            go, then a tap to stop the meter. Each must throw, at the power of the drag's length. Control: the same
//            drags pushed forward (toward the pins), which is not a pull: no ball may go, so the check must fail.
//
//   node tests/bowling-play.mjs [--gpu gl|webgpu|gl,webgpu]
import { openCart, call, gpusArg } from './lib/romdev.mjs';

const BALL_MAX = 900; // frames a ball may take to come to rest
let failures = 0;
const fail = (m) => { console.log(`FAIL: ${m}`); failures++; };
const ok = (m) => console.log(`ok: ${m}`);

async function startGame(h) {
  await h.step(240); // the loading screen and the title
  await h.timeline([{ frame: h.frame + 2, button: 'south', until: h.frame + 6 }], h.frame + 60);
  const st = await h.state();
  if (!st['game.playing']) throw new Error(`${h.app}: the title's Play did not start a game`);
}

async function stepUntil(h, field, equals, max) {
  const r = await call('frame', { op: 'step', frames: max, stopWhen: { field, equals } }, h.session, { timeoutMs: 600000 + max * 3000 });
  await h.now(); // the step ran its own frames: the handle's clock follows
  return r.stopped;
}

async function padGame(gpu, lock) {
  const h = await openCart('bowling', { gpu, seed: 7, tag: lock ? 'pad' : 'pad-control' });
  try {
    await startGame(h);
    for (let ball = 0; ball < 21; ball++) {
      const f = h.frame;
      const steer = ball % 3 === 0 ? [] : [{ frame: f + 70, button: ball % 2 ? 'right' : 'left', until: f + 71 + (ball % 2) }];
      const tl = [{ frame: f + 4, button: 'down', until: f + 4 + 44 + (ball * 7) % 16 }, ...steer];
      if (!lock) { await h.timeline(tl, f + 170); break; }
      // lock the pull, then watch the meter sweep and stop it in its straight middle, as a player aiming straight does
      // (the original's curve below full power runs the ball into the gutter: a meter stopped anywhere would test luck)
      tl.push({ frame: f + 80, button: 'south', until: f + 83 });
      await h.timeline(tl, f + 86);
      const m1 = (await h.state())['shot.meter_x100'];
      await h.step(1);
      const m2 = (await h.state())['shot.meter_x100'];
      let pos = m2 / 100, dir = Math.sign(m2 - m1) || 1, n = 0;
      while (Math.abs(pos) > 0.05 && n < 300) { pos += dir * 2 / (1.7 * 60); if (pos >= 1) pos = 1, dir = -1; else if (pos <= -1) pos = -1, dir = 1; n++; }
      const at = h.frame + Math.max(1, n);
      await h.timeline([{ frame: at, button: 'south', until: at + 3 }], at + 60);
      if (!(await stepUntil(h, 'game.state', 1, BALL_MAX))) {
        if ((await h.state())['game.done']) break;
        throw new Error('a ball never came to rest');
      }
      if ((await h.state())['game.done']) break;
    }
    const st = await h.state();
    const rolls = st['game.rolls'].slice(0, st['game.nrolls']);
    const frames = st['game.frames'];
    const snd = st['snd.count']; // clack, gutter, pinclack, pinhit, roll, spare, strike
    const problems = [];
    // the engine drew everything: no program missing, no draw skipped (a light made in the wrong order skips every lit draw)
    if (st['cw.three.missing'] !== 0) problems.push(`${st['cw.three.missing']} draw states have no program`);
    const ev = await h.events();
    const errs = (ev.log || []).filter((l) => /\[error\]/.test(l.text));
    if (errs.length) problems.push(`engine errors: ${errs.map((l) => l.text).join(' | ').slice(0, 300)}`);
    if (!st['game.done']) problems.push(`the game did not finish (frame ${st['game.frame']}, ${st['game.nrolls']} balls)`);
    if (!(st['game.nrolls'] >= 11 && st['game.nrolls'] <= 21)) problems.push(`${st['game.nrolls']} balls`);
    if (st['game.pad_throws'] !== st['game.nrolls'] || st['game.throws'] !== st['game.nrolls']) problems.push(`throws ${st['game.throws']} (pad ${st['game.pad_throws']}) for ${st['game.nrolls']} balls`);
    const knocked = rolls.reduce((a, b) => a + b, 0);
    if (knocked < 30) problems.push(`only ${knocked} pins fell in the game`);
    if (st['game.done'] && frames[9] !== st['game.score']) problems.push(`score ${st['game.score']} but the tenth frame's total is ${frames[9]}`);
    if (!(snd[4] > 0 && snd[3] + snd[1] > 0)) problems.push(`sounds: roll ${snd[4]}, crash ${snd[3]}, gutter ${snd[1]}`);
    return { problems, summary: `${st['game.nrolls']} balls, rolls ${rolls.join(' ')}, score ${st['game.score']}, strikes ${st['game.strikes']}, spares ${st['game.spares']}` };
  } finally { await h.close(); }
}

// the pad's four directions, each held 20 frames from a fresh ball: what each did to the line and the pull. `swap` presses
// the remapped pad (up for right, down for left, left for down, right for up): the control.
async function padMapping(gpu, swap) {
  const h = await openCart('bowling', { gpu, seed: 3, tag: swap ? 'map-control' : 'map' });
  try {
    await startGame(h);
    await h.step(30);
    const as = swap ? { right: 'up', left: 'down', down: 'left', up: 'right' } : { right: 'right', left: 'left', down: 'down', up: 'up' };
    const seen = {};
    for (const dir of ['right', 'left', 'left', 'down', 'up']) {
      const before = await h.state();
      await h.timeline([{ frame: h.frame + 1, button: as[dir], until: h.frame + 21 }], h.frame + 24);
      const after = await h.state();
      seen[dir] = { aim: after['shot.aim_mrad'] - before['shot.aim_mrad'], power: after['shot.power_x100'] - before['shot.power_x100'] };
    }
    const problems = [];
    if (!(seen.right.aim > 100 && !seen.right.power)) problems.push(`right: aim ${seen.right.aim} mrad, power ${seen.right.power}`);
    if (!(seen.left.aim < -100 && !seen.left.power)) problems.push(`left: aim ${seen.left.aim} mrad, power ${seen.left.power}`);
    if (!(seen.down.power >= 25 && !seen.down.aim)) problems.push(`down: power ${seen.down.power}, aim ${seen.down.aim}`);
    if (!(seen.up.power <= -20 && !seen.up.aim)) problems.push(`up: power ${seen.up.power}, aim ${seen.up.aim}`);
    return { problems, summary: Object.entries(seen).map(([k, v]) => `${k} aim ${v.aim} power ${v.power}`).join(', ') };
  } finally { await h.close(); }
}

async function pointer(h, x, y, active, frames) {
  await call('input', { op: 'pointer', id: 1, x: Math.round(x), y: Math.round(y), active, left: active }, h.session);
  await h.step(frames);
}

async function touchBalls(gpu, back) {
  const h = await openCart('bowling', { gpu, seed: 9, tag: back ? 'touch' : 'touch-control' });
  try {
    await startGame(h);
    const powers = [];
    for (let ball = 0; ball < 3; ball++) {
      await h.step(30);
      const len = [270, 220, 300][ball], dir = back ? -1 : 1; // the lane runs left to right on screen
      const x0 = 900 + ball * 60, y0 = 700;
      for (let i = 0; i <= 8; i++) await pointer(h, x0 + dir * len * i / 8, y0 + (ball - 1) * 4 * i / 8, true, 3);
      await pointer(h, x0 + dir * len, y0, false, 10);
      const st0 = await h.state();
      powers.push(st0['shot.power_x100']);
      await h.step(25);
      await pointer(h, 960, 540, true, 2);
      await pointer(h, 960, 540, false, 4);
      if (back) await stepUntil(h, 'game.state', 1, BALL_MAX);
    }
    const st = await h.state();
    const problems = [];
    if (st['game.touch_throws'] !== 3) problems.push(`${st['game.touch_throws']} touch throws of 3`);
    // the power is the drag's length along the lane's axis over MAX_PULL (300): within a few percent
    [270, 220, 300].forEach((len, i) => { const want = Math.round(Math.min(1, len * 0.97 / 300) * 100); if (Math.abs(powers[i] - want) > 8) problems.push(`ball ${i + 1}: power ${powers[i]} for a ${len} px drag (about ${want})`); });
    return { problems, summary: `touch throws ${st['game.touch_throws']}, powers ${powers.join(' ')}` };
  } finally { await h.close(); }
}

for (const gpu of gpusArg()) {
  const map = await padMapping(gpu, false);
  if (map.problems.length) fail(`${gpu} pad mapping: ${map.problems.join('; ')}`); else ok(`${gpu} pad mapping (the original's): ${map.summary}`);
  const mapc = await padMapping(gpu, true);
  if (mapc.problems.length) ok(`${gpu} pad mapping control (the remapped pad) fails as it must (${mapc.problems[0]})`); else fail(`${gpu} pad mapping control passed: the check cannot fail`);
  const pad = await padGame(gpu, true);
  if (pad.problems.length) fail(`${gpu} pad game: ${pad.problems.join('; ')} (${pad.summary})`); else ok(`${gpu} pad game: ${pad.summary}`);
  const padc = await padGame(gpu, false);
  if (padc.problems.length) ok(`${gpu} pad control fails as it must (${padc.problems[0]})`); else fail(`${gpu} pad control passed: the check cannot fail`);
  const touch = await touchBalls(gpu, true);
  if (touch.problems.length) fail(`${gpu} touch: ${touch.problems.join('; ')} (${touch.summary})`); else ok(`${gpu} touch: ${touch.summary}`);
  const touchc = await touchBalls(gpu, false);
  if (touchc.problems.length) ok(`${gpu} touch control fails as it must (${touchc.problems[0]})`); else fail(`${gpu} touch control passed: the check cannot fail`);
}
if (failures) { console.log(`${failures} failure(s)`); process.exit(1); }
