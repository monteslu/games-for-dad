// spades rules: the C port (games/spades/src/rules.c) against the original Lua cart's rules, scoring and CPU on
// 400 seeded deals, plus the C suite's invariants over thousands of games; every check with a control that must
// fail. See tests/lib/tricks-rules.mjs.
//
//   node tests/spades-rules.mjs [--lua <games-for-dad spades/app dir> [--lua-bin <lua 5.4>]]
import { runTricksRules } from './lib/tricks-rules.mjs';
runTricksRules({ game: 'spades', seed: 7, deals: 400, minControls: 7 });
