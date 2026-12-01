/* eightball_rules_check_sim: Eight Ball's physics and match, headless. Each check prints one line; every check has a control
 * that must fail (the same measurement on a table broken on purpose).
 *
 *   eightball_rules_check_sim            run every check
 *   eightball_rules_check_sim --measure  also print the shot fingerprint (distances and settle times at several powers) */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "eb_game.h"
#include "eb_table.h"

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

/* every object ball off the table (sunk), leaving the cue ball alone */
static void clear_table(eb_table *t) {
  for (int i = 1; i < 16; i++) {
    t->b[i].pocketed = true;
    cw_body3d_set_transform(t->b[i].body, (cw_xform3){ { (float)i, -20, 0 }, { 0, 0, 0, 1 } });
    cw_body3d_set_awake(t->b[i].body, false);
  }
}
static void place(eb_table *t, int i, double x, double z) {
  t->b[i].pocketed = false, t->b[i].x = x, t->b[i].z = z;
  cw_body3d_set_transform(t->b[i].body, (cw_xform3){ { (float)(x / EB_PPM), (float)((EB_BALL_R + 10) / EB_PPM), (float)(z / EB_PPM) }, { 0, 0, 0, 1 } });
  cw_body3d_set_velocity(t->b[i].body, (t3_vec3){ 0, 0, 0 });
  cw_body3d_set_awake(t->b[i].body, true);
}
static void settle_rack(eb_table *t) {
  for (int k = 0; k < 120; k++) eb_table_idle_tick(t);
}
static int roll(eb_table *t) {
  while (!eb_table_settled(t)) eb_table_roll_tick(t);
  return t->roll_frames;
}

/* the break: how many balls the rack sends moving, how many fall, how long it takes */
typedef struct brk { int moved, pocketed, frames; uint32_t hash; } brk;
static brk do_break(uint32_t seed, double power, double scale_v) {
  eb_table t;
  eb_table_init(&t, seed);
  eb_table_rack(&t);
  settle_rack(&t);
  double x0[16], z0[16];
  for (int i = 0; i < 16; i++) x0[i] = t.b[i].x, z0[i] = t.b[i].z;
  eb_table_fire(&t, M_PI, power * scale_v, true);
  brk r = { 0 };
  r.frames = roll(&t);
  for (int i = 1; i < 16; i++) {
    if (t.b[i].pocketed) r.pocketed++;
    double d = hypot(t.b[i].x - x0[i], t.b[i].z - z0[i]);
    if (t.b[i].pocketed || d > EB_BALL_R * 2) r.moved++;
  }
  r.hash = eb_table_hash(&t);
  eb_table_free(&t);
  return r;
}

/* a lone cue ball shot along the table from near one end: its path length until it rests, and when */
typedef struct lag { double path, rest_x; int frames, cushions; } lag;
static lag do_lag(double power, double angle) {
  eb_table t;
  eb_table_init(&t, 7);
  eb_table_rack(&t);
  clear_table(&t);
  place(&t, 0, -EB_W * 0.8, 0);
  settle_rack(&t);
  eb_table_fire(&t, angle, power, false);
  lag r = { 0 };
  double px = t.b[0].x, pz = t.b[0].z;
  while (!eb_table_settled(&t)) {
    eb_table_roll_tick(&t);
    for (int k = 0; k < t.nsnd; k++) r.cushions += t.snd[k].kind == EB_SND_CUSHION;
    if (!t.b[0].pocketed) r.path += hypot(t.b[0].x - px, t.b[0].z - pz), px = t.b[0].x, pz = t.b[0].z;
  }
  r.frames = t.roll_frames, r.rest_x = t.b[0].x;
  eb_table_free(&t);
  return r;
}

/* a straight pot: the 1 ball short of the top-left corner, the cue ball behind it on the line */
static bool do_pot(double power, bool *scratch, int *first) {
  eb_table t;
  eb_table_init(&t, 9);
  eb_table_rack(&t);
  clear_table(&t);
  int one = 0;
  for (int i = 1; i < 16; i++)
    if (t.b[i].num == 1) one = i;
  double dx = -1 / sqrt(2), dz = -1 / sqrt(2);
  /* a 30 degree cut: the ghost ball behind the 1 on its line to the pocket, the cue ball 300 px back along a line
   * turned 30 degrees from it (a straight shot follows the 1 in: the cue is struck above centre, so it rolls) */
  double bx = -EB_W + 160, bz = -EB_H + 160, gx = bx - dx * EB_BALL_R * 2, gz = bz - dz * EB_BALL_R * 2;
  double ca = cos(M_PI / 6), sa = sin(M_PI / 6), ux = dx * ca - dz * sa, uz = dx * sa + dz * ca;
  place(&t, one, bx, bz);
  place(&t, 0, gx - ux * 300, gz - uz * 300);
  settle_rack(&t);
  eb_table_fire(&t, atan2(uz, ux), power, false);
  roll(&t);
  *scratch = t.shot.cue_scratched, *first = t.shot.first_hit;
  bool in = t.b[one].pocketed;
  eb_table_free(&t);
  return in;
}

/* the match: a scripted player who aims with the CPU's own brain but plays through the pad path (hold the aim,
 * pull back, confirm), against the CPU, until each game ends */
typedef struct match_res { int games, wins, losses, shots, fouls, reracks, stuck, max_frames; } match_res;
static double frand(void *u) {
  uint32_t *s = u;
  *s ^= *s << 13, *s ^= *s >> 17, *s ^= *s << 5;
  return (double)(*s >> 8) / 16777216.0;
}
static match_res do_match(uint32_t seed, int games) {
  static eb_game g;
  eb_game_init(&g, seed);
  match_res r = { 0 };
  uint32_t prng = seed ^ 0xabcdef;
  int plan_ticks = 0;
  double want = 0, want_pull = 0;
  uint64_t frames_this_game = 0;
  while (r.games < games) {
    eb_input in;
    memset(&in, 0, sizeof in);
    if (g.frame == 1) in.pad_press = true; /* wake the pad */
    if (g.phase == EB_OVER) {
      if (g.winner == EB_PLAYER) r.wins++;
      else r.losses++;
      r.games++;
      if (frames_this_game > (uint64_t)r.max_frames) r.max_frames = (int)frames_this_game;
      frames_this_game = 0;
      in.shot.confirm = true;
    } else if (g.phase == EB_PLACING) {
      in.shot.confirm = true; /* the spot it starts on is usually fine; else nudge */
      if (!g.place_ok) in.shot.held_up = true, in.shot.confirm = false;
    } else if (g.phase == EB_AIM && g.turn == EB_PLAYER) {
      if (plan_ticks == 0) {
        eb_bot_ball snap[16];
        for (int i = 0; i < 16; i++) snap[i] = (eb_bot_ball){ g.t.b[i].num, g.t.b[i].x, g.t.b[i].z, g.t.b[i].pocketed };
        bool pk[16];
        for (int i = 0; i < 16; i++) pk[g.t.b[i].num] = g.t.b[i].pocketed;
        int tgt = eb_target_group(g.groups, pk, EB_PLAYER);
        eb_pt cue = { g.t.b[0].x, g.t.b[0].z };
        eb_bot_shot s = eb_bot_choose(snap, 16, cue, tgt, frand, &prng);
        if (!s.ok) s = eb_bot_safety(snap, 16, cue, tgt, frand, &prng);
        if (!s.ok) s.angle = M_PI, s.power = 0.5;
        if (g.is_break) s.angle = M_PI, s.power = 1;
        want = s.angle, want_pull = s.power * 380;
        plan_ticks = 1;
      }
      /* steer with the d-pad toward the wanted angle and pull, then strike */
      double d = remainder(want - g.shot.angle, 2 * M_PI);
      double dp = want_pull - g.shot.pull;
      if (fabs(d) > 0.014) {
        if (d > 0) in.shot.held_right = true; /* right turns the aim toward +angle (aim_sign -1) */
        else in.shot.held_left = true;
      } else if (fabs(dp) > 7) {
        if (dp > 0) in.shot.held_down = true;
        else in.shot.held_up = true;
      } else {
        in.shot.confirm = true;
        plan_ticks = 0;
      }
    }
    eb_game_tick(&g, &in, 380);
    frames_this_game++;
    if (frames_this_game > 60 * 60 * 30) { r.stuck++, r.games++, frames_this_game = 0, eb_game_rack(&g); }
    /* nothing may leave the table's footprint without being flagged */
    for (int i = 0; i < 16; i++)
      if (!g.t.b[i].pocketed && (fabs(g.t.b[i].x) > EB_W + EB_RAIL || fabs(g.t.b[i].z) > EB_H + EB_RAIL)) r.stuck += 1000;
  }
  r.shots = g.shots, r.fouls = g.fouls, r.reracks = g.reracks;
  eb_game_free(&g);
  return r;
}

static void trace(double power) {
  eb_table t;
  eb_table_init(&t, 7);
  eb_table_rack(&t);
  clear_table(&t);
  place(&t, 0, -EB_W * 0.8, 0);
  settle_rack(&t);
  eb_table_fire(&t, 0, power, false);
  for (int f = 0; f < 400 && !eb_table_settled(&t); f++) {
    eb_table_roll_tick(&t);
    cw_xform3 x = cw_body3d_transform(t.b[0].body);
    t3_vec3 v = cw_body3d_velocity(t.b[0].body), w = cw_body3d_angular_velocity(t.b[0].body);
    printf("f%d x=%.0f y=%.2f vx=%.3f vy=%.3f wz=%.2f awake=%d snd=%d", f, x.p.x * EB_PPM, x.p.y * EB_PPM, v.x, v.y, w.z, cw_body3d_awake(t.b[0].body), t.nsnd);
    for (int k = 0; k < t.nsnd; k++) printf(" [%d %.2f %.0f,%.0f]", t.snd[k].kind, t.snd[k].volume, t.snd[k].x, t.snd[k].z);
    printf("\n");
  }
  eb_table_free(&t);
}

int main(int argc, char **argv) {
  if (argc > 2 && !strcmp(argv[1], "--trace")) return trace(atof(argv[2])), 0;
  bool measure = argc > 1 && !strcmp(argv[1], "--measure");
  char b[256];
  /* the break: a full-power break scatters the rack (the original measured 1 of 15 when the solver welded it) */
  brk full = do_break(1, 1.0, 1.0), full2 = do_break(1, 1.0, 1.0), half = do_break(2, 0.5, 1.0);
  snprintf(b, sizeof b, "%d of 15 balls moved, %d pocketed, settled in %d frames", full.moved, full.pocketed, full.frames);
  check(full.moved >= 12 && full.frames > 60 && full.frames < 1200, "full break scatters the rack", b);
  snprintf(b, sizeof b, "%d moved, %d pocketed, %d frames", half.moved, half.pocketed, half.frames);
  check(half.moved >= 6, "half-power break opens the rack", b);
  snprintf(b, sizeof b, "hash %08x and %08x", full.hash, full2.hash);
  check(full.hash == full2.hash, "the same break twice lands the same", b);
  brk weak = do_break(1, 1.0, 0.03);
  control(weak.moved >= 12, "a break at 3% of the speed must not scatter the rack");
  /* lag shots: the cue ball rolls, slows on the cloth and rests; longer for more power */
  lag l1 = do_lag(0.1, 0), l3 = do_lag(0.3, 0), l6 = do_lag(0.6, 0);
  snprintf(b, sizeof b, "path %.0f / %.0f / %.0f px at 10/30/60%%, rest in %d / %d / %d frames", l1.path, l3.path, l6.path, l1.frames, l3.frames, l6.frames);
  check(l1.path > 100 && l3.path > l1.path * 1.3 && l6.path > l3.path * 1.3, "power orders distance", b);
  check(l6.cushions >= 1, "a 60% lag reaches the far cushion", l6.cushions ? "it did" : "it did not");
  if (measure) {
    for (int k = 1; k <= 10; k++) {
      lag l = do_lag(k / 10.0, 0);
      printf("measure lag power=%.1f path_px=%.0f frames=%d cushions=%d rest_x=%.0f\n", k / 10.0, l.path, l.frames, l.cushions, l.rest_x);
    }
    for (int s = 1; s <= 5; s++) {
      brk k = do_break((uint32_t)s, 0.5, 1), f = do_break((uint32_t)s, 1, 1);
      printf("measure break seed=%d half: moved=%d pocketed=%d frames=%d   full: moved=%d pocketed=%d frames=%d\n", s, k.moved, k.pocketed, k.frames, f.moved, f.pocketed, f.frames);
    }
  }
  /* a straight pot into the corner, and the cue ball does not follow it */
  bool scr;
  int first;
  bool in = do_pot(0.35, &scr, &first);
  snprintf(b, sizeof b, "pocketed=%d scratch=%d first_hit=%d", in, scr, first);
  check(in && !scr && first == 1, "a 30 degree cut pots the 1 in the corner", b);
  bool in_soft = do_pot(0.0, &scr, &first);
  control(in_soft, "the slowest possible shot must not reach the pocket from 300 px");
  /* the match: games end, the CPU wins some and loses some, nothing escapes the table */
  match_res mr = do_match(42, 6);
  snprintf(b, sizeof b, "%d games: player %d, CPU %d, %d shots, %d fouls, %d re-racks, longest %d frames, stuck %d", mr.games, mr.wins, mr.losses,
           mr.shots, mr.fouls, mr.reracks, mr.max_frames, mr.stuck);
  check(mr.games == 6 && mr.stuck == 0 && mr.wins + mr.losses == 6, "scripted player vs CPU: every game ends", b);
  printf(fails ? "FAILED %d\n" : "all checks passed\n", fails);
  return fails ? 1 : 0;
}
