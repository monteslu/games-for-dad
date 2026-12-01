// poker-shot: frames of a poker cart through romdev (its own host and session), with its debug state at each, for
// looking at the game and for the launcher art and the README picture.
//
//   node tests/poker-shot.mjs <app> <gl|webgpu> <out dir> <frame>[,<frame>...] [--cmd "<request>"]... [KEY=VALUE ...]
//
// Writes <out dir>/<app>-<gpu>-<frame>.png at each frame (ascending; stepped in ranges, never a call a frame) and
// prints the game's debug fields there. KEY=VALUE pairs go to the cart's environment before its first frame.
import { mkdirSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { openCart } from './lib/romdev.mjs';

const args = process.argv.slice(2);
const pos = [], cmds = [], env = [];
for (let i = 0; i < args.length; i++) {
  if (args[i] === '--cmd') cmds.push(args[++i]);
  else if (/^[A-Z_][A-Z0-9_]*=/.test(args[i])) env.push(args[i]);
  else pos.push(args[i]);
}
const [app, gpu, dir, list] = pos;
if (!app || !['gl', 'webgpu'].includes(gpu) || !dir || !list) {
  console.error('usage: poker-shot.mjs <app> <gl|webgpu> <out dir> <frame>[,<frame>...] [--cmd "<request>"]... [KEY=VALUE ...]');
  process.exit(2);
}
const frames = list.split(',').map(Number).sort((a, b) => a - b);
mkdirSync(resolve(dir), { recursive: true });
const h = await openCart(app, { gpu, seed: null, tag: 'shot', load: env.length ? { firstCommand: `env ${env.join(' ')}` } : {} });
try {
  for (const c of cmds) await h.command(c);
  for (const f of frames) {
    if (f > h.frame) await h.step(f - h.frame);
    const file = join(resolve(dir), `${app}-${gpu}-${f}.png`);
    await h.shot(file);
    const st = await h.state();
    const pick = Object.fromEntries(Object.entries(st).filter(([k]) => /^(game|view|input|ck)\./.test(k)));
    console.log(`${file} ${JSON.stringify(pick)}`);
  }
} finally {
  await h.close();
}
