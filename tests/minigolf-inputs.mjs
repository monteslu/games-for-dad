// Writes minigolf's input scripts for its gates (tests/minigolf-gates.json): a person's putts on the pad and by touch
// and the mouse, each with a control that must fail. Hole 1's tee is at (372, 378) and its cup at (1548, 703); the
// pad's putter starts aimed at the cup.
//
//   node tests/minigolf-inputs.mjs
//
// minigolf-pad.json: Play, the putter drawn back for 56 frames (full power, 299 px), putt: a hole in one; then on
//   hole 2 the putter turned for 20 frames and drawn back halfway, putt. CONTROL: the same with no draw-back, so both
//   putts are nudges and no stroke is played.
// minigolf-touch.json: Play, a finger pressed in the middle of the screen and dragged 220 px left (a putt to the right
//   along the green), let go; then the mouse pressed lower down and dragged 160 px up-left, let go. CONTROL: both drags
//   only 5 px long (under the 8 px dead zone): no putt.
import { writeFileSync } from 'node:fs';
import { join, resolve, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';

const ROOT = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const out = (name, steps) => writeFileSync(join(ROOT, 'tests', name), '[' + steps.map((s) => JSON.stringify(s)).join(',\n ') + ']\n');

function pad(draw1, draw2) {
  const s = [{ frame: 20, buttons: ['south'] }, { frame: 24 }];
  if (draw1) s.push({ frame: 64, buttons: ['down'] }, { frame: 64 + draw1 });
  s.push({ frame: 130, buttons: ['south'] }, { frame: 133 });
  // the ball runs to the cup and the next hole is built by frame 400
  s.push({ frame: 520, buttons: ['right'] }, { frame: 540 });
  if (draw2) s.push({ frame: 560, buttons: ['down'] }, { frame: 560 + draw2 });
  s.push({ frame: 620, buttons: ['east'] }, { frame: 623 });
  return s;
}
function drag(kind, at, x0, y0, dx, dy, frames) {
  const s = [];
  for (let i = 0; i <= frames; i++) {
    const t = i / frames, x = Math.round(x0 + dx * t), y = Math.round(y0 + dy * t);
    s.push(kind === 'touch' ? { frame: at + i, touches: [{ id: 1, x, y }] } : { frame: at + i, mouse: { x, y, buttons: ['left'] } });
  }
  s.push(kind === 'touch' ? { frame: at + frames + 1 } : { frame: at + frames + 1, mouse: { x: Math.round(x0 + dx), y: Math.round(y0 + dy) } });
  return s;
}
function touch(kt, km) {
  return [{ frame: 20, buttons: ['south'] }, { frame: 24 }, ...drag('touch', 80, 960, 540, -220 * kt, 0, 20),
    ...drag('mouse', 520, 1100, 800, -110 * km, -120 * km, 16), { frame: 540 }];
}
out('minigolf-pad.json', pad(56, 28));
out('minigolf-pad-control.json', pad(0, 0));
out("minigolf-touch.json", touch(1, 1));
out('minigolf-touch-control.json', touch(5 / 220, 5 / Math.hypot(110, 120)));
console.log('wrote tests/minigolf-pad.json, minigolf-pad-control.json, minigolf-touch.json, minigolf-touch-control.json');
