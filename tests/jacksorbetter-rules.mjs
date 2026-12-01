// jacksorbetter rules gate (CI runs tests/<game>-rules.mjs): the shared poker rules check (tests/poker-rules.mjs) on this game's
// traces of the original Lua cart, with its controls, and the hand evaluator on 6000 hands.
import { spawnSync } from 'node:child_process';
import { join, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';

const r = spawnSync(process.execPath, [join(dirname(fileURLToPath(import.meta.url)), 'poker-rules.mjs'), 'jacks', 'eval'], { stdio: 'inherit' });
process.exit(r.status ?? 1);
