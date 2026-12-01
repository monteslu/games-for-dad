// Writes the poker games' gate input scripts (tests/<game>-pad.json, -touch.json and their controls):
//   node tests/poker-inputs.mjs
// The pad scripts play on the d-pad and the confirm buttons alone (south and east both); the touch scripts on taps
// and mouse clicks alone (the pad only presses Play on the title). Each control is the same script with every
// confirm press moved to an unbound button (west) or every tap moved onto the bare felt, so no hand is dealt.
import { writeFileSync } from 'node:fs';
import { join, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';

const DIR = dirname(fileURLToPath(import.meta.url));
const press = (out, frame, b) => { out.push({ frame, buttons: [b] }, { frame: frame + 4 }); };
const tap = (out, frame, x, y, id = 1) => { out.push({ frame, touches: [{ id, x, y }] }, { frame: frame + 4 }); };
const write = (name, steps) => writeFileSync(join(DIR, name), '[' + steps.map((s) => JSON.stringify(s)).join(',\n ') + ']\n');
const swapConfirm = (steps) => steps.map((s) => (s.buttons ? { ...s, buttons: s.buttons.map((b) => (b === 'south' || b === 'east') && s.frame > 30 ? 'west' : b) } : s));
const onFelt = (steps) => steps.map((s) => (s.touches ? { ...s, touches: s.touches.map((t) => ({ ...t, x: 960, y: 760 })) } : s));

// Jacks or Better on the pad: Play; deal; right, hold; right, right, hold (with east); down to DRAW, draw; deal again
// once the result shows; down, draw at once (nothing held); deal a third hand; hold the first card; up from the
// button climbs to the middle card, hold it; down, draw.
{
  const s = [];
  press(s, 20, 'south');
  press(s, 100, 'south');
  press(s, 200, 'right'); press(s, 215, 'south');
  press(s, 230, 'right'); press(s, 245, 'right'); press(s, 260, 'east');
  press(s, 275, 'down'); press(s, 290, 'south');
  press(s, 420, 'south');
  press(s, 520, 'down'); press(s, 540, 'east');
  press(s, 660, 'south');
  press(s, 760, 'south'); press(s, 775, 'down'); press(s, 790, 'up'); press(s, 805, 'south');
  press(s, 820, 'down'); press(s, 835, 'south');
  write('jacksorbetter-pad.json', s);
  write('jacksorbetter-pad-control.json', swapConfirm(s));
}
// Jacks or Better by touch and the mouse (the pad only presses Play): DEAL tapped; the second and fourth cards tapped
// (held) by two fingers, the fourth tapped again (let go) and the fifth clicked with the mouse; DRAW tapped; DEAL again;
// DRAW at once. The cards' middles are the game's own (debug field view.card_xy). The control taps the bare felt.
{
  const CARD = [[418, 523], [687, 523], [960, 523], [1233, 523], [1502, 523]];
  const BTN = [960, 930];
  const s = [];
  const click = (out, frame, x, y) => { out.push({ frame, mouse: { x, y, buttons: ['left'] } }, { frame: frame + 4, mouse: { x, y, buttons: [] } }); };
  press(s, 20, 'south');
  tap(s, 100, ...BTN, 1);
  tap(s, 200, ...CARD[1], 2); tap(s, 220, ...CARD[3], 7); tap(s, 240, ...CARD[3], 1);
  click(s, 260, ...CARD[4]);
  tap(s, 290, ...BTN, 3);
  tap(s, 420, ...BTN, 1);
  tap(s, 540, ...BTN, 9);
  write('jacksorbetter-touch.json', s);
  write('jacksorbetter-touch-control.json', onFelt(s).map((x) => (x.mouse ? { ...x, mouse: { ...x.mouse, x: 960, y: 760 } } : x)));
}
// The studs on the pad: Play, then every 45 frames a confirm (deal, or the focused action: check or call), and now and
// then down (to bet or raise) or down twice (fold) before it: every action of the menu gets played.
for (const game of ['fivecardstud', 'sevencardstud']) {
  const s = [];
  press(s, 20, 'south');
  for (let f = 100, k = 0; f < 2300; f += 45, k++) {
    if (k % 7 === 3) { press(s, f, 'down'); f += 14; }
    if (k % 11 === 6) { press(s, f, 'down'); f += 14; press(s, f, 'down'); f += 14; }
    press(s, f, k % 2 ? 'east' : 'south');
  }
  write(`${game}-pad.json`, s);
  write(`${game}-pad-control.json`, swapConfirm(s));
  // touch: the button column (DEAL is its first place; CHECK or CALL, BET or RAISE, FOLD below it)
  const t = [];
  press(t, 20, 'south');
  const slot = (i) => [1585 + 155, 520 + i * 148 + 46];
  for (let f = 100, k = 0; f < 2300; f += 45, k++) {
    const i = k % 9 === 4 ? 1 : k % 13 === 8 ? 2 : 0;
    tap(t, f, ...slot(i), 1 + (k % 9));
  }
  write(`${game}-touch.json`, t);
  write(`${game}-touch-control.json`, onFelt(t));
}
console.log('wrote the poker gate inputs');
