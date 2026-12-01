/**
 * Controller mapping — load, save, and apply raw→standard remappings.
 *
 * Returns gamepad-shaped objects with standard buttons[]/axes[] arrays.
 * For real gamepads, the original object is the prototype so all other
 * properties (vibrationActuator, id, index, connected, timestamp) pass through.
 *
 * Mapping entry types:
 *   button → button    (most common)
 *   axis → axis        (stick remapping)
 *   axis → button      (dpad-as-axis, triggers-as-axis)
 *   half-axis → button (split axis: +/- for dpad on single axis)
 *   axis inversion     (inverted Y axis)
 *   trigger range      ([-1,1] → [0,1] normalization)
 *
 * Note: SDL hat switches (h0.1, h0.4, etc) are resolved by SDL internally
 * before data reaches JS. Neither browser getGamepads() nor gamepad-node
 * ever expose raw hat values — they arrive as buttons or axes already.
 *
 * Mapping format:
 * {
 *   id: "Some Controller (Vendor: 1234 Product: 5678)",
 *   deadzone: 0.1,
 *   map: [
 *     { type: "button", src: 1, target: "b0" },               // btn 1 → BUTTON_SOUTH
 *     { type: "axis", src: 0, target: "a0" },                  // axis 0 → LEFT_STICK_X
 *     { type: "axis", src: 1, target: "a1", invert: true },    // axis 1 → LEFT_STICK_Y flipped
 *     { type: "axis", src: 2, target: "b6", triggerRange: true }, // trigger axis → button
 *     { type: "axis", src: 0, target: "b15", half: "+" },      // +axis → DPAD_RIGHT
 *     { type: "axis", src: 0, target: "b14", half: "-" },      // -axis → DPAD_LEFT
 *   ]
 * }
 *
 * Target notation:
 *   "b0"-"b16"  = standard button index
 *   "a0"-"a3"   = standard axis index
 */

const STORAGE_PREFIX = 'gamepad-utils:';

const DEFAULT_AXIS_THRESHOLD = 0.3;

// Standard button indices (W3C Gamepad spec)
export const STANDARD_BUTTONS = {
  BUTTON_SOUTH: 0,
  BUTTON_EAST: 1,
  BUTTON_WEST: 2,
  BUTTON_NORTH: 3,
  LEFT_SHOULDER: 4,
  RIGHT_SHOULDER: 5,
  LEFT_TRIGGER: 6,
  RIGHT_TRIGGER: 7,
  SELECT: 8,
  START: 9,
  LEFT_STICK: 10,
  RIGHT_STICK: 11,
  DPAD_UP: 12,
  DPAD_DOWN: 13,
  DPAD_LEFT: 14,
  DPAD_RIGHT: 15,
  GUIDE: 16,
};

export const STANDARD_AXES = {
  LEFT_STICK_X: 0,
  LEFT_STICK_Y: 1,
  RIGHT_STICK_X: 2,
  RIGHT_STICK_Y: 3,
};

// --- Storage ---

/**
 * Load a mapping from localStorage by controller id.
 */
export function loadMapping(id) {
  try {
    if (typeof localStorage === 'undefined') return null;
    const json = localStorage.getItem(STORAGE_PREFIX + id);
    return json ? JSON.parse(json) : null;
  } catch {
    return null;
  }
}

/**
 * Save a mapping to localStorage.
 */
export function saveMapping(mapping) {
  try {
    if (typeof localStorage === 'undefined') return false;
    localStorage.setItem(STORAGE_PREFIX + mapping.id, JSON.stringify(mapping));
    return true;
  } catch {
    return false;
  }
}

/**
 * Remove a mapping from localStorage.
 */
export function removeMapping(id) {
  try {
    if (typeof localStorage === 'undefined') return false;
    localStorage.removeItem(STORAGE_PREFIX + id);
    return true;
  } catch {
    return false;
  }
}

/**
 * List all saved mapping ids from localStorage.
 */
export function listMappings() {
  try {
    if (typeof localStorage === 'undefined') return [];
    const ids = [];
    for (let i = 0; i < localStorage.length; i++) {
      const key = localStorage.key(i);
      if (key.startsWith(STORAGE_PREFIX)) {
        ids.push(key.slice(STORAGE_PREFIX.length));
      }
    }
    return ids;
  } catch {
    return [];
  }
}

// --- In-memory registry ---

const registry = new Map();

export function registerMapping(mapping) {
  registry.set(mapping.id, mapping);
}

export function unregisterMapping(id) {
  registry.delete(id);
}

/**
 * Get mapping for a controller id. Checks in-memory first, then localStorage.
 */
export function getMapping(id) {
  return registry.get(id) || loadMapping(id);
}

// --- Helpers ---

function parseTarget(target) {
  const kind = target[0]; // 'b' or 'a'
  const idx = parseInt(target.slice(1), 10);
  return { kind, idx };
}

function makeButton(pressed, value) {
  return { pressed, touched: pressed, value: value !== undefined ? value : (pressed ? 1.0 : 0.0) };
}

const EMPTY_BTN = Object.freeze({ pressed: false, touched: false, value: 0.0 });

/**
 * Wrap a gamepad object with overridden buttons/axes and named aliases.
 * Uses Object.create so the original gamepad is the prototype —
 * vibrationActuator, id, index, connected, timestamp all pass through.
 *
 * Named aliases (BUTTON_SOUTH, DPAD_UP, LEFT_STICK_X, etc.) point to
 * the same objects in buttons[]/axes[], not copies.
 */
function wrapGamepad(gp, buttons, axes, extraProps) {
  // Plain object — no native Gamepad prototype (native getters throw on wrappers)
  let id = '', index = 0, connected = true, timestamp = 0;
  try { id = gp.id; } catch (e) {}
  try { index = gp.index; } catch (e) {}
  try { connected = gp.connected; } catch (e) {}
  try { timestamp = gp.timestamp; } catch (e) {}
  const wrapped = {
    id, index, connected, timestamp,
    buttons, axes,
    mapping: 'standard',
    vibrationActuator: gp.vibrationActuator || null,
  };

  // Named button aliases — same object references as buttons[]
  wrapped.BUTTON_SOUTH = buttons[0];
  wrapped.BUTTON_EAST = buttons[1];
  wrapped.BUTTON_WEST = buttons[2];
  wrapped.BUTTON_NORTH = buttons[3];
  wrapped.LEFT_SHOULDER = buttons[4];
  wrapped.RIGHT_SHOULDER = buttons[5];
  wrapped.LEFT_TRIGGER = buttons[6];
  wrapped.RIGHT_TRIGGER = buttons[7];
  wrapped.SELECT = buttons[8];
  wrapped.START = buttons[9];
  wrapped.LEFT_STICK = buttons[10];
  wrapped.RIGHT_STICK = buttons[11];
  wrapped.DPAD_UP = buttons[12];
  wrapped.DPAD_DOWN = buttons[13];
  wrapped.DPAD_LEFT = buttons[14];
  wrapped.DPAD_RIGHT = buttons[15];
  wrapped.GUIDE = buttons[16];

  // Named axis aliases — direct values (axes are primitives, so snapshot)
  wrapped.LEFT_STICK_X = axes[0];
  wrapped.LEFT_STICK_Y = axes[1];
  wrapped.RIGHT_STICK_X = axes[2];
  wrapped.RIGHT_STICK_Y = axes[3];

  if (extraProps) {
    for (const [k, v] of Object.entries(extraProps)) {
      wrapped[k] = v;
    }
  }
  return wrapped;
}

// --- Apply mapping ---

/**
 * Apply a mapping to a raw (non-standard) gamepad.
 * Returns a gamepad-shaped object with standard buttons[17] and axes[4].
 * The original gamepad is the prototype (rumble etc. pass through).
 */
export function applyMapping(rawGamepad, mapping) {
  const threshold = mapping.threshold || DEFAULT_AXIS_THRESHOLD;
  const rawButtons = rawGamepad.buttons || [];
  const rawAxes = rawGamepad.axes || [];

  const buttons = new Array(17).fill(EMPTY_BTN);
  const axes = [0, 0, 0, 0];

  for (const entry of mapping.map) {
    const { type, src, target, invert, half, triggerRange } = entry;
    const tgt = parseTarget(target);

    if (type === 'button') {
      const raw = rawButtons[src];
      if (!raw) continue;
      const pressed = typeof raw === 'object' ? raw.pressed : !!raw;
      const value = typeof raw === 'object' ? raw.value : (pressed ? 1.0 : 0.0);

      if (tgt.kind === 'b') {
        buttons[tgt.idx] = makeButton(pressed, value);
      } else if (tgt.kind === 'a') {
        axes[tgt.idx] = pressed ? (invert ? -1 : 1) : 0;
      }
    }

    else if (type === 'axis') {
      let val = rawAxes[src];
      if (val === undefined) continue;
      if (invert) val = -val;

      if (tgt.kind === 'a') {
        axes[tgt.idx] = val;
      }
      else if (tgt.kind === 'b') {
        if (triggerRange) {
          const normalized = (val + 1) / 2;
          buttons[tgt.idx] = makeButton(normalized > threshold, normalized);
        } else if (half === '+') {
          buttons[tgt.idx] = makeButton(val > threshold, Math.max(0, val));
        } else if (half === '-') {
          buttons[tgt.idx] = makeButton(val < -threshold, Math.max(0, -val));
        } else {
          buttons[tgt.idx] = makeButton(Math.abs(val) > threshold, Math.abs(val));
        }
      }
    }
  }

  return wrapGamepad(rawGamepad, buttons, axes);
}

/**
 * Normalize a standard-mapped gamepad (clone buttons/axes so they're mutable).
 * Returns a wrapped gamepad — original is prototype.
 */
export function normalizeStandard(gp) {
  const buttons = [];
  for (let i = 0; i <= 16; i++) {
    const b = gp.buttons[i];
    buttons[i] = b
      ? { pressed: b.pressed, touched: b.touched || b.pressed, value: b.value }
      : EMPTY_BTN;
  }
  const axes = [
    gp.axes[0] || 0,
    gp.axes[1] || 0,
    gp.axes[2] || 0,
    gp.axes[3] || 0,
  ];
  return wrapGamepad(gp, buttons, axes);
}

/**
 * Wrap an unmapped raw gamepad. Passes through raw indices as-is
 * but flags needsMapping = true so the game/UI can prompt remapping.
 */
export function wrapRaw(gp) {
  const buttons = [];
  for (let i = 0; i <= 16; i++) {
    const b = gp.buttons[i];
    buttons[i] = b
      ? { pressed: b.pressed, touched: b.touched || b.pressed, value: b.value }
      : EMPTY_BTN;
  }
  const axes = [
    gp.axes[0] || 0,
    gp.axes[1] || 0,
    gp.axes[2] || 0,
    gp.axes[3] || 0,
  ];
  return wrapGamepad(gp, buttons, axes, { needsMapping: true });
}
