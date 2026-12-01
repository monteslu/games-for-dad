/* Combo's match (the original's main.lua and field.lua): a 4:3 field on the left, the launcher hard against its right
 * wall, no pockets. Every shot puts a NEW low-tier marble on the launcher, so clutter accumulates and only merging
 * removes it. Physics is Box2D with zero gravity (this is a 2D game drawn in 3D: the original's own conclusion after a
 * 3D first version let balls climb walls and rest on rails); the boundary is the original's clamp, not a collider.
 * Lengths are the original's field pixels; the world runs in metres at CB_PPM. */
#ifndef CB_GAME_H
#define CB_GAME_H

#include <stdbool.h>
#include <stdint.h>

#include "cartwheel/physics2d.h"
#include "cb_merge.h"
#include "ck_shot.h"

#define CB_PPM 520.0
#define CB_W 540.0           /* field half extents: 4:3 */
#define CB_H 405.0
#define CB_BALL_R 52.0       /* big marbles: the field is 13.8 x 10.4 diameters, so a merge reads across a room */
#define CB_MAX_BALLS 64
/* marble material: lively glass beads; the damping is what ends a shot, firm so the table settles promptly */
#define CB_RESTITUTION 0.60f
#define CB_FRICTION 0.02f
#define CB_DAMPING 2.4f
#define CB_SHOT_V_MIN 0.7
#define CB_SHOT_V_MAX 11.0

enum { CB_AIM, CB_ROLL, CB_OVER };
enum { CB_MOOD_NONE, CB_MOOD_WIN, CB_MOOD_LOSS };

typedef struct cb_ball {
  int tier;
  cw_body2d body;
  bool dead;
  double x, z;               /* last observed, field px */
  int combo, combo_t;        /* the multiplier a bank or a merge builds, and the ticks it lasts */
  uint32_t id;               /* stable across the array's compaction (the view keys its state on it) */
  bool launcher;             /* the marble the cue is behind */
} cb_ball;

/* what happened, for the view's effects and sounds */
enum { CB_EV_MERGE, CB_EV_CLEAR, CB_EV_BANK, CB_EV_CLICK, CB_EV_STRIKE, CB_EV_LOAD, CB_EV_FULL };
typedef struct cb_event { int kind; double x, z; int tier, combo, gained; uint32_t id, gone; float speed; } cb_event;

typedef struct cb_input {
  ck_shot_input shot;
  bool pad_press;            /* any pad press this tick (the first only wakes the pad UI) */
  bool tap;                  /* a finger or click went down this tick */
} cb_input;

typedef struct cb_game {
  cw_world2d world;
  cb_ball b[CB_MAX_BALLS];
  int n;
  int cue;                   /* index of the launcher marble, -1 */
  ck_shot shot;
  int phase;
  char message[48];
  int mood;
  int64_t score, best;
  double life, life_shown;
  bool won;
  bool pad_used;
  int roll_frames;
  uint32_t rng, next_id;
  uint64_t frame;
  cb_event ev[48];
  int nev;
  /* counters for the checks */
  int shots, merges, clears, fulls, games, max_tier, banks, pad_shots, drag_shots;
} cb_game;

void cb_game_init(cb_game *g, uint32_t seed);
void cb_game_free(cb_game *g);
void cb_game_new(cb_game *g);
/* one fixed tick; pull_max is the cap the view measured this frame (field px) */
void cb_game_tick(cb_game *g, const cb_input *in, double pull_max);
/* the live tiers (for the life math) */
int cb_game_tiers(const cb_game *g, int *out);
/* the drawn place of a ball (metres), interpolated by alpha */
cw_vec2 cb_game_pose(const cb_game *g, int i, float alpha);
uint32_t cb_game_hash(const cb_game *g);
/* the checks: empty the field, or put a ball down (cue: it sits on the launcher, behind the cue) */
void cb_game_clear(cb_game *g);
int cb_game_add(cb_game *g, int tier, double x, double z, bool cue);
extern const ck_shot_tuning CB_SHOT_TUNING;

#endif
