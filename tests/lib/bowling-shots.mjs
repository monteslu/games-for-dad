// bowling's hook check, shared by the recorder (games/bowling/tools/capture-hook-reference.mjs, the original cart) and
// the gate (tests/bowling-hook.mjs, the port): the shots, the pad script that throws each one, and the reading of the
// cart's trace log.
//
// Both carts log the same three lines when traced (the original through a trace build of its main.lua, see the
// recorder; the port with BOWLING_TRACE set):
//   BT <aim rad> <power 0..1> <spin -1..1>     at the throw
//   BP <n> <x> <y> <z>                         the ball after each physics step of the roll, px (n from 1)
//   BE <pins down> <gutter 0|1> <x> <y> <z>    when the ball has come to rest; then a fresh rack and the first ball again
//
// Every shot is thrown on the pad from a fresh load, exactly as a player throws it in either game: the line steered
// with left or right (a frame is half a degree), the ball drawn back with down (a frame is a sixtieth of full power),
// the pull locked with the throw button, and the curve meter stopped with it K frames later (a frame moves the meter
// 1/51 of its half width from the middle; its middle 16% is straight).

export const LANE_HALF = 172; // BW_LANE_W / 2
export const STATIONS = Array.from({ length: 30 }, (_, i) => 700 + i * 100); // z, foul line (620) to just short of the rack (3740)

// K: 8 straight, 30 a mid right curve, 50 a full right, 127 a mid left, 150 a full left
const K = { straight: 8, midR: 30, fullR: 50, midL: 127, fullL: 150 };
export const SHOTS = [];
for (const [pname, pull] of [['full', 60], ['firm', 45], ['soft', 30]])
  for (const [kname, k] of Object.entries(K)) SHOTS.push({ name: `${pname}-${kname}`, aim: 0, pull, k });
SHOTS.push({ name: 'full-aimR6-fullL', aim: 6, pull: 60, k: 150 });
SHOTS.push({ name: 'firm-aimL4-midR', aim: -4, pull: 45, k: 30 });

// the input({op:'sequence'}) steps of one shot, from a ball waiting at the foul line, through `tail` frames of the roll
export function shotSteps(s, tail = 900) {
  const st = [];
  const idle = (n) => n > 0 && st.push({ input: { ports: [{}] }, frames: n });
  const hold = (btn, n) => n > 0 && st.push({ input: { ports: [{ [btn]: true }] }, frames: n });
  idle(4);
  if (s.aim) { hold(s.aim > 0 ? 'right' : 'left', Math.abs(s.aim)); idle(3); }
  hold('down', s.pull); idle(3);
  hold('a', 3); idle(s.k - 3); hold('a', 3);
  idle(tail);
  return st;
}

// the trace log of one shot (wasm({op:'events'}).log) as {bt, path, end}
export function readTrace(log) {
  let bt = null, end = null;
  const path = [];
  for (const { text } of log) {
    const w = text.trim().split(/\s+/);
    const i = w.findIndex((t) => t === 'BT' || t === 'BP' || t === 'BE');
    if (i < 0) continue;
    const v = w.slice(i + 1).map(Number);
    if (w[i] === 'BT') { if (bt) throw new Error('two throws in one shot\'s log'); bt = { aim: v[0], power: v[1], spin: v[2] }; }
    else if (w[i] === 'BP') path.push({ n: v[0], x: v[1], y: v[2], z: v[3] });
    else if (!end) end = { down: v[0], gutter: v[1], x: v[2], y: v[3], z: v[4] };
  }
  return { bt, path, end };
}

// the ball at each station down the lane: x and the step it got there, while it is still on the boards (it leaves
// them past |x| = LANE_HALF + 12, as both games count a gutter ball); `gutterZ` is where it left them, if it did
export function stations(path) {
  const out = [];
  let gutterZ = null, gutterSide = 0;
  for (let i = 1; i < path.length; i++) {
    const a = path[i - 1], b = path[i];
    if (gutterZ === null && Math.abs(b.x) > LANE_HALF + 12 && b.y < 52) { gutterZ = Math.round(b.z); gutterSide = Math.sign(b.x); }
    if (gutterZ !== null) break;
    for (const z of STATIONS)
      if (a.z < z && b.z >= z) {
        const t = (z - a.z) / (b.z - a.z);
        out.push({ z, x: +(a.x + (b.x - a.x) * t).toFixed(2), n: +(a.n + t).toFixed(2) });
      }
  }
  return { at: out, gutterZ, gutterSide };
}

// THE CURVE FOLLOWS THE METER: how far the ball went sideways, off the line it was aimed along, from the release to the
// pins (where it first reaches z HEAD_Z, a pin spacing short of the head pin) or to where it left the boards. `spin` is
// the curve it was thrown with: a right curve (+) bends toward -x, the near gutter as the camera sees it, so the meter's
// sign is -sign(spin). Returns {dx, ends: 'pins' | 'gutter' | 'stopped', z, side (the gutter's, 0 if none), meter}.
export const HEAD_Z = 3740 - 96;
export function hookTravel(path, aim) {
  if (!path.length) throw new Error('an empty path');
  const a = path[0];
  let end = path[path.length - 1], ends = 'stopped', side = 0;
  for (const p of path) {
    if (Math.abs(p.x) > LANE_HALF + 12 && p.y < 52) { end = p, ends = 'gutter', side = Math.sign(p.x); break; }
    if (p.z >= HEAD_Z) { end = p, ends = 'pins'; break; }
  }
  return { dx: +(end.x - a.x - Math.tan(aim) * (end.z - a.z)).toFixed(2), ends, z: Math.round(end.z), side };
}

// the direction rule on one shot's travel: the meter's sign, and never the far gutter (the one opposite the meter)
export function meterRule(t, spin) {
  const want = -Math.sign(spin), bad = [];
  if (Math.sign(t.dx) !== want) bad.push(`went ${t.dx} px sideways, against the meter (${want < 0 ? '-x' : '+x'})`);
  if (t.ends === 'gutter' && t.side === -want) bad.push(`ran into the far gutter at z ${t.z}`);
  return bad;
}
