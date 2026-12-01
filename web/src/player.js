// The player: one cart, one canvas, one rAF loop.
//
// This is wasmcart-web-test's main.js reduced to the parts a shipping site
// needs, and it inherits that file's hard-won details rather than
// rediscovering them. The ones that are NOT obvious, and that a rewrite
// would get wrong:
//
//   * AUDIO MUST BE RESUMED FROM A GESTURE. Browsers start an AudioContext
//     suspended, so a cart that begins on page load is silent forever
//     unless something resumes it inside a real click/key/touch handler.
//     The gallery's "play" click is that gesture.
//   * A FRAMEBUFFER CART IS ARGB, A CANVAS IS RGBA. The byte order differs
//     and the swap is per-pixel. All ten of these games are GL carts and
//     never touch that path, but a wrong blit renders blue-for-red rather
//     than failing, so the loop is kept honest here.
//   * GL AND 2D CONTEXTS CANNOT SHARE A CANVAS. Once a canvas has handed
//     out one kind of context it will never give the other, so switching
//     carts REPLACES the canvas element rather than reusing it.
//   * runFrame MAY CHANGE RESOLUTION. A cart can resize after its first
//     frame (deferred init), so the canvas is re-checked every frame
//     rather than only at load.

import { CartHostWeb, BUTTON } from 'wasmcart/web';
import { createInput } from './vendor/gamepad-utils/index.js';

const MAX_AUDIO_RATE = 768000;
const MIN_AUDIO_RATE = 3000;

/** A gamepad-utils pad -> the wasmcart pad struct. */
function padToCart(gp) {
  let buttons = 0;
  if (gp.BUTTON_SOUTH.pressed) buttons |= BUTTON.A;
  if (gp.BUTTON_EAST.pressed) buttons |= BUTTON.B;
  if (gp.BUTTON_WEST.pressed) buttons |= BUTTON.X;
  if (gp.BUTTON_NORTH.pressed) buttons |= BUTTON.Y;
  if (gp.LEFT_SHOULDER.pressed) buttons |= BUTTON.L;
  if (gp.RIGHT_SHOULDER.pressed) buttons |= BUTTON.R;
  if (gp.START.pressed) buttons |= BUTTON.START;
  if (gp.SELECT.pressed) buttons |= BUTTON.SELECT;
  if (gp.DPAD_UP.pressed) buttons |= BUTTON.UP;
  if (gp.DPAD_DOWN.pressed) buttons |= BUTTON.DOWN;
  if (gp.DPAD_LEFT.pressed) buttons |= BUTTON.LEFT;
  if (gp.DPAD_RIGHT.pressed) buttons |= BUTTON.RIGHT;
  if (gp.LEFT_STICK.pressed) buttons |= BUTTON.L3;
  if (gp.RIGHT_STICK.pressed) buttons |= BUTTON.R3;

  return {
    connected: true,
    buttons,
    leftX: Math.round(gp.LEFT_STICK_X * 32767),
    leftY: Math.round(gp.LEFT_STICK_Y * 32767),
    rightX: Math.round(gp.RIGHT_STICK_X * 32767),
    rightY: Math.round(gp.RIGHT_STICK_Y * 32767),
    // 32767, not 255: wasmcart ABI v4 widened wc_pad_t's triggers from
    // uint8 to int16, so they now share the sticks' scale above. Left at
    // 255 a fully pressed trigger reads to the cart as under 1% travel.
    leftTrigger: Math.round(gp.LEFT_TRIGGER.value * 32767),
    rightTrigger: Math.round(gp.RIGHT_TRIGGER.value * 32767),
    name: gp.id === 'keyboard' ? 'Keyboard' : (gp.id || ''),
  };
}

export class Player {
  /**
   * @param {HTMLElement} container - the canvas's parent; sized by CSS.
   * @param {(msg: string) => void} [onStatus]
   */
  constructor(container, onStatus) {
    this.container = container;
    this.onStatus = onStatus || (() => {});
    this.cart = null;
    this.canvas = null;
    this.gl = null;
    this.ctx2d = null;
    this.imageData = null;
    this.audioCtx = null;
    this.audioNextTime = 0;
    this.running = false;
    this.input = createInput({ target: document });
    this._onResize = () => this._scaleCanvas();
    window.addEventListener('resize', this._onResize);
    this._pointerHandlers = [];
  }

  /**
   * Wire mouse and touch through to the cart.
   *
   * Carts poll `wc.pointer(slot)` for slots 0..9 (0 is the mouse, 1..9 are
   * fingers), so the host has to be fed pointer state or every tap is
   * swallowed. Three of these games are explicitly built to be tapped --
   * Jewels' own help text says "Tap a jewel" -- and without this they can
   * only be played with a pad or keyboard.
   *
   * COORDINATES ARE CART PIXELS, NOT CSS PIXELS. The canvas is letterboxed
   * to fit its box, so a click at CSS (300,200) is somewhere else entirely
   * in a 1920x1080 cart. Scale by the ratio of backing store to displayed
   * size, or every tap lands in the wrong place -- and worse on a phone,
   * where the scale factor is largest.
   */
  _attachPointer() {
    const canvas = this.canvas;
    if (!canvas) return;

    // Browser pointerId -> cart slot. Slot 0 is reserved for the mouse so a
    // desk user always lands there; touches take 1..9, as the carts expect.
    const slots = new Map();
    const freeSlots = [1, 2, 3, 4, 5, 6, 7, 8, 9];

    const toCart = (ev) => {
      const r = canvas.getBoundingClientRect();
      // A zero-sized rect means the canvas is not laid out yet; ignore
      // rather than divide by zero and send NaN into the cart.
      if (!r.width || !r.height) return null;
      return {
        x: Math.round(((ev.clientX - r.left) / r.width) * canvas.width),
        y: Math.round(((ev.clientY - r.top) / r.height) * canvas.height),
      };
    };

    const slotFor = (ev) => {
      if (ev.pointerType === 'mouse') return 0;
      let s = slots.get(ev.pointerId);
      if (s === undefined) {
        s = freeSlots.shift();
        if (s === undefined) return null;   // more than 9 fingers: ignore
        slots.set(ev.pointerId, s);
      }
      return s;
    };

    const down = (ev) => {
      if (!this.cart) return;
      const p = toCart(ev);
      const slot = slotFor(ev);
      if (!p || slot === null) return;
      // Keep receiving move/up even if the finger leaves the canvas, so a
      // drag that runs off the edge still ends cleanly.
      canvas.setPointerCapture?.(ev.pointerId);
      this.cart.pointerDown(slot, p.x, p.y, ev.button || 0);
      ev.preventDefault();
    };

    const move = (ev) => {
      if (!this.cart) return;
      const p = toCart(ev);
      const slot = slotFor(ev);
      if (!p || slot === null) return;
      this.cart.pointerMove(slot, p.x, p.y);
    };

    const up = (ev) => {
      if (!this.cart) return;
      const slot = slotFor(ev);
      if (slot === null) return;
      this.cart.pointerUp(slot, ev.button || 0);
      if (slot !== 0) {
        slots.delete(ev.pointerId);
        freeSlots.push(slot);
        freeSlots.sort((a, b) => a - b);
      }
      ev.preventDefault();
    };

    const opts = { passive: false };
    const pairs = [
      ['pointerdown', down], ['pointermove', move],
      ['pointerup', up], ['pointercancel', up],
    ];
    for (const [name, fn] of pairs) {
      canvas.addEventListener(name, fn, opts);
      this._pointerHandlers.push([name, fn]);
    }
    // A touch that scrolls or zooms the page is a touch the game never sees.
    canvas.style.touchAction = 'none';
  }

  _detachPointer() {
    for (const [name, fn] of this._pointerHandlers) {
      this.canvas?.removeEventListener(name, fn);
    }
    this._pointerHandlers = [];
  }

  /**
   * Fetch and start a cart.
   * MUST be called from a user gesture, or audio never resumes.
   * @param {string} url
   * @param {(received: number, total: number) => void} [onProgress]
   */
  async load(url, onProgress) {
    this.stop();

    const bytes = await this._fetchCart(url, onProgress);

    // THE BYTES ARE THE GROUND TRUTH, not the content-type: a dev server or a
    // misconfigured host can label anything however it likes. A cart is
    // either a ZIP (`PK\x03\x04`) or a bare wasm module (`\0asm`); anything
    // else is something the server substituted, most often an SPA fallback
    // page. Checking here turns the host's opaque "expected .wasc (ZIP) or
    // .wasm bytes" into a message naming the URL and the fix.
    const isZip = bytes[0] === 0x50 && bytes[1] === 0x4b;
    const isWasm =
      bytes[0] === 0x00 && bytes[1] === 0x61 && bytes[2] === 0x73 && bytes[3] === 0x6d;
    if (!isZip && !isWasm) {
      const head = new TextDecoder().decode(bytes.subarray(0, 60)).trim();
      throw new Error(
        `${url} did not return a cart (got ${bytes.length} bytes starting ` +
        `"${head.slice(0, 40)}"). It was probably never built -- run that ` +
        `game's build.sh, or \`npm run carts\` for all of them.`
      );
    }

    // A fresh canvas per cart: a canvas that has produced a 2D context can
    // never produce a WebGL2 one, and vice versa.
    this._replaceCanvas();

    // SIZE THE CANVAS BEFORE THE CONTEXT EXISTS. The GL viewport is
    // initialised from the drawing buffer at context-creation time, and the
    // host does not reset it -- so creating the context on a 320x240
    // placeholder and resizing afterwards left the viewport at 320x240 for
    // the life of the cart. Every game then drew its full 1920x1080 frame
    // into a small corner of the canvas, which is exactly what it looked
    // like: a whole game shrunk into the bottom-left.
    //
    // preferredWidth/Height below are only a HINT; the cart may pick its own
    // size and getInfo() is authoritative. Sizing to the hint first means the
    // common case (a cart that accepts it) is right from frame one, and the
    // resize path further down handles a cart that disagrees.
    this.canvas.width = 1920;
    this.canvas.height = 1080;

    this.gl = this.canvas.getContext('webgl2', {
      antialias: false,
      desynchronized: true,
    });
    if (!this.gl) {
      throw new Error(
        'This browser could not create a WebGL2 context, which every game here needs.'
      );
    }

    this.cart = new CartHostWeb();
    await this.cart.load(bytes, {
      glBackend: this.gl,
      audioSampleRate: 48000,
      preferredWidth: 1920,
      preferredHeight: 1080,
    });

    const info = this.cart.getInfo();

    // A pure framebuffer cart needs a 2D context, which means yet another
    // canvas -- the WebGL2 one above cannot be re-typed.
    if (!this.cart.usesGL && !(info.gpuApi > 0)) {
      this._replaceCanvas();
      this.gl = null;
      this.ctx2d = this.canvas.getContext('2d');
    }

    // If the cart chose a size other than the hint, the canvas must follow --
    // and so must the GL viewport, since resizing the canvas resets the
    // drawing buffer but NOT the viewport the context was created with.
    if (this.canvas.width !== info.width || this.canvas.height !== info.height) {
      this.canvas.width = info.width;
      this.canvas.height = info.height;
      this.gl?.viewport(0, 0, info.width, info.height);
    }
    this._scaleCanvas();

    // Wire pointer input now: the canvas is final (a framebuffer cart may
    // have replaced it above) and the cart exists to receive events.
    this._detachPointer();
    this._attachPointer();

    if (info.audioPtr) this._initAudio(info.audioSampleRate);

    this.onStatus(
      `${info.width}x${info.height} · ${this.cart.usesGL ? 'GL' : 'framebuffer'}`
    );

    this.running = true;
    requestAnimationFrame(this._frame);
  }

  /** Fetch with progress, so a big cart is not a frozen screen. */
  async _fetchCart(url, onProgress) {
    const res = await fetch(url);
    if (!res.ok) {
      throw new Error(`Could not load the game (${res.status} ${res.statusText}).`);
    }

    // A 200 IS NOT PROOF IT IS A CART. A single-page site answers unknown
    // paths with index.html, so a missing or misnamed cart arrives as HTML
    // with a cheerful 200 -- and the host then reports "expected .wasc (ZIP)
    // or .wasm bytes", which says nothing about the actual problem. Catch it
    // here, where the URL is still in hand, and say what went wrong.
    const type = res.headers.get('content-type') || '';
    if (type.includes('text/html')) {
      throw new Error(
        `That game's cart is not on the server (got a web page instead of a ` +
        `cart at ${url}). It probably was not built -- run its build.sh, or ` +
        `\`npm run carts\` for all of them.`
      );
    }

    const total = Number(res.headers.get('content-length')) || 0;
    // No body reader, or no length to measure against: just take the bytes.
    if (!res.body || !onProgress) {
      return new Uint8Array(await res.arrayBuffer());
    }

    const reader = res.body.getReader();
    const chunks = [];
    let received = 0;
    for (;;) {
      const { done, value } = await reader.read();
      if (done) break;
      chunks.push(value);
      received += value.length;
      onProgress(received, total);
    }

    const out = new Uint8Array(received);
    let at = 0;
    for (const c of chunks) {
      out.set(c, at);
      at += c.length;
    }
    return out;
  }

  _replaceCanvas() {
    const next = document.createElement('canvas');
    next.className = 'screen';
    next.width = 320;
    next.height = 240;
    if (this.canvas) this.canvas.replaceWith(next);
    else this.container.appendChild(next);
    this.canvas = next;
    this.gl = null;
    this.ctx2d = null;
    this.imageData = null;
  }

  // Letterbox: fit the cart's aspect inside the container, never crop, never
  // stretch. The container is sized by CSS so this stays a pure calculation.
  _scaleCanvas() {
    if (!this.canvas) return;
    // In fullscreen the CSS rule owns the size (100vw/vh + object-fit), so
    // writing inline styles here would fight it and win, pinning the canvas
    // at its windowed size on a full screen.
    if (document.fullscreenElement === this.canvas) {
      this.canvas.style.width = '';
      this.canvas.style.height = '';
      return;
    }
    const w = this.canvas.width;
    const h = this.canvas.height;
    const box = this.container.getBoundingClientRect();
    if (!box.width || !box.height || !w || !h) return;
    const scale = Math.min(box.width / w, box.height / h);
    this.canvas.style.width = `${Math.floor(w * scale)}px`;
    this.canvas.style.height = `${Math.floor(h * scale)}px`;
  }

  _initAudio(rate) {
    const sampleRate =
      rate >= MIN_AUDIO_RATE && rate <= MAX_AUDIO_RATE ? rate : 48000;
    this.audioCtx = new AudioContext({ sampleRate });
    this.audioNextTime = 0;
    // Called from the gallery's click, so this resume is allowed.
    if (this.audioCtx.state === 'suspended') this.audioCtx.resume();
  }

  _queueAudio(samples, isF32, rate) {
    const ctx = this.audioCtx;
    if (!ctx || !samples || samples.length === 0) return;
    if (ctx.state === 'suspended') ctx.resume();

    const frames = samples.length / 2; // interleaved stereo
    const buffer = ctx.createBuffer(2, frames, rate || ctx.sampleRate);
    const left = buffer.getChannelData(0);
    const right = buffer.getChannelData(1);
    if (isF32) {
      for (let i = 0; i < frames; i++) {
        left[i] = samples[i * 2];
        right[i] = samples[i * 2 + 1];
      }
    } else {
      for (let i = 0; i < frames; i++) {
        left[i] = samples[i * 2] / 32768;
        right[i] = samples[i * 2 + 1] / 32768;
      }
    }

    const src = ctx.createBufferSource();
    src.buffer = buffer;
    src.connect(ctx.destination);
    // Queue back to back. If we have fallen behind, restart from now rather
    // than scheduling in the past, which would drop the buffer silently.
    const now = ctx.currentTime;
    if (this.audioNextTime < now) this.audioNextTime = now;
    src.start(this.audioNextTime);
    this.audioNextTime += buffer.duration;
  }

  // ARGB8888 (B,G,R,A in memory order) -> RGBA for putImageData.
  _drawFramebuffer(fb, width, height) {
    if (!this.ctx2d) return;
    if (
      !this.imageData ||
      this.imageData.width !== width ||
      this.imageData.height !== height
    ) {
      this.imageData = this.ctx2d.createImageData(width, height);
    }
    const dst = this.imageData.data;
    for (let i = 0, n = width * height; i < n; i++) {
      const p = i * 4;
      dst[p] = fb[p + 2];
      dst[p + 1] = fb[p + 1];
      dst[p + 2] = fb[p];
      dst[p + 3] = 255;
    }
    this.ctx2d.putImageData(this.imageData, 0, 0);
  }

  _frame = () => {
    if (!this.running || !this.cart) return;

    let pads = [];
    try {
      for (const gp of this.input.getInput()) {
        if (!gp || !gp.BUTTON_SOUTH) continue;
        try {
          pads.push(padToCart(gp));
        } catch {
          // A pad whose getters throw is skipped, not fatal.
        }
      }
    } catch {
      pads = [];
    }

    const result = this.cart.runFrame(pads);
    if (!result) {
      requestAnimationFrame(this._frame);
      return;
    }

    // A cart may resize after its first frame.
    if (
      result.width !== this.canvas.width ||
      result.height !== this.canvas.height
    ) {
      this.canvas.width = result.width;
      this.canvas.height = result.height;
      // Resizing a canvas resets its drawing buffer but leaves the GL
      // viewport where it was, so it has to be re-set or the cart renders
      // into a corner from here on. Same trap as at load.
      this.gl?.viewport(0, 0, result.width, result.height);
      this._scaleCanvas();
    }

    if (result.framebuffer) {
      this._drawFramebuffer(result.framebuffer, result.width, result.height);
    }
    if (result.audio) {
      this._queueAudio(
        result.audio,
        this.cart.info.audioIsF32,
        this.cart.info.audioSampleRate
      );
    }

    requestAnimationFrame(this._frame);
  };

  stop() {
    this.running = false;
    this._detachPointer();
    if (this.cart) {
      this.cart.destroy();
      this.cart = null;
    }
    if (this.audioCtx) {
      this.audioCtx.close();
      this.audioCtx = null;
    }
  }

  destroy() {
    this.stop();
    window.removeEventListener('resize', this._onResize);
    this.input?.destroy?.();
  }
}
