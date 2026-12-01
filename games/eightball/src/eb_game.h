/* Eight Ball's match (the game half of the original's main.lua): the phases (aim, roll, placing, over), the turn,
 * the CPU's shots and the messages. Input arrives as plain flags; the view supplies the pull's cap and the pointer's
 * spot on the cloth. */
#ifndef EB_GAME_H
#define EB_GAME_H

#include <stdbool.h>
#include <stdint.h>

#include "ck_shot.h"
#include "eb_bot.h"
#include "eb_rules.h"
#include "eb_table.h"

enum { EB_AIM, EB_ROLL, EB_PLACING, EB_OVER };
enum { EB_MOOD_NONE, EB_MOOD_WIN, EB_MOOD_LOSS };

typedef struct eb_input {
  ck_shot_input shot;   /* d-pad held and pressed, confirm, the pointer on the cloth */
  bool pad_press;       /* any pad direction or confirm pressed this tick (wakes the pad UI) */
  bool tap;             /* a finger or click went down this tick */
  bool tap_place;       /* ...on the PLACE button */
  bool ptr_on_place;    /* the pointer is over the PLACE button */
} eb_input;

typedef struct eb_game {
  eb_table t;
  ck_shot shot;
  int phase, turn;
  int groups[2];
  bool is_break, ball_in_hand;
  int winner;                     /* -1 */
  char message[64];
  int mood;
  bool pad_used;                  /* the cue and the aim line wait for a real press (a phone reports a pad nobody holds) */
  int cpu_think;
  double place_x, place_z;
  bool place_ok;
  uint32_t rng;                   /* the aim hint's error and the CPU's misses */
  uint64_t frame;
  /* what happened, for the view and the checks */
  int shots, cpu_shots, pad_shots, drag_shots, racks, fouls, wins, losses, reracks, places;
  bool fired_now;                 /* this tick struck */
  double fired_angle, fired_power;
  bool settled_now;               /* this tick a roll ended */
  eb_verdict last;
} eb_game;

void eb_game_init(eb_game *g, uint32_t seed);
void eb_game_free(eb_game *g);
void eb_game_rack(eb_game *g);
/* one fixed tick; pull_max is the cap the view measured this frame (table px) */
void eb_game_tick(eb_game *g, const eb_input *in, double pull_max);
/* the CPU is on the table (or the roll after its shot) */
static inline bool eb_game_cpu_turn(const eb_game *g) { return g->turn == EB_CPU && g->phase != EB_OVER; }
/* the shot's tuning (the original's numbers) */
extern const ck_shot_tuning EB_SHOT_TUNING;

#endif
