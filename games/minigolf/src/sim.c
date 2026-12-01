/* sim.c: the physics of a putt, ported from the original Lua cart (main.lua love.update, course.lua M.build).
 *
 * The original ran Box3D through wasmcart-lua's `b3` binding: positions in cart pixels, converted to metres by
 * b3.set_meter(90). This file makes the same Box3D calls with the same numbers, so a putt rolls the same way; the
 * reference test (tests/minigolf-sim.c) replays putts recorded from the original cart and checks where they stop.
 *
 * Two things differ from the original ON PURPOSE, both because the original's own rule ("what you see is exactly
 * what the ball hits", course.lua) says the original was wrong there:
 *   - polygon rails collide as their real shape (one prism per triangle). The original gave each polygon edge an
 *     axis-aligned box spanning the edge, so a diagonal rail pushed the ball back from empty grass beside it.
 *   - polygon water, sand and push zones act on the ball. The original only tested rectangles and circles, so a
 *     ball rolled straight across 51 drawn ponds.
 *   - water replays from where the putt was struck, as the original's header says it does; its code put the ball
 *     back on the tee.
 * golf_sim_set_faithful(g, true) turns all three back to the original's behaviour; the reference test runs that
 * way, and its controls show each fix changes what it should. */
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include <box3d/box3d.h>
#include <box3d/collision.h>

#include "holes.h"
#include "sim_internal.h"

#define PPM 90.0f
#define RESTITUTION 0.45f
#define FRICTION 0.28f
#define ROLLING 0.055f
#define LIN_DAMP 0.35f
#define ANG_DAMP 0.55f
#define SETTLE_V 14.0f
#define SAND_DRAG 0.80f
#define ZONE_PUSH 320.0f
#define SPIN_SPEED 1.15f
#define SUNK_PAUSE 2.4f
#define VERGE 26.0f
#define DT (1.0f / 60.0f)

const int golf_par[GOLF_HOLES] = { 2, 3, 2, 3, 3, 4, 3, 3, 4, 3, 3, 4, 4, 4, 3, 4, 3, 4, 3, 4, 4, 5 };

static float damp_scale = 1.0f; /* tests only: the control that must fail */
void golf_sim_test_perturb(float k) { damp_scale = k; }

static inline float m(float px) { return px / PPM; }

struct golf_sim {
  b3WorldId world;
  bool has_world, faithful;
  b3BodyId ball, spinner;
  bool has_spinner;
  float spin_x, spin_y, spin_angle;
  int hole, strokes, total;
  golf_state state;
  float sunk_timer;
  float tee_x, tee_y, cup_x, cup_y, strike_x, strike_y;
  bool has_last_v;
  float last_vx, last_vz;
  golf_frame frame;
};

golf_sim *golf_sim_new(void) {
  golf_sim *g = calloc(1, sizeof *g);
  if (!g) abort();
  g->hole = 1;
  return g;
}

void golf_sim_free(golf_sim *g) {
  if (!g) return;
  if (g->has_world) b3DestroyWorld(g->world);
  free(g);
}

void golf_sim_set_faithful(golf_sim *g, bool on) { g->faithful = on; }

static void set_material(b3ShapeId s, float friction, float restitution, float rolling, bool set_rolling) {
  b3SurfaceMaterial mt = b3Shape_GetSurfaceMaterial(s);
  mt.friction = friction;
  mt.restitution = restitution;
  if (set_rolling) mt.rollingResistance = rolling;
  b3Shape_SetSurfaceMaterial(s, mt);
}

static b3BodyId body_at(golf_sim *g, float x, float h, float y, b3BodyType type) {
  b3BodyDef def = b3DefaultBodyDef();
  def.type = type;
  def.position = (b3Pos){ m(x), m(h), m(y) };
  return b3CreateBody(g->world, &def);
}

static b3ShapeId box_shape(b3BodyId b, float hx, float hy, float hz) {
  b3ShapeDef def = b3DefaultShapeDef();
  def.density = 1.0f;
  b3BoxHull hull = b3MakeBoxHull(m(hx), m(hy), m(hz));
  return b3CreateHullShape(b, &def, &hull.base);
}

static void static_box(golf_sim *g, float x, float h, float y, float hx, float hy, float hz, float fr, float rest) {
  b3BodyId b = body_at(g, x, h, y, b3_staticBody);
  set_material(box_shape(b, hx, hy, hz), fr, rest, 0, false);
}

/* a polygon rail as its real shape: ear-clip the outline, one prism hull per triangle */
static float tri_area2(const float *p, int a, int b, int c) {
  return (p[2 * b] - p[2 * a]) * (p[2 * c + 1] - p[2 * a + 1]) - (p[2 * c] - p[2 * a]) * (p[2 * b + 1] - p[2 * a + 1]);
}
static bool in_tri(const float *p, int a, int b, int c, int q, float sign) {
  float x = p[2 * q], y = p[2 * q + 1];
  float pts[8] = { p[2 * a], p[2 * a + 1], p[2 * b], p[2 * b + 1], p[2 * c], p[2 * c + 1], x, y };
  float d1 = tri_area2(pts, 0, 1, 3) * sign, d2 = tri_area2(pts, 1, 2, 3) * sign, d3 = tri_area2(pts, 2, 0, 3) * sign;
  return d1 > 0 && d2 > 0 && d3 > 0;
}
int golf_triangulate(const float *p, int n, int *tris) {
  int idx[64], cnt = n, out = 0;
  if (n > 64 || n < 3) abort();
  float area = 0;
  for (int i = 0; i < n; i++) {
    int j = (i + 1) % n;
    area += p[2 * i] * p[2 * j + 1] - p[2 * j] * p[2 * i + 1];
  }
  float sign = area >= 0 ? 1.0f : -1.0f;
  for (int i = 0; i < n; i++) idx[i] = i;
  int guard = 0;
  while (cnt > 3 && guard++ < 4096) {
    bool cut = false;
    for (int k = 0; k < cnt; k++) {
      int a = idx[(k + cnt - 1) % cnt], b = idx[k], c = idx[(k + 1) % cnt];
      float ar = tri_area2(p, a, b, c) * sign;
      if (ar < 1e-3f) {
        /* a degenerate (collinear) vertex: drop it without a triangle */
        if (fabsf(ar) < 1e-3f) {
          memmove(&idx[k], &idx[k + 1], (size_t)(cnt - k - 1) * sizeof(int));
          cnt--;
          cut = true;
          break;
        }
        continue;
      }
      bool ear = true;
      for (int q = 0; q < cnt && ear; q++) {
        int v = idx[q];
        if (v == a || v == b || v == c) continue;
        if (in_tri(p, a, b, c, v, sign)) ear = false;
      }
      if (!ear) continue;
      tris[out * 3] = a;
      tris[out * 3 + 1] = b;
      tris[out * 3 + 2] = c;
      out++;
      memmove(&idx[k], &idx[k + 1], (size_t)(cnt - k - 1) * sizeof(int));
      cnt--;
      cut = true;
      break;
    }
    if (!cut) break;
  }
  if (cnt == 3 && fabsf(tri_area2(p, idx[0], idx[1], idx[2])) > 1e-3f) {
    tris[out * 3] = idx[0];
    tris[out * 3 + 1] = idx[1];
    tris[out * 3 + 2] = idx[2];
    out++;
  }
  return out;
}

static void poly_rail(golf_sim *g, const golf_entity *e) {
  const float *pt = &golf_points[2 * e->p0];
  int n = e->pn;
  if (g->faithful) {
    for (int i = 0; i < n; i++) {
      int j = (i + 1) % n;
      float x1 = pt[2 * i], z1 = pt[2 * i + 1], x2 = pt[2 * j], z2 = pt[2 * j + 1];
      float dx = x2 - x1, dz = z2 - z1;
      if (sqrtf(dx * dx + dz * dz) > 1)
        static_box(g, e->x + (x1 + x2) / 2, GOLF_WALL_H / 2, e->y + (z1 + z2) / 2, fmaxf(3, fabsf(dx) / 2),
                   GOLF_WALL_H / 2, fmaxf(3, fabsf(dz) / 2), 0.5f, e->restitution);
    }
    return;
  }
  int tris[64 * 3];
  int nt = golf_triangulate(pt, n, tris);
  b3BodyId b = body_at(g, e->x, 0, e->y, b3_staticBody);
  for (int t = 0; t < nt; t++) {
    b3Vec3 v[6];
    for (int k = 0; k < 3; k++) {
      float x = pt[2 * tris[t * 3 + k]], z = pt[2 * tris[t * 3 + k] + 1];
      v[k] = (b3Vec3){ m(x), 0, m(z) };
      v[k + 3] = (b3Vec3){ m(x), m(GOLF_WALL_H), m(z) };
    }
    b3HullData *hull = b3CreateHull(v, 6, 8);
    if (!hull) continue; /* a sliver too thin to hull; its neighbours cover it */
    b3ShapeDef def = b3DefaultShapeDef();
    def.density = 1.0f;
    set_material(b3CreateHullShape(b, &def, hull), 0.5f, e->restitution, 0, false);
    b3DestroyHull(hull);
  }
}

golf_frame golf_hole_frame(int hole) {
  const golf_hole_def *hd = &golf_holes[hole - 1];
  float minx = 1e9f, maxx = -1e9f, miny = 1e9f, maxy = -1e9f;
  for (int i = 0; i < hd->count; i++) {
    const golf_entity *e = &golf_entities[hd->first + i];
    if (e->role != GE_WALL && e->role != GE_SPINNER) continue;
    float x1, x2, y1, y2;
    if (e->kind == GK_RECT) {
      x1 = e->x - e->hw; x2 = e->x + e->hw; y1 = e->y - e->hh; y2 = e->y + e->hh;
    } else if (e->kind == GK_CIRCLE) {
      x1 = e->x - e->r; x2 = e->x + e->r; y1 = e->y - e->r; y2 = e->y + e->r;
    } else {
      x1 = y1 = 1e9f; x2 = y2 = -1e9f;
      for (int k = 0; k < e->pn; k++) {
        float px = e->x + golf_points[2 * (e->p0 + k)], pz = e->y + golf_points[2 * (e->p0 + k) + 1];
        x1 = fminf(x1, px); x2 = fmaxf(x2, px); y1 = fminf(y1, pz); y2 = fmaxf(y2, pz);
      }
    }
    minx = fminf(minx, x1); maxx = fmaxf(maxx, x2); miny = fminf(miny, y1); maxy = fmaxf(maxy, y2);
  }
  if (minx > maxx) { minx = 210; maxx = 1710; miny = 40; maxy = 1040; }
  golf_frame f;
  f.x0 = minx - VERGE;
  f.y0 = miny - VERGE;
  f.w = (maxx - minx) + VERGE * 2;
  f.h = (maxy - miny) + VERGE * 2;
  f.cx = f.x0 + f.w / 2;
  f.cy = f.y0 + f.h / 2;
  return f;
}

static void place_ball(golf_sim *g, float x, float y) {
  b3Body_SetTransform(g->ball, (b3Pos){ m(x), m(GOLF_BALL_R), m(y) }, b3MakeQuatFromAxisAngle((b3Vec3){ 0, 1, 0 }, 0));
  b3Body_SetLinearVelocity(g->ball, (b3Vec3){ 0, 0, 0 });
  b3Body_SetAngularVelocity(g->ball, (b3Vec3){ 0, 0, 0 });
}

void golf_sim_build(golf_sim *g, int hole) {
  if (hole < 1 || hole > GOLF_HOLES) abort();
  if (g->has_world) b3DestroyWorld(g->world);
  b3WorldDef wd = b3DefaultWorldDef();
  wd.gravity = (b3Vec3){ 0, -9.81f, 0 };
  g->world = b3CreateWorld(&wd);
  g->has_world = true;
  g->hole = hole;
  g->has_spinner = false;
  g->frame = golf_hole_frame(hole);
  const golf_frame *f = &g->frame;
  static_box(g, f->cx, -GOLF_FLOOR_T / 2, f->cy, f->w / 2, GOLF_FLOOR_T / 2, f->h / 2, 0.85f, 0.2f);

  const golf_hole_def *hd = &golf_holes[hole - 1];
  g->tee_x = 400; g->tee_y = 540; g->cup_x = g->cup_y = -1;
  for (int i = 0; i < hd->count; i++) {
    const golf_entity *e = &golf_entities[hd->first + i];
    switch (e->role) {
    case GE_TEE: g->tee_x = e->x; g->tee_y = e->y; break;
    case GE_CUP: g->cup_x = e->x; g->cup_y = e->y; break;
    case GE_SPINNER: {
      g->spinner = body_at(g, e->x, GOLF_WALL_H / 2, e->y, b3_kinematicBody);
      set_material(box_shape(g->spinner, e->hw, GOLF_WALL_H / 2, e->hh), 0.4f, 0.6f, 0, false);
      g->has_spinner = true;
      g->spin_x = e->x; g->spin_y = e->y; g->spin_angle = 0;
      break;
    }
    case GE_WALL:
      if (e->kind == GK_RECT) {
        static_box(g, e->x, GOLF_WALL_H / 2, e->y, e->hw, GOLF_WALL_H / 2, e->hh, 0.5f, e->restitution);
      } else if (e->kind == GK_CIRCLE) {
        b3BodyId b = body_at(g, e->x, GOLF_WALL_H / 2, e->y, b3_staticBody);
        b3ShapeDef def = b3DefaultShapeDef();
        def.density = 1.0f;
        b3Sphere s = { { 0, 0, 0 }, m(e->r) };
        set_material(b3CreateSphereShape(b, &def, &s), 0.5f, e->restitution, 0, false);
      } else {
        poly_rail(g, e);
      }
      break;
    default: break;
    }
  }
  g->ball = body_at(g, g->tee_x, GOLF_BALL_R, g->tee_y, b3_dynamicBody);
  {
    b3ShapeDef def = b3DefaultShapeDef();
    def.density = 1.0f;
    b3Sphere s = { { 0, 0, 0 }, m(GOLF_BALL_R) };
    set_material(b3CreateSphereShape(g->ball, &def, &s), FRICTION, RESTITUTION, ROLLING, true);
  }
  b3Body_SetLinearDamping(g->ball, LIN_DAMP * damp_scale);
  b3Body_SetAngularDamping(g->ball, ANG_DAMP);
  b3Body_SetBullet(g->ball, true);
  g->strokes = 0;
  g->state = GS_AIM;
  g->has_last_v = false;
  g->strike_x = g->tee_x;
  g->strike_y = g->tee_y;
}

void golf_sim_restart(golf_sim *g) {
  g->total = 0;
  golf_sim_build(g, 1);
}

void golf_sim_ball(const golf_sim *g, float *x, float *y, float *h, float q[4]) {
  b3Pos p = b3Body_GetPosition(g->ball);
  if (x) *x = p.x * PPM;
  if (y) *y = p.z * PPM;
  if (h) *h = p.y * PPM;
  if (q) {
    b3Quat r = b3Body_GetRotation(g->ball);
    q[0] = r.v.x; q[1] = r.v.y; q[2] = r.v.z; q[3] = r.s;
  }
}

void golf_sim_ball_velocity(const golf_sim *g, float *vx, float *vy) {
  b3Vec3 v = b3Body_GetLinearVelocity(g->ball);
  *vx = v.x * PPM;
  *vy = v.z * PPM;
}

bool golf_sim_strike(golf_sim *g, float angle, float pull) {
  if (g->state != GS_AIM) return false;
  float sp = (fminf(pull, GOLF_MAX_PULL) / GOLF_MAX_PULL) * GOLF_MAX_SPEED;
  if (sp < 40) return false; /* a nudge is not a stroke */
  /* horizontal only: a putter does not loft the ball */
  b3Body_SetLinearVelocity(g->ball, (b3Vec3){ m(cosf(angle) * sp), 0, m(sinf(angle) * sp) });
  golf_sim_ball(g, &g->strike_x, &g->strike_y, NULL, NULL);
  g->strokes++;
  g->state = GS_ROLLING;
  return true;
}

/* is the ball (centre x, y) touching zone e, the original's proximity rule: the zone grown by the ball's radius */
bool golf_zone_hit(const golf_entity *e, float bx, float by, bool faithful) {
  if (e->kind == GK_CIRCLE) {
    float dx = bx - e->x, dy = by - e->y, rr = e->r + GOLF_BALL_R;
    return dx * dx + dy * dy < rr * rr;
  }
  if (e->kind == GK_RECT) return fabsf(bx - e->x) < e->hw + GOLF_BALL_R && fabsf(by - e->y) < e->hh + GOLF_BALL_R;
  if (faithful) return false;
  const float *p = &golf_points[2 * e->p0];
  float px = bx - e->x, py = by - e->y;
  bool inside = false;
  float best = 1e18f;
  for (int i = 0, j = e->pn - 1; i < e->pn; j = i++) {
    float xi = p[2 * i], yi = p[2 * i + 1], xj = p[2 * j], yj = p[2 * j + 1];
    if (((yi > py) != (yj > py)) && (px < (xj - xi) * (py - yi) / (yj - yi) + xi)) inside = !inside;
    float ex = xj - xi, ey = yj - yi, l2 = ex * ex + ey * ey;
    float t = l2 > 0 ? fmaxf(0, fminf(1, ((px - xi) * ex + (py - yi) * ey) / l2)) : 0;
    float qx = xi + ex * t - px, qy = yi + ey * t - py;
    best = fminf(best, qx * qx + qy * qy);
  }
  return inside || best < GOLF_BALL_R * GOLF_BALL_R;
}

golf_events golf_sim_tick(golf_sim *g) {
  golf_events ev;
  memset(&ev, 0, sizeof ev);
  if (g->state == GS_ROLLING || g->state == GS_AIM) b3World_Step(g->world, DT, 4);
  if (g->has_spinner) {
    g->spin_angle += SPIN_SPEED * DT;
    b3Body_SetTransform(g->spinner, (b3Pos){ m(g->spin_x), m(GOLF_WALL_H / 2), m(g->spin_y) },
                        b3MakeQuatFromAxisAngle((b3Vec3){ 0, 1, 0 }, g->spin_angle));
  }
  if (g->state == GS_ROLLING) {
    float vx, vz;
    golf_sim_ball_velocity(g, &vx, &vz);
    float speed = sqrtf(vx * vx + vz * vz);
    float bx, by;
    golf_sim_ball(g, &bx, &by, NULL, NULL);
    if (g->has_last_v) {
      float dvx = vx - g->last_vx, dvz = vz - g->last_vz;
      float impact = sqrtf(dvx * dvx + dvz * dvz);
      if (impact > 180) {
        ev.rail_hit = fminf(1, impact / 900);
        ev.hit_x = bx;
        ev.hit_y = by;
      }
    }
    g->has_last_v = true;
    g->last_vx = vx;
    g->last_vz = vz;

    const golf_hole_def *hd = &golf_holes[g->hole - 1];
    for (int i = 0; i < hd->count; i++) {
      const golf_entity *e = &golf_entities[hd->first + i];
      if (e->role != GE_WATER && e->role != GE_SAND && e->role != GE_PUSH) continue;
      if (!golf_zone_hit(e, bx, by, g->faithful)) continue;
      if (e->role == GE_WATER) {
        ev.water = true;
        ev.hit_x = bx;
        ev.hit_y = by;
        g->strokes++; /* water costs a stroke */
        if (g->faithful) place_ball(g, g->tee_x, g->tee_y);
        else place_ball(g, g->strike_x, g->strike_y);
        g->state = GS_AIM;
        break;
      } else if (e->role == GE_SAND) {
        b3Body_SetLinearVelocity(g->ball, (b3Vec3){ m(vx * SAND_DRAG), 0, m(vz * SAND_DRAG) });
      } else {
        float a = e->impulse_angle * 3.14159265358979f / 180.0f;
        float p = (e->impulse != 0 ? e->impulse : 1) * ZONE_PUSH * DT;
        b3Body_SetLinearVelocity(g->ball, (b3Vec3){ m(vx + cosf(a) * p), 0, m(vz + sinf(a) * p) });
      }
    }

    if (g->cup_x >= 0) {
      float dx = bx - g->cup_x, dy = by - g->cup_y;
      if (dx * dx + dy * dy < GOLF_CUP_R * GOLF_CUP_R) {
        g->state = GS_SUNK;
        g->sunk_timer = SUNK_PAUSE;
        g->total += g->strokes - golf_par[g->hole - 1];
        b3Body_SetLinearVelocity(g->ball, (b3Vec3){ 0, 0, 0 });
        b3Body_SetAngularVelocity(g->ball, (b3Vec3){ 0, 0, 0 });
        b3Body_SetTransform(g->ball, (b3Pos){ m(g->cup_x), m(-GOLF_BALL_R * 0.4f), m(g->cup_y) },
                            b3MakeQuatFromAxisAngle((b3Vec3){ 0, 1, 0 }, 0));
        ev.sunk = true;
        ev.hit_x = bx;
        ev.hit_y = by;
      }
    }
    if (g->state == GS_ROLLING && speed < SETTLE_V) {
      b3Body_SetLinearVelocity(g->ball, (b3Vec3){ 0, 0, 0 });
      b3Body_SetAngularVelocity(g->ball, (b3Vec3){ 0, 0, 0 });
      g->state = GS_AIM;
    }
  } else if (g->state == GS_SUNK) {
    g->sunk_timer -= DT;
    if (g->sunk_timer <= 0) {
      if (g->hole >= GOLF_HOLES) {
        g->state = GS_DONE;
      } else {
        golf_sim_build(g, g->hole + 1);
        ev.next_hole = true;
      }
    }
  }
  return ev;
}

/* the bot's planning world: the ball put down at (x, y), at rest, the spinner at its angle */
void golf_sim_test_place(golf_sim *g, float x, float y, float spin) {
  place_ball(g, x, y);
  g->state = GS_AIM;
  g->has_last_v = false;
  if (g->has_spinner) {
    g->spin_angle = spin;
    b3Body_SetTransform(g->spinner, (b3Pos){ m(g->spin_x), m(GOLF_WALL_H / 2), m(g->spin_y) }, b3MakeQuatFromAxisAngle((b3Vec3){ 0, 1, 0 }, spin));
  }
}

int golf_sim_hole(const golf_sim *g) { return g->hole; }
golf_state golf_sim_state(const golf_sim *g) { return g->state; }
int golf_sim_strokes(const golf_sim *g) { return g->strokes; }
int golf_sim_total(const golf_sim *g) { return g->total; }
float golf_sim_sunk_timer(const golf_sim *g) { return g->sunk_timer; }
void golf_sim_tee(const golf_sim *g, float *x, float *y) { *x = g->tee_x; *y = g->tee_y; }
void golf_sim_cup(const golf_sim *g, float *x, float *y) { *x = g->cup_x; *y = g->cup_y; }
golf_frame golf_sim_frame(const golf_sim *g) { return g->frame; }
float golf_sim_spinner_angle(const golf_sim *g) { return g->has_spinner ? g->spin_angle : 0; }
