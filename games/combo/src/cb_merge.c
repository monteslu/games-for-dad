/* Combo's rules (cb_merge.h): a port of the original's merge.lua. */
#include "cb_merge.h"

#include <stdlib.h>

const int CB_VALUE[CB_TIERS + 1] = { 0, 1, 2, 3, 5, 10, 20, 100 };
const double CB_COST[CB_TIERS + 1] = { 0, 4, 3.5, 3, 2, 1.5, 1, 0 };

/* the rules check's control (tests/combo-rules.mjs): CB_RULES_BREAK names a rule broken on purpose */
static bool broken(const char *what) {
  static const char *b = (const char *)1;
  if (b == (const char *)1) b = getenv("CB_RULES_BREAK");
  if (!b) return false;
  const char *p = b, *q = what;
  while (*p && *q && *p == *q) p++, q++;
  return *p == 0 && *q == 0;
}

double cb_life_cost(const int *tiers, int n) {
  double c = 0;
  for (int i = 0; i < n; i++)
    if (tiers[i] >= 1 && tiers[i] <= CB_TIERS) c += broken("cost") ? 1 : CB_COST[tiers[i]];
  return c;
}

double cb_life(const int *tiers, int n, double max_allowed) {
  double ratio = cb_life_cost(tiers, n) / max_allowed;
  double life = broken("linear") ? 100 - 100 * ratio : 100 - 100 * ratio * ratio * ratio;
  if (life < 0) return 0;
  if (life > 100) return 100;
  return life;
}

bool cb_warning(const int *tiers, int n, double max_allowed) { return cb_life_cost(tiers, n) + 4 > max_allowed; }

int cb_merge_score(int tier, int combo) {
  int v = tier >= 1 && tier <= CB_TIERS ? CB_VALUE[tier] : 0;
  return v * (combo > 1 ? combo : 1);
}
