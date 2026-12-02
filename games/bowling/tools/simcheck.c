/* bowling_simcheck: the simulation without a window, for tests/bowling-sim.mjs. Prints one JSON line per check:
 *
 *   {"kind":"aim", ...}    a full-power straight ball aimed to arrive `target` px off the centre of the head pin:
 *                          how many pins fell (pin action: the ball itself can touch three or four)
 *   {"kind":"hook", ...}   a full-power ball aimed straight with a full curve each way: where it crossed the head
 *                          pin's line, the furthest it went, whether it stayed on the boards (slower curves are thrown
 *                          one at a time with the path mode below)
 *   {"kind":"cycle", ...}  the pinsetter after a ball: what stood still stands where it stood, the deadwood is gone,
 *                          and a fresh rack stands on its ten spots
 *   {"kind":"hash", ...}   the world's state hash after a fixed sequence (the same on every run and host)
 *
 * bowling_simcheck path <aim rad> <power 0..1> <spin -1..1>: one ball from a fresh rack, logged as the cart's trace
 * logs it (BP <n> <x> <y> <z> after each step, BE <down> <gutter> <x> <y> <z> at rest), for the hook checks */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/bowl.h"
#include "../src/shot.h"
#include "../src/sim.h"

#define DT (1.0f / 60.0f)

static bw_sim S;

static int roll(float aim, float power, float spin, float *x_at_pins, float *max_off, bool *gutter, int *steps) {
  bw_sim_place_ball(&S);
  bw_shot sh;
  memset(&sh, 0, sizeof sh);
  sh.aim = aim, sh.power_set = true, sh.power = power, sh.spin_set = true, sh.spin = spin;
  float vx, vz;
  if (!bw_shot_launch(&sh, &vx, &vz)) return -1;
  bw_sim_throw(&S, vx, vz, spin);
  *x_at_pins = 1e9f, *max_off = 0, *gutter = false;
  int n = 0;
  for (; n < 60 * 30; n++) {
    float bx, by, bz;
    bw_sim_ball_pos(&S, &bx, &by, &bz);
    if (*x_at_pins > 1e8f && bz >= BW_PIN_ROW_Z - BW_PIN_SPACING) *x_at_pins = bx;
    if (bz < BW_PIN_ROW_Z - BW_PIN_SPACING && fabsf(bx) > *max_off) *max_off = fabsf(bx);
    if (bw_sim_step(&S, DT)) break;
    if (S.in_gutter) *gutter = true;
  }
  *steps = n;
  return bw_sim_count_down(&S);
}

static void fresh_rack(void) { bw_sim_reset_rack(&S); }

static int path(float aim, float power, float spin) {
  bw_sim_place_ball(&S);
  bw_shot sh;
  memset(&sh, 0, sizeof sh);
  sh.aim = aim, sh.power_set = true, sh.power = power, sh.spin_set = true, sh.spin = spin;
  float vx, vz, x, y, z;
  if (!bw_shot_launch(&sh, &vx, &vz)) return 1;
  bw_sim_throw(&S, vx, vz, spin);
  for (int n = 1; n <= 60 * 30; n++) {
    bool ended = bw_sim_step(&S, DT);
    bw_sim_ball_pos(&S, &x, &y, &z);
    printf("BP %d %.2f %.2f %.2f\n", n, x, y, z);
    if (ended) break;
  }
  printf("BE %d %d %.2f %.2f %.2f\n", bw_sim_count_down(&S), S.in_gutter ? 1 : 0, x, y, z);
  return 0;
}

int main(int argc, char **argv) {
  bw_sim_build(&S);
  /* BOWLING_HOOK=force020: the hook check's control (the push-only hook the port first shipped with) */
  /* BOWLING_HOOK_ORIGINAL_LOW=1: the original's hook at every power (the direction check's control) */
  S.hook_control = getenv("BOWLING_HOOK") && !strcmp(getenv("BOWLING_HOOK"), "force020") ? BW_HOOK_PUSH_ONLY
                   : getenv("BOWLING_HOOK_ORIGINAL_LOW") ? BW_HOOK_ORIGINAL_LOW : BW_HOOK_PLAY;
  if (argc == 5 && !strcmp(argv[1], "path")) return path(strtof(argv[2], NULL), strtof(argv[3], NULL), strtof(argv[4], NULL));
  const float travel = BW_PIN_ROW_Z - BW_FOUL_Z;
  static const struct { float target; const char *label; } AIMS[] = {
    { 0, "dead centre" }, { 24, "slight right" }, { 48, "right pocket" }, { 90, "wide right" }, { 130, "edge right" },
    { -48, "left pocket" }, { -90, "wide left" }, { -130, "edge left" },
  };
  for (int i = 0; i < (int)(sizeof AIMS / sizeof AIMS[0]); i++) {
    fresh_rack();
    float aim = atanf(AIMS[i].target / travel), xp, mo;
    bool gut;
    int steps;
    int down = roll(aim, 1.0f, 0, &xp, &mo, &gut, &steps);
    printf("{\"kind\":\"aim\",\"label\":\"%s\",\"target\":%.0f,\"x_at_pins\":%.1f,\"down\":%d,\"gutter\":%s,\"steps\":%d}\n",
           AIMS[i].label, AIMS[i].target, xp, down, gut ? "true" : "false", steps);
  }
  for (int k = -1; k <= 1; k++) {
    fresh_rack();
    float xp, mo;
    bool gut;
    int steps;
    int down = roll(0, 1.0f, (float)k, &xp, &mo, &gut, &steps);
    printf("{\"kind\":\"hook\",\"spin\":%d,\"x_at_pins\":%.1f,\"max_off\":%.1f,\"gutter\":%s,\"down\":%d,\"steps\":%d}\n", k, xp, mo,
           gut ? "true" : "false", down, steps);
  }
  /* the pinsetter: a ball that leaves pins standing, then the deadwood cycle */
  {
    fresh_rack();
    float xp, mo;
    bool gut;
    int steps;
    int down = roll(atanf(110 / travel), 1.0f, 0, &xp, &mo, &gut, &steps);
    float before[10][2];
    bool stood[10];
    for (int i = 0; i < 10; i++) {
      cw_xform3 x = bw_sim_pin_xform(&S, i);
      before[i][0] = x.p.x * BW_PPM, before[i][1] = x.p.z * BW_PPM;
      stood[i] = !S.pins[i].down;
    }
    bw_sim_place_ball(&S);
    bw_sim_begin_cycle(&S, BW_RACK_CLEAR_DEADWOOD);
    float max_lift = 0;
    for (int n = 0; n < (int)(BW_CYCLE_S * 60) + 30; n++) {
      bw_sim_step(&S, DT);
      for (int i = 0; i < 10; i++)
        if (stood[i]) {
          float y = bw_sim_pin_xform(&S, i).p.y * BW_PPM - BW_PIN_H * 0.5f;
          if (y > max_lift) max_lift = y;
        }
    }
    int still = 0, moved = 0, gone = 0, left = 0;
    float worst = 0;
    for (int i = 0; i < 10; i++) {
      cw_xform3 x = bw_sim_pin_xform(&S, i);
      if (stood[i]) {
        float d = hypotf(x.p.x * BW_PPM - before[i][0], x.p.z * BW_PPM - before[i][1]);
        if (d > worst) worst = d;
        float up = 1 - 2 * (x.q.x * x.q.x + x.q.z * x.q.z);
        if (d < 4 && up > 0.99f && fabsf(x.p.y * BW_PPM - BW_PIN_H * 0.5f) < 3) still++;
        else moved++;
      } else if (S.pins[i].parked) gone++;
      else left++;
    }
    printf("{\"kind\":\"cycle\",\"rack\":\"deadwood\",\"down\":%d,\"stood\":%d,\"still\":%d,\"moved\":%d,\"gone\":%d,\"left\":%d,"
           "\"worst_px\":%.2f,\"max_lift\":%.0f,\"standing_after\":%d}\n",
           down, 10 - down, still, moved, gone, left, worst, max_lift, bw_sim_standing(&S));
    /* then a fresh rack after the next ball */
    roll(0, 0.8f, 0, &xp, &mo, &gut, &steps);
    bw_sim_place_ball(&S);
    bw_sim_begin_cycle(&S, BW_RACK_NEW);
    for (int n = 0; n < (int)(BW_CYCLE_S * 60) + 60; n++) bw_sim_step(&S, DT);
    int spotted = 0;
    for (int i = 0; i < 10; i++) {
      cw_xform3 x = bw_sim_pin_xform(&S, i);
      float up = 1 - 2 * (x.q.x * x.q.x + x.q.z * x.q.z);
      if (fabsf(x.p.x * BW_PPM - S.pins[i].x) < 1 && fabsf(x.p.z * BW_PPM - S.pins[i].z) < 1 && up > 0.999f &&
          fabsf(x.p.y * BW_PPM - BW_PIN_H * 0.5f) < 3 && !S.pins[i].parked && !S.pins[i].down)
        spotted++;
    }
    printf("{\"kind\":\"cycle\",\"rack\":\"new\",\"spotted\":%d,\"standing_after\":%d}\n", spotted, bw_sim_standing(&S));
  }
  cw_phys_stats st = cw_world3d_stats(S.world);
  printf("{\"kind\":\"hash\",\"hash\":%u,\"steps\":%d}\n", st.hash, st.steps);
  bw_sim_destroy(&S);
  return 0;
}
