/**
 * Controller SVG visualization for the mapper UI.
 * Vanilla JS port of gamepads/src/gamepad.jsx.
 * Accepts a highlight target to show which control to map.
 *
 * Usage:
 *   buildControllerSVG()                              // all white/default
 *   buildControllerSVG({ highlight: 'b0' })           // single highlight
 *   buildControllerSVG({ highlight: ['b0', 'b12'] })  // multiple highlights
 */

const RED = '#e53935';
const WHITE = '#ffffff';
const BLACK = '#000000';

// Map mapper step targets to our element IDs
// b0=South, b1=East, b2=West, b3=North, b4=LShoulder, b5=RShoulder,
// b6=LTrigger, b7=RTrigger, b8=Select, b9=Start, b10=LStick, b11=RStick,
// b12=DpadUp, b13=DpadDown, b14=DpadLeft, b15=DpadRight, b16=Guide
// a0=LeftStickX, a1=LeftStickY, a2=RightStickX, a3=RightStickY

export function buildControllerSVG(opts = {}) {
  const h = opts.highlight || '';
  const hSet = Array.isArray(h) ? new Set(h) : new Set(h ? [h] : []);

  const hi = (id) => hSet.has(id);

  // Stick axes: -1..1 range, default 0
  const axes = opts.axes || [0, 0, 0, 0];

  // Face buttons
  const bS = hi('b0'), bE = hi('b1'), bW = hi('b2'), bN = hi('b3');
  // Shoulders/triggers
  const lSh = hi('b4'), rSh = hi('b5'), lTr = hi('b6'), rTr = hi('b7');
  // System
  const sel = hi('b8'), start = hi('b9'), guide = hi('b16');
  // Stick clicks — only these fill the stick red
  const lStk = hi('b10'), rStk = hi('b11');
  // Dpad
  const dU = hi('b12'), dD = hi('b13'), dL = hi('b14'), dR = hi('b15');

  const fill = (active) => active ? RED : WHITE;
  const txtFill = (active) => active ? WHITE : BLACK;
  const strokeW = (active) => active ? '3' : '1';

  return `<svg viewBox="0 0 600 450" xmlns="http://www.w3.org/2000/svg" style="width:100%;height:auto;background:#fff;border-radius:8px;">
  <!-- Controller body -->
  <g transform="translate(-128.09714,-243.74222)">
    <!-- Left grip -->
    <g transform="translate(58.719552,141.85595)">
      <path d="m 263.57143,419.50504 c -28.03572,56.42858 -80.49928,92.08847 -100.73276,90.44683 -20.23348,-1.64165 -48.23687,-25.58484 -45.92365,-67.64816 4.55975,-82.91401 73.58785,-221.40908 83.79926,-229.94153 10.21141,-8.53244 18.78619,-14.07754 71.22999,-14.52433 41.022,-0.34948 55.19859,-2.26138 52.34145,25.95291"
        style="fill:none;stroke:#000;stroke-width:2"/>
      <path d="m 473.50901,365.07965 c 0,0 0.73545,8.10393 -6.7986,8.0934 -7.53405,-0.0105 -70.34884,0.0366 -77.88289,0.0261 -7.53405,-0.0105 -5.72717,-8.24589 -5.72717,-8.24589"
        transform="translate(-58.719552,-141.85595)" style="fill:none;stroke:#000;stroke-width:2"/>
    </g>
    <!-- Left stick housing -->
    <ellipse cx="348.72" cy="533.15" rx="47.56" ry="47.56" style="fill:#fff;stroke:#000;stroke-width:2"/>
    <ellipse cx="310.86" cy="442.43" rx="77.42" ry="77.42" style="fill:#fff;stroke:#000;stroke-width:2"/>
    <rect width="65.54" height="34.46" x="304.64" y="492.36" style="fill:#fff;stroke:#fff"/>
    <!-- Right grip -->
    <path d="m 534.42715,561.36099 c 28.03572,56.42858 80.49928,92.08847 100.73276,90.44683 20.23348,-1.64165 48.23687,-25.58484 45.92365,-67.64816 -4.55975,-82.91401 -73.58785,-221.40908 -83.79926,-229.94153 -10.21141,-8.53244 -18.78619,-14.07754 -71.22999,-14.52433 -41.022,-0.34948 -55.19859,-2.26138 -52.34145,25.95291"
      style="fill:none;stroke:#000;stroke-width:2"/>
    <!-- Right stick housing -->
    <ellipse cx="508" cy="533.15" rx="47.56" ry="47.56" transform="scale(-1,1)" style="fill:#fff;stroke:#000;stroke-width:2"/>
    <ellipse cx="545.86" cy="442.43" rx="77.42" ry="77.42" transform="scale(-1,1)" style="fill:#fff;stroke:#000;stroke-width:2"/>
    <rect width="65.70" height="33.64" x="486.27" y="492.48" style="fill:#fff;stroke:#fff;stroke-width:2"/>
    <!-- Center bar -->
    <path d="m 395.71429,539.50504 64.82142,0.0893" style="fill:none;stroke:#000;stroke-width:2"/>
  </g>

  <!-- D-pad area -->
  <g transform="translate(-128.09714,-243.74222)">
    <!-- D-pad cross background -->
    <ellipse cx="309.11" cy="438.95" rx="36.37" ry="46.21"
      transform="matrix(1.358,0,0,1.069,-109.76,-28.21)" style="fill:#fff;stroke:#000"/>
    <!-- D-pad arms -->
    <path d="m 300.14,392.89 c 0,0 0.22,6.21 0.32,9.66 -0.56,11.96 2.83,22.26 -5.30,27.18 -5.89,3.45 -19.27,1.58 -33.02,1.58" style="fill:none;stroke:#000;stroke-width:2"/>
    <path d="m 357.87,430.53 c 0,0 -6.21,0.22 -9.66,0.32 -11.96,-0.56 -22.26,2.83 -27.18,-5.30 -3.45,-5.89 -1.58,-19.27 -1.58,-33.02" style="fill:none;stroke:#000;stroke-width:2"/>
    <path d="m 299.93,489.22 c 0,0 0.22,-6.21 0.32,-9.66 -0.56,-11.96 2.83,-22.26 -5.30,-27.18 -5.89,-3.45 -19.27,-1.58 -33.02,-1.58" style="fill:none;stroke:#000;stroke-width:2"/>
    <path d="m 357.92,451.16 c 0,0 -6.21,-0.22 -9.66,-0.32 -11.96,0.56 -22.26,-2.83 -27.18,5.30 -3.45,5.89 -1.58,19.27 -1.58,33.02" style="fill:none;stroke:#000;stroke-width:2"/>
    <!-- Guide button housing -->
    <ellipse cx="349.77" cy="530.62" rx="19.95" ry="25.76"
      transform="matrix(1.834,0,0,1.428,-291.54,-223.11)" style="fill:#fff;stroke:#000"/>
    <!-- Right face button housing -->
    <ellipse cx="349.77" cy="530.62" rx="19.95" ry="25.76"
      transform="matrix(1.834,0,0,1.428,-133.86,-223.62)" style="fill:#fff;stroke:#000"/>
    <!-- Guide button -->
    <ellipse cx="426.60" cy="471.96" rx="14.16" ry="14.24"
      style="fill:${fill(guide)};stroke:#000;stroke-width:2"/>
  </g>

  <!-- Start / Select -->
  <g transform="translate(-128.09714,-243.74222)">
    <!-- Start button -->
    <rect width="25.69" height="18.46" x="445.35" y="395.10" ry="8.60"
      style="fill:${fill(start)};stroke:#000;stroke-width:1.44;stroke-linejoin:round"/>
    <path d="m 451.84,399.22 0,10.57 13.39,-5.28 z"
      style="fill:${txtFill(start)};stroke:#000;stroke-width:1.44px;stroke-linejoin:round"/>
    <!-- Select button -->
    <rect width="25.69" height="18.46" x="386.68" y="395.51" ry="8.60"
      style="fill:${fill(sel)};stroke:#000;stroke-width:1.44;stroke-linejoin:round"/>
    <path d="m 405.54,399.64 0,10.57 -13.39,-5.28 z"
      style="fill:${txtFill(sel)};stroke:#000;stroke-width:1.44px;stroke-linejoin:square"/>

    <!-- Right Trigger -->
    <path d="m 500,339 v -12 l 4,-6 70,0 3,3 0,4 -43,0 -12.7,12"
      style="fill:${fill(rTr)};stroke:#000;stroke-width:0.9px"/>
    <!-- Left Trigger -->
    <path d="m 355,340 v -14 l -4,-6 -70,1 -4,4 0,3 h 42 l 12,12"
      style="fill:${fill(lTr)};stroke:#000;stroke-width:0.89px"/>

    <!-- Left Stick -->
    <ellipse cx="${350.36 + axes[0] * 20}" cy="${535.15 + axes[1] * 20}" rx="19.14" ry="19.53"
      style="fill:${lStk ? RED : 'none'};stroke:${(lStk || axes[0] !== 0 || axes[1] !== 0) ? RED : '#888'};stroke-width:2"/>
    <!-- Right Stick -->
    <ellipse cx="${508.30 + axes[2] * 20}" cy="${534.21 + axes[3] * 20}" rx="19.14" ry="19.53"
      style="fill:${rStk ? RED : 'none'};stroke:${(rStk || axes[2] !== 0 || axes[3] !== 0) ? RED : '#888'};stroke-width:2"/>

    <!-- D-pad arrows -->
    <path d="m 338.95,435.45 0,10.30 16.12,-5.15 z"
      style="fill:${dR ? WHITE : BLACK};stroke:${dR ? RED : BLACK};stroke-width:${strokeW(dR)}px;stroke-linejoin:square"/>
    <path d="m 314.70,469.60 -10.30,0 5.15,16.12 z"
      style="fill:${dD ? WHITE : BLACK};stroke:${dD ? RED : BLACK};stroke-width:${strokeW(dD)}px;stroke-linejoin:square"/>
    <path d="m 304.43,411.83 10.30,0 -5.15,-16.12 z"
      style="fill:${dU ? WHITE : BLACK};stroke:${dU ? RED : BLACK};stroke-width:${strokeW(dU)}px;stroke-linejoin:square"/>
    <path d="m 281.30,446.02 0,-10.30 -16.12,5.15 z"
      style="fill:${dL ? WHITE : BLACK};stroke:${dL ? RED : BLACK};stroke-width:${strokeW(dL)}px;stroke-linejoin:square"/>
  </g>

  <!-- Shoulder buttons -->
  <g transform="translate(-128.09714,-243.74222)">
    <path d="m 535,328 62,0 6.5,7 0,28 -10,-12.5 -14,-7 -20,-3 -25,-1 -13,-0.2 14,-12"
      style="fill:${fill(rSh)};stroke:#000;stroke-width:1px"/>
    <path d="m 330,340 -10.7,-11.7 -61,-0.1 -9,7.7 0.1,32 10,-14 10,-6.5 10,-4 15,-2 15,-1"
      style="fill:${fill(lSh)};stroke:#000;stroke-width:1px"/>
  </g>

  <!-- Face buttons -->
  <g transform="translate(-128.09714,-243.74222)">
    <!-- South (A) -->
    <path d="m 547.26,454.97 c -8.99,0.15 -17.15,8.16 -17.09,17.41 -0.47,8.76 6.53,16.79 14.95,18.03 8.14,1.45 16.89,-3.50 19.68,-11.48 2.55,-6.82 0.42,-15.14 -5.25,-19.69 -3.38,-2.94 -7.85,-4.46 -12.28,-4.27 z"
      style="fill:${fill(bS)};stroke:#000;stroke-width:2"/>
    <!-- West (X) -->
    <path d="m 507.35,419.97 c -8.99,0.15 -17.15,8.16 -17.09,17.41 -0.47,8.76 6.53,16.79 14.95,18.03 8.14,1.45 16.89,-3.50 19.68,-11.48 2.55,-6.82 0.42,-15.14 -5.25,-19.69 -3.38,-2.94 -7.85,-4.46 -12.28,-4.27 z"
      style="fill:${fill(bW)};stroke:#000;stroke-width:2"/>
    <!-- East (B) -->
    <path d="m 587.35,419.97 c -8.99,0.15 -17.15,8.16 -17.09,17.41 -0.47,8.76 6.53,16.79 14.95,18.03 8.14,1.45 16.89,-3.50 19.68,-11.48 2.55,-6.82 0.42,-15.14 -5.25,-19.69 -3.38,-2.94 -7.85,-4.46 -12.28,-4.27 z"
      style="fill:${fill(bE)};stroke:#000;stroke-width:2"/>
    <!-- North (Y) -->
    <path d="m 547.35,379.97 c -8.99,0.15 -17.15,8.16 -17.09,17.41 -0.47,8.76 6.53,16.79 14.95,18.03 8.14,1.45 16.89,-3.50 19.68,-11.48 2.55,-6.82 0.42,-15.14 -5.25,-19.69 -3.38,-2.94 -7.85,-4.46 -12.28,-4.27 z"
      style="fill:${fill(bN)};stroke:#000;stroke-width:2"/>
  </g>

  <!-- Guide label -->
  <g transform="translate(-128.09714,-243.74222)" font-family="monospace" font-weight="bold">
    <text x="418" y="477" fill="${txtFill(guide)}" font-size="14">M</text>
  </g>

  <!-- Shoulder/Trigger labels -->
  <g transform="translate(-128.09714,-243.74222)" font-family="monospace" font-size="12" font-weight="bold">
    <text x="280" y="340" fill="${lSh ? WHITE : '#666'}">LB</text>
    <text x="560" y="340" fill="${rSh ? WHITE : '#666'}">RB</text>
    <text x="285" y="328" fill="${lTr ? WHITE : '#666'}">LT</text>
    <text x="555" y="328" fill="${rTr ? WHITE : '#666'}">RT</text>
  </g>

  <!-- Stick labels -->
  <g transform="translate(-128.09714,-243.74222)" font-family="monospace" font-size="11" font-weight="bold" text-anchor="middle">
    <text x="${350 + axes[0] * 20}" y="${539 + axes[1] * 20}" fill="${lStk ? WHITE : '#aaa'}">L</text>
    <text x="${508 + axes[2] * 20}" y="${538 + axes[3] * 20}" fill="${rStk ? WHITE : '#aaa'}">R</text>
  </g>
</svg>`;
}
