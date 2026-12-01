/**
 * Controller Mapper UI
 *
 * Walks the user through mapping a non-standard controller to standard layout.
 * Shows raw button/axis state live alongside mapping prompts.
 * Outputs mapping JSON compatible with gamepad-utils.
 */

// gamepad-utils is VENDORED (web/src/vendor/), not an npm dependency: it is
// not published to the registry, so a bare specifier would resolve on this
// machine and fail on a clean CI runner.
import { saveMapping, registerMapping } from './vendor/gamepad-utils/index.js';
import { buildControllerSVG } from './controller-svg.js';

// Mapping steps — order matches mapper_ui.md
const STEPS = [
  // Buttons
  { target: 'b0',  label: 'A / Cross',         type: 'button', prompt: 'Press the A button (bottom face button)' },
  { target: 'b1',  label: 'B / Circle',        type: 'button', prompt: 'Press the B button (right face button)' },
  { target: 'b2',  label: 'X / Square',        type: 'button', prompt: 'Press the X button (left face button)' },
  { target: 'b3',  label: 'Y / Triangle',      type: 'button', prompt: 'Press the Y button (top face button)' },
  { target: 'b12', label: 'D-pad Up',          type: 'button', prompt: 'Press D-pad UP' },
  { target: 'b13', label: 'D-pad Down',        type: 'button', prompt: 'Press D-pad DOWN' },
  { target: 'b14', label: 'D-pad Left',        type: 'button', prompt: 'Press D-pad LEFT' },
  { target: 'b15', label: 'D-pad Right',       type: 'button', prompt: 'Press D-pad RIGHT' },
  { target: 'b4',  label: 'Left Shoulder (LB)',  type: 'button', prompt: 'Press LEFT SHOULDER (LB/L1)' },
  { target: 'b5',  label: 'Right Shoulder (RB)', type: 'button', prompt: 'Press RIGHT SHOULDER (RB/R1)' },
  { target: 'b6',  label: 'Left Trigger (LT)',   type: 'button', prompt: 'Press or pull LEFT TRIGGER (LT/L2)' },
  { target: 'b7',  label: 'Right Trigger (RT)',  type: 'button', prompt: 'Press or pull RIGHT TRIGGER (RT/R2)' },
  { target: 'b8',  label: 'Select / Back',     type: 'button', prompt: 'Press SELECT / BACK / SHARE' },
  { target: 'b9',  label: 'Start',             type: 'button', prompt: 'Press START / OPTIONS' },
  { target: 'b16', label: 'Guide / Home',      type: 'button', prompt: 'Press GUIDE / HOME / PS button' },
  { target: 'b10', label: 'Left Stick Click',  type: 'button', prompt: 'Click the LEFT STICK (L3)' },
  { target: 'b11', label: 'Right Stick Click', type: 'button', prompt: 'Click the RIGHT STICK (R3)' },
  // Axes
  { target: 'a0',  label: 'Left Stick X',      type: 'axis', prompt: 'Move LEFT STICK RIGHT',   expectPositive: true },
  { target: 'a1',  label: 'Left Stick Y',      type: 'axis', prompt: 'Move LEFT STICK DOWN',    expectPositive: true },
  { target: 'a2',  label: 'Right Stick X',     type: 'axis', prompt: 'Move RIGHT STICK RIGHT',  expectPositive: true },
  { target: 'a3',  label: 'Right Stick Y',     type: 'axis', prompt: 'Move RIGHT STICK DOWN',   expectPositive: true },
];

const AXIS_THRESHOLD = 0.5;
const BUTTON_THRESHOLD = 0.5;

export class ControllerMapper {
  constructor() {
    this.overlay = null;
    this.gamepadIndex = null;
    this.stepIndex = 0;
    this.mappingEntries = [];
    this.restSnapshot = null;  // snapshot of neutral/rest state (for detection)
    this.rafId = null;
    this.onComplete = null;
    this._settled = false; // true once user input has returned to neutral
    this._renderedStep = -1; // track which step was last rendered
    this._renderedSettled = null; // track settled state for re-render
  }

  /**
   * Open the mapper UI for a specific gamepad.
   * @param {number} gamepadIndex - navigator.getGamepads() index
   * @param {Function} [onComplete] - called with mapping object when done
   */
  open(gamepadIndex, onComplete) {
    this.gamepadIndex = gamepadIndex;
    this.stepIndex = 0;
    this.mappingEntries = [];
    this.onComplete = onComplete;
    this._renderedStep = -1;
    this._renderedSettled = null;
    this._createOverlay();
    this._captureRest();
    this._settled = true;
    this._update();
  }

  close() {
    if (this.rafId) cancelAnimationFrame(this.rafId);
    if (this.overlay) {
      this.overlay.remove();
      this.overlay = null;
    }
  }

  _createOverlay() {
    if (this.overlay) this.overlay.remove();

    const overlay = document.createElement('div');
    overlay.id = 'mapper-overlay';
    overlay.innerHTML = `
      <style>
        #mapper-overlay {
          position: fixed; top: 0; left: 0; right: 0; bottom: 0;
          background: rgba(0,0,0,0.92); color: #eee; z-index: 9999;
          font-family: monospace; display: flex; flex-direction: column;
          padding: 20px; overflow: auto;
        }
        #mapper-overlay .mapper-header {
          text-align: center; margin-bottom: 16px;
        }
        #mapper-overlay .mapper-header h2 { margin: 0 0 4px 0; font-size: 18px; }
        #mapper-overlay .mapper-header .gp-id { color: #888; font-size: 12px; }
        #mapper-overlay .mapper-body {
          display: flex; gap: 24px; flex: 1; min-height: 0;
        }
        #mapper-overlay .mapper-left {
          flex: 1; display: flex; flex-direction: column; align-items: center;
          justify-content: center;
        }
        #mapper-overlay .mapper-right {
          flex: 1; display: flex; flex-direction: column; gap: 12px;
          overflow-y: auto;
        }
        #mapper-overlay .prompt {
          font-size: 22px; text-align: center; margin-bottom: 20px;
          color: #4fc3f7;
        }
        #mapper-overlay .step-label {
          font-size: 14px; color: #888; text-align: center; margin-bottom: 4px;
        }
        #mapper-overlay .buttons-row {
          display: flex; gap: 6px; justify-content: center; margin-bottom: 12px;
        }
        #mapper-overlay .skip-btn, #mapper-overlay .redo-btn, #mapper-overlay .done-btn {
          padding: 8px 18px; border: 1px solid #555; background: #222;
          color: #eee; font-family: monospace; font-size: 14px; cursor: pointer;
          border-radius: 4px;
        }
        #mapper-overlay .skip-btn:hover, #mapper-overlay .redo-btn:hover,
        #mapper-overlay .done-btn:hover { background: #333; }
        #mapper-overlay .done-btn { border-color: #4caf50; color: #4caf50; }
        #mapper-overlay h3 { margin: 0 0 8px 0; font-size: 14px; color: #aaa; }
        #mapper-overlay .raw-buttons {
          display: grid; grid-template-columns: repeat(auto-fill, 48px);
          gap: 4px;
        }
        #mapper-overlay .raw-btn {
          width: 48px; height: 36px; border: 1px solid #333;
          display: flex; flex-direction: column; align-items: center;
          justify-content: center; font-size: 10px; border-radius: 3px;
          background: #1a1a1a;
        }
        #mapper-overlay .raw-btn.active { background: #b71c1c; border-color: #f44336; }
        #mapper-overlay .raw-btn .idx { color: #666; }
        #mapper-overlay .raw-btn .val { color: #ccc; font-size: 9px; }
        #mapper-overlay .raw-axis {
          display: flex; align-items: center; gap: 8px; margin-bottom: 4px;
        }
        #mapper-overlay .raw-axis .axis-idx { width: 20px; color: #666; font-size: 12px; text-align: right; }
        #mapper-overlay .axis-bar-container {
          flex: 1; height: 16px; background: #1a1a1a; border: 1px solid #333;
          border-radius: 2px; position: relative; overflow: hidden;
        }
        #mapper-overlay .axis-bar {
          position: absolute; top: 0; height: 100%;
          transition: width 0.05s, left 0.05s;
        }
        #mapper-overlay .axis-val { width: 50px; font-size: 11px; text-align: right; }
        #mapper-overlay .progress {
          text-align: center; color: #666; font-size: 12px; margin-top: 8px;
        }
        #mapper-overlay .mapped-list {
          font-size: 11px; color: #666; margin-top: 12px; max-height: 120px;
          overflow-y: auto;
        }
        #mapper-overlay .mapped-list div { margin-bottom: 2px; }
        #mapper-overlay .complete-screen {
          text-align: center; display: flex; flex-direction: column;
          align-items: center; justify-content: center; flex: 1;
        }
        #mapper-overlay .complete-screen h2 { color: #4caf50; margin-bottom: 16px; }
        #mapper-overlay .complete-screen .buttons-row { margin-top: 20px; }
      </style>
      <div class="mapper-header">
        <h2>Controller Mapper</h2>
        <div class="gp-id" id="mapper-gp-id"></div>
      </div>
      <div class="mapper-body">
        <div class="mapper-left" id="mapper-left"></div>
        <div class="mapper-right" id="mapper-right"></div>
      </div>
    `;
    document.body.appendChild(overlay);
    this.overlay = overlay;

    // Capture keyboard events so the game doesn't react
    overlay.addEventListener('keydown', (e) => { e.stopPropagation(); e.preventDefault(); });
    overlay.addEventListener('keyup', (e) => { e.stopPropagation(); e.preventDefault(); });
    overlay.tabIndex = 0;
    overlay.focus();
  }

  _getGamepad() {
    const gps = navigator.getGamepads();
    return gps[this.gamepadIndex] || null;
  }

  /** Capture the current state as the "rest" (neutral) position. */
  _captureRest() {
    const gp = this._getGamepad();
    if (!gp) { this.restSnapshot = null; return; }
    this.restSnapshot = {
      buttons: Array.from(gp.buttons, b => b.value),
      axes: Array.from(gp.axes),
    };
  }

  /** Check if all inputs have returned to near their rest positions. */
  _isSettled(gp) {
    if (!this.restSnapshot) return true;
    // Check all buttons are released
    for (let i = 0; i < gp.buttons.length; i++) {
      if (gp.buttons[i].value > BUTTON_THRESHOLD) return false;
    }
    // Check all axes are near their rest position
    // (triggers rest at -1.0, sticks at 0.0 — compare against rest, not zero)
    for (let i = 0; i < gp.axes.length; i++) {
      const rest = i < this.restSnapshot.axes.length ? this.restSnapshot.axes[i] : 0;
      if (Math.abs(gp.axes[i] - rest) > AXIS_THRESHOLD) return false;
    }
    return true;
  }

  _detectChange(gp) {
    if (!this.restSnapshot || !this._settled) return null;

    // Check buttons
    for (let i = 0; i < gp.buttons.length; i++) {
      const rest = i < this.restSnapshot.buttons.length ? this.restSnapshot.buttons[i] : 0;
      const now = gp.buttons[i].value;
      if (rest < BUTTON_THRESHOLD && now >= BUTTON_THRESHOLD) {
        return { type: 'button', src: i };
      }
    }

    // Check axes
    for (let i = 0; i < gp.axes.length; i++) {
      const rest = i < this.restSnapshot.axes.length ? this.restSnapshot.axes[i] : 0;
      const now = gp.axes[i];
      const delta = now - rest;
      if (Math.abs(delta) > AXIS_THRESHOLD) {
        return { type: 'axis', src: i, value: now, wasValue: rest, direction: delta > 0 ? '+' : '-' };
      }
    }

    return null;
  }

  _recordInput(change, step) {
    if (step.type === 'axis' && step.target.startsWith('a')) {
      // Mapping axis → axis
      const entry = { type: 'axis', src: change.src, target: step.target };
      if (change.type === 'axis') {
        // Check inversion: we asked for positive direction, did it go negative?
        if (step.expectPositive && change.direction === '-') {
          entry.invert = true;
        }
      }
      return entry;
    }

    if (step.type === 'button' && step.target.startsWith('b')) {
      if (change.type === 'button') {
        // Button → button
        return { type: 'button', src: change.src, target: step.target };
      }
      if (change.type === 'axis') {
        // Axis → button (could be dpad-as-axis or trigger-as-axis)
        const entry = { type: 'axis', src: change.src, target: step.target };

        // Check if trigger: axis starts near -1 and moves toward +1
        if (change.wasValue < -0.7 && change.value > 0) {
          entry.triggerRange = true;
        } else {
          // Half-axis (dpad on axis)
          entry.half = change.direction;
        }
        return entry;
      }
    }

    // Fallback: accept any detected input for any target
    if (change.type === 'button') {
      return { type: 'button', src: change.src, target: step.target };
    }
    if (change.type === 'axis') {
      return { type: 'axis', src: change.src, target: step.target };
    }

    return null;
  }

  _update() {
    const gp = this._getGamepad();
    if (!gp) {
      // Controller disconnected
      if (this.overlay) {
        const left = this.overlay.querySelector('#mapper-left');
        left.innerHTML = '<div class="prompt">Controller disconnected. Reconnect to continue.</div>';
      }
      this.rafId = requestAnimationFrame(() => this._update());
      return;
    }

    // Update gamepad ID
    const gpIdEl = this.overlay.querySelector('#mapper-gp-id');
    gpIdEl.textContent = gp.id;

    if (this.stepIndex >= STEPS.length) {
      this._showComplete(gp);
      return;
    }

    // Check if settled (user released everything after last mapping)
    if (!this._settled) {
      if (this._isSettled(gp)) {
        this._settled = true;
        // Re-capture rest now that everything is neutral
        this._captureRest();
        this._settled = true; // _captureRest doesn't touch _settled, but be safe
        // Skip this frame — detect on next frame with a clean rest snapshot
        this._renderStep(gp);
        this._renderRaw(gp);
        this.rafId = requestAnimationFrame(() => this._update());
        return;
      }
    }

    // Try to detect input
    if (this._settled) {
      const change = this._detectChange(gp);
      if (change) {
        const step = STEPS[this.stepIndex];
        const entry = this._recordInput(change, step);
        if (entry) {
          this.mappingEntries.push({ entry, stepLabel: step.label });
          this.stepIndex++;
          // Mark unsettled — wait for user to release before next detection
          this._settled = false;
          // If that was the last step, show complete screen immediately
          if (this.stepIndex >= STEPS.length) {
            this._showComplete(gp);
            return;
          }
        }
      }
    }

    this._renderStep(gp);
    this._renderRaw(gp);
    this.rafId = requestAnimationFrame(() => this._update());
  }

  _renderStep(gp) {
    // Only re-render when step or settled state changes (avoid destroying buttons mid-click)
    if (this.stepIndex === this._renderedStep && this._settled === this._renderedSettled) return;
    this._renderedStep = this.stepIndex;
    this._renderedSettled = this._settled;

    const left = this.overlay.querySelector('#mapper-left');
    const step = STEPS[this.stepIndex];

    let html = '';
    // Controller SVG with current target highlighted
    html += `<div style="max-width:360px;margin:0 auto 12px">${buildControllerSVG({ highlight: step.target })}</div>`;
    html += `<div class="step-label">Step ${this.stepIndex + 1} of ${STEPS.length}: ${step.label}</div>`;
    html += `<div class="prompt">${step.prompt}</div>`;
    if (!this._settled) {
      html += `<div style="color:#ff9800;font-size:13px;margin-bottom:12px">Release all inputs...</div>`;
    }
    html += `<div class="buttons-row">`;
    html += `<button class="skip-btn" id="mapper-skip">Skip</button>`;
    if (this.stepIndex > 0) {
      html += `<button class="redo-btn" id="mapper-redo">Redo Previous</button>`;
    }
    html += `</div>`;
    html += `<div class="progress">${this.mappingEntries.length} inputs mapped</div>`;

    left.innerHTML = html;

    // Wire buttons
    const skipBtn = this.overlay.querySelector('#mapper-skip');
    if (skipBtn) skipBtn.onclick = () => {
      this._renderedStep = -1; // force re-render
      this.stepIndex++;
      this._captureRest();
      this._settled = true;
    };
    const redoBtn = this.overlay.querySelector('#mapper-redo');
    if (redoBtn) redoBtn.onclick = () => {
      this._renderedStep = -1; // force re-render
      this.stepIndex--;
      this.mappingEntries.pop();
      this._captureRest();
      this._settled = true;
    };
  }

  _renderRaw(gp) {
    const right = this.overlay.querySelector('#mapper-right');

    let html = '<h3>Raw Buttons</h3><div class="raw-buttons">';
    for (let i = 0; i < gp.buttons.length; i++) {
      const val = gp.buttons[i].value;
      const active = val > 0.1;
      html += `<div class="raw-btn${active ? ' active' : ''}">`;
      html += `<span class="idx">${i}</span>`;
      html += `<span class="val">${val.toFixed(2)}</span>`;
      html += `</div>`;
    }
    html += '</div>';

    html += '<h3 style="margin-top:12px">Raw Axes</h3>';
    for (let i = 0; i < gp.axes.length; i++) {
      const val = gp.axes[i];
      const pct = ((val + 1) / 2) * 100; // -1..1 → 0..100
      const color = val > 0.05 ? '#4caf50' : val < -0.05 ? '#f44336' : '#666';
      html += `<div class="raw-axis">`;
      html += `<span class="axis-idx">${i}</span>`;
      html += `<div class="axis-bar-container">`;
      // Center line
      html += `<div style="position:absolute;left:50%;top:0;bottom:0;width:1px;background:#444"></div>`;
      // Value bar from center
      if (val >= 0) {
        html += `<div class="axis-bar" style="left:50%;width:${(val/2)*100}%;background:${color}"></div>`;
      } else {
        html += `<div class="axis-bar" style="left:${pct}%;width:${(-val/2)*100}%;background:${color}"></div>`;
      }
      html += `</div>`;
      html += `<span class="axis-val" style="color:${color}">${val.toFixed(3)}</span>`;
      html += `</div>`;
    }

    right.innerHTML = html;
  }

  _showComplete(gp) {
    if (this.rafId) cancelAnimationFrame(this.rafId);

    const mapping = {
      id: gp.id,
      map: this.mappingEntries.map(m => m.entry),
    };

    const left = this.overlay.querySelector('#mapper-left');
    left.innerHTML = `
      <div class="complete-screen">
        <div style="max-width:300px;margin:0 auto 16px">${buildControllerSVG()}</div>
        <h2>Mapping Complete</h2>
        <div>${this.mappingEntries.length} inputs mapped for:</div>
        <div style="color:#888;font-size:12px;margin-top:4px">${gp.id}</div>
        <div class="buttons-row">
          <button class="done-btn" id="mapper-save">Save & Apply</button>
          <button class="skip-btn" id="mapper-copy">Copy JSON</button>
          <button class="skip-btn" id="mapper-close">Cancel</button>
        </div>
      </div>
    `;

    // Still show raw state for test
    this.rafId = requestAnimationFrame(() => this._renderRawLoop(gp));

    this.overlay.querySelector('#mapper-save').onclick = () => {
      saveMapping(mapping);
      registerMapping(mapping);
      this.close();
      if (this.onComplete) this.onComplete(mapping);
    };

    this.overlay.querySelector('#mapper-copy').onclick = () => {
      navigator.clipboard.writeText(JSON.stringify(mapping, null, 2));
      const btn = this.overlay.querySelector('#mapper-copy');
      btn.textContent = 'Copied!';
      setTimeout(() => { if (btn) btn.textContent = 'Copy JSON'; }, 1500);
    };

    this.overlay.querySelector('#mapper-close').onclick = () => {
      this.close();
    };
  }

  _renderRawLoop(gp) {
    const currentGp = this._getGamepad();
    if (currentGp && this.overlay) {
      this._renderRaw(currentGp);
      this.rafId = requestAnimationFrame(() => this._renderRawLoop());
    }
  }
}

/**
 * Find non-standard gamepads that need mapping.
 * @returns {Array<{index: number, id: string}>}
 */
export function findUnmappedGamepads() {
  const gps = navigator.getGamepads();
  const result = [];
  for (let i = 0; i < gps.length; i++) {
    const gp = gps[i];
    if (!gp) continue;
    if (gp.mapping !== 'standard' && gp.mapping !== 'xbox') {
      result.push({ index: i, id: gp.id });
    }
  }
  return result;
}
