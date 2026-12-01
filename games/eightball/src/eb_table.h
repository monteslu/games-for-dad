/* Eight Ball's table as physics (the original's table3d.lua and the physics half of main.lua): Box3D through the
 * engine's wrapper, with every measured billiard constant the original carries. Lengths in and out are table pixels
 * (eb_geom.h); the world runs in metres. */
#ifndef EB_TABLE_H
#define EB_TABLE_H

#include <stdbool.h>
#include <stdint.h>

#include "cartwheel/physics3d.h"
#include "eb_geom.h"
#include "eb_rules.h"

/* cue-ball speed at no and full power, metres a second (a real break is 7 to 11; a soft roll about 1) */
#define EB_SHOT_V_MIN 0.7
#define EB_SHOT_V_MAX 11.0

typedef struct eb_ball {
  int num;              /* 0 = the cue ball */
  cw_body3d body;
  cw_shape3d shape;
  bool pocketed;
  double x, z;          /* last observed, table px */
  int sunk_pocket;      /* the pocket it fell into (presentation), -1 */
} eb_ball;

/* what the presentation hears during a roll */
enum { EB_SND_STRIKE, EB_SND_CLICK, EB_SND_CUSHION, EB_SND_POCKET };
typedef struct eb_sound { int kind; float volume; float x, z; } eb_sound;

typedef struct eb_table {
  cw_world3d world;
  cw_body3d floor;
  cw_shape3d cushion[6];
  eb_ball b[16];        /* b[0] is the cue ball; the rest in rack order */
  int roll_frames;
  eb_shot shot;
  eb_sound snd[32];
  int nsnd;
  uint32_t rng;         /* the rack's shuffle and the balls' resting faces */
} eb_table;

void eb_table_init(eb_table *t, uint32_t seed);
void eb_table_free(eb_table *t);
/* a new rack: cue ball on the head spot, the apex on the foot spot, the 8 in the middle of the third row, a solid
 * and a stripe in the back corners */
void eb_table_rack(eb_table *t);
/* strike the cue ball at a power 0..1, slightly above centre as a real cue does (so it rolls rather than slides) */
void eb_table_fire(eb_table *t, double angle, double power, bool is_break);
/* one frame of the roll: two half steps of 1/120 s, then the shot's story (first contact, pots, rails, sounds) */
void eb_table_roll_tick(eb_table *t);
/* the gentle step between shots, so bodies settle visually */
void eb_table_idle_tick(eb_table *t);
/* the roll is over: every ball asleep (after 30 frames), or the 1200-frame cap */
bool eb_table_settled(const eb_table *t);
bool eb_table_moving(const eb_table *t);
/* hold a scratched cue ball out of play, under the table and asleep */
void eb_table_park_cue(eb_table *t);
void eb_table_place_cue(eb_table *t, double x, double z);
/* a spot for ball in hand: not inside another ball, not over a pocket */
bool eb_table_place_ok(const eb_table *t, double x, double z);
/* the drawn pose: position (metres) and rotation of a ball, interpolated by alpha */
cw_xform3 eb_table_pose(const eb_table *t, int i, float alpha);
/* the table's state as words for the checks: every ball's position (rounded to 0.01 px) and flags */
uint32_t eb_table_hash(const eb_table *t);

#endif
