/* Eight Ball's CPU opponent (the original's bot.lua): a beatable club player. It picks a real shot the way a person
 * does (a ball of its group with a clear line to a pocket, hit at the ghost-ball point) and misses like a person: a
 * small random error on the aim, scaled by how hard the shot is. */
#ifndef EB_BOT_H
#define EB_BOT_H

#include <stdbool.h>

#include "eb_geom.h"

/* the aim error in radians before difficulty scaling */
#define EB_BOT_SKILL 0.045

typedef struct eb_bot_ball { int num; double x, z; bool pocketed; } eb_bot_ball;
typedef struct eb_bot_shot { double angle, power; int target; bool ok; } eb_bot_shot;
typedef double (*eb_rng_fn)(void *u); /* uniform in [0, 1) */

/* target: EB_NONE (open table), EB_SOLIDS, EB_STRIPES or EB_EIGHT. balls[0..n) includes the cue ball (num 0). */
eb_bot_shot eb_bot_choose(const eb_bot_ball *balls, int n, eb_pt cue, int target, eb_rng_fn rng, void *u);
/* nothing makeable: roll gently at the nearest legal ball */
eb_bot_shot eb_bot_safety(const eb_bot_ball *balls, int n, eb_pt cue, int target, eb_rng_fn rng, void *u);
/* ball in hand: a spot with a clear look at a legal ball */
eb_pt eb_bot_place(const eb_bot_ball *balls, int n, int target);

#endif
