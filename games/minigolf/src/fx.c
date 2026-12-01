/* fx.c: the effects (fx.h). Particles live in cart pixels (x, y on the course, h up) under real gravity and are drawn
 * as instanced meshes; the light over the cup swells in a quarter second and fades over two (never a flash). */
#include "fx.h"

#include <math.h>
#include <string.h>

#include "course.h"

#define MAXP 320
#define GRAV (9.81f / MG_S) /* px/s^2 */
#define RINGS 4

enum { K_FLECK, K_DROP, K_CONFETTI, K_COUNT };

typedef struct { float x, y, h, vx, vy, vh, life, age, spin, ax, ay, size; int kind; t3_color col; } part;

static struct {
  t3_object *root;
  part p[MAXP];
  int n;
  t3_instanced_mesh *im[K_COUNT];
  t3_mesh *ring[RINGS];
  t3_material *ring_mat[RINGS];
  float ring_t[RINGS], ring_x[RINGS], ring_y[RINGS], ring_h[RINGS];
  t3_light *light;
  float light_t, light_k;
  mg_pop pops[MG_FX_POPS];
  int npops;
  uint32_t rng;
} F;

static float rnd(void) {
  F.rng = F.rng * 1664525u + 1013904223u;
  return (float)(F.rng >> 8) / 16777216.0f;
}

static t3_instanced_mesh *instanced(t3_geometry *g, t3_material *m, bool cast) {
  t3_instanced_mesh *im = t3_instanced_mesh_new(g, m, MAXP);
  T3_OBJ(im)->cast_shadow = cast, T3_OBJ(im)->receive_shadow = true;
  im->count = 0;
  t3_object_add(F.root, im);
  t3_release(im);
  t3_release(g), t3_release(m);
  return im;
}

void mg_fx_init(t3_object *root) {
  memset(&F, 0, sizeof F);
  F.root = root, F.rng = 12345;
  const float S = MG_S;
  t3_material *m = t3_mesh_standard_material_new(0xffffff);
  m->roughness = 0.9f;
  F.im[K_FLECK] = instanced(t3_box_geometry_new(1.0f * S, 0.5f * S, 3.0f * S, 1, 1, 1), m, false);
  m = t3_mesh_physical_material_new(0xffffff);
  m->color = (t3_color){ 0.85f, 0.95f, 1.0f }, m->roughness = 0.05f, m->clearcoat = 1;
  F.im[K_DROP] = instanced(t3_sphere_geometry_new(1.0f * S, 8, 6), m, false);
  m = t3_mesh_standard_material_new(0xffffff);
  m->roughness = 0.7f, m->side = T3_DOUBLE_SIDE;
  F.im[K_CONFETTI] = instanced(t3_plane_geometry_new(11.0f * S, 6.5f * S, 1, 1), m, true);
  for (int i = 0; i < RINGS; i++) {
    t3_geometry *g = t3_ring_geometry_new(0.86f, 1.0f, 48, 1);
    t3_mat4 rx = { { 1, 0, 0, 0, 0, 0, -1, 0, 0, 1, 0, 0, 0, 0, 0, 1 } };
    t3_geometry_apply_matrix4(g, &rx);
    t3_material *rm = t3_mesh_basic_material_new(0xffffff);
    rm->transparent = true, rm->depth_write = false, rm->opacity = 0;
    F.ring_mat[i] = rm;
    F.ring[i] = t3_mesh_new(g, rm);
    T3_OBJ(F.ring[i])->visible = false;
    t3_object_add(root, F.ring[i]);
    t3_release(F.ring[i]), t3_release(g);
  }
  F.light = t3_point_light_new(0xffc98a, 0, 1.2f, 2);
  t3_object_add(root, F.light);
  t3_release(F.light);
}

void mg_fx_reset(void) {
  F.n = 0, F.npops = 0, F.light_t = 0, F.light_k = 0;
  for (int i = 0; i < RINGS; i++) F.ring_t[i] = 0, T3_OBJ(F.ring[i])->visible = false;
  for (int k = 0; k < K_COUNT; k++) F.im[k]->count = 0;
  F.light->intensity = 0;
}

static part *spawn(int kind) {
  if (F.n >= MAXP) return NULL;
  part *p = &F.p[F.n++];
  memset(p, 0, sizeof *p);
  p->kind = kind;
  return p;
}

void mg_fx_turf(float x, float y, float dx, float dy, float k) {
  float l = hypotf(dx, dy);
  if (l < 1e-4f) dx = 1, dy = 0, l = 1;
  dx /= l, dy /= l;
  int n = (int)(6 + 10 * fminf(k, 1.5f));
  for (int i = 0; i < n; i++) {
    part *p = spawn(K_FLECK);
    if (!p) return;
    float sp = (120 + 260 * rnd()) * (0.5f + 0.5f * fminf(k, 1.5f)), a = (rnd() - 0.5f) * 1.6f;
    float c = cosf(a), s = sinf(a);
    p->x = x, p->y = y, p->h = 1;
    p->vx = (dx * c - dy * s) * sp, p->vy = (dx * s + dy * c) * sp, p->vh = 160 + 320 * rnd();
    p->life = 0.6f + 0.5f * rnd(), p->spin = (rnd() - 0.5f) * 30, p->size = 0.7f + 0.6f * rnd();
    float g = 0.75f + 0.5f * rnd();
    p->col = (t3_color){ 0.10f * g, 0.32f * g, 0.08f * g };
  }
}

void mg_fx_splash(float x, float y, float h) {
  for (int i = 0; i < 26; i++) {
    part *p = spawn(K_DROP);
    if (!p) break;
    float a = rnd() * 6.2831853f, sp = 40 + 140 * rnd();
    p->x = x, p->y = y, p->h = h + 2;
    p->vx = cosf(a) * sp, p->vy = sinf(a) * sp, p->vh = 260 + 380 * rnd();
    p->life = 1.2f, p->size = 1.2f + 1.8f * rnd();
    p->col = (t3_color){ 1, 1, 1 };
    p->ax = h; /* the water's level: a drop ends there */
  }
  for (int r = 0; r < 3; r++)
    for (int i = 0; i < RINGS; i++)
      if (F.ring_t[i] <= 0) {
        F.ring_t[i] = 0.001f - (float)r * 0.22f, F.ring_x[i] = x, F.ring_y[i] = y, F.ring_h[i] = h + 0.6f;
        break;
      }
}

void mg_fx_celebrate(float x, float y, bool big) {
  static const t3_color COL[6] = { { 0.95f, 0.25f, 0.25f }, { 1.0f, 0.80f, 0.15f }, { 0.25f, 0.55f, 0.95f },
                                   { 0.98f, 0.98f, 0.95f }, { 0.60f, 0.30f, 0.85f }, { 0.20f, 0.75f, 0.45f } };
  int n = big ? 150 : 70;
  for (int i = 0; i < n; i++) {
    part *p = spawn(K_CONFETTI);
    if (!p) break;
    float a = rnd() * 6.2831853f, sp = 160 + 520 * rnd();
    p->x = x + cosf(a) * 10, p->y = y + sinf(a) * 10, p->h = 20;
    p->vx = cosf(a) * sp, p->vy = sinf(a) * sp, p->vh = (big ? 760 : 600) + 520 * rnd();
    p->life = 3.6f + 1.2f * rnd(), p->spin = (rnd() - 0.5f) * 16, p->size = 0.8f + 0.5f * rnd();
    p->ax = rnd() * 6.28f, p->ay = rnd() * 6.28f;
    p->col = COL[i % 6];
  }
  F.light_t = 0.0001f, F.light_k = big ? 1.6f : 1.0f;
  t3_vec3 w = mg_world(x, y, 120);
  t3_object_set_position(F.light, w.x, w.y, w.z);
}

void mg_fx_popup(float x, float y, const char *text) {
  if (F.npops == MG_FX_POPS) memmove(&F.pops[0], &F.pops[1], sizeof(mg_pop) * (MG_FX_POPS - 1)), F.npops--;
  mg_pop *p = &F.pops[F.npops++];
  p->x = x, p->y = y, p->h = 60, p->t = 0;
  strncpy(p->text, text, sizeof p->text - 1);
  p->text[sizeof p->text - 1] = 0;
}

void mg_fx_update(float dt) {
  const float S = MG_S;
  int counts[K_COUNT] = { 0 };
  for (int i = 0; i < F.n;) {
    part *p = &F.p[i];
    p->age += dt;
    if (p->age >= p->life) {
      F.p[i] = F.p[--F.n];
      continue;
    }
    float drag = p->kind == K_CONFETTI ? 2.6f : p->kind == K_FLECK ? 1.2f : 0.2f;
    p->vh -= GRAV * dt * (p->kind == K_CONFETTI ? 0.35f : 1.0f);
    float kd = expf(-drag * dt);
    p->vx *= kd, p->vy *= kd;
    if (p->kind == K_CONFETTI) {
      if (p->vh < -160) p->vh = -160; /* paper falls slowly, fluttering */
      p->vx += sinf(p->age * 5 + p->ax) * 40 * dt, p->vy += cosf(p->age * 4 + p->ay) * 40 * dt;
    }
    p->x += p->vx * dt, p->y += p->vy * dt, p->h += p->vh * dt;
    float floor_h = p->kind == K_DROP ? p->ax : 0.3f;
    if (p->h <= floor_h) {
      if (p->kind == K_DROP) { /* back into the water */
        F.p[i] = F.p[--F.n];
        continue;
      }
      p->h = floor_h, p->vh = 0, p->vx *= 0.2f, p->vy *= 0.2f, p->spin *= 0.2f; /* lies on the green */
    }
    /* it shrinks away over its last half second */
    float k = fminf(1, (p->life - p->age) / 0.5f) * p->size;
    t3_quat q;
    if (p->kind == K_CONFETTI) {
      float flat = p->h <= 0.31f ? 1.0f : 0.0f;
      t3_euler e = { flat ? -1.5708f : p->age * p->spin + p->ax, p->age * p->spin * 0.7f + p->ay, flat ? 0 : p->age * 3, T3_XYZ };
      q = t3_quat_from_euler(e);
    } else q = t3_quat_from_axis_angle((t3_vec3){ 0.3f, 1, 0.2f }, p->age * p->spin);
    t3_mat4 m;
    t3_mat4_compose(&m, mg_world(p->x, p->y, p->h), q, (t3_vec3){ k, k, k });
    int c = counts[p->kind]++;
    t3_instanced_mesh_set_matrix_at(F.im[p->kind], c, &m);
    t3_instanced_mesh_set_color_at(F.im[p->kind], c, p->col);
    i++;
  }
  for (int k = 0; k < K_COUNT; k++) {
    F.im[k]->count = counts[k];
    if (counts[k]) {
      F.im[k]->instance_matrix->version++;
      if (F.im[k]->instance_color) F.im[k]->instance_color->version++;
    }
  }
  for (int i = 0; i < RINGS; i++) {
    if (F.ring_t[i] == 0) continue;
    F.ring_t[i] += dt;
    float t = F.ring_t[i];
    if (t >= 1.4f) {
      F.ring_t[i] = 0, T3_OBJ(F.ring[i])->visible = false;
      continue;
    }
    bool on = t > 0;
    T3_OBJ(F.ring[i])->visible = on;
    if (!on) continue;
    float r = (8 + 70 * sqrtf(t / 1.4f)) * S;
    F.ring_mat[i]->opacity = 0.55f * (1 - t / 1.4f) * fminf(1, t * 8);
    t3_vec3 w = mg_world(F.ring_x[i], F.ring_y[i], F.ring_h[i]);
    t3_object_set_position(F.ring[i], w.x, w.y, w.z);
    t3_object_set_scale(F.ring[i], r, 1, r);
  }
  /* the light: swells over 0.3 s, holds, fades over 2 s */
  if (F.light_t > 0) {
    F.light_t += dt;
    float t = F.light_t, e = t < 0.3f ? t / 0.3f : t < 0.8f ? 1 : fmaxf(0, 1 - (t - 0.8f) / 2.0f);
    e = e * e * (3 - 2 * e);
    F.light->intensity = 2.2f * F.light_k * e;
    if (t > 2.8f) F.light_t = 0, F.light->intensity = 0;
  }
  for (int i = 0; i < F.npops;) {
    F.pops[i].t += dt;
    if (F.pops[i].t > 2.2f) {
      memmove(&F.pops[i], &F.pops[i + 1], sizeof(mg_pop) * (size_t)(F.npops - i - 1));
      F.npops--;
      continue;
    }
    i++;
  }
}

int mg_fx_pops(const mg_pop **out) {
  *out = F.pops;
  return F.npops;
}
int mg_fx_alive(void) { return F.n; }
float mg_fx_light(void) { return F.light ? F.light->intensity : 0; }
