/* eightball_rules_check <trace>: replays a trace of the original Lua game's rules.lua and bot.lua
 * (tests/eightball-rules-driver.lua) through the C port and fails on the first answer that differs.
 * EB_RULES_BREAK=<rule> (eb_rules.c) breaks a rule on purpose: the control tests/eightball-rules.mjs runs. */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "eb_bot.h"
#include "eb_rules.h"

static uint32_t rng_state;
static double rng01(void *u) {
  (void)u;
  uint32_t x = rng_state;
  x ^= x << 13, x ^= x >> 17, x ^= x << 5;
  rng_state = x;
  return (double)(x >> 8) / 16777216.0;
}
static void seed(uint32_t s) { rng_state = s ? s : 0x9e3779b9u; }

static bool near(double a, double b) { return fabs(a - b) <= 1e-9 * (1 + fabs(a)); }

int main(int argc, char **argv) {
  if (argc < 2) {
    fprintf(stderr, "usage: eightball_rules_check <trace>\n");
    return 2;
  }
  FILE *f = fopen(argv[1], "r");
  if (!f) {
    fprintf(stderr, "cannot open %s\n", argv[1]);
    return 2;
  }
  char line[8192];
  int n = 0, judged = 0, bots = 0, lineno = 0;
  while (fgets(line, sizeof line, f)) {
    lineno++;
    char *tok = strtok(line, " \n");
    if (!tok) continue;
    if (!strcmp(tok, "judge")) {
      int groups[2], seat;
      groups[0] = atoi(strtok(NULL, " ")), groups[1] = atoi(strtok(NULL, " ")), seat = atoi(strtok(NULL, " "));
      const char *pm = strtok(NULL, " ");
      bool pocketed[16];
      for (int i = 0; i < 16; i++) pocketed[i] = pm[i] == '1';
      eb_shot s;
      memset(&s, 0, sizeof s);
      s.first_hit = atoi(strtok(NULL, " "));
      s.cue_scratched = atoi(strtok(NULL, " ")), s.rail_after = atoi(strtok(NULL, " ")), s.is_break = atoi(strtok(NULL, " "));
      s.npocketed = atoi(strtok(NULL, " "));
      for (int i = 0; i < s.npocketed; i++) s.pocketed[i] = atoi(strtok(NULL, " "));
      s.noff = atoi(strtok(NULL, " "));
      for (int i = 0; i < s.noff; i++) s.off_table[i] = atoi(strtok(NULL, " "));
      strtok(NULL, " "); /* = */
      int want[6];
      for (int i = 0; i < 6; i++) want[i] = atoi(strtok(NULL, " "));
      const char *reason = strtok(NULL, " \n");
      eb_verdict v = eb_judge(groups, pocketed, seat, &s);
      char got_reason[64] = "-";
      if (v.reason) {
        snprintf(got_reason, sizeof got_reason, "%s", v.reason);
        for (char *p = got_reason; *p; p++)
          if (*p == ' ') *p = '_';
      }
      int got[6] = { v.foul, v.lose, v.win, v.cont, v.rerack, v.assigned };
      if (memcmp(got, want, sizeof got) || strcmp(got_reason, reason)) {
        printf("line %d: judge differs: lua foul=%d lose=%d win=%d cont=%d rerack=%d assigned=%d %s; C %d %d %d %d %d %d %s\n", lineno, want[0], want[1],
               want[2], want[3], want[4], want[5], reason, got[0], got[1], got[2], got[3], got[4], got[5], got_reason);
        return 1;
      }
      judged++;
    } else if (!strcmp(tok, "bot")) {
      int target = atoi(strtok(NULL, " "));
      eb_pt cue;
      cue.x = strtod(strtok(NULL, " "), NULL), cue.z = strtod(strtok(NULL, " "), NULL);
      uint32_t rs = (uint32_t)strtoul(strtok(NULL, " "), NULL, 10);
      eb_bot_ball balls[16];
      for (int i = 0; i < 16; i++) {
        char *b = strtok(NULL, " ");
        int pk;
        sscanf(b, "%d,%lf,%lf,%d", &balls[i].num, &balls[i].x, &balls[i].z, &pk);
        balls[i].pocketed = pk;
      }
      strtok(NULL, " "); /* = */
      double w[10];
      for (int k = 0; k < 2; k++) {
        for (int i = 0; i < 4; i++) w[k * 4 + i] = strtod(strtok(NULL, " "), NULL);
        strtok(NULL, " "); /* | */
      }
      w[8] = strtod(strtok(NULL, " "), NULL), w[9] = strtod(strtok(NULL, " \n"), NULL);
      seed(rs);
      eb_bot_shot c = eb_bot_choose(balls, 16, cue, target, rng01, NULL);
      eb_bot_shot s = eb_bot_safety(balls, 16, cue, target, rng01, NULL);
      eb_pt p = eb_bot_place(balls, 16, target);
      bool ok = c.ok == (w[0] != 0) && s.ok == (w[4] != 0) && near(p.x, w[8]) && near(p.z, w[9]);
      if (ok && c.ok) ok = near(c.angle, w[1]) && near(c.power, w[2]) && c.target == (int)w[3];
      if (ok && s.ok) ok = near(s.angle, w[5]) && near(s.power, w[6]) && s.target == (int)w[7];
      if (!ok) {
        printf("line %d: bot differs: lua choose %g %.12f %.12f %g safety %g %.12f %.12f %g place %.6f %.6f; C choose %d %.12f %.12f %d safety %d %.12f "
               "%.12f %d place %.6f %.6f\n",
               lineno, w[0], w[1], w[2], w[3], w[4], w[5], w[6], w[7], w[8], w[9], c.ok, c.angle, c.power, c.target, s.ok, s.angle, s.power, s.target, p.x,
               p.z);
        return 1;
      }
      bots++;
    }
    n++;
  }
  fclose(f);
  printf("ok   %s: %d judged shots and %d CPU tables match the original\n", argv[1], judged, bots);
  return 0;
}
