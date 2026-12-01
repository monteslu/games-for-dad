/* Combo's rules (the original's merge.lua and the tier tables of its balls.lua).
 *
 * THE MERGE MECHANIC IS NUSAN'S, from Combo Pool (PICO-8, p8jam2 2019, https://www.lexaloffle.com/bbs/?tid=3467):
 * two balls of the same tier that touch become one ball of the next tier up; the life bar measures CLUTTER, not
 * time, on a cubic curve; and the per-tier costs are inverted against the per-tier scores, so that clearing the table
 * and scoring are the same act. That design is theirs; this is an independent implementation of it.
 *
 *   tier      1    2    3    4    5    6    7
 *   value     1    2    3    5   10   20  100
 *   cost      4  3.5    3    2  1.5    1    0
 *
 * Pure: no physics, no rendering. */
#ifndef CB_MERGE_H
#define CB_MERGE_H

#include <stdbool.h>

#define CB_TIERS 7
/* the difficulty dial: the life cost the table may carry (24 is about six junk balls at this ball size) */
#define CB_MAX_ALLOWED 24.0

extern const int CB_VALUE[CB_TIERS + 1];   /* index by tier, 1..7 */
extern const double CB_COST[CB_TIERS + 1];

/* the life cost of the balls on the table (tiers[0..n), dead ones excluded by the caller) */
double cb_life_cost(const int *tiers, int n);
/* life 0..100: 100 - 100 * (cost / max)^3. CUBIC, deliberately: half a table costs 12% of your life, 80% costs half.
 * Relaxed while there is room, then urgent fast. Do not flatten it. */
double cb_life(const int *tiers, int n, double max_allowed);
/* one more junk ball would overflow: four cost units of headroom */
bool cb_warning(const int *tiers, int n, double max_allowed);
/* a merge's worth: the tier's value times the combo the balls carry */
int cb_merge_score(int tier, int combo);

#endif
