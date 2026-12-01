/* Eight Ball's table as physics (eb_table.h): the original's Box3D setup, constant for constant. */
#include "eb_table.h"

#include <math.h>
#include <string.h>

#include "box3d/box3d.h"

/* Measured billiard constants (Dr Dave / Mathavan et al), as the original carries them:
 *   ball-ball restitution 0.92-0.98; ball-cloth rolling resistance 0.005-0.015;
 *   ball-cushion restitution about 0.82, sliding friction about 0.14.
 * The ball's friction is the BALL-CLOTH sliding coefficient (0.15-0.4, typically 0.2): it converts a struck ball's
 * sliding into rolling. */
#define CLOTH_FRICTION 0.22f
#define CUSHION_FRICTION 0.14f
#define CUSHION_RESTITUTION 0.82f
#define BALL_FRICTION 0.22f
#define BALL_RESTITUTION 0.94f
#define BALL_ROLLING 0.010f
#define BALL_DENSITY 1268.0f

static float m(double px) { return (float)(px / EB_PPM); }
static double px(float metres) { return (double)metres * EB_PPM; }

static uint32_t rnd(eb_table *t) {
  uint32_t x = t->rng;
  x ^= x << 13, x ^= x >> 17, x ^= x << 5;
  return t->rng = x;
}
static double rnd01(eb_table *t) { return (double)(rnd(t) >> 8) / 16777216.0; }
static int rnd_int(eb_table *t, int n) { return 1 + (int)(rnd(t) % (uint32_t)n); } /* 1..n, as love.math.random(n) */

void eb_table_init(eb_table *t, uint32_t seed) {
  memset(t, 0, sizeof *t);
  t->rng = seed ? seed : 0x9e3779b9u;
  cw_world3d_def wd = cw_world3d_default_def();
  wd.gravity = (t3_vec3){ 0, -9.81f, 0 };
  /* the original stepped the roll at 8 substeps (the idle steps took 4: nothing moves then) */
  wd.substeps = 8;
  wd.hit_speed = 0.6f; /* below this an impact raises no hit, so a jostling rack does not machine-gun the click */
  t->world = cw_world3d_create(&wd);
  /* the cloth: a thin static box, balls roll on its top face (10 px up) */
  cw_body3d_def fd = cw_body3d_default_def();
  fd.type = CW_BODY_STATIC;
  t->floor = cw_body3d_create(t->world, &fd);
  cw_shape3d_def sd = cw_shape3d_default_def();
  sd.material = cw_phys_material_default();
  sd.material.friction = CLOTH_FRICTION, sd.material.restitution = 0, sd.material.rolling_resistance = 0;
  cw_shape3d_box(t->floor, &sd, (t3_vec3){ m(EB_W + EB_RAIL * 2), m(10), m(EB_H + EB_RAIL * 2) }, cw_xform3_identity());
  /* the cushions, split at the side pockets so a ball can fall in; the gap only as wide as the pocket */
  double seg = (EB_W - EB_POCKET_R) / 2, off = EB_POCKET_R + seg;
  const double C[6][4] = { { -off, -EB_H - EB_RAIL, seg, EB_RAIL }, { off, -EB_H - EB_RAIL, seg, EB_RAIL }, { -off, EB_H + EB_RAIL, seg, EB_RAIL },
                           { off, EB_H + EB_RAIL, seg, EB_RAIL },   { -EB_W - EB_RAIL, 0, EB_RAIL, EB_H - EB_POCKET_R },
                           { EB_W + EB_RAIL, 0, EB_RAIL, EB_H - EB_POCKET_R } };
  for (int i = 0; i < 6; i++) {
    cw_body3d_def cd = cw_body3d_default_def();
    cd.type = CW_BODY_STATIC;
    cd.position = (t3_vec3){ m(C[i][0]), m(22), m(C[i][1]) };
    cw_body3d b = cw_body3d_create(t->world, &cd);
    cw_shape3d_def s = cw_shape3d_default_def();
    s.material = cw_phys_material_default();
    s.material.friction = CUSHION_FRICTION, s.material.restitution = CUSHION_RESTITUTION, s.material.rolling_resistance = 0;
    s.hit_events = true;
    t->cushion[i] = cw_shape3d_box(b, &s, (t3_vec3){ m(C[i][2]), m(22), m(C[i][3]) }, cw_xform3_identity());
  }
}

void eb_table_free(eb_table *t) {
  if (cw_world3d_valid(t->world)) cw_world3d_destroy(t->world);
  memset(t, 0, sizeof *t);
}

static t3_quat axis_angle(double ax, double ay, double az, double angle) {
  double s = sin(angle * 0.5);
  return (t3_quat){ (float)(ax * s), (float)(ay * s), (float)(az * s), (float)cos(angle * 0.5) };
}

static void add_ball(eb_table *t, int i, int num, double x, double z) {
  eb_ball *b = &t->b[i];
  b->num = num, b->pocketed = false, b->x = x, b->z = z, b->sunk_pocket = -1;
  cw_body3d_def bd = cw_body3d_default_def();
  bd.position = (t3_vec3){ m(x), m(EB_BALL_R + 10), m(z) };
  /* damping split the right way: linear bleeds travel; angular is light so the cloth's friction can spin the ball
   * up and it ROLLS (the original's comment: at 0.9 the balls never rolled) */
  bd.linear_damping = 0.28f, bd.angular_damping = 0.06f;
  /* continuous collision on the cue ball only: on all sixteen the solver treated the touching rack as one welded
   * mass and a full break moved one ball */
  bd.bullet = num == 0;
  if (num != 0) {
    /* a random resting face: a fresh body shows its number straight up like a display case */
    double ax = rnd01(t) * 2 - 1, ay = rnd01(t) * 2 - 1, az = rnd01(t) * 2 - 1, al = sqrt(ax * ax + ay * ay + az * az);
    if (al < 0.01) ax = 0, ay = 1, az = 0, al = 1;
    bd.rotation = axis_angle(ax / al, ay / al, az / al, rnd01(t) * M_PI * 2);
  }
  b->body = cw_body3d_create(t->world, &bd);
  cw_shape3d_def sd = cw_shape3d_default_def();
  sd.material = cw_phys_material_default();
  sd.material.friction = BALL_FRICTION, sd.material.restitution = BALL_RESTITUTION, sd.material.rolling_resistance = BALL_ROLLING;
  sd.density = BALL_DENSITY;
  sd.hit_events = true;
  b->shape = cw_shape3d_sphere(b->body, &sd, (t3_vec3){ 0, 0, 0 }, m(EB_BALL_R));
  b3Body_SetSleepThreshold(cw_body3d_raw(b->body), 0.02f); /* about 2 cm/s */
}

void eb_table_rack(eb_table *t) {
  for (int i = 0; i < 16; i++)
    if (cw_body3d_valid(t->b[i].body)) cw_body3d_destroy(t->b[i].body);
  memset(t->b, 0, sizeof t->b);
  /* the rack's order: the 8 in the middle of the third row, a solid and a stripe in the back corners, the rest
   * shuffled (the original's rackOrder) */
  int solids[7], stripes[7], ns = 7, nt = 7;
  for (int i = 0; i < 7; i++) solids[i] = i + 1, stripes[i] = i + 9;
  for (int i = 6; i >= 1; i--) {
    int j = rnd_int(t, i + 1) - 1, x = solids[i];
    solids[i] = solids[j], solids[j] = x;
  }
  for (int i = 6; i >= 1; i--) {
    int j = rnd_int(t, i + 1) - 1, x = stripes[i];
    stripes[i] = stripes[j], stripes[j] = x;
  }
  int slot[15] = { 0 };
  slot[4] = 8;
  slot[10] = solids[--ns];
  slot[14] = stripes[--nt];
  int rest[13], nr = 0;
  for (int i = 0; i < ns; i++) rest[nr++] = solids[i];
  for (int i = 0; i < nt; i++) rest[nr++] = stripes[i];
  for (int i = nr - 1; i >= 1; i--) {
    int j = rnd_int(t, i + 1) - 1, x = rest[i];
    rest[i] = rest[j], rest[j] = x;
  }
  for (int i = 0, k = 0; i < 15; i++)
    if (!slot[i]) slot[i] = rest[k++];
  /* the cue ball on the head spot (a quarter of the way along, on the right); the apex on the foot spot, the rack
   * growing away from the cue ball */
  add_ball(t, 0, 0, EB_W * 0.5, 0);
  const double dx = EB_BALL_R * 1.74, dz = EB_BALL_R * 2.02; /* touching spheres */
  for (int row = 0, i = 0; row < 5; row++)
    for (int k = 0; k <= row; k++, i++) add_ball(t, i + 1, slot[i], -EB_W * 0.5 - row * dx, (k - row / 2.0) * dz);
  memset(&t->shot, 0, sizeof t->shot);
  t->shot.first_hit = -1;
  t->roll_frames = 0;
}

void eb_table_fire(eb_table *t, double angle, double power, bool is_break) {
  eb_ball *c = &t->b[0];
  double v = EB_SHOT_V_MIN + (EB_SHOT_V_MAX - EB_SHOT_V_MIN) * power;
  double imp = (double)cw_body3d_mass(c->body) * v; /* impulse = mass x the speed wanted */
  cw_body3d_set_awake(c->body, true);
  cw_xform3 x = cw_body3d_transform(c->body);
  /* slightly above centre, as a real cue: forward roll at once instead of a sliding ball */
  t3_vec3 at = { x.p.x, x.p.y + m(EB_BALL_R * 0.45), x.p.z };
  cw_body3d_apply_impulse(c->body, (t3_vec3){ (float)(cos(angle) * imp), 0, (float)(sin(angle) * imp) }, &at);
  memset(&t->shot, 0, sizeof t->shot);
  t->shot.first_hit = -1, t->shot.is_break = is_break;
  t->roll_frames = 0;
  t->nsnd = 0;
  if (t->nsnd < 32) t->snd[t->nsnd++] = (eb_sound){ EB_SND_STRIKE, (float)(0.3 + 0.7 * power), (float)c->x, (float)c->z };
}

static int ball_of_shape(const eb_table *t, cw_shape3d s) {
  for (int i = 0; i < 16; i++)
    if (t->b[i].shape.id == s.id) return i;
  return -1;
}
static bool is_cushion(const eb_table *t, cw_shape3d s) {
  for (int i = 0; i < 6; i++)
    if (t->cushion[i].id == s.id) return true;
  return false;
}
static void sound(eb_table *t, int kind, double vol, double x, double z) {
  if (t->nsnd < 32) t->snd[t->nsnd++] = (eb_sound){ kind, (float)vol, (float)x, (float)z };
}

static void sink(eb_table *t, eb_ball *b) {
  b->pocketed = true;
  cw_body3d_set_velocity(b->body, (t3_vec3){ 0, 0, 0 });
  cw_body3d_set_angular_velocity(b->body, (t3_vec3){ 0, 0, 0 });
  cw_body3d_set_transform(b->body, (cw_xform3){ { 0, m(-9000), 0 }, { 0, 0, 0, 1 } });
}

/* the shot's story out of the physics: what was hit first, what fell, whether anything reached a cushion. The rules
 * judge it; this only reports. */
static void observe(eb_table *t) {
  int n;
  const cw_phys_event3d *ev = cw_world3d_events(t->world, &n);
  eb_shot *s = &t->shot;
  for (int i = 0; i < n; i++) {
    if (ev[i].type != CW_PHYS_HIT) continue;
    double speed = px(ev[i].speed);
    bool cush = is_cushion(t, ev[i].shape_a) || is_cushion(t, ev[i].shape_b);
    int a = ball_of_shape(t, ev[i].shape_a), b = ball_of_shape(t, ev[i].shape_b);
    bool cue = a == 0 || b == 0;
    double hx = px(ev[i].point.x), hz = px(ev[i].point.z);
    if (cush) {
      if (s->first_hit >= 0) s->rail_after = true;
      if (speed > 120) sound(t, EB_SND_CUSHION, 0.35 * fmin(1.0, speed / 600), hx, hz);
    } else if (cue && s->first_hit < 0) {
      int other = a == 0 ? b : a;
      if (other > 0) s->first_hit = t->b[other].num;
      sound(t, EB_SND_CLICK, 0.35 + fmin(1.0, speed / 900) * 0.5, hx, hz);
    } else if (speed > 150) sound(t, EB_SND_CLICK, 0.3 * fmin(1.5, speed / 600 + 0.4), hx, hz);
  }
  for (int i = 0; i < 16; i++) {
    eb_ball *b = &t->b[i];
    if (b->pocketed) continue;
    cw_xform3 x = cw_body3d_transform(b->body);
    b->x = px(x.p.x), b->z = px(x.p.z);
    /* pocketed the moment the ball reaches a pocket mouth, not once it has fallen: waiting let a ball roll through
     * the side pocket's gap and onto the floor */
    if (px(x.p.y) < -60 || eb_over_pocket(b->x, b->z)) {
      for (int k = 0; k < 6; k++) {
        double dx = b->x - EB_POCKETS[k].x, dz = b->z - EB_POCKETS[k].z;
        if (dx * dx + dz * dz < EB_POCKET_R * EB_POCKET_R) b->sunk_pocket = k;
      }
      sink(t, b);
      if (b->num == 0) s->cue_scratched = true;
      else if (s->npocketed < 16) s->pocketed[s->npocketed++] = b->num;
      sound(t, EB_SND_POCKET, 0.55, b->x, b->z);
    } else if (fabs(b->x) > EB_W + 200 || fabs(b->z) > EB_H + 200) {
      b->pocketed = true;
      if (s->noff < 16) s->off_table[s->noff++] = b->num;
      cw_body3d_set_transform(b->body, (cw_xform3){ { 0, m(-9000), 0 }, { 0, 0, 0, 1 } });
    }
  }
}

void eb_table_roll_tick(eb_table *t) {
  /* two half steps a frame at 8 substeps: coarser and a fast ball can pass between two racked balls without a
   * contact, which is exactly how a break ends up moving one ball */
  t->nsnd = 0; /* this frame's sounds only (the strike, if any, was read the frame it was struck) */
  cw_world3d_tick_begin(t->world);
  cw_world3d_step(t->world, 1.0f / 120.0f);
  observe(t);
  cw_world3d_step(t->world, 1.0f / 120.0f);
  observe(t);
  t->roll_frames++;
}

void eb_table_idle_tick(eb_table *t) {
  cw_world3d_tick_begin(t->world);
  cw_world3d_step(t->world, 1.0f / 60.0f);
  for (int i = 0; i < 16; i++)
    if (!t->b[i].pocketed) {
      cw_xform3 x = cw_body3d_transform(t->b[i].body);
      t->b[i].x = px(x.p.x), t->b[i].z = px(x.p.z);
    }
}

bool eb_table_moving(const eb_table *t) {
  for (int i = 0; i < 16; i++)
    if (!t->b[i].pocketed && cw_body3d_awake(t->b[i].body)) return true;
  return false;
}

bool eb_table_settled(const eb_table *t) { return (t->roll_frames > 30 && !eb_table_moving(t)) || t->roll_frames > 1200; }

void eb_table_park_cue(eb_table *t) {
  eb_ball *c = &t->b[0];
  c->pocketed = true;
  cw_body3d_set_transform(c->body, (cw_xform3){ { 0, m(-4000), 0 }, { 0, 0, 0, 1 } });
  cw_body3d_set_velocity(c->body, (t3_vec3){ 0, 0, 0 });
  cw_body3d_set_angular_velocity(c->body, (t3_vec3){ 0, 0, 0 });
  cw_body3d_set_awake(c->body, false);
}

void eb_table_place_cue(eb_table *t, double x, double z) {
  eb_ball *c = &t->b[0];
  c->pocketed = false, c->x = x, c->z = z, c->sunk_pocket = -1;
  cw_body3d_set_transform(c->body, (cw_xform3){ { m(x), m(EB_BALL_R + 10), m(z) }, { 0, 0, 0, 1 } });
  cw_body3d_set_velocity(c->body, (t3_vec3){ 0, 0, 0 });
  cw_body3d_set_angular_velocity(c->body, (t3_vec3){ 0, 0, 0 });
  cw_body3d_set_awake(c->body, true);
}

bool eb_table_place_ok(const eb_table *t, double x, double z) {
  for (int i = 1; i < 16; i++) {
    const eb_ball *b = &t->b[i];
    if (b->pocketed) continue;
    double dx = x - b->x, dz = z - b->z;
    if (dx * dx + dz * dz < (EB_BALL_R * 2) * (EB_BALL_R * 2)) return false;
  }
  return !eb_over_pocket(x, z);
}

cw_xform3 eb_table_pose(const eb_table *t, int i, float alpha) { return cw_body3d_interpolated(t->b[i].body, alpha); }

uint32_t eb_table_hash(const eb_table *t) {
  uint32_t h = 2166136261u;
  for (int i = 0; i < 16; i++) {
    const eb_ball *b = &t->b[i];
    int32_t v[4] = { b->num, b->pocketed, (int32_t)lround(b->x * 100), (int32_t)lround(b->z * 100) };
    const uint8_t *p = (const uint8_t *)v;
    for (size_t k = 0; k < sizeof v; k++) h = (h ^ p[k]) * 16777619u;
  }
  return h;
}
