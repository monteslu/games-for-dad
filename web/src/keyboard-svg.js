/**
 * SVG keyboard visualization showing mapped controls.
 * Generates an inline SVG of a standard QWERTY keyboard with
 * mapped keys highlighted by color and labeled with their function.
 */

// Key layout: rows of { code, label, w? (width multiplier, default 1) }
const ROWS = [
  [
    { code: 'Backquote', label: '`' }, { code: 'Digit1', label: '1' }, { code: 'Digit2', label: '2' },
    { code: 'Digit3', label: '3' }, { code: 'Digit4', label: '4' }, { code: 'Digit5', label: '5' },
    { code: 'Digit6', label: '6' }, { code: 'Digit7', label: '7' }, { code: 'Digit8', label: '8' },
    { code: 'Digit9', label: '9' }, { code: 'Digit0', label: '0' }, { code: 'Minus', label: '-' },
    { code: 'Equal', label: '=' }, { code: 'Backspace', label: 'Bksp', w: 2 },
  ],
  [
    { code: 'Tab', label: 'Tab', w: 1.5 }, { code: 'KeyQ', label: 'Q' }, { code: 'KeyW', label: 'W' },
    { code: 'KeyE', label: 'E' }, { code: 'KeyR', label: 'R' }, { code: 'KeyT', label: 'T' },
    { code: 'KeyY', label: 'Y' }, { code: 'KeyU', label: 'U' }, { code: 'KeyI', label: 'I' },
    { code: 'KeyO', label: 'O' }, { code: 'KeyP', label: 'P' }, { code: 'BracketLeft', label: '[' },
    { code: 'BracketRight', label: ']' }, { code: 'Backslash', label: '\\', w: 1.5 },
  ],
  [
    { code: 'CapsLock', label: 'Caps', w: 1.75 }, { code: 'KeyA', label: 'A' }, { code: 'KeyS', label: 'S' },
    { code: 'KeyD', label: 'D' }, { code: 'KeyF', label: 'F' }, { code: 'KeyG', label: 'G' },
    { code: 'KeyH', label: 'H' }, { code: 'KeyJ', label: 'J' }, { code: 'KeyK', label: 'K' },
    { code: 'KeyL', label: 'L' }, { code: 'Semicolon', label: ';' }, { code: 'Quote', label: "'" },
    { code: 'Enter', label: 'Enter', w: 2.25 },
  ],
  [
    { code: 'ShiftLeft', label: 'Shift', w: 2.25 }, { code: 'KeyZ', label: 'Z' }, { code: 'KeyX', label: 'X' },
    { code: 'KeyC', label: 'C' }, { code: 'KeyV', label: 'V' }, { code: 'KeyB', label: 'B' },
    { code: 'KeyN', label: 'N' }, { code: 'KeyM', label: 'M' }, { code: 'Comma', label: ',' },
    { code: 'Period', label: '.' }, { code: 'Slash', label: '/' },
    { code: 'ShiftRight', label: 'Shift', w: 2.75 },
  ],
  [
    { code: 'ControlLeft', label: 'Ctrl', w: 1.5 },
    { code: 'AltLeft', label: 'Alt', w: 1.25 },
    { code: 'Space', label: '', w: 6.25 },
    { code: 'AltRight', label: 'Alt', w: 1.25 },
    { code: 'ControlRight', label: 'Ctrl', w: 1.5 },
  ],
];

// Separate row for arrow keys
const ARROW_KEYS = [
  { code: 'ArrowUp', label: '\u2191' },
  { code: 'ArrowLeft', label: '\u2190' },
  { code: 'ArrowDown', label: '\u2193' },
  { code: 'ArrowRight', label: '\u2192' },
];

// Action name → color category
const ACTION_COLORS = {
  DPAD_UP: '#e55', DPAD_DOWN: '#e55', DPAD_LEFT: '#e55', DPAD_RIGHT: '#e55',
  BUTTON_SOUTH: '#55e', BUTTON_EAST: '#55e', BUTTON_WEST: '#55e', BUTTON_NORTH: '#55e',
  LEFT_SHOULDER: '#e90', RIGHT_SHOULDER: '#e90', LEFT_TRIGGER: '#e90', RIGHT_TRIGGER: '#e90',
  SELECT: '#5b5', START: '#5b5', GUIDE: '#5b5',
  LEFT_STICK: '#888', RIGHT_STICK: '#888',
  RIGHT_STICK_UP: '#a5a', RIGHT_STICK_DOWN: '#a5a', RIGHT_STICK_LEFT: '#a5a', RIGHT_STICK_RIGHT: '#a5a',
};

// Short display labels for actions (face buttons use diamond icon instead)
const ACTION_LABELS = {
  DPAD_UP: '\u2191', DPAD_DOWN: '\u2193', DPAD_LEFT: '\u2190', DPAD_RIGHT: '\u2192',
  BUTTON_SOUTH: '_diamond_south', BUTTON_EAST: '_diamond_east',
  BUTTON_NORTH: '_diamond_north', BUTTON_WEST: '_diamond_west',
  LEFT_SHOULDER: 'LB', RIGHT_SHOULDER: 'RB', LEFT_TRIGGER: 'LT', RIGHT_TRIGGER: 'RT',
  SELECT: 'Sel', START: 'Start', GUIDE: 'Guide',
  LEFT_STICK: 'L3', RIGHT_STICK: 'R3',
  RIGHT_STICK_UP: 'R\u2191', RIGHT_STICK_DOWN: 'R\u2193', RIGHT_STICK_LEFT: 'R\u2190', RIGHT_STICK_RIGHT: 'R\u2192',
};

// Generate a 4-circle diamond icon SVG snippet
// cx,cy = center of the diamond, filled = which position to highlight ('south','east','north','west')
function diamondIcon(cx, cy, filled) {
  const r = 3.5;   // circle radius
  const d = 8;     // distance from center
  const positions = {
    north: [cx, cy - d],
    south: [cx, cy + d],
    west:  [cx - d, cy],
    east:  [cx + d, cy],
  };
  let svg = '';
  for (const [pos, [px, py]] of Object.entries(positions)) {
    const isFilled = pos === filled;
    svg += `<circle cx="${px}" cy="${py}" r="${r}" fill="${isFilled ? '#fff' : 'none'}" stroke="#fff" stroke-width="1.5"/>`;
  }
  return svg;
}

const KEY_SIZE = 46;
const KEY_PAD = 4;
const KEY_R = 5;

/**
 * Build the SVG string for the keyboard visualization.
 * @param {Object} keymap - The active keymap (action → event.code)
 * @param {Set} [pressedKeys] - Set of currently pressed event.code values
 * @returns {string} SVG markup
 */
export function buildKeyboardSVG(keymap, pressedKeys) {
  // Build reverse map: code → { color, actionLabel }
  const mapped = {};
  for (const [action, code] of Object.entries(keymap)) {
    mapped[code] = {
      color: ACTION_COLORS[action] || '#888',
      actionLabel: ACTION_LABELS[action] || action,
    };
  }

  const unit = KEY_SIZE + KEY_PAD;
  let svgKeys = '';
  let y = KEY_PAD;

  for (const row of ROWS) {
    let x = KEY_PAD;
    for (const key of row) {
      const w = (key.w || 1) * KEY_SIZE + (key.w ? (key.w - 1) * KEY_PAD : 0);
      const info = mapped[key.code];
      const pressed = pressedKeys && pressedKeys.has(key.code);
      const fill = info ? info.color : '#333';
      const stroke = info ? info.color : '#555';
      const textColor = info ? '#fff' : '#888';
      const opacity = pressed ? 1 : (info ? 0.3 : 1);

      svgKeys += `<rect x="${x}" y="${y}" width="${w}" height="${KEY_SIZE}" rx="${KEY_R}" fill="${fill}" fill-opacity="${opacity}" stroke="${stroke}" stroke-width="${pressed ? 3 : 1.5}"/>`;
      // Key label (top-left)
      svgKeys += `<text x="${x + 6}" y="${y + 14}" fill="${textColor}" font-size="11" font-family="monospace">${escHtml(key.label)}</text>`;
      // Action label (centered, bottom half) — diamond icon for face buttons
      if (info) {
        if (info.actionLabel.startsWith('_diamond_')) {
          const pos = info.actionLabel.replace('_diamond_', '');
          svgKeys += diamondIcon(x + w / 2, y + KEY_SIZE - 14, pos);
        } else {
          svgKeys += `<text x="${x + w / 2}" y="${y + KEY_SIZE - 10}" fill="#fff" font-size="13" font-weight="bold" font-family="monospace" text-anchor="middle">${escHtml(info.actionLabel)}</text>`;
        }
      }
      x += w + KEY_PAD;
    }
    y += unit;
  }

  // Arrow keys — positioned to the right, below main keyboard
  const arrowBaseX = 13 * unit + KEY_PAD + 50;
  const arrowBaseY = 3 * unit + KEY_PAD; // align with shift row

  const arrowPositions = {
    ArrowUp:    [1, 0],
    ArrowLeft:  [0, 1],
    ArrowDown:  [1, 1],
    ArrowRight: [2, 1],
  };

  for (const key of ARROW_KEYS) {
    const [col, row] = arrowPositions[key.code];
    const ax = arrowBaseX + col * unit;
    const ay = arrowBaseY + row * unit;
    const info = mapped[key.code];
    const pressed = pressedKeys && pressedKeys.has(key.code);
    const fill = info ? info.color : '#333';
    const stroke = info ? info.color : '#555';
    const textColor = info ? '#fff' : '#888';
    const opacity = pressed ? 1 : (info ? 0.3 : 1);

    svgKeys += `<rect x="${ax}" y="${ay}" width="${KEY_SIZE}" height="${KEY_SIZE}" rx="${KEY_R}" fill="${fill}" fill-opacity="${opacity}" stroke="${stroke}" stroke-width="${pressed ? 3 : 1.5}"/>`;
    svgKeys += `<text x="${ax + KEY_SIZE / 2}" y="${ay + 18}" fill="${textColor}" font-size="14" font-family="monospace" text-anchor="middle">${escHtml(key.label)}</text>`;
    if (info) {
      if (info.actionLabel.startsWith('_diamond_')) {
        const pos = info.actionLabel.replace('_diamond_', '');
        svgKeys += diamondIcon(ax + KEY_SIZE / 2, ay + KEY_SIZE - 14, pos);
      } else {
        svgKeys += `<text x="${ax + KEY_SIZE / 2}" y="${ay + KEY_SIZE - 10}" fill="#fff" font-size="11" font-weight="bold" font-family="monospace" text-anchor="middle">${escHtml(info.actionLabel)}</text>`;
      }
    }
  }

  const totalW = 15.5 * unit + KEY_PAD + 3 * unit + 30;
  const totalH = 5 * unit + KEY_PAD;

  return `<svg viewBox="0 0 ${totalW} ${totalH}" xmlns="http://www.w3.org/2000/svg" style="width:100%;height:auto;">${svgKeys}</svg>`;
}

function escHtml(s) {
  return s.replace(/&/g, '&amp;').replace(/</g, '&lt;').replace(/>/g, '&gt;').replace(/"/g, '&quot;');
}
