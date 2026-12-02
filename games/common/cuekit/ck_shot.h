/* The cue games' shot: PULL THE CUE BACK, nothing timed and no on-screen button (shared by Eight Ball and Combo).
 *
 *   left / right  swing the aim (held: a step every tick; the press itself adds one more, as the original did)
 *   down / up     draw the cue back and push it in; how far back IS the power, and the stick fades cream to red
 *   confirm       strike
 *   touch, mouse  drag from the ball: the cue lands under the finger and stretches back as it moves away (the pull is
 *                 measured from the ball to the finger, on the cloth), and lifting off strikes
 *
 * The mechanic is from the original games (and an older pool game before them): impulse = min(distance * k, max),
 * with the stick colour fading by that same fraction. It beats a sweeping power bar because nothing is TIMED: the
 * shot is wherever the cue was left.
 *
 * Pure: the caller supplies the ball's position, the pointer's spot on the cloth and the pull's cap, all in the
 * game's own table units. */
#ifndef CK_SHOT_H
#define CK_SHOT_H

#include <stdbool.h>

typedef struct ck_shot_input {
  bool held_left, held_right, held_up, held_down;    /* down this tick */
  bool edge_left, edge_right, edge_up, edge_down;    /* pressed this tick (debounced) */
  bool confirm;                                      /* confirm pressed this tick (debounced) */
  bool woke;                                         /* this tick's press only woke the pad UI: no strike */
  bool ptr_down;                                     /* a finger or the mouse button is down */
  bool ptr_on_cloth;                                 /* ...and its spot on the cloth is known: */
  double ptr_x, ptr_z;
} ck_shot_input;

typedef struct ck_shot_tuning {
  double aim_step;     /* radians a tick: 0.014 */
  double pull_step;    /* table units a tick */
  double min_pull;     /* a strike needs more than this (else the pull resets) */
  double drag_dead;    /* a drag counts from this far from the ball */
  double aim_sign;     /* +1 or -1: which way left turns the aim, so right sweeps the cue clockwise on screen */
} ck_shot_tuning;

typedef struct ck_shot {
  double angle;        /* the aim, radians in the table plane (x, z) */
  double pull;         /* how far the cue is drawn back */
  double pull_max;     /* the cap, refreshed by the caller every tick */
  bool dragging;       /* a pointer drag is aiming */
  bool arm_drag;       /* the screen has been released since this phase began */
  bool fired;          /* this tick struck: */
  double fire_angle, fire_power;
  bool need_pull;      /* this tick's confirm had too little pull (the caller shows how to pull back) */
  int pad_strikes, drag_strikes;
} ck_shot;

void ck_shot_reset(ck_shot *s, double angle);
/* A fresh aim: no pull, no drag (the original's startPlayerAim). */
void ck_shot_begin(ck_shot *s);
/* the next shot, the cue still drawn back as far as it was for the last one (a pad player sets the power once and
 * only adjusts it); a drag still sets the pull from the finger */
void ck_shot_next(ck_shot *s);
/* A finger still down from the tap that got here (PLACE, dismissing a result) must lift before it can aim. */
void ck_shot_disarm(ck_shot *s);
/* One tick of aiming at a ball at (bx, bz). */
void ck_shot_tick(ck_shot *s, const ck_shot_tuning *t, const ck_shot_input *in, double bx, double bz);

/* The stick's colour at a power 0..1: cream at a touch, red at full (the original's colours). */
void ck_stick_color(double power, float rgb[3]);

#endif
