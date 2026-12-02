/* bowling's throw: the three things the player sets (direction, power, curve) and the hook they produce. Pure, so
 * the tests can drive it without a window.
 *
 *   1. THE PULL sets direction and power together, the pool games' gesture: drag back from wherever the finger lands,
 *      the drag resolved onto the lane's own axes as they appear on screen (they are not perpendicular there), the
 *      ball leaving opposite it. On a pad, left/right is the line and down/up how hard; confirm locks both (confirm
 *      with nothing pulled is a medium ball, so a naive press still plays).
 *   2. THE CURVE METER then sweeps, and one tap (or confirm) stops it and throws. Its middle is wide and straight. */
#ifndef BOWLING_SHOT_H
#define BOWLING_SHOT_H

#include <stdbool.h>

typedef struct bw_shot {
  float aim;          /* radians off straight down the lane; + toward +x */
  float pull;         /* 0..BW_MAX_PULL */
  bool power_set;     /* step one done */
  float power;        /* 0..1, locked by step one */
  float spin_pos;     /* -1..1, the meter's marker */
  float spin_dir;
  bool spin_set;
  float spin;         /* the curve the stop chose, after the dead zone: -1..1 */
  /* the drag in progress */
  bool dragging;
  float drag_x, drag_y;
} bw_shot;

void bw_shot_reset(bw_shot *s);

/* the meter's marker, mapped through the wide straight middle */
float bw_spin_value(float pos);

/* advances the marker (only once the power is in and until it is stopped) */
void bw_shot_tick_meter(bw_shot *s, float dt);

/* The pad's half of step one, for one tick: held directions move the line and the pull. */
void bw_shot_pad(bw_shot *s, bool left, bool right, bool down, bool up, float dt);
/* confirm on the pad: locks the pull (a medium ball when nothing is pulled); returns true when it did */
bool bw_shot_pad_lock(bw_shot *s);

/* The touch half of step one. A drag is a screen vector (dx, dy in 1920x1080 pixels from where the finger landed);
 * zx, zy is the unit screen direction of down-the-lane (+z) at the ball, ax, ay that of across-the-lane (+x). Solves
 * the 2x2 basis (the axes are skewed on screen), so a straight-back drag aims straight. */
void bw_shot_drag(bw_shot *s, float dx, float dy, float zx, float zy, float ax, float ay);
/* the finger came up: locks the pull when it pulled back at all (a release with no pull is not a shot) */
bool bw_shot_release(bw_shot *s);

/* stop the meter: the curve is chosen, and the ball is thrown */
void bw_shot_stop_meter(bw_shot *s);

/* the launch velocity (px/s, along x and z); false when too slow to leave the hand */
bool bw_shot_launch(const bw_shot *s, float *vx, float *vz);

/* THE HOOK, the original's, for one step while the ball rolls: f is how far down the run the ball is (0 at the foul
 * line, 1 at the head pin), throw_spin the curve it was thrown with (-1..1). Returns false outside the bite. Inside it,
 * *spin is the side roll to hold the ball at (rad/s about +z, the line of the lane: the original sets the ball's whole
 * angular velocity to it every step, which also takes away its forward roll, so the ball skids) and *acc the sideways
 * push in px/s^2 along +x. The roll's grip and the push pull against each other; what wins depends on the speed. At
 * full power the push wins and the port keeps that hook exactly (tests/bowling-hook.mjs); a slower ball that cannot
 * afford the skid rolls instead (bw_hook_afford, bowl.h), so the curve always follows the meter. */
bool bw_hook(float throw_spin, float f, float *spin, float *acc);
/* how much of the skid to the head pin a ball at z (px), moving at vz (px/s) down the lane, can afford: the share of
 * the distance left that it could skid against the lane's friction (>= 1: all of it). bowl.h says what the hook does
 * with it. */
float bw_hook_afford(float vz, float z);
/* the control the hook check must fail: the hook as a sideways push alone, at 0.20 of the weight, no roll */
float bw_hook_force_only(float throw_spin, float f);

#endif
