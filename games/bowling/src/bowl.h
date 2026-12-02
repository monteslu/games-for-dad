/* bowling: the alley's numbers, shared by the simulation, the view and the tests.
 *
 * Every length here is in the original game's units, "px": the lane runs at 8 px per inch (pins on 12 in centres
 * are PIN_SPACING = 96 px apart), and the physics world is those px divided by PPM (90 px to the simulated metre), as
 * the original's Box3D world was. Keeping the original's numbers, and its scale, is what keeps the throw, the hook
 * and the pin action exactly as they were tuned: see the original's docs/BOWLING.md for why each value is what it is.
 * tests/bowling-rack.mjs reads these #defines straight out of this file. */
#ifndef BOWLING_BOWL_H
#define BOWLING_BOWL_H

#define BW_PPM 90.0f                 /* px to the simulated metre */
#define BW_GRAVITY 9.81f             /* simulated metres per second squared */

/* the lane: its width is set by the rack (the corner pins must stand on the boards), its run is shortened from life
 * so the ball stays big enough to see */
#define BW_LANE_W 344.0f
#define BW_LANE_LEN 4140.0f          /* the near end of the model to the pit */
#define BW_FOUL_Z 620.0f             /* where the boards start; the ball sits at FOUL_Z + BALL_R */
#define BW_GUTTER_W 90.0f           /* the original's flat gutter */
/* the gutters as built (sim.c, view.c): a circular channel just wide enough for the ball to drop into and run along
 * its bottom. A real lane's gutter is 9.25 in, 77 px here, a little wider than its 8.5 in ball; this game's ball is
 * half again life size (52 px, so it reads from the couch), so the channel is one ball wide, 104 px (12.5 in): 1.35
 * times life against the ball's 1.5. Then the capping between this lane's gutter and the next one's, 18 px (2.2 in)
 * a side. The original's flat gutters were 90 px with 12 px walls. */
#define BW_GUT_W 104.0f
#define BW_GUT_R 54.0f
#define BW_GUT_DEPTH 44.0f
#define BW_CAP_W 18.0f
#define BW_CAP_H 24.0f
#define BW_WALL_H 60.0f
#define BW_PIT_LEN 680.0f
#define BW_PIT_DEPTH 150.0f

/* the ball, deliberately oversized (8.5 in would be lost at this camera distance) */
#define BW_BALL_R 52.0f
/* the pin: its belly radius and its height, true to scale */
#define BW_PIN_R 19.0f
#define BW_PIN_H 120.0f
#define BW_PIN_SPACING 96.0f
#define BW_PIN_ROW_Z 3740.0f         /* the head pin */
#define BW_PIN_SEG 22                /* sides of each of the pin's hulls */

/* pin action (BOWLING.md "Pin action is the game") */
#define BW_BALL_FRICTION 0.18f
#define BW_LANE_FRICTION 0.6f        /* the boards (Box3D's default material); the ball meets them at sqrt(0.18 * 0.6) */
#define BW_BALL_REST 0.05f
#define BW_BALL_ROLL 0.004f
#define BW_PIN_FRICTION 0.22f
#define BW_PIN_REST 0.55f
#define BW_PIN_DENSITY 0.9f          /* against the pin's computed volume: 4:1 ball to pin */
#define BW_BALL_DENSITY 0.40f
#define BW_PIN_LIN_DAMP 0.04f
#define BW_PIN_ANG_DAMP 0.06f
#define BW_BALL_LIN_DAMP 0.08f
#define BW_BALL_ANG_DAMP 0.12f
#define BW_SUBSTEPS 8

/* the throw: one pull sets direction and power, a sweeping meter sets the curve */
#define BW_MAX_PULL 300.0f           /* finger travel for full power (the newest tuning: 180 -> 300) */
#define BW_MAX_SPEED 1500.0f         /* px per second at full power */
#define BW_PULL_WORLD 760.0f         /* how far back up the lane the drawn arrow reaches at full power */
#define BW_MIN_SPEED 200.0f          /* a throw slower than this does not leave the hand */
/* THE HOOK, as the original tuned it: the side roll the curve meter sets (MAX_SPIN rad/s about the line of the lane at a
 * full curve), re-asserted every step while the hook bites, and a sideways push of HOOK_FORCE times the ball's weight
 * against it (shot.h). tests/bowling-hook.mjs holds the port's paths to the original cart's, recorded in romdev. */
#define BW_HOOK_FORCE 0.34f
#define BW_MAX_SPIN 3.2f             /* rad/s of side roll at a full curve */
#define BW_HOOK_START 0.18f          /* where down the run the hook starts to bite */
#define BW_HOOK_TAPER 0.35f          /* how much of the side roll is spent by the pins */
/* THE CURVE ALWAYS FOLLOWS THE METER (a departure from the original, whose curve did so only at full power). The
 * original's hook holds the ball in a skid all the way to the pins: it re-asserts the side roll as the ball's whole
 * spin every step, which takes away its forward roll, so the lane brakes the ball at about a third of g. A full-power
 * ball has the speed to skid that far; a slower one skids to a crawl mid-lane, and with its forward slip gone the side
 * roll's grip on the lane (which pulls the opposite way to the push) outpulls the push and rolls it into the far gutter.
 * So the hook asks whether the ball can afford the skid: the share k = v^2 / (2 * mu * g * d) of the distance d left to
 * the head pin that the ball could skid against the lane's friction. While k >= 1 the hook is the original's, untouched
 * (every full-power shot stays there, so it hooks exactly as the original did). Once k < 1 the ball rolls for good: its
 * spin is left alone and the push curves it, scaled by k^ROLL_PUSH; a throw that cannot afford the skid from the hand
 * also leaves it with less side roll, scaled by k^ROLL_SPIN. A slower curve then bends the meter's way by less than a
 * full-power one and still reaches the pins (tests/bowling-hook.mjs and tests/bowling-sim.mjs). */
#define BW_HOOK_ROLL_PUSH 1.5f
#define BW_HOOK_ROLL_SPIN 2.0f
#define BW_SPIN_SWEEP 1.7f           /* seconds for one end-to-end pass of the curve meter */
#define BW_SPIN_DEAD 0.16f           /* the middle of the meter that reads as straight */
#define BW_MAX_AIM_DEG 30.0f         /* the aim goes where you point it, gutter included */

/* settling: a beat of stillness before a ball is counted */
#define BW_SETTLE_S 1.1f
#define BW_STILL_BALL 40.0f          /* px/s */
#define BW_STILL_PIN 30.0f
#define BW_DOWN_TILT 0.72f           /* a pin whose up vector's y is below this is down */

#define BW_DECK_END_Z (BW_PIN_ROW_Z + 3.0f * BW_PIN_SPACING * 0.87f + BW_PIN_R * 2.0f)
#define BW_BACK_ROW_Z (BW_PIN_ROW_Z + 3.0f * BW_PIN_SPACING * 0.87f)

/* the ten spots, head pin first, row by row from the bowler's left (x < 0 is the bowler's left) */
static inline void bw_pin_spot(int i, float *x, float *z) {
  static const int row_of[10] = { 0, 1, 1, 2, 2, 2, 3, 3, 3, 3 };
  static const int idx_of[10] = { 0, 0, 1, 0, 1, 2, 0, 1, 2, 3 };
  int row = row_of[i], k = idx_of[i];
  *x = ((float)k - (float)row * 0.5f) * BW_PIN_SPACING;
  *z = BW_PIN_ROW_Z + (float)row * BW_PIN_SPACING * 0.87f;
}

#endif
