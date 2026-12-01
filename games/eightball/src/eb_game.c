/* Eight Ball's match (eb_game.h): the original's love.update, phase for phase. */
#include "eb_game.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

/* aim 0.014 rad a tick, the cue 7 px a tick, a strike needs 12 px of pull, a drag counts from 20 px. Left turns the
 * aim toward -z: with z down the screen, right then sweeps the cue clockwise (measured in the original). */
const ck_shot_tuning EB_SHOT_TUNING = { .aim_step = 0.014, .pull_step = 7, .min_pull = 12, .drag_dead = 20, .aim_sign = -1 };

static uint32_t rnd(eb_game *g) {
  uint32_t x = g->rng;
  x ^= x << 13, x ^= x >> 17, x ^= x << 5;
  return g->rng = x;
}
static double rnd01(void *u) { return (double)(rnd((eb_game *)u) >> 8) / 16777216.0; }

static void say(eb_game *g, const char *msg, int mood) {
  snprintf(g->message, sizeof g->message, "%s", msg ? msg : "");
  g->mood = mood;
}

static void pocketed_of(const eb_game *g, bool out[16]) {
  for (int n = 0; n < 16; n++) out[n] = false;
  for (int i = 0; i < 16; i++) out[g->t.b[i].num] = g->t.b[i].pocketed;
}

static int snapshot(const eb_game *g, eb_bot_ball out[16]) {
  for (int i = 0; i < 16; i++) out[i] = (eb_bot_ball){ g->t.b[i].num, g->t.b[i].x, g->t.b[i].z, g->t.b[i].pocketed };
  return 16;
}

/* A fresh player shot: the cue starts HALF drawn back so a shot is one press away, and pointed at a sensible ball with
 * a small random error, never dead on. The line is a hint about direction, not a solved shot. */
static void start_player_aim(eb_game *g) {
  ck_shot_begin(&g->shot);
  bool pk[16];
  pocketed_of(g, pk);
  int tgt = eb_target_group(g->groups, pk, EB_PLAYER);
  const eb_ball *cue = &g->t.b[0];
  int best = -1;
  double best_d = 0;
  for (int i = 1; i < 16; i++) {
    const eb_ball *b = &g->t.b[i];
    if (b->pocketed) continue;
    int grp = eb_group_of(b->num);
    bool legal = (tgt == EB_NONE && b->num != 8) || (tgt == EB_EIGHT && b->num == 8) || (tgt != EB_NONE && tgt != EB_EIGHT && grp == tgt);
    if (!legal) continue;
    double dx = b->x - cue->x, dz = b->z - cue->z, d = dx * dx + dz * dz;
    if (best < 0 || d < best_d) best_d = d, best = i;
  }
  if (best >= 0) g->shot.angle = atan2(g->t.b[best].z - cue->z, g->t.b[best].x - cue->x) + (rnd01(g) * 2 - 1) * 0.06;
  g->shot.pull = g->shot.pull_max * 0.5; /* half power to start */
}

void eb_game_rack(eb_game *g) {
  eb_table_rack(&g->t);
  memset(g->groups, 0, sizeof g->groups);
  g->is_break = true, g->turn = EB_PLAYER, g->phase = EB_AIM, g->ball_in_hand = false, g->winner = -1;
  say(g, "YOUR BREAK", EB_MOOD_NONE);
  /* point at the rack: the cue ball sits on the right, the rack to its left */
  g->shot.angle = M_PI;
  g->shot.pull = 0;
  if (g->pad_used) start_player_aim(g);
  g->racks++;
}

void eb_game_init(eb_game *g, uint32_t seed) {
  memset(g, 0, sizeof *g);
  g->rng = seed ? seed * 2654435761u + 1 : 0x2545f491u;
  eb_table_init(&g->t, seed ^ 0x51ed2701u);
  ck_shot_reset(&g->shot, M_PI);
  g->shot.pull_max = EB_H;
  eb_game_rack(g);
}

void eb_game_free(eb_game *g) { eb_table_free(&g->t); }

static void fire(eb_game *g, double angle, double power) {
  eb_table_fire(&g->t, angle, power, g->is_break);
  g->phase = EB_ROLL;
  g->fired_now = true, g->fired_angle = angle, g->fired_power = power;
  g->shots++;
}

static void end_turn(eb_game *g, eb_verdict v) {
  g->last = v;
  if (v.rerack) {
    g->reracks++;
    eb_game_rack(g);
    say(g, v.reason, EB_MOOD_NONE);
    return;
  }
  if (v.win) {
    g->winner = g->turn, g->phase = EB_OVER;
    say(g, g->turn == EB_PLAYER ? "YOU WIN!" : "CPU WINS", g->turn == EB_PLAYER ? EB_MOOD_WIN : EB_MOOD_LOSS);
    if (g->turn == EB_PLAYER) g->wins++;
    else g->losses++;
    return;
  }
  if (v.lose) {
    g->winner = g->turn == EB_PLAYER ? EB_CPU : EB_PLAYER, g->phase = EB_OVER;
    say(g, g->turn == EB_PLAYER ? v.reason : "CPU FOULED - YOU WIN!", g->turn == EB_PLAYER ? EB_MOOD_LOSS : EB_MOOD_WIN);
    if (g->winner == EB_PLAYER) g->wins++;
    else g->losses++;
    return;
  }
  if (v.assigned != EB_NONE) {
    g->groups[g->turn] = v.assigned;
    g->groups[1 - g->turn] = v.assigned == EB_SOLIDS ? EB_STRIPES : EB_SOLIDS;
  }
  g->is_break = false;
  if (v.foul) {
    say(g, v.reason, EB_MOOD_LOSS);
    g->turn = 1 - g->turn, g->ball_in_hand = true, g->fouls++;
  } else if (v.cont) {
    say(g, "NICE SHOT", EB_MOOD_WIN);
    g->ball_in_hand = false;
  } else {
    say(g, "", EB_MOOD_NONE);
    g->turn = 1 - g->turn, g->ball_in_hand = false;
  }
  if (g->t.b[0].pocketed) g->ball_in_hand = true; /* the cue must come back if it fell */
  if (g->ball_in_hand && g->turn == EB_PLAYER) {
    g->phase = EB_PLACING;
    g->place_x = EB_W * 0.5, g->place_z = 0;
    say(g, "BALL IN HAND", g->mood);
  } else {
    g->phase = EB_AIM;
    g->cpu_think = 0;
    if (g->turn == EB_PLAYER) start_player_aim(g);
  }
}

void eb_game_tick(eb_game *g, const eb_input *in, double pull_max) {
  g->frame++;
  g->fired_now = false, g->settled_now = false;
  g->t.nsnd = 0;
  bool woke = false;
  if (in->pad_press && !g->pad_used) {
    /* the first press only wakes the pad UI; it must not also fire a shot the player never aimed */
    g->pad_used = true, woke = true;
    if (g->phase == EB_AIM && g->turn == EB_PLAYER) start_player_aim(g);
  }
  if (g->phase == EB_ROLL) {
    eb_table_roll_tick(&g->t);
    if (eb_table_settled(&g->t)) {
      /* park a scratched cue ball off the table until it is placed again (re-placing it here once showed two cue
       * balls: the real one and the crosshair being aimed) */
      if (g->t.b[0].pocketed) eb_table_park_cue(&g->t);
      bool pk[16];
      pocketed_of(g, pk);
      g->settled_now = true;
      end_turn(g, eb_judge(g->groups, pk, g->turn, &g->t.shot));
    }
    return;
  }
  eb_table_idle_tick(&g->t); /* keep the world ticking gently so bodies settle */
  if (g->phase == EB_OVER) {
    /* the tap that dismisses the result must not also start a shot on the new rack */
    if (in->shot.confirm || in->tap) {
      eb_game_rack(g);
      ck_shot_disarm(&g->shot);
    }
    return;
  }
  if (g->phase == EB_PLACING) {
    const double sp = 7;
    if (in->shot.held_left) g->place_x -= sp;
    if (in->shot.held_right) g->place_x += sp;
    if (in->shot.held_up) g->place_z -= sp;
    if (in->shot.held_down) g->place_z += sp;
    /* touch and mouse drag the ball around the cloth; it does NOT place on release (the release must stay free for
     * the PLACE button): confirm is a separate, deliberate act */
    if (in->shot.ptr_down && !in->ptr_on_place && in->shot.ptr_on_cloth) g->place_x = in->shot.ptr_x, g->place_z = in->shot.ptr_z;
    g->place_x = fmax(-EB_W + EB_BALL_R, fmin(EB_W - EB_BALL_R, g->place_x));
    g->place_z = fmax(-EB_H + EB_BALL_R, fmin(EB_H - EB_BALL_R, g->place_z));
    /* not inside another ball, not over a pocket: shown red and PLACE refuses */
    g->place_ok = eb_table_place_ok(&g->t, g->place_x, g->place_z);
    if (g->place_ok && ((in->shot.confirm && !woke) || in->tap_place)) {
      eb_table_place_cue(&g->t, g->place_x, g->place_z);
      g->ball_in_hand = false, g->phase = EB_AIM, g->places++;
      say(g, "", EB_MOOD_NONE);
      /* the finger that tapped PLACE is still down: it must lift before it can aim */
      ck_shot_disarm(&g->shot);
    }
    return;
  }
  if (g->turn == EB_CPU) {
    g->cpu_think++;
    eb_bot_ball snap[16];
    int n = snapshot(g, snap);
    bool pk[16];
    pocketed_of(g, pk);
    int tgt = eb_target_group(g->groups, pk, EB_CPU);
    if (g->ball_in_hand) {
      eb_pt spot = eb_bot_place(snap, n, tgt);
      eb_table_place_cue(&g->t, spot.x, spot.z);
      g->ball_in_hand = false;
    }
    if (g->cpu_think > 50) { /* a beat before it shoots, so the player sees the table */
      eb_pt cue = { g->t.b[0].x, g->t.b[0].z };
      snapshot(g, snap);
      eb_bot_shot s = eb_bot_choose(snap, n, cue, tgt, rnd01, g);
      if (!s.ok) s = eb_bot_safety(snap, n, cue, tgt, rnd01, g);
      g->cpu_shots++;
      if (s.ok) {
        g->shot.angle = s.angle;
        fire(g, s.angle, s.power);
      } else fire(g, rnd01(g) * M_PI * 2, 0.4);
    }
    return;
  }
  /* the player's shot: aim, pull back, strike */
  g->shot.pull_max = pull_max;
  ck_shot_input si = in->shot;
  si.woke = woke;
  ck_shot_tick(&g->shot, &EB_SHOT_TUNING, &si, g->t.b[0].x, g->t.b[0].z);
  if (g->shot.fired) {
    g->pad_shots = g->shot.pad_strikes, g->drag_shots = g->shot.drag_strikes;
    fire(g, g->shot.fire_angle, g->shot.fire_power);
  } else if (g->shot.need_pull) say(g, "PULL BACK FIRST", EB_MOOD_NONE);
}
