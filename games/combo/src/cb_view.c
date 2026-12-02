/* Combo's view (cb_view.h). Field px convert to metres at VS: the field is drawn at 0.6 of the physics' size, so a
 * marble is 6 cm across its radius and the table a pocketless 5-foot table; the cue is scaled to the marbles. The
 * field's z runs down the screen. */
#include "cb_view.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "cartwheel/debug.h"
#include "ck_art.h"
#include "ck_view.h"

#define S_ 0.6
#define VS (S_ / CB_PPM)
#define M(px) ((float)((px) * VS))
#define CLOTH_Y 0.0f
#define RAIL_PX 34.0        /* the cushion's depth beyond the field's edge (drawn) */
#define RW_PX 70.0          /* the rail cap beyond the cushion */
#define TABLE_H_M 0.80f

/* The tiers' colours: NuSan's ramp from Combo Pool (PICO-8 1, 13, 6, 9, 10, 8, 14: navy, lavender, light grey, orange,
 * yellow, red, pink) in the same hue order, pulled apart so neighbours differ at a glance from across a room. The
 * original's lavender and light grey were close in hue AND lightness; here tier 2 is a saturated violet and tier 3 a
 * bright pearl, the navy is a deeper royal blue and the pink a paler rose against the red. tests/combo-tiers.mjs measures
 * every neighbouring pair as rendered (CIEDE2000 at least 20), with the original ramp as its control. */
const float CB_TIER_RGB[8][3] = { { 0, 0, 0 },           { 0.10f, 0.20f, 0.62f }, { 0.62f, 0.26f, 0.92f }, { 0.97f, 0.96f, 0.93f },
                                  { 0.95f, 0.36f, 0.00f }, { 1.00f, 0.88f, 0.05f }, { 0.78f, 0.00f, 0.10f }, { 1.00f, 0.62f, 0.82f } };
/* the original's ramp as it converted it (the tier check's control: CB_OLD_RAMP=1 draws it) */
static const float TIER_RGB_ORIGINAL[8][3] = { { 0, 0, 0 },           { 0.11f, 0.17f, 0.33f }, { 0.51f, 0.46f, 0.61f }, { 0.76f, 0.76f, 0.78f },
                                               { 1.00f, 0.64f, 0.00f }, { 1.00f, 0.93f, 0.15f }, { 1.00f, 0.00f, 0.30f }, { 1.00f, 0.47f, 0.66f } };
static const float *tier_rgb(int tier) {
  tier = tier < 1 ? 1 : tier > 7 ? 7 : tier;
  const char *old = cw_test_env("CB_OLD_RAMP");
  return old && *old && *old != '0' ? TIER_RGB_ORIGINAL[tier] : CB_TIER_RGB[tier];
}

typedef struct marble_view {
  uint32_t id;           /* the ball shown in this slot (0 none) */
  cw_node node, core;
  t3_material *glass, *core_m;
  t3_quat q;
  float x, z;            /* last drawn, metres */
  float pop;             /* seconds since it merged up (the swell), < 0 none */
  int tier;
  int gi;
} marble_view;

typedef struct ghost { cw_node node; t3_material *glass, *core_m; cw_node core; float t; float x0, z0; uint32_t into; int tier; bool live; } ghost;
typedef struct glow { cw_node light; float t, power; float rgb[3]; bool live; } glow;

static struct {
  cw_node root, camera;
  marble_view m[CB_MAX_BALLS];
  ghost gh[8];
  glow gl[4];
  cw_texture chip[8];
  ck_cue cue;
  bool cue_shown;
  float strike_t;
  double strike_angle, strike_power;
  t3_vec3 strike_from;
  float flood;          /* the detonation's light, seconds since (< 0 none) */
  cw_node flood_light;
  float glow_now;
} V;

static float ball_y(void) { return CLOTH_Y + M(CB_BALL_R); }
/* the lamp's mouth over the table's middle (assets/scenes/main.cwscene's Lamp; src/main.c's room: lamp_y) */
static const t3_vec3 LAMP = { 0, CLOTH_Y + 1.18f, 0 };
static float lin(float c) { return ck_lin(c * 255); }

static t3_material *cloth_mat(float rep) {
  t3_material *m = t3_mesh_physical_material_new(0xffffff);
  m->roughness = 0.92f;
  m->sheen = 1.0f, m->sheen_roughness = 0.55f, m->sheen_color = (t3_color){ 0.10f, 0.30f, 0.16f };
  const float green[3] = { 0.010f, 0.105f, 0.038f };
  t3_material_set_map(m, ck_tex(ck_art_cloth(512, green, 0xc0b0u), 512, 512, true, true, rep, rep));
  t3_release(m->map);
  m->normal_map = ck_tex(ck_art_cloth_normal(256, 0xc0b1u), 256, 256, false, true, rep * 4, rep * 4);
  m->normal_scale = (t3_vec2){ 0.35f, 0.35f };
  return m;
}
static t3_material *wood(void) {
  const float cherry[3] = { 0.11f, 0.030f, 0.014f };
  t3_material *m = ck_coat(1, 1, 1, 0.42f, 0.7f, 0.12f);
  t3_material_set_map(m, ck_tex(ck_art_wood(1024, 256, cherry, 0.3f, 0, 0xc4e7u), 1024, 256, true, true, 1, 1));
  t3_release(m->map);
  return m;
}

static void build_table(cw_node t) {
  const double W = CB_W, H = CB_H, R = RAIL_PX;
  const double top_px = CB_BALL_R * 1.32; /* the cushion's nose a little over the marble's middle */
  ck_piece(t, "Cloth", ck_holed_plane(M(-W - R), M(W + R), M(-H - R), M(H + R), CLOTH_Y, M(10), NULL, NULL, 0, 0, 0, 0, 2.2f), cloth_mat(1), false, true);
  /* the cushions, mitred into the corners */
  const float prof[][2] = { { M(R), CLOTH_Y }, { M(R), M(top_px + 6) }, { M(4), M(top_px + 2) }, { M(-3), M(top_px * 0.72) }, { 0, CLOTH_Y } };
  struct { double half, at; float yaw; } seg[4] = { { W + R, H, 0 }, { W + R, H, 3.14159265f }, { H, W, 1.5707963f }, { H, W, -1.5707963f } };
  for (int i = 0; i < 4; i++) {
    cw_node n = ck_piece(t, "Cushion", ck_prism(prof, 5, -M(seg[i].half), M(seg[i].half), 2.2f), cloth_mat(1), true, true);
    t3_vec3 at = i == 0 ? (t3_vec3){ 0, 0, M(seg[i].at) } : i == 1 ? (t3_vec3){ 0, 0, -M(seg[i].at) } : i == 2 ? (t3_vec3){ M(seg[i].at), 0, 0 } : (t3_vec3){ -M(seg[i].at), 0, 0 };
    cw_node3d_set_position(n, at);
    cw_node3d_set_rotation(n, (t3_vec3){ 0, seg[i].yaw, 0 });
  }
  /* the rail cap: lacquered cherry, with diamonds */
  double ox = W + R + RW_PX, oz = H + R + RW_PX, cap = top_px + 8;
  struct { double x0, x1, z0, z1; } st[4] = { { -ox, ox, -oz, -(H + R) }, { -ox, ox, H + R, oz }, { -ox, -(W + R), -(H + R), H + R }, { W + R, ox, -(H + R), H + R } };
  for (int i = 0; i < 4; i++) ck_piece(t, "RailCap", ck_holed_plane(M(st[i].x0), M(st[i].x1), M(st[i].z0), M(st[i].z1), M(cap), M(8), NULL, NULL, 0, 0, 0, 0, 0.9f), wood(), true, true);
  float top = M(cap), apron = 0.16f;
  const float edge[][2] = { { 0, top - apron }, { 0.010f, top - apron }, { 0.010f, top - 0.012f }, { 0.004f, top - 0.002f }, { -0.008f, top }, { -0.008f, top - apron } };
  struct { float len, at; float yaw; } ap[4] = { { M(ox * 2), M(oz), 0 }, { M(ox * 2), M(oz), 3.14159265f }, { M(oz * 2), M(ox), 1.5707963f }, { M(oz * 2), M(ox), -1.5707963f } };
  for (int i = 0; i < 4; i++) {
    cw_node n = ck_piece(t, "Apron", ck_prism(edge, 6, -ap[i].len / 2 - 0.010f, ap[i].len / 2 + 0.010f, 0.9f), wood(), true, true);
    t3_vec3 at = i == 0 ? (t3_vec3){ 0, 0, ap[i].at } : i == 1 ? (t3_vec3){ 0, 0, -ap[i].at } : i == 2 ? (t3_vec3){ ap[i].at, 0, 0 } : (t3_vec3){ -ap[i].at, 0, 0 };
    cw_node3d_set_position(n, at);
    cw_node3d_set_rotation(n, (t3_vec3){ 0, ap[i].yaw, 0 });
  }
  float floor = CLOTH_Y - TABLE_H_M, leg_top = top - apron - 0.1f;
  float body_top = top - apron + 0.02f, body_bot = leg_top - 0.03f; /* under the bed, on the legs */
  cw_node body = ck_piece_on(t, "Body", t3_box_geometry_new(M(ox * 2) - 0.06f, body_top - body_bot, M(oz * 2) - 0.06f, 1, 1, 1), ck_std(0.035f, 0.018f, 0.010f, 0.6f, 0), true, true, leg_top);
  cw_node3d_set_position(body, (t3_vec3){ 0, (body_top + body_bot) / 2, 0 });
  const float lp[][2] = { { 0.001f, 0 },     { 0.065f, 0 },     { 0.065f, 0.05f }, { 0.052f, 0.07f },          { 0.044f, 0.22f },
                          { 0.058f, 0.32f }, { 0.048f, 0.38f }, { 0.040f, 0.48f }, { 0.055f, 0.52f },          { 0.062f, leg_top - floor },
                          { 0.001f, leg_top - floor } };
  for (int i = 0; i < 4; i++) {
    cw_node n = ck_piece_on(t, "Leg", ck_lathe(lp, 11, 28), wood(), true, true, floor + 0.012f);
    cw_node3d_set_position(n, (t3_vec3){ (i % 2 ? 1 : -1) * (M(ox) - 0.10f), floor, (i < 2 ? -1 : 1) * (M(oz) - 0.10f) });
  }
  double mid = R + RW_PX * 0.5;
  for (int s = -1; s <= 1; s += 2) {
    for (int k = 1; k <= 7; k++) {
      cw_node n = ck_piece(t, "Diamond", t3_cylinder_geometry_new(M(7), M(7), 0.002f, 4, 1, false), ck_coat(0.80f, 0.82f, 0.86f, 0.25f, 1, 0.05f), false, true);
      cw_node3d_set_position(n, (t3_vec3){ M(-W + W * 2 * k / 8.0), top + 0.0004f, (float)s * M(H + mid) });
      cw_node3d_set_scale(n, (t3_vec3){ 1.6f, 1, 0.8f });
    }
    for (int k = 1; k <= 3; k++) {
      cw_node n = ck_piece(t, "Diamond", t3_cylinder_geometry_new(M(7), M(7), 0.002f, 4, 1, false), ck_coat(0.80f, 0.82f, 0.86f, 0.25f, 1, 0.05f), false, true);
      cw_node3d_set_position(n, (t3_vec3){ (float)s * M(W + mid), top + 0.0004f, M(-H + H * 2 * k / 4.0) });
      cw_node3d_set_scale(n, (t3_vec3){ 0.8f, 1, 1.6f });
    }
  }
  /* the launcher: a brass ring let into the cloth where each new marble waits */
  cw_node ring = ck_piece_on(t, "Launcher", t3_torus_geometry_new(M(CB_BALL_R * 0.62), M(3.5), 10, 48, 6.2831853f), ck_std(0.85f, 0.62f, 0.30f, 0.28f, 1), false, true, CLOTH_Y);
  cw_node3d_set_position(ring, (t3_vec3){ M(CB_W - CB_BALL_R * 1.6), CLOTH_Y + 0.001f, 0 });
  cw_node3d_set_rotation(ring, (t3_vec3){ 1.5707963f, 0, 0 });
}

static void tint(t3_material *glass, t3_material *core, int tier) {
  const float *c = tier_rgb(tier);
  t3_color lc = { lin(c[0]), lin(c[1]), lin(c[2]) };
  glass->color = lc;
  glass->attenuation_color = lc;
  core->color = lc;
  core->emissive = (t3_color){ lc.r * 0.25f, lc.g * 0.25f, lc.b * 0.25f };
}

/* a cat's-eye marble: clear glass tinted its tier's colour round a vane of solid colour */
static cw_node marble(cw_node parent, t3_material **glass_out, t3_material **core_out, cw_node *core_node) {
  float r = M(CB_BALL_R);
  t3_material *g = t3_mesh_physical_material_new(0xffffff);
  g->roughness = 0.04f, g->metalness = 0;
  g->transmission = 0.3f, g->thickness = r * 2, g->ior = 1.5f, g->attenuation_distance = r * 0.5f;
  g->clearcoat = 1.0f, g->clearcoat_roughness = 0.02f;
  t3_material *c = t3_mesh_physical_material_new(0xffffff);
  c->roughness = 0.25f, c->clearcoat = 0.6f;
  *glass_out = g, *core_out = c;
  t3_retain(g), t3_retain(c);
  cw_node n = ck_piece(parent, "Marble", t3_sphere_geometry_new(r, 40, 28), g, true, true);
  /* the vane: a flattened sphere through the middle, turned so it reads from any side as the marble rolls */
  cw_node core = ck_piece(n, "Vane", t3_sphere_geometry_new(r * 0.80f, 28, 18), c, true, false);
  cw_node3d_set_scale(core, (t3_vec3){ 1, 0.5f, 1 });
  *core_node = core;
  return n;
}

void cb_view_build(cw_node root, cw_node camera) {
  memset(&V, 0, sizeof V);
  V.root = root, V.camera = camera;
  V.strike_t = -1, V.flood = -1;
  cw_node t = cw_node_new("Node3D", "Table");
  cw_node_add_child(root, t);
  build_table(t);
  for (int i = 0; i < CB_MAX_BALLS; i++) {
    marble_view *m = &V.m[i];
    m->node = marble(root, &m->glass, &m->core_m, &m->core);
    m->gi = ck_ground_add(m->node, NULL, M(CB_BALL_R), CLOTH_Y, "Marble");
    m->q = (t3_quat){ 0, 0, 0, 1 };
    m->pop = -1;
    cw_node_set(m->node, "visible", cw_val_bool(false));
  }
  for (int i = 0; i < 8; i++) {
    ghost *g = &V.gh[i];
    g->node = marble(root, &g->glass, &g->core_m, &g->core);
    cw_node_set(g->node, "visible", cw_val_bool(false));
  }
  for (int i = 0; i < 4; i++) {
    glow *l = &V.gl[i];
    l->light = cw_node_new("OmniLight3D", "MergeLight");
    cw_node_add_child(root, l->light);
    cw_node_set(l->light, "energy", cw_val_float(0));
    cw_node_set(l->light, "range", cw_val_float(0.7));
    cw_node_set(l->light, "decay", cw_val_float(2));
  }
  V.flood_light = cw_node_new("OmniLight3D", "ClearLight");
  cw_node_add_child(root, V.flood_light);
  cw_node_set(V.flood_light, "energy", cw_val_float(0));
  cw_node_set(V.flood_light, "range", cw_val_float(2.5));
  cw_node3d_set_position(V.flood_light, (t3_vec3){ 0, 0.35f, 0 });
  for (int k = 1; k <= 7; k++) {
    const int TW = 128, TH = 64;
    uint8_t *px = malloc((size_t)TW * TH * 4);
    const float *c = CB_TIER_RGB[k];
    for (int j = 0; j < TH; j++)
      for (int i = 0; i < TW; i++) {
        /* the vane's band brighter through the middle */
        float band = fabsf((float)j / (float)TH - 0.5f) < 0.12f ? 1.0f : 0.82f;
        uint8_t *o = px + ((size_t)j * TW + (size_t)i) * 4;
        o[0] = (uint8_t)(fminf(1, c[0] * band) * 255), o[1] = (uint8_t)(fminf(1, c[1] * band) * 255), o[2] = (uint8_t)(fminf(1, c[2] * band) * 255), o[3] = 255;
      }
    uint8_t *chip = ck_art_ball_chip(px, TW, TH, 96);
    free(px);
    V.chip[k] = cw_texture_from_pixels(96, 96, chip, &(cw_texture_desc){ .filter = CW_FILTER_LINEAR });
    free(chip);
  }
  ck_cue_build(&V.cue, root, (float)(M(CB_BALL_R) / 0.0286f));
  ck_cue_pose(&V.cue, (t3_vec3){ 0, 0, 0 }, 1, 0, 0, 0, false);
}

cw_texture cb_view_chip(int tier) { return V.chip[tier < 1 ? 1 : tier > 7 ? 7 : tier]; }
bool cb_view_cue_shown(void) { return V.cue_shown; }
float cb_view_glow(void) { return V.glow_now; }

static marble_view *slot_of(uint32_t id) {
  for (int i = 0; i < CB_MAX_BALLS; i++)
    if (V.m[i].id == id) return &V.m[i];
  return NULL;
}

static void light_at(float x, float z, int tier, float power) {
  glow *best = &V.gl[0];
  for (int i = 0; i < 4; i++)
    if (!V.gl[i].live || V.gl[i].t > best->t) best = &V.gl[i];
  for (int i = 0; i < 4; i++)
    if (!V.gl[i].live) { best = &V.gl[i]; break; }
  best->live = true, best->t = 0, best->power = power;
  const float *c = tier_rgb(tier);
  for (int k = 0; k < 3; k++) best->rgb[k] = 0.35f + 0.65f * c[k];
  cw_node3d_set_position(best->light, (t3_vec3){ x, ball_y() + 0.09f, z });
}

void cb_view_events(const cb_game *g) {
  for (int i = 0; i < g->nev; i++) {
    const cb_event *e = &g->ev[i];
    if (e->kind == CB_EV_MERGE) {
      marble_view *to = slot_of(e->id), *gone = slot_of(e->gone);
      if (to) to->pop = 0;
      if (gone) {
        /* the vanished marble glides into the survivor as it fades */
        for (int k = 0; k < 8; k++)
          if (!V.gh[k].live) {
            ghost *gh = &V.gh[k];
            gh->live = true, gh->t = 0, gh->x0 = gone->x, gh->z0 = gone->z, gh->into = e->id, gh->tier = e->tier - 1;
            tint(gh->glass, gh->core_m, gh->tier);
            cw_node3d_set_quaternion(gh->node, gone->q);
            break;
          }
        gone->id = 0;
        cw_node_set(gone->node, "visible", cw_val_bool(false));
      }
      light_at(M(e->x), M(e->z), e->tier, 0.5f + 0.5f * (float)e->tier / 7.0f);
    } else if (e->kind == CB_EV_STRIKE) {
      V.strike_t = 0, V.strike_angle = g->shot.fire_angle, V.strike_power = g->shot.fire_power;
      V.strike_from = (t3_vec3){ M(e->x), ball_y(), M(e->z) };
    } else if (e->kind == CB_EV_CLEAR) {
      V.flood = 0;
      light_at(M(e->x), M(e->z), 7, 1.0f);
    }
  }
}

static float ease(float t) { return t < 0 ? 0 : t > 1 ? 1 : t * t * (3 - 2 * t); }

void cb_view_sync(const cb_game *g, float alpha, float dt, bool show_cue) {
  /* slots follow the balls by id: a slot whose ball is gone frees itself */
  bool seen[CB_MAX_BALLS] = { 0 };
  for (int i = 0; i < g->n; i++) {
    const cb_ball *b = &g->b[i];
    if (b->dead) continue;
    marble_view *m = slot_of(b->id);
    if (!m) {
      for (int k = 0; k < CB_MAX_BALLS && !m; k++)
        if (V.m[k].id == 0) m = &V.m[k];
      if (!m) continue;
      cw_vec2 p = cb_game_pose(g, i, alpha);
      m->id = b->id, m->x = p.x * (float)S_, m->z = p.y * (float)S_, m->tier = 0, m->pop = -1;
      m->q = (t3_quat){ 0, 0, 0, 1 };
    }
    seen[m - V.m] = true;
    if (m->tier != b->tier) m->tier = b->tier, tint(m->glass, m->core_m, b->tier);
    cw_vec2 p = cb_game_pose(g, i, alpha);
    float x = p.x * (float)S_, z = p.y * (float)S_;
    /* rolling: turned about the axis across its travel by the distance over the radius */
    float dx = x - m->x, dz = z - m->z, d = sqrtf(dx * dx + dz * dz);
    if (d > 1e-6f) {
      float ang = d / M(CB_BALL_R), ax = dz / d, az = -dx / d, s = sinf(ang / 2);
      t3_quat r = { ax * s, 0, az * s, cosf(ang / 2) };
      t3_quat q = m->q;
      m->q = (t3_quat){ r.w * q.x + r.x * q.w + r.y * q.z - r.z * q.y, r.w * q.y - r.x * q.z + r.y * q.w + r.z * q.x,
                        r.w * q.z + r.x * q.y - r.y * q.x + r.z * q.w, r.w * q.w - r.x * q.x - r.y * q.y - r.z * q.z };
      float l = sqrtf(m->q.x * m->q.x + m->q.y * m->q.y + m->q.z * m->q.z + m->q.w * m->q.w);
      m->q.x /= l, m->q.y /= l, m->q.z /= l, m->q.w /= l;
    }
    m->x = x, m->z = z;
    float sc = 1;
    if (m->pop >= 0) {
      m->pop += dt;
      float k = m->pop / 0.45f;
      sc = k < 1 ? 1 + 0.22f * sinf(k * 3.14159265f) * (1 - k * 0.3f) : 1;
      if (k >= 1) m->pop = -1;
    }
    cw_node3d_set_position(m->node, (t3_vec3){ x, ball_y() * sc, z });
    ck_env_aim(m->glass, (t3_vec3){ x, ball_y(), z }, LAMP);
    ck_env_aim(m->core_m, (t3_vec3){ x, ball_y(), z }, LAMP);
    cw_node3d_set_quaternion(m->node, m->q);
    cw_node3d_set_scale(m->node, (t3_vec3){ sc, sc, sc });
    ck_ground_set(m->gi, CLOTH_Y, true);
    cw_node_set(m->node, "visible", cw_val_bool(true));
  }
  for (int k = 0; k < CB_MAX_BALLS; k++)
    if (!seen[k] && V.m[k].id) V.m[k].id = 0, cw_node_set(V.m[k].node, "visible", cw_val_bool(false));
  for (int k = 0; k < CB_MAX_BALLS; k++)
    if (!V.m[k].id) ck_ground_set(V.m[k].gi, CLOTH_Y, false);
  /* ghosts: the merged-away marble slides into the survivor and shrinks */
  for (int k = 0; k < 8; k++) {
    ghost *gh = &V.gh[k];
    if (!gh->live) continue;
    gh->t += dt;
    float e = ease(gh->t / 0.22f);
    marble_view *to = slot_of(gh->into);
    float tx = to ? to->x : gh->x0, tz = to ? to->z : gh->z0;
    float sc = 1 - e;
    cw_node3d_set_position(gh->node, (t3_vec3){ gh->x0 + (tx - gh->x0) * e, ball_y() * fmaxf(sc, 0.05f), gh->z0 + (tz - gh->z0) * e });
    cw_node3d_set_scale(gh->node, (t3_vec3){ fmaxf(sc, 0.01f), fmaxf(sc, 0.01f), fmaxf(sc, 0.01f) });
    cw_node_set(gh->node, "visible", cw_val_bool(gh->t < 0.22f));
    if (gh->t >= 0.22f) gh->live = false;
  }
  /* the merge lights: a swell (0.12 s) and a long fade (0.9 s); nothing flashes */
  V.glow_now = 0;
  for (int k = 0; k < 4; k++) {
    glow *l = &V.gl[k];
    if (!l->live) continue;
    l->t += dt;
    float a = l->t < 0.12f ? ease(l->t / 0.12f) : 1 - ease((l->t - 0.12f) / 0.9f);
    if (l->t > 1.02f) l->live = false, a = 0;
    float en = a * l->power;
    V.glow_now = fmaxf(V.glow_now, en);
    cw_node_set(l->light, "energy", cw_val_float(en * 2.2f));
    cw_node_set(l->light, "color", cw_val_color(l->rgb[0], l->rgb[1], l->rgb[2], 1));
  }
  if (V.flood >= 0) {
    V.flood += dt;
    float a = V.flood < 0.5f ? ease(V.flood / 0.5f) : 1 - ease((V.flood - 0.5f) / 2.0f);
    if (V.flood > 2.5f) V.flood = -1, a = 0;
    cw_node_set(V.flood_light, "energy", cw_val_float(a * 6.0f));
    cw_node_set(V.flood_light, "color", cw_val_color(1.0f, 0.62f, 0.78f, 1));
    V.glow_now = fmaxf(V.glow_now, a);
  }
  /* the cue: behind the launcher marble while the player aims, then its follow-through */
  bool aiming = show_cue && g->phase == CB_AIM && g->cue >= 0 && (g->pad_used || g->shot.dragging);
  if (aiming) {
    V.strike_t = -1;
    const cb_ball *c = &g->b[g->cue];
    double a = g->shot.angle, back = CB_BALL_R * 1.4 + g->shot.pull * 0.5;
    t3_vec3 tip = { M(c->x - cos(a) * back), ball_y(), M(c->z - sin(a) * back) };
    float elev = 0.10f;
    ck_cue_clear(&tip, (float)cos(a), (float)sin(a), M(CB_W), M(CB_H), M(CB_BALL_R * 1.32 + 8) + 0.02f, &elev);
    ck_cue_pose(&V.cue, tip, (float)cos(a), (float)sin(a), elev, g->shot.pull / fmax(1, g->shot.pull_max), true);
    V.cue_shown = true;
  } else if (V.strike_t >= 0 && V.strike_t < 0.9f) {
    V.strike_t += dt;
    double a = V.strike_angle;
    double back0 = CB_BALL_R * 1.4 + V.strike_power * g->shot.pull_max * 0.5, back1 = CB_BALL_R + 3;
    double back = back0 + (back1 - back0) * ease(V.strike_t / 0.07f);
    t3_vec3 tip = { V.strike_from.x - (float)cos(a) * M(back), ball_y(), V.strike_from.z - (float)sin(a) * M(back) };
    float elev = 0.10f;
    ck_cue_clear(&tip, (float)cos(a), (float)sin(a), M(CB_W), M(CB_H), M(CB_BALL_R * 1.32 + 8) + 0.02f, &elev);
    ck_cue_pose(&V.cue, tip, (float)cos(a), (float)sin(a), elev, (float)V.strike_power, true);
    V.cue_shown = true;
  } else {
    ck_cue_pose(&V.cue, (t3_vec3){ 0, 0, 0 }, 1, 0, 0, 0, false);
    V.cue_shown = false;
  }
}

bool cb_view_to_canvas(float w, float h, double x, double z, float *cx, float *cy) {
  return ck_to_canvas(V.camera, w, h, (t3_vec3){ M(x), ball_y(), M(z) }, cx, cy);
}

bool cb_view_from_canvas(float w, float h, float cx, float cy, double *x, double *z) {
  float wx, wz;
  if (!ck_from_canvas(V.camera, w, h, cx, cy, ball_y(), &wx, &wz)) return false;
  *x = wx / VS, *z = wz / VS;
  return true;
}

double cb_view_pull_max(float w, float h) {
  float rx, ry, mx, my;
  if (!cb_view_to_canvas(w, h, CB_W, 0, &rx, &ry) || !cb_view_to_canvas(w, h, 0, 0, &mx, &my)) return CB_W;
  double per = fabs(rx - mx) / CB_W;
  if (per < 1e-4) return CB_W;
  return fmax(200, fmax(0, w - rx) / per);
}
