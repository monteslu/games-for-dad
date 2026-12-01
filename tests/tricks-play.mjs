// The trick games played through romdev (spades, pinochle): each game's self-playing cart (<game>_auto: the CPU plays
// your seat through the pad, a finger and the mouse in turn) runs at the originals' FAST pace (TT_FAST=1) on GL and on
// WebGPU, and must play whole hands: hands scored, cards played by the pad, by a tap and by a click, every bid and pass
// made, no illegal card from any seat, every card at rest lying on the baize or the card under it (never floating),
// the HUD's words at 4.5:1 against their plates, and no draw state missing from the program table. A mid-hand
// screenshot of each run is kept in out/tricks-play/ to look at.
//
// Controls, each must fail: TT_BOT_OFF=1 (your seat presses nothing: no hand is played), TT_TEST_ILLEGAL=1 (a CPU
// plays a card the rules forbid), TT_TEST_FLOAT=1 (the taken books hang over the baize).
//
//   node tests/tricks-play.mjs [spades|pinochle ...] [--gpu gl|webgpu] [--frames N] [--no-controls]
import { mkdirSync } from 'node:fs';
import { join } from 'node:path';
import { openCart, gpusArg, ROOT } from './lib/romdev.mjs';

const argv = process.argv.slice(2);
const opt = (k, d) => { const i = argv.indexOf(k); return i >= 0 ? argv[i + 1] : d; };
const VALUED = new Set(['--gpu', '--frames']);
const games = argv.filter((a, i) => !a.startsWith('--') && !VALUED.has(argv[i - 1]));
const GAMES = games.length ? games : ['spades', 'pinochle'];
const FRAMES = +opt('--frames', 4800);
const OUT = join(ROOT, 'out/tricks-play');
mkdirSync(OUT, { recursive: true });

const P = { spades: 'sp', pinochle: 'pn' };
const PLAYING = { spades: [5, 6, 7, 8], pinochle: [7, 8, 9, 10] }; // the states of trick play
const SEED = { spades: 'SPADES_SEED=11', pinochle: 'PINOCHLE_SEED=11' };

// what a run must show; returns the failures (an empty list passes)
function judge(game, f) {
  const p = P[game], bad = [];
  if (!(f[`${p}.hands`] >= 1)) bad.push(`no hand scored (${p}.hands ${f[`${p}.hands`]})`);
  for (const k of ['pad_plays', 'tap_plays', 'click_plays']) if (!(f[`${p}.${k}`] >= 1)) bad.push(`no card played by ${k.replace('_plays', '')} (${p}.${k} ${f[`${p}.${k}`]})`);
  if (f[`${p}.illegal`] !== 0) bad.push(`${f[`${p}.illegal`]} illegal plays`);
  if (f['tt.ground_bad'] !== 0) bad.push(`${f['tt.ground_bad']} frames with a card resting off the baize`);
  if (!(f['tt.landed'] >= 52)) bad.push(`only ${f['tt.landed']} card flights landed`);
  if (f['hud.low_contrast'] !== 0) bad.push(`${f['hud.low_contrast']} HUD texts under 4.5:1 on their plates`);
  if (game === 'pinochle') {
    if (!(f['pn.passes'] >= 2)) bad.push(`the pass did not happen (pn.passes ${f['pn.passes']})`);
    if (f['pn.sizes_bad'] !== 0) bad.push('a hand was not twelve after the pass');
  }
  const miss = String(f['cw.three.missing_states'] || '').trim();
  if (miss) bad.push(`draw states missing from the program table: ${miss.split('\n').join(', ')}`);
  return bad;
}

async function run(game, gpu, env, frames, shotAt) {
  const h = await openCart(`${game}_auto`, { gpu, tag: `${game}-${gpu}`, load: { firstCommand: `env TT_FAST=1 ${SEED[game]} ${env}`.trim() } });
  try {
    let shot = null;
    for (let done = 1; done < frames;) {
      const k = Math.min(600, frames - done);
      await h.step(k);
      done += k;
      if (shotAt && !shot && done >= shotAt) {
        const st = await h.state();
        // a moment of play: cards in the trick or a hand being picked
        if (PLAYING[game].includes(st[`${P[game]}.state`]) && st[`${P[game]}.plays`] % 4 >= 2 || done >= shotAt + 1800) {
          shot = join(OUT, `${game}-${gpu}.png`);
          await h.shot(shot);
        }
      }
    }
    return { fields: await h.state(), shot };
  } finally {
    await h.close();
  }
}

let failed = 0;
for (const game of GAMES) {
  for (const gpu of gpusArg()) {
    const { fields, shot } = await run(game, gpu, '', FRAMES, 1500);
    const bad = judge(game, fields);
    const p = P[game];
    console.log(`${bad.length ? 'FAIL' : 'ok  '} ${game} ${gpu}: ${fields[`${p}.hands`]} hands, ${fields[`${p}.plays`]} cards played (pad ${fields[`${p}.pad_plays`]}, tap ${fields[`${p}.tap_plays`]}, click ${fields[`${p}.click_plays`]}), score ${fields[`${p}.score`]}, flights ${fields['tt.landed']}${shot ? `, shot ${shot}` : ''}`);
    for (const b of bad) console.log(`       ${b}`);
    if (bad.length) failed++;
  }
  if (argv.includes('--no-controls')) continue;
  // the controls: one GPU is enough (they break the game, not the renderer)
  const gpu = gpusArg()[0];
  for (const [env, frames] of [['TT_BOT_OFF=1', 2400], ['TT_TEST_ILLEGAL=1', FRAMES], ['TT_TEST_FLOAT=1', FRAMES]]) {
    const { fields } = await run(game, gpu, env, frames, 0);
    const bad = judge(game, fields);
    console.log(`${bad.length ? 'ok  ' : 'FAIL'} control ${game} ${env}: ${bad.length ? `caught (${bad[0]})` : 'NOT caught: the check cannot fail'}`);
    if (!bad.length) failed++;
  }
}
console.log(failed ? `FAIL ${failed}` : 'ok   every trick game run and control');
process.exit(failed ? 1 : 0);
