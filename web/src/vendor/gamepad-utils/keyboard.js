/**
 * Keyboard adapter — normalizes DOM and SDL keyboard events into key state.
 * Uses event.code (physical key position) for international keyboard support.
 */

// Default keyboard mapping: event.code → standard gamepad input
// WASD = left stick + dpad, Arrows = right stick
export const DEFAULT_KEYMAP = {
  // WASD → left stick axes AND dpad buttons
  DPAD_UP: 'KeyW',
  DPAD_DOWN: 'KeyS',
  DPAD_LEFT: 'KeyA',
  DPAD_RIGHT: 'KeyD',

  // Arrows → right stick axes
  RIGHT_STICK_UP: 'ArrowUp',
  RIGHT_STICK_DOWN: 'ArrowDown',
  RIGHT_STICK_LEFT: 'ArrowLeft',
  RIGHT_STICK_RIGHT: 'ArrowRight',

  // Face buttons (right-hand cluster)
  //   l  ;     →   W  N
  //   ,  .     →   S  E
  BUTTON_SOUTH: 'Comma',
  BUTTON_EAST: 'Period',
  BUTTON_NORTH: 'Semicolon',
  BUTTON_WEST: 'KeyL',

  // Shoulders / triggers
  LEFT_SHOULDER: 'KeyQ',
  RIGHT_SHOULDER: 'KeyE',
  LEFT_TRIGGER: 'KeyZ',
  RIGHT_TRIGGER: 'KeyX',

  // System
  SELECT: 'Backslash',
  START: 'Enter',
  GUIDE: 'KeyM',

  // Stick clicks
  LEFT_STICK: 'KeyR',
  RIGHT_STICK: 'KeyF',
};

// SDL scancode → event.code mapping (subset covering typical game keys)
const SDL_SCANCODE_TO_CODE = {
  4: 'KeyA', 5: 'KeyB', 6: 'KeyC', 7: 'KeyD', 8: 'KeyE', 9: 'KeyF',
  10: 'KeyG', 11: 'KeyH', 12: 'KeyI', 13: 'KeyJ', 14: 'KeyK', 15: 'KeyL',
  16: 'KeyM', 17: 'KeyN', 18: 'KeyO', 19: 'KeyP', 20: 'KeyQ', 21: 'KeyR',
  22: 'KeyS', 23: 'KeyT', 24: 'KeyU', 25: 'KeyV', 26: 'KeyW', 27: 'KeyX',
  28: 'KeyY', 29: 'KeyZ',
  30: 'Digit1', 31: 'Digit2', 32: 'Digit3', 33: 'Digit4', 34: 'Digit5',
  35: 'Digit6', 36: 'Digit7', 37: 'Digit8', 38: 'Digit9', 39: 'Digit0',
  40: 'Enter', 41: 'Escape', 42: 'Backspace', 43: 'Tab', 44: 'Space',
  79: 'ArrowRight', 80: 'ArrowLeft', 81: 'ArrowDown', 82: 'ArrowUp',
  224: 'ControlLeft', 225: 'ShiftLeft', 226: 'AltLeft',
  228: 'ControlRight', 229: 'ShiftRight', 230: 'AltRight',
};

export function createKeyboard(target, options = {}) {
  const keymap = { ...DEFAULT_KEYMAP, ...options.keymap };
  const keys = new Set();

  // Build reverse lookup: code → set of gamepad input names
  let _reverseMap = null;
  let _lastKeymap = null;

  function getReverseMap() {
    if (_reverseMap && _lastKeymap === keymap) return _reverseMap;
    _reverseMap = {};
    for (const [name, code] of Object.entries(keymap)) {
      if (!_reverseMap[code]) _reverseMap[code] = [];
      _reverseMap[code].push(name);
    }
    _lastKeymap = keymap;
    return _reverseMap;
  }

  function onKeyDown(code) {
    keys.add(code);
  }

  function onKeyUp(code) {
    keys.delete(code);
  }

  // Attach listeners
  let cleanup;

  if (target && typeof target.addEventListener === 'function') {
    // DOM-like target (browser, jsgamelauncher)
    const handleDown = (e) => {
      if (e.code) onKeyDown(e.code);
    };
    const handleUp = (e) => {
      if (e.code) onKeyUp(e.code);
    };
    target.addEventListener('keydown', handleDown);
    target.addEventListener('keyup', handleUp);
    cleanup = () => {
      target.removeEventListener('keydown', handleDown);
      target.removeEventListener('keyup', handleUp);
    };
  } else if (target && typeof target.on === 'function') {
    // SDL window (Node.js @kmamal/sdl)
    const handleDown = (e) => {
      const code = SDL_SCANCODE_TO_CODE[e.scancode];
      if (code) onKeyDown(code);
    };
    const handleUp = (e) => {
      const code = SDL_SCANCODE_TO_CODE[e.scancode];
      if (code) onKeyUp(code);
    };
    target.on('keyDown', handleDown);
    target.on('keyUp', handleUp);
    cleanup = () => {
      target.off('keyDown', handleDown);
      target.off('keyUp', handleUp);
    };
  }

  function isPressed(code) {
    return keys.has(code);
  }

  // Build a standard gamepad-shaped object from keyboard state.
  // Same shape as W3C Gamepad: buttons[0-16], axes[0-3], mapping, id, connected.
  function getGamepad() {
    const btn = (name) => {
      const code = keymap[name];
      const pressed = code ? isPressed(code) : false;
      return { pressed, touched: pressed, value: pressed ? 1.0 : 0.0 };
    };

    const axis = (negName, posName) => {
      const neg = keymap[negName] && isPressed(keymap[negName]) ? -1 : 0;
      const pos = keymap[posName] && isPressed(keymap[posName]) ? 1 : 0;
      return neg + pos;
    };

    const buttons = [
      btn('BUTTON_SOUTH'),     // 0
      btn('BUTTON_EAST'),      // 1
      btn('BUTTON_WEST'),      // 2
      btn('BUTTON_NORTH'),     // 3
      btn('LEFT_SHOULDER'),    // 4
      btn('RIGHT_SHOULDER'),   // 5
      btn('LEFT_TRIGGER'),     // 6
      btn('RIGHT_TRIGGER'),    // 7
      btn('SELECT'),           // 8
      btn('START'),            // 9
      btn('LEFT_STICK'),       // 10
      btn('RIGHT_STICK'),      // 11
      btn('DPAD_UP'),          // 12
      btn('DPAD_DOWN'),        // 13
      btn('DPAD_LEFT'),        // 14
      btn('DPAD_RIGHT'),       // 15
      btn('GUIDE'),            // 16
    ];
    const axes = [
      axis('DPAD_LEFT', 'DPAD_RIGHT'),              // 0: LEFT_STICK_X
      axis('DPAD_UP', 'DPAD_DOWN'),                  // 1: LEFT_STICK_Y
      axis('RIGHT_STICK_LEFT', 'RIGHT_STICK_RIGHT'), // 2: RIGHT_STICK_X
      axis('RIGHT_STICK_UP', 'RIGHT_STICK_DOWN'),    // 3: RIGHT_STICK_Y
    ];

    return {
      id: 'keyboard',
      index: -1,
      connected: true,
      mapping: 'standard',
      timestamp: typeof performance !== 'undefined' ? performance.now() : Date.now(),
      buttons,
      axes,
      // Named aliases — same objects as buttons[], same values as axes[]
      BUTTON_SOUTH: buttons[0],
      BUTTON_EAST: buttons[1],
      BUTTON_WEST: buttons[2],
      BUTTON_NORTH: buttons[3],
      LEFT_SHOULDER: buttons[4],
      RIGHT_SHOULDER: buttons[5],
      LEFT_TRIGGER: buttons[6],
      RIGHT_TRIGGER: buttons[7],
      SELECT: buttons[8],
      START: buttons[9],
      LEFT_STICK: buttons[10],
      RIGHT_STICK: buttons[11],
      DPAD_UP: buttons[12],
      DPAD_DOWN: buttons[13],
      DPAD_LEFT: buttons[14],
      DPAD_RIGHT: buttons[15],
      GUIDE: buttons[16],
      LEFT_STICK_X: axes[0],
      LEFT_STICK_Y: axes[1],
      RIGHT_STICK_X: axes[2],
      RIGHT_STICK_Y: axes[3],
    };
  }

  function hasInput() {
    return keys.size > 0;
  }

  function destroy() {
    if (cleanup) cleanup();
    keys.clear();
  }

  return { getGamepad, hasInput, isPressed, destroy, keymap, getReverseMap };
}
