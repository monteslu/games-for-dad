/* Eight Ball's rules (eb_rules.h): a line-for-line port of the original's rules.lua. */
#include "eb_rules.h"

#include <stdlib.h>

int eb_group_of(int n) {
  if (n == 8) return EB_EIGHT;
  if (n >= 1 && n <= 7) return EB_SOLIDS;
  if (n >= 9 && n <= 15) return EB_STRIPES;
  return EB_NONE;
}

int eb_remaining(const bool pocketed[16], int group) {
  int n = 0;
  for (int b = 0; b < 16; b++)
    if (!pocketed[b] && eb_group_of(b) == group) n++;
  return n;
}

bool eb_on_eight(const bool pocketed[16], int group) { return group != EB_NONE && eb_remaining(pocketed, group) == 0; }

int eb_target_group(const int groups[2], const bool pocketed[16], int seat) {
  int g = groups[seat];
  if (g == EB_NONE) return EB_NONE;
  if (eb_on_eight(pocketed, g)) return EB_EIGHT;
  return g;
}

bool eb_legal_first(const int groups[2], const bool pocketed[16], int seat, int num) {
  if (num <= 0) return false;
  int t = eb_target_group(groups, pocketed, seat);
  if (t == EB_NONE) return num != 8; /* open table: anything but the 8 */
  if (t == EB_EIGHT) return num == 8;
  return eb_group_of(num) == t;
}

/* The rules-check control (tests/eightball-rules.mjs): EB_RULES_BREAK names a rule the C build gets wrong on
 * purpose, and the check must then fail. */
static int broken(const char *what) {
  static const char *b = (const char *)1;
  if (b == (const char *)1) b = getenv("EB_RULES_BREAK");
  if (!b) return 0;
  const char *p = b, *q = what;
  while (*p && *q && *p == *q) p++, q++;
  return *p == 0 && *q == 0;
}

eb_verdict eb_judge(const int groups[2], const bool pocketed[16], int seat, const eb_shot *s) {
  eb_verdict r = { 0 };
  int group = groups[seat];
  bool shooting_eight = eb_on_eight(pocketed, group);
  bool pocketed_eight = false;
  int own = 0;
  for (int i = 0; i < s->npocketed; i++) {
    int n = s->pocketed[i];
    if (n == 8) pocketed_eight = true;
    else if (group != EB_NONE && eb_group_of(n) == group) own++;
  }
  /* the 8 settles everything else */
  if (pocketed_eight) {
    if (s->is_break && !broken("break")) {
      r.rerack = true, r.reason = "8 ON THE BREAK - RE-RACK"; /* the break can never lose */
      return r;
    }
    if (!shooting_eight) {
      r.lose = true, r.reason = "THE 8 WENT DOWN TOO EARLY";
      return r;
    }
    if (s->cue_scratched) {
      r.lose = true, r.reason = "SCRATCH ON THE 8";
      return r;
    }
    /* the 8 when it was your last ball wins, however it got there */
    r.win = true, r.reason = "8 BALL - GAME";
    return r;
  }
  for (int i = 0; i < s->noff; i++)
    if (s->off_table[i] == 8) {
      r.lose = true, r.reason = "THE 8 LEFT THE TABLE";
      return r;
    }
  /* fouls: one of them, the scratch */
  if (s->cue_scratched) r.foul = true, r.reason = "SCRATCH";
  if (broken("wrongfirst") && s->first_hit > 0 && !eb_legal_first(groups, pocketed, seat, s->first_hit)) r.foul = true, r.reason = "FOUL";
  /* group assignment: the first legally pocketed ball claims it */
  if (!r.foul && group == EB_NONE && s->npocketed > 0) {
    for (int i = 0; i < s->npocketed; i++) {
      int g = eb_group_of(s->pocketed[i]);
      if (g == EB_SOLIDS || g == EB_STRIPES) {
        r.assigned = broken("assign") ? (g == EB_SOLIDS ? EB_STRIPES : EB_SOLIDS) : g;
        own = 0;
        for (int k = 0; k < s->npocketed; k++)
          if (eb_group_of(s->pocketed[k]) == g) own++;
        break;
      }
    }
  }
  /* does the shooter keep the table? */
  if (r.foul) r.cont = false;
  else if (s->is_break) r.cont = s->npocketed > 0; /* the breaker continues if anything went down */
  else if (r.assigned != EB_NONE) r.cont = true;
  else if (group != EB_NONE && own > 0) r.cont = true;
  else r.cont = false;
  return r;
}
