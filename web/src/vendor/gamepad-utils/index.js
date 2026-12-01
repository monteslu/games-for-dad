/**
 * gamepad-utils — universal gamepad + keyboard input normalization.
 *
 * Works in browser, jsgamelauncher (emulated DOM), and Node.js (SDL).
 * Zero dependencies.
 *
 * Returns standard gamepad-shaped objects. Real gamepads are wrapped via
 * Object.create so vibrationActuator and other properties pass through.
 * Non-standard gamepads have their buttons/axes remapped to standard layout.
 * Keyboard produces a synthetic gamepad with the same shape.
 *
 * Usage:
 *   import { createInput } from 'gamepad-utils';
 *   const input = createInput({ target: document });
 *   const gamepads = input.getInput();
 *   if (gamepads[0].buttons[0].pressed) jump();  // standard gamepad API
 *   gamepads[0].vibrationActuator?.playEffect(...); // passthrough
 */

import { createKeyboard, DEFAULT_KEYMAP } from './keyboard.js';
import {
  getMapping, registerMapping, unregisterMapping,
  applyMapping, normalizeStandard, wrapRaw,
  saveMapping, loadMapping, removeMapping, listMappings,
  STANDARD_BUTTONS, STANDARD_AXES,
} from './mapping.js';

export {
  DEFAULT_KEYMAP,
  registerMapping, unregisterMapping,
  saveMapping, loadMapping, removeMapping, listMappings,
  STANDARD_BUTTONS, STANDARD_AXES,
};

/**
 * Create an input manager.
 *
 * @param {Object} options
 * @param {EventTarget} [options.target] - DOM element or DOM-like emitter for keyboard events
 * @param {Object} [options.sdlWindow] - @kmamal/sdl window for keyboard events (Node.js)
 * @param {Function} [options.getGamepads] - Custom gamepad polling function.
 *   Defaults to navigator.getGamepads if available.
 * @param {Object} [options.keymap] - Override default keyboard mapping (event.code values)
 * @param {number} [options.deadzone=0.08] - Default analog stick deadzone
 */
export function createInput(options = {}) {
  const {
    target,
    sdlWindow,
    getGamepads: customGetGamepads,
    keymap,
    deadzone = 0.08,
  } = options;

  // Keyboard adapter
  const kbTarget = target || sdlWindow;
  const keyboard = kbTarget ? createKeyboard(kbTarget, { keymap }) : null;

  // Gamepad polling function
  let pollGamepads;
  if (customGetGamepads) {
    pollGamepads = customGetGamepads;
  } else if (typeof navigator !== 'undefined' && navigator.getGamepads) {
    pollGamepads = () => navigator.getGamepads();
  } else {
    pollGamepads = () => [];
  }

  /**
   * Poll all input sources and return an array of standard gamepad objects.
   *
   * Every returned object has standard buttons[0-16] and axes[0-3].
   * Real gamepads are wrapped (Object.create) so rumble etc. pass through.
   * Keyboard is always the last entry.
   */
  function getInput() {
    const result = [];
    const gamepads = pollGamepads();

    for (let i = 0; i < gamepads.length; i++) {
      const gp = gamepads[i];
      if (!gp) continue;

      if (gp.mapping === 'standard' || gp.mapping === 'xbox') {
        result.push(normalizeStandard(gp));
      } else {
        const mapping = getMapping(gp.id);
        if (mapping) {
          result.push(applyMapping(gp, mapping));
        } else {
          result.push(wrapRaw(gp));
        }
      }
    }

    // Apply global deadzone to all gamepad sticks
    for (const gp of result) {
      for (let a = 0; a < 4; a++) {
        if (Math.abs(gp.axes[a]) < deadzone) gp.axes[a] = 0;
      }
    }

    // Keyboard as synthetic gamepad (always last)
    if (keyboard) {
      result.push(keyboard.getGamepad());
    }

    return result;
  }

  /**
   * Update the keyboard mapping at runtime.
   */
  function setKeymap(newKeymap) {
    if (keyboard) {
      Object.assign(keyboard.keymap, newKeymap);
    }
  }

  /**
   * Clean up event listeners.
   */
  function destroy() {
    if (keyboard) keyboard.destroy();
  }

  return { getInput, setKeymap, destroy };
}
