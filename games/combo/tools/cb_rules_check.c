/* combo_rules_check <trace>: replays a trace of the original Lua game's merge.lua (tests/combo-rules-driver.lua)
 * through the C port and fails on the first answer that differs. CB_RULES_BREAK=<rule> (cb_merge.c) breaks a rule on
 * purpose: the controls tests/combo-rules.mjs runs. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cb_merge.h"

static bool near(double a, double b) { return fabs(a - b) <= 1e-9 * (1 + fabs(a)); }

int main(int argc, char **argv) {
  if (argc < 2) {
    fprintf(stderr, "usage: combo_rules_check <trace>\n");
    return 2;
  }
  FILE *f = fopen(argv[1], "r");
  if (!f) {
    fprintf(stderr, "cannot open %s\n", argv[1]);
    return 2;
  }
  char line[4096];
  int lives = 0, scores = 0, lineno = 0;
  while (fgets(line, sizeof line, f)) {
    lineno++;
    char *tok = strtok(line, " \n");
    if (!tok) continue;
    if (!strcmp(tok, "life")) {
      double maxa = strtod(strtok(NULL, " "), NULL);
      int n = atoi(strtok(NULL, " ")), tiers[64];
      for (int i = 0; i < n; i++) tiers[i] = atoi(strtok(NULL, " "));
      strtok(NULL, " ");
      double cost = strtod(strtok(NULL, " "), NULL), life = strtod(strtok(NULL, " "), NULL);
      int warn = atoi(strtok(NULL, " \n"));
      double c = cb_life_cost(tiers, n), l = cb_life(tiers, n, maxa);
      int w = cb_warning(tiers, n, maxa);
      if (!near(c, cost) || !near(l, life) || w != warn) {
        printf("line %d: life differs: lua cost %.6f life %.6f warning %d; C %.6f %.6f %d\n", lineno, cost, life, warn, c, l, w);
        return 1;
      }
      lives++;
    } else if (!strcmp(tok, "score")) {
      int tier = atoi(strtok(NULL, " ")), combo = atoi(strtok(NULL, " "));
      strtok(NULL, " ");
      double want = strtod(strtok(NULL, " \n"), NULL);
      int got = cb_merge_score(tier, combo);
      if (!near(got, want)) {
        printf("line %d: score differs: lua %g C %d (tier %d combo %d)\n", lineno, want, got, tier, combo);
        return 1;
      }
      scores++;
    }
  }
  fclose(f);
  printf("ok   %s: %d tables' life and %d merge scores match the original\n", argv[1], lives, scores);
  return 0;
}
