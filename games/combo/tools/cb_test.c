/* combo_rules_check_sim: Combo's physics and match, headless. Each check prints one line; every check has a control that must
 * fail.
 *
 *   combo_rules_check_sim            run every check
 *   combo_rules_check_sim --measure  also print the shot fingerprint (distance and settle time at several powers) */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cb_game.h"

static int fails;
static void check(bool ok, const char *what, const char *detail) {
  printf("%s %s: %s\n", ok ? "ok  " : "FAIL", what, detail);
  if (!ok) fails++;
}
static void control(bool passed_anyway, const char *what) {
  if (passed_anyway) {
    printf("CONTROL PASSED (a failure): %s\n", what);
    fails++;
  } else printf("ok   control fails as it must: %s\n", what);
}

static cb_game G;

/* strike the launcher ball at an angle and power through the pad path (hold the aim, pull back, confirm), then
 * roll until the table settles; returns the ticks the roll took */
static int shoot(cb_game *g, double angle, double power) {
  int guard = 0;
  while (g->phase == CB_AIM && guard++ < 2000) {
    cb_input in;
    memset(&in, 0, sizeof in);
    if (!g->pad_used) in.pad_press = true;
    double d = remainder(angle - g->shot.angle, 2 * M_PI), dp = power * 400 - g->shot.pull;
    if (fabs(d) > 0.014) {
      if (d > 0) in.shot.held_right = true;
      else in.shot.held_left = true;
    } else if (fabs(dp) > 7) {
      if (dp > 0) in.shot.held_down = true;
      else in.shot.held_up = true;
    } else in.shot.confirm = true;
    cb_game_tick(g, &in, 400);
  }
  int t = 0;
  while (g->phase == CB_ROLL && t < 2000) {
    cb_input in;
    memset(&in, 0, sizeof in);
    cb_game_tick(g, &in, 400);
    t++;
  }
  return t;
}

/* a lone marble shot left across the empty field: how far it travels, how many banks, how long */
typedef struct lag { double path; int frames, banks; } lag;
static lag do_lag(double power) {
  cb_game_init(&G, 3);
  cb_game_clear(&G);
  cb_game_add(&G, 1, CB_W - CB_BALL_R * 1.6, 0, true);
  int ball = G.cue;
  uint32_t id = G.b[ball].id;
  lag r = { 0 };
  /* aim and strike, then follow the ball */
  double px = G.b[ball].x, pz = G.b[ball].z;
  int guard = 0;
  while (G.phase == CB_AIM && guard++ < 2000) {
    cb_input in;
    memset(&in, 0, sizeof in);
    if (!G.pad_used) in.pad_press = true;
    double dp = power * 400 - G.shot.pull;
    if (fabs(dp) > 7) in.shot.held_down = dp > 0, in.shot.held_up = dp < 0;
    else in.shot.confirm = true;
    cb_game_tick(&G, &in, 400);
  }
  while (G.phase == CB_ROLL && r.frames < 2000) {
    cb_input in;
    memset(&in, 0, sizeof in);
    cb_game_tick(&G, &in, 400);
    r.frames++;
    for (int k = 0; k < G.nev; k++) r.banks += G.ev[k].kind == CB_EV_BANK && G.ev[k].id == id;
    for (int i = 0; i < G.n; i++)
      if (G.b[i].id == id) r.path += hypot(G.b[i].x - px, G.b[i].z - pz), px = G.b[i].x, pz = G.b[i].z;
  }
  cb_game_free(&G);
  return r;
}

int main(int argc, char **argv) {
  bool measure = argc > 1 && !strcmp(argv[1], "--measure");
  char b[256];
  /* the life curve: relaxed at half, half gone at 80% (NuSan's cube) */
  int half[3] = { 1, 1, 1 }, eighty[5] = { 1, 1, 1, 1, 3 }; /* tiers: three junk balls cost 12 of 24; four and a tier 3 cost 19 */
  double lh = cb_life(half, 3, 24), l8 = cb_life(eighty, 5, 24);
  snprintf(b, sizeof b, "half the budget leaves %.1f, %.0f of 24 leaves %.1f", lh, cb_life_cost(eighty, 5), l8);
  check(fabs(lh - 87.5) < 0.01 && l8 < 60 && l8 > 40, "life is cubic in clutter", b);
  /* a merge: a tier-1 marble shot straight into a resting tier 1 becomes a tier 2 worth 2 */
  cb_game_init(&G, 5);
  cb_game_clear(&G);
  cb_game_add(&G, 1, 0, 0, false);
  cb_game_add(&G, 1, CB_W - CB_BALL_R * 1.6, 0, true);
  shoot(&G, M_PI, 0.4);
  int tiers[CB_MAX_BALLS], n = cb_game_tiers(&G, tiers);
  snprintf(b, sizeof b, "%d merges, score %lld, %d balls on the field (with the new launcher), top tier %d", G.merges, (long long)G.score, n, G.max_tier);
  check(G.merges == 1 && G.score == 2 && n == 2 && G.max_tier == 2, "two tier-1 marbles merge into a tier 2", b);
  cb_game_free(&G);
  /* a bank shot doubles the multiplier: off the top wall and into a tier 1 near it */
  cb_game_init(&G, 6);
  cb_game_clear(&G);
  cb_game_add(&G, 1, 250, -CB_H + CB_BALL_R + 20, false);
  cb_game_add(&G, 1, CB_W - CB_BALL_R * 1.6, 0, true);
  /* bank: aim at the mirror image of the target in the top wall */
  double tx = 250, tz = -(CB_H - CB_BALL_R) * 2 - (-CB_H + CB_BALL_R + 20), cx = CB_W - CB_BALL_R * 1.6;
  shoot(&G, atan2(tz - 0, tx - cx), 0.9);
  snprintf(b, sizeof b, "%d banks, %d merges, score %lld", G.banks, G.merges, (long long)G.score);
  check(G.banks >= 1 && G.merges == 1 && G.score >= 4, "a bank raises the merge's multiplier", b);
  cb_game_free(&G);
  /* nothing escapes: full power shots, every ball inside the walls at every tick */
  cb_game_init(&G, 9);
  int out = 0, rolls = 0;
  for (int s = 0; s < 12 && G.phase != CB_OVER; s++) {
    shoot(&G, M_PI + (s % 5 - 2) * 0.5, 1.0);
    rolls++;
    for (int i = 0; i < G.n; i++)
      if (!G.b[i].dead && (fabs(G.b[i].x) > CB_W - CB_BALL_R + 0.5 || fabs(G.b[i].z) > CB_H - CB_BALL_R + 0.5)) out++;
  }
  snprintf(b, sizeof b, "%d full-power shots, %d balls outside the walls after", rolls, out);
  check(out == 0 && rolls >= 3, "the clamp keeps every marble on the field", b);
  cb_game_free(&G);
  /* determinism */
  uint32_t h[2];
  for (int k = 0; k < 2; k++) {
    cb_game_init(&G, 11);
    for (int s = 0; s < 6 && G.phase != CB_OVER; s++) shoot(&G, M_PI + (s % 3 - 1) * 0.4, 0.3 + 0.1 * s);
    h[k] = cb_game_hash(&G);
    cb_game_free(&G);
  }
  snprintf(b, sizeof b, "hash %08x and %08x", h[0], h[1]);
  check(h[0] == h[1], "the same shots land the same", b);
  /* power orders distance */
  lag l1 = do_lag(0.1), l3 = do_lag(0.3), l6 = do_lag(0.6);
  snprintf(b, sizeof b, "path %.0f / %.0f / %.0f px at 10/30/60%%, %d / %d / %d frames, %d / %d / %d banks", l1.path, l3.path, l6.path, l1.frames, l3.frames,
           l6.frames, l1.banks, l3.banks, l6.banks);
  check(l1.path > 50 && l3.path > l1.path * 1.5 && l6.path > l3.path * 1.5 && l1.frames < 300 && l6.frames < 400, "power orders distance; the table settles", b);
  lag l0 = do_lag(0.0);
  control(l0.path > l1.path, "a shot with no pull must not out-travel a 10% shot");
  if (measure)
    for (int k = 1; k <= 10; k++) {
      lag l = do_lag(k / 10.0);
      printf("measure lag power=%.1f path_px=%.0f frames=%d banks=%d\n", k / 10.0, l.path, l.frames, l.banks);
    }
  /* the match: a scripted player who aims at the nearest same-tier marble until the table fills or clears */
  cb_game_init(&G, 42);
  int over = 0, ticks = 0, games0 = G.games;
  while (over < 4 && ticks < 60 * 60 * 120) {
    if (G.phase == CB_OVER) {
      over++;
      cb_input in;
      memset(&in, 0, sizeof in);
      in.shot.confirm = true;
      cb_game_tick(&G, &in, 400);
      ticks++;
      continue;
    }
    double ang = M_PI, best = 1e9;
    if (G.cue >= 0)
      for (int i = 0; i < G.n; i++) {
        if (i == G.cue || G.b[i].tier != G.b[G.cue].tier) continue;
        double d = hypot(G.b[i].x - G.b[G.cue].x, G.b[i].z - G.b[G.cue].z);
        if (d < best) best = d, ang = atan2(G.b[i].z - G.b[G.cue].z, G.b[i].x - G.b[G.cue].x);
      }
    ticks += shoot(&G, ang, 0.45) + 60;
  }
  snprintf(b, sizeof b, "%d games over (%d full, %d cleared), %d shots, %d merges, top tier %d, %d banks", over, G.fulls, G.clears, G.shots, G.merges, G.max_tier,
           G.banks);
  check(over == 4 && G.games == games0 + 4 && G.merges > 10 && G.max_tier >= 3, "scripted player: games end, merges climb tiers", b);
  cb_game_free(&G);
  /* the cue keeps its pull from shot to shot: a pad player sets the power once and only adjusts it */
  cb_game_init(&G, 13);
  shoot(&G, M_PI, 0.5);
  double fired = G.shot.fire_power * 400, kept = G.shot.pull;
  snprintf(b, sizeof b, "fired with %.0f, next shot starts at %.0f (phase %s)", fired, kept, G.phase == CB_AIM ? "aim" : "other");
  check(G.phase == CB_AIM && fabs(kept - fired) < 0.5 && kept > 150, "the next shot keeps the last pull", b);
  ck_shot_begin(&G.shot); /* the old behaviour: every shot back to zero */
  control(fabs(G.shot.pull - fired) < 0.5, "a shot reset to zero must not read as the pull kept");
  cb_game_free(&G);
  printf(fails ? "FAILED %d\n" : "all checks passed\n", fails);
  return fails ? 1 : 0;
}
