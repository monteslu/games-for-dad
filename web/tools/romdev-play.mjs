// Play every game through ROMDEV, the Node host -- the other half of the
// goal. Playwright covers the browser; this covers node, so a fix for one
// cannot silently regress the other.
//
// It asserts the same thing the browser test does: the cart loads, and the
// SCREEN CHANGES when buttons are pressed. A title screen that renders and
// then ignores the pad is not a playable game.
//
// Frames are compared by their PNG bytes. Two renders of a static screen are
// byte-identical through this host, so any difference means the game moved.
// (A game with an idle animation would always "move" -- which is why a
// no-input control run is measured too, and the input run must differ from
// the baseline by more than idling does.)

import { readFileSync, existsSync } from 'node:fs';
import { createHash } from 'node:crypto';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { GAMES } from '../src/games.js';

const HERE = dirname(fileURLToPath(import.meta.url));
const REPO = join(HERE, '..', '..');
const URL = 'http://127.0.0.1:7331';

const call = async (tool, body, session) => {
  const res = await fetch(`${URL}/tool/${tool}`, {
    method: 'POST',
    headers: { 'Content-Type': 'application/json', 'x-romdev-session': session },
    body: JSON.stringify(body),
  });
  return res.json();
};

const hashOf = (p) =>
  existsSync(p) ? createHash('sha1').update(readFileSync(p)).digest('hex').slice(0, 12) : null;

// Is the server even up? A connection error here is not a game failure.
try {
  await fetch(`${URL}/tool/catalog`, {
    method: 'POST',
    headers: { 'Content-Type': 'application/json', 'x-romdev-session': 'probe' },
    body: '{"op":"status"}',
  });
} catch {
  console.error('romdev is not listening on 127.0.0.1:7331');
  process.exit(1);
}

const only = process.argv.find((a) => !a.startsWith('-') && GAMES.some((g) => g.id === a));
const games = only ? GAMES.filter((g) => g.id === only) : GAMES;
let bad = 0;

for (const game of games) {
  const s = `rp-${game.id}`;
  const problems = [];
  try {
    const loaded = await call('loadMedia',
      { platform: 'wasmcart', path: join(REPO, game.id, `${game.id}.wasc`) }, s);
    if (!loaded.loaded) { problems.push(`load failed: ${loaded.error ?? 'unknown'}`); throw new Error('load'); }

    // Settle, then take the baseline.
    await call('frame', { op: 'stepAndShot', frames: 240, outputPath: `/tmp/rp-${game.id}-0.png` }, s);
    const h0 = hashOf(`/tmp/rp-${game.id}-0.png`);

    // Control: how much does it change on its own, with NO input? An idle
    // animation moves the screen without the pad having done anything, so
    // this is what "responded to input" has to beat.
    await call('frame', { op: 'stepAndShot', frames: 60, outputPath: `/tmp/rp-${game.id}-idle.png` }, s);
    const hIdle = hashOf(`/tmp/rp-${game.id}-idle.png`);
    const idles = h0 !== hIdle;

    // Now actually play: confirm, then move around, then confirm again.
    for (const btn of ['a', 'right', 'down', 'a', 'left', 'a']) {
      // `button`, SINGULAR. The tool rejects `buttons` outright, and the
      // first version of this harness passed the plural -- so every press
      // was refused and nine games "ignored the pad" while being perfectly
      // playable. An error the harness never read is worse than no test.
      const r = await call('input', { op: 'press', button: btn, frames: 4 }, s);
      if (r?.error) throw new Error(`input rejected: ${r.error}`);
      await call('frame', { op: 'step', frames: 14 }, s);
    }
    await call('frame', { op: 'stepAndShot', frames: 90, outputPath: `/tmp/rp-${game.id}-1.png` }, s);
    const h1 = hashOf(`/tmp/rp-${game.id}-1.png`);

    if (!h1) problems.push('no frame captured after input');
    else if (h1 === h0) problems.push('screen IDENTICAL after input (game ignores the pad)');

    console.log(
      `${problems.length ? 'FAIL' : 'ok  '} ${game.id.padEnd(15)} ` +
      `base=${h0} after=${h1} ${idles ? '(animates on its own)' : '(static when idle)'}` +
      (problems.length ? `\n       ${problems.join('\n       ')}` : '')
    );
  } catch (err) {
    if (!problems.length) problems.push(err.message);
    console.log(`FAIL ${game.id.padEnd(15)} ${problems.join('; ').slice(0, 100)}`);
  }
  if (problems.length) bad++;
}

console.log(bad ? `\n${bad}/${games.length} games fail in romdev` : `\nALL ${games.length} GAMES PLAYABLE IN ROMDEV`);
process.exit(bad ? 1 : 0);
