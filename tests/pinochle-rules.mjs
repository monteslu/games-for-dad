// pinochle rules: the C port (games/pinochle/src/rules.c) against the original Lua cart's rules, meld, scoring and
// CPU on 600 seeded deals (bids, trump, the pass, every meld by name, every card, every score), plus the C suite's
// invariants over thousands of hands; every check with a control that must fail. See tests/lib/tricks-rules.mjs.
//
//   node tests/pinochle-rules.mjs [--lua <games-for-dad pinochle/app dir> [--lua-bin <lua 5.4>]]
import { runTricksRules } from './lib/tricks-rules.mjs';
runTricksRules({ game: 'pinochle', seed: 11, deals: 600, minControls: 7 });
