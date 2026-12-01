/* Combo's match (cb_game.h): the original's love.update and field.lua, step for step. */
#include "cb_game.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

/* the shot is Eight Ball's, unchanged: 0.014 rad and 7 px a tick, 12 px to strike, 20 px of dead zone. The launcher
 * is on the right and shots travel left, so the cue's rest angle is mirrored from Eight Ball's. */
const ck_shot_tuning CB_SHOT_TUNING = { .aim_step = 0.014, .pull_step = 7, .min_pull = 12, .drag_dead = 20, .aim_sign = -1 };

static float m(double px) { return (float)(px / CB_PPM); }
static double px(float metres) { return (double)metres * CB_PPM; }

static uint32_t rnd(cb_game *g) {
  uint32_t x = g->rng;
  x ^= x << 13, x ^= x >> 17, x ^= x << 5;
  return g->rng = x;
}
static double rnd01(cb_game *g) { return (double)(rnd(g) >> 8) / 16777216.0; }

static void event(cb_game *g, cb_event e) {
  if (g->nev < 48) g->ev[g->nev++] = e;
}
static void say(cb_game *g, const char *s, int mood) {
  snprintf(g->message, sizeof g->message, "%s", s);
  g->mood = mood;
}

static int add_ball(cb_game *g, int tier, double x, double z, bool cue) {
  if (g->n >= CB_MAX_BALLS) return -1;
  cb_ball *b = &g->b[g->n];
  memset(b, 0, sizeof *b);
  cw_body2d_def bd = cw_body2d_default_def();
  bd.position = (cw_pos2){ m(x), m(z) };
  bd.linear_damping = CB_DAMPING;
  bd.bullet = cue;
  b->body = cw_body2d_create(g->world, &bd);
  cw_shape2d_def sd = cw_shape2d_default_def();
  sd.density = 1.0f;
  sd.material = cw_phys_material_default();
  sd.material.friction = CB_FRICTION, sd.material.restitution = CB_RESTITUTION;
  cw_shape2d_circle(b->body, &sd, (cw_vec2){ 0, 0 }, m(CB_BALL_R));
  b->tier = tier, b->x = x, b->z = z, b->combo = 1, b->id = ++g->next_id, b->launcher = cue;
  return g->n++;
}

/* a fresh marble on the launcher, hard against the right wall: low tiers only (a tier 4 would skip the work) */
static void load_launcher(cb_game *g) {
  int tier = rnd01(g) < 0.78 ? 1 : 2;
  g->cue = add_ball(g, tier, CB_W - CB_BALL_R * 1.6, 0, true);
  event(g, (cb_event){ .kind = CB_EV_LOAD, .x = CB_W - CB_BALL_R * 1.6, .tier = tier, .id = g->b[g->cue].id });
}

void cb_game_new(cb_game *g) {
  for (int i = 0; i < g->n; i++)
    if (cw_body2d_valid(g->b[i].body)) cw_body2d_destroy(g->b[i].body);
  g->n = 0, g->cue = -1;
  /* a few balls already on the field, so the first shot has something to work with */
  for (int i = 0; i < 4; i++) {
    double x = (rnd01(g) * 1.1 - 0.35) * CB_W, z = (rnd01(g) * 1.5 - 0.75) * CB_H;
    add_ball(g, rnd01(g) < 0.7 ? 1 : 2, x, z, false);
  }
  load_launcher(g);
  g->phase = CB_AIM;
  say(g, "", CB_MOOD_NONE);
  g->score = 0, g->life = 100, g->life_shown = 100, g->won = false;
  g->shot.angle = M_PI; /* straight across the field from the right-hand launcher */
  g->shot.pull = 0;
  g->games++;
}

void cb_game_init(cb_game *g, uint32_t seed) {
  memset(g, 0, sizeof *g);
  g->rng = seed ? seed * 2654435761u + 1 : 0x2545f491u;
  cw_world2d_def wd = cw_world2d_default_def();
  wd.gravity = (cw_vec2){ 0, 0 };
  wd.substeps = 8; /* the original's roll; its idle steps took 4 (nothing moves then) */
  g->world = cw_world2d_create(&wd);
  ck_shot_reset(&g->shot, M_PI);
  g->shot.pull_max = 400;
  g->cue = -1;
  cb_game_new(g);
}

void cb_game_free(cb_game *g) {
  if (cw_world2d_valid(g->world)) cw_world2d_destroy(g->world);
  memset(g, 0, sizeof *g);
}

int cb_game_tiers(const cb_game *g, int *out) {
  int n = 0;
  for (int i = 0; i < g->n; i++)
    if (!g->b[i].dead) out[n++] = g->b[i].tier;
  return n;
}

/* THE BOUNDARY, after every step for every ball: past an edge, flip that component of the velocity and clamp the
 * position back (the clamp is what makes escape impossible). True if the ball hit a wall. */
static bool clamp_to_field(cb_ball *b) {
  cw_pos2 p = cw_body2d_position(b->body);
  cw_vec2 v = cw_body2d_velocity(b->body);
  double x = px((float)p.x), y = px((float)p.y), vx = v.x, vy = v.y;
  double lx = CB_W - CB_BALL_R, ly = CB_H - CB_BALL_R;
  bool hit = false;
  if (x > lx) x = lx, vx = -fabs(vx), hit = true;
  else if (x < -lx) x = -lx, vx = fabs(vx), hit = true;
  if (y > ly) y = ly, vy = -fabs(vy), hit = true;
  else if (y < -ly) y = -ly, vy = fabs(vy), hit = true;
  if (hit) {
    cw_body2d_set_transform(b->body, (cw_xform2){ { m(x), m(y) }, cw_body2d_transform(b->body).q });
    cw_body2d_set_velocity(b->body, (cw_vec2){ (float)vx, (float)vy });
  }
  return hit;
}

static int ball_of_body(cb_game *g, cw_body2d body) {
  for (int i = 0; i < g->n; i++)
    if (g->b[i].body.id == body.id && !g->b[i].dead) return i;
  return -1;
}

/* THE RULE: two balls of the same tier that touch become one ball of the next tier up. Contact BEGIN events are the
 * trigger, as the original's (the solver already knows who touched whom this step). */
static void observe(cb_game *g) {
  int n;
  const cw_phys_event2d *ev = cw_world2d_events(g->world, &n);
  for (int i = 0; i < n; i++) {
    if (ev[i].type != CW_PHYS_CONTACT_BEGIN) continue;
    int a = ball_of_body(g, ev[i].body_a), b = ball_of_body(g, ev[i].body_b);
    if (a < 0 || b < 0 || a == b) continue;
    cb_ball *b1 = &g->b[a], *b2 = &g->b[b];
    if (b1->tier != b2->tier) {
      event(g, (cb_event){ .kind = CB_EV_CLICK, .x = (b1->x + b2->x) * 0.5, .z = (b1->z + b2->z) * 0.5, .tier = b1->tier });
      continue;
    }
    int tier = b1->tier, combo = b1->combo > b2->combo ? b1->combo : b2->combo;
    if (tier >= CB_TIERS) {
      /* the top tier detonates: the board clears and the game is won */
      event(g, (cb_event){ .kind = CB_EV_CLEAR, .x = (b1->x + b2->x) * 0.5, .z = (b1->z + b2->z) * 0.5, .tier = tier, .combo = combo,
                           .gained = cb_merge_score(tier, combo) * 5 });
      for (int k = 0; k < g->n; k++) g->b[k].dead = true;
      g->score += cb_merge_score(tier, combo) * 5;
      g->won = true, g->phase = CB_OVER, g->clears++;
      say(g, "BOARD CLEAR", CB_MOOD_WIN);
      g->cue = -1;
      return;
    }
    /* b2 dies, b1 is promoted IN PLACE so the merged marble keeps its momentum: two beads fusing */
    b2->dead = true;
    b1->tier = tier + 1;
    b1->combo = combo * 2 > 8 ? 8 : combo * 2;
    b1->combo_t = 60;
    int gained = cb_merge_score(tier + 1, combo);
    g->score += gained;
    g->merges++;
    if (tier + 1 > g->max_tier) g->max_tier = tier + 1;
    event(g, (cb_event){ .kind = CB_EV_MERGE, .x = b1->x, .z = b1->z, .tier = tier + 1, .combo = combo, .gained = gained, .id = b1->id, .gone = b2->id });
  }
}

static bool any_moving(const cb_game *g) {
  for (int i = 0; i < g->n; i++) {
    if (g->b[i].dead) continue;
    cw_vec2 v = cw_body2d_velocity(g->b[i].body);
    double vx = px(v.x), vy = px(v.y);
    if (vx * vx + vy * vy > 4) return true;
  }
  return false;
}

static void read_positions(cb_game *g) {
  for (int i = 0; i < g->n; i++) {
    if (g->b[i].dead) continue;
    cw_pos2 p = cw_body2d_position(g->b[i].body);
    g->b[i].x = px((float)p.x), g->b[i].z = px((float)p.y);
  }
}

static void fire(cb_game *g, double angle, double power) {
  if (g->cue < 0) return;
  cb_ball *c = &g->b[g->cue];
  double v = CB_SHOT_V_MIN + (CB_SHOT_V_MAX - CB_SHOT_V_MIN) * power;
  double imp = (double)cw_body2d_mass(c->body) * v;
  cw_body2d_apply_impulse(c->body, (cw_vec2){ (float)(cos(angle) * imp), (float)(sin(angle) * imp) }, NULL);
  event(g, (cb_event){ .kind = CB_EV_STRIKE, .x = c->x, .z = c->z, .tier = c->tier, .speed = (float)power, .id = c->id });
  c->launcher = false;
  g->cue = -1; /* a field ball now; a new one loads when the table settles */
  g->phase = CB_ROLL;
  g->roll_frames = 0;
  g->shots++;
}

void cb_game_tick(cb_game *g, const cb_input *in, double pull_max) {
  g->frame++;
  g->nev = 0;
  bool woke = false;
  if (in->pad_press && !g->pad_used) g->pad_used = true, woke = true;
  /* the dead go; the array closes up (the launcher's index follows) */
  int w = 0, cue_id = g->cue >= 0 ? (int)g->b[g->cue].id : -1;
  for (int i = 0; i < g->n; i++) {
    if (g->b[i].dead) {
      cw_body2d_destroy(g->b[i].body);
      continue;
    }
    g->b[w++] = g->b[i];
  }
  g->n = w;
  g->cue = -1;
  for (int i = 0; i < g->n; i++)
    if ((int)g->b[i].id == cue_id) g->cue = i;
  /* a multiplier lasts a second */
  for (int i = 0; i < g->n; i++)
    if (g->b[i].combo_t > 0 && --g->b[i].combo_t <= 0) g->b[i].combo = 1;
  int tiers[CB_MAX_BALLS];
  if (g->phase == CB_ROLL) {
    cw_world2d_step(g->world, 1.0f / 60.0f);
    for (int i = 0; i < g->n; i++) {
      cb_ball *b = &g->b[i];
      if (b->dead || !clamp_to_field(b)) continue;
      /* a bank raises the ball's own multiplier: with no pockets, the walls are the whole toolkit */
      if (b->combo < 8) b->combo *= 2, b->combo_t = 60;
      g->banks++;
      cw_vec2 v = cw_body2d_velocity(b->body);
      event(g, (cb_event){ .kind = CB_EV_BANK, .x = b->x, .z = b->z, .tier = b->tier, .combo = b->combo, .speed = (float)hypot(v.x, v.y), .id = b->id });
    }
    observe(g);
    g->roll_frames++;
    read_positions(g);
    if ((g->roll_frames > 30 && !any_moving(g)) || g->roll_frames > 900) {
      int n = cb_game_tiers(g, tiers);
      g->life = cb_life(tiers, n, CB_MAX_ALLOWED);
      if (g->life <= 0 && !g->won) {
        g->phase = CB_OVER, g->fulls++;
        say(g, "TABLE FULL", CB_MOOD_LOSS);
        event(g, (cb_event){ .kind = CB_EV_FULL });
      } else if (g->phase != CB_OVER) {
        load_launcher(g);
        g->phase = CB_AIM;
        say(g, "", CB_MOOD_NONE);
        ck_shot_begin(&g->shot);
      }
    }
    return;
  }
  cw_world2d_step(g->world, 1.0f / 60.0f);
  for (int i = 0; i < g->n; i++)
    if (!g->b[i].dead) clamp_to_field(&g->b[i]);
  read_positions(g);
  int n = cb_game_tiers(g, tiers);
  g->life = cb_life(tiers, n, CB_MAX_ALLOWED);
  g->life_shown += (g->life - g->life_shown) * 0.12;
  if (g->phase == CB_OVER) {
    if (in->shot.confirm || in->tap) {
      if (g->score > g->best) g->best = g->score;
      cb_game_new(g);
      ck_shot_disarm(&g->shot);
    }
    return;
  }
  if (g->phase == CB_AIM && g->cue >= 0) {
    g->shot.pull_max = pull_max;
    ck_shot_input si = in->shot;
    si.woke = woke;
    ck_shot_tick(&g->shot, &CB_SHOT_TUNING, &si, g->b[g->cue].x, g->b[g->cue].z);
    if (g->shot.fired) {
      g->pad_shots = g->shot.pad_strikes, g->drag_shots = g->shot.drag_strikes;
      fire(g, g->shot.fire_angle, g->shot.fire_power);
    } else if (g->shot.need_pull) say(g, "PULL BACK FIRST", CB_MOOD_NONE);
  }
}

cw_vec2 cb_game_pose(const cb_game *g, int i, float alpha) { return cw_body2d_interpolated(g->b[i].body, alpha).p; }

uint32_t cb_game_hash(const cb_game *g) {
  uint32_t h = 2166136261u;
  for (int i = 0; i < g->n; i++) {
    const cb_ball *b = &g->b[i];
    int32_t v[4] = { b->tier, b->dead, (int32_t)lround(b->x * 100), (int32_t)lround(b->z * 100) };
    const uint8_t *p = (const uint8_t *)v;
    for (size_t k = 0; k < sizeof v; k++) h = (h ^ p[k]) * 16777619u;
  }
  int64_t s = g->score;
  const uint8_t *p = (const uint8_t *)&s;
  for (size_t k = 0; k < sizeof s; k++) h = (h ^ p[k]) * 16777619u;
  return h;
}

void cb_game_clear(cb_game *g) {
  for (int i = 0; i < g->n; i++)
    if (cw_body2d_valid(g->b[i].body)) cw_body2d_destroy(g->b[i].body);
  g->n = 0, g->cue = -1;
}

int cb_game_add(cb_game *g, int tier, double x, double z, bool cue) {
  int i = add_ball(g, tier, x, z, cue);
  if (cue) g->cue = i;
  return i;
}
