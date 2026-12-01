// The site: a catalog of games, and a player for one of them.
//
// Two views in one page, swapped by the hash (#/ and #/play/<id>), so the
// back button works and a game has a linkable URL without pulling in a
// router. State lives in the hash and nowhere else.
//
// THE LOAD IS ALWAYS FROM A CLICK. Browsers keep an AudioContext suspended
// until a real user gesture, so a cart started any other way -- on page
// load, from a hash on first paint -- plays silently forever. Landing
// directly on #/play/<id> therefore shows a start button rather than
// autoplaying: one click, and the sound works.

import { GAMES, GAMES_BY_ID, cartURL } from './games.js';
import { Player } from './player.js';
import { ControllerMapper, findUnmappedGamepads } from './mapper.js';

const app = document.getElementById('app');
const mapper = new ControllerMapper();
let player = null;

// ── catalog ───────────────────────────────────────────────────────────────

function renderCatalog() {
  teardownPlayer();
  document.body.classList.remove('playing');

  app.innerHTML = `
    <header class="masthead">
      <h1>Games for Dad</h1>
      <p class="tagline">
        Ten original games built for one player: a gamepad, a TV, and no
        clock on any of them. They run right here in the browser.
      </p>
    </header>
    <ul class="catalog">
      ${GAMES.map(
        (g) => `
        <li>
          <a class="game" href="#/play/${g.id}">
            <img class="icon" src="icons/${g.id}.png" alt="" width="64" height="64" loading="lazy">
            <span class="game-text">
              <span class="game-title">${g.title}</span>
              <span class="game-blurb">${g.blurb}</span>
            </span>
          </a>
        </li>`
      ).join('')}
    </ul>
    <footer class="footer">
      <p>
        A gamepad is the best way to play. No pad? The keyboard works:
        <kbd>W</kbd><kbd>A</kbd><kbd>S</kbd><kbd>D</kbd> to move,
        <kbd>,</kbd> to confirm.
      </p>
    </footer>
  `;
}

// ── player ────────────────────────────────────────────────────────────────

function renderPlayer(game) {
  teardownPlayer();
  document.body.classList.add('playing');

  app.innerHTML = `
    <div class="stage" id="stage">
      <div class="screen-box" id="screen-box">
        <div class="overlay" id="overlay">
          <h2>${game.title}</h2>
          <p class="note">${game.note}</p>
          <button class="primary" id="start">Start</button>
          <p class="hint" id="hint"></p>
        </div>
      </div>
      <div class="controls">
        <a class="btn" href="#/">&larr; Catalog</a>
        <button class="btn" id="fullscreen">Fullscreen</button>
        <button class="btn" id="config">Gamepad setup</button>
        <span class="status" id="status"></span>
      </div>
    </div>
  `;

  const box = document.getElementById('screen-box');
  const overlay = document.getElementById('overlay');
  const status = document.getElementById('status');
  const hint = document.getElementById('hint');

  player = new Player(box, (msg) => {
    status.textContent = msg;
  });
  // A handle for tools/pointer.mjs, which wraps the cart's pointer entry
  // points to prove taps actually arrive. Harmless in production: it is one
  // reference to an object the page already owns.
  window.__player = player;

  document.getElementById('start').addEventListener('click', async () => {
    overlay.innerHTML = '<p class="loading" id="loading">Loading&hellip;</p>';
    const loading = document.getElementById('loading');
    try {
      await player.load(cartURL(game), (received, total) => {
        loading.textContent = total
          ? `Loading… ${Math.round((received / total) * 100)}%`
          : `Loading… ${(received / 1048576).toFixed(1)} MB`;
      });
      overlay.remove();
    } catch (err) {
      // Say what failed in words the player can act on, and keep the
      // console copy for whoever is debugging it.
      console.error(err);
      overlay.innerHTML = `
        <h2>That did not load</h2>
        <p class="note">${err.message}</p>
        <a class="primary" href="#/">Back to the catalog</a>`;
    }
  });

  // FULLSCREEN THE CANVAS, not the stage. Fullscreening the stage takes the
  // control row and the letterbox chrome up with it, so the game ends up
  // surrounded by a toolbar on a black field -- which is not what anyone
  // means by fullscreen. The canvas alone fills the screen, and Escape (or
  // the button, once you move the mouse) comes back out.
  const fsBtn = document.getElementById('fullscreen');
  fsBtn.addEventListener('click', () => {
    if (document.fullscreenElement) document.exitFullscreen();
    else player?.canvas?.requestFullscreen?.().catch(() => {});
  });
  document.addEventListener('fullscreenchange', onFullscreenChange);

  document.getElementById('config').addEventListener('click', () => {
    const pads = navigator.getGamepads?.() ?? [];
    const live = [...pads].filter(Boolean);
    if (live.length === 0) {
      hint.textContent =
        'No gamepad detected. Plug one in and press a button, then try again.';
      return;
    }
    // Prefer one the browser could not map itself; that is the pad that
    // actually needs this.
    const unmapped = findUnmappedGamepads?.() ?? [];
    const target = unmapped.length ? unmapped[0].index : live[0].index;
    mapper.open(target);
  });
}

function onFullscreenChange() {
  const btn = document.getElementById('fullscreen');
  if (btn) btn.textContent = document.fullscreenElement ? 'Exit fullscreen' : 'Fullscreen';
  // The stage changed size, so the letterbox needs recomputing.
  player?._scaleCanvas();
}

function teardownPlayer() {
  document.removeEventListener('fullscreenchange', onFullscreenChange);
  if (player) {
    player.destroy();
    player = null;
  }
}

// ── routing ───────────────────────────────────────────────────────────────

function route() {
  const m = location.hash.match(/^#\/play\/([\w-]+)$/);
  const game = m && GAMES_BY_ID.get(m[1]);
  if (game) renderPlayer(game);
  else renderCatalog();
}

window.addEventListener('hashchange', route);
route();
