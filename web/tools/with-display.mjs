// Run a command with a working DISPLAY, so Chromium can reach the real GPU.
//
// The browser tests need a display: without one Chromium silently falls back
// to SwiftShader, a CPU rasteriser, and testing GL carts on that measures the
// wrong machine entirely (smoke.mjs refuses to run when it detects one).
//
// The trap is the X COOKIE. On a Wayland desktop, Xwayland uses a private
// auth file whose name is random per session -- $XAUTHORITY often points
// somewhere else or is unset, so the browser cannot open the display even
// though :0 exists. The real path is in Xwayland's own command line, so read
// it from there rather than guessing.
//
// NO HARDCODED PATHS: everything is discovered at run time, so this works on
// any box and simply passes through where there is nothing to discover (a
// plain X session, or CI with Xvfb).

import { spawnSync } from 'node:child_process';

const argv = process.argv.slice(2);
if (argv.length === 0) {
  console.error('usage: node tools/with-display.mjs <command> [args...]');
  process.exit(2);
}

const env = { ...process.env };

if (!env.DISPLAY) env.DISPLAY = ':0';

// Find the live Xwayland auth file, if this is a Wayland session.
if (!env.XAUTHORITY) {
  const ps = spawnSync('ps', ['-o', 'args=', '-C', 'Xwayland'], { encoding: 'utf8' });
  const m = ps.stdout?.match(/-auth\s+(\S+)/);
  if (m) {
    env.XAUTHORITY = m[1];
    console.log(`display: ${env.DISPLAY} (Xwayland cookie ${m[1]})`);
  } else {
    console.log(`display: ${env.DISPLAY}`);
  }
} else {
  console.log(`display: ${env.DISPLAY} (XAUTHORITY already set)`);
}

const res = spawnSync(argv[0], argv.slice(1), { env, stdio: 'inherit' });
process.exit(res.status ?? 1);
