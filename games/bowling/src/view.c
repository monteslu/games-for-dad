/* bowling's view (view.h). Lengths are the simulation's px (bowl.h) until the last moment, VW() turns them into render
 * units, so every number here reads against the original's. */
#include "view.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "cartwheel/core.h"
#include "cartwheel/math.h"
#include "bowl.h"
#include "geo.h"
#include "tex.h"

/* the gutters, capping and kickbacks, as sim.c builds them */
#define GW BW_GUT_W
#define G_R BW_GUT_R
#define G_DEPTH BW_GUT_DEPTH
#define CAP_H BW_CAP_H
#define CAP_X (BW_LANE_W * 0.5f + GW)          /* the capping's inner face */
#define CAP_W BW_CAP_W
#define KICK_H 210.0f                           /* drawn lower than sim.c's 380 so they never wall off the racks beside ours */
#define KICK_NEAR_H 100.0f                      /* drawn lower on the camera's side (under a pin's height), so it never hides the rack */
#define KICK_Z0 (BW_PIN_ROW_Z - 150.0f)
#define PIT_Z1 (BW_DECK_END_Z + BW_PIT_LEN)
#define PITCH ((CAP_X + CAP_W) * 2.0f)          /* one lane to the next */
#define APPROACH_Z0 (-880.0f)
#define MASK_Z 4200.0f                          /* the masking panels' face */
#define MASK_Y0 560.0f
#define MASK_Y1 900.0f
#define NEIGHBOURS 5                            /* lanes beside ours: -1, +1 .. +4 */
static const int NB[NEIGHBOURS] = { -1, 1, 2, 3, 4 };

#define SWEEP_UP 420.0f
#define SWEEP_DOWN 26.0f
#define TABLE_UP 520.0f
#define TABLE_DOWN (BW_PIN_H + 6.0f)

static struct {
  cw_node root, alley;
  int step;
  cw_node ball, pins[10], sweep, table, rake;
  cw_node deck_light, glow_light, lamps[3];
  t3_geometry *pin_geo;
  t3_material *pin_mat;
  float glow, glow_target, glow_kind;
  float t;
  /* the grounding gate (view_ground): every placed prop's gap to what it stands on, px; BOWLING_GROUND_RAISE lifts
   * our lane's props (its control) */
  float raise_px;
  struct { const char *what; float gap; } ground[64];
  int nground;
  cw_node ret;
  float ret_x, ret_z1, ret_w;
  bool hide;
  /* BOWLING_PIN_SOLO (the solid-pin check, tests/bowling-pin-solid.mjs): the head pin alone, every other pin of ours
   * and the neighbours' racks hidden */
  bool solo;
  /* BOWLING_PIN_LOOK_OLD (the solid-pin check's control): the pins, their lamp and the probes as the port had them
   * before: the lamp straight over the deck, the pins in the lane probe's capture */
  bool old_look;
  /* BOWLING_PIN_UNCAPTURED (the same check's reference): no reflection probe captures a pin */
  bool uncaptured;
  cw_node nb_pins;
} V;

static void ground_add(const char *what, float gap) {
  if (V.nground < 64) V.ground[V.nground].what = what, V.ground[V.nground].gap = gap, V.nground++;
}

static t3_vec3 P3(float x, float y, float z) { return (t3_vec3){ VW(x), VW(y), VW(z) }; }

static t3_texture *texture(uint8_t *px, int w, int h, bool repeat) {
  t3_texture *t = t3_texture_new(w, h, px);
  free(px);
  t->color_space = T3_SRGB_COLOR_SPACE;
  t->anisotropy = 8;
  t->generate_mipmaps = true;
  if (repeat) t->wrap_s = t->wrap_t = T3_REPEAT;
  return t;
}

static t3_material *standard(float r, float g, float b, float rough, float metal) {
  t3_material *m = t3_mesh_standard_material_new(0xffffff);
  m->color = (t3_color){ r, g, b }, m->roughness = rough, m->metalness = metal;
  return m;
}
/* lacquer: a clear coat over a colour or a map */
static t3_material *lacquer(t3_texture *map, float r, float g, float b, float rough, float coat, float coat_rough) {
  t3_material *m = t3_mesh_physical_material_new(0xffffff);
  m->color = (t3_color){ r, g, b }, m->roughness = rough, m->metalness = 0;
  m->clearcoat = coat, m->clearcoat_roughness = coat_rough;
  if (map) t3_material_set_map(m, map), t3_release(map);
  return m;
}

/* a node holding one mesh (the node owns it; the mesh keeps the geometry and material) */
static cw_node piece(cw_node parent, const char *name, t3_geometry *g, t3_material *m, bool cast, bool receive) {
  cw_node n = cw_node_new("Node3D", name);
  cw_node_add_child(parent, n);
  t3_object *grp = t3_group_new();
  t3_mesh *mesh = t3_mesh_new(g, m);
  mesh->base.cast_shadow = cast, mesh->base.receive_shadow = receive;
  t3_object_add(grp, mesh);
  cw_node3d_set_object(n, grp);
  t3_release(mesh), t3_release(grp), t3_release(g), t3_release(m);
  return n;
}

static cw_node spot(cw_node parent, const char *name, t3_vec3 at, t3_vec3 aim, t3_color c, float energy, float angle, float penumbra, bool shadow) {
  cw_node l = cw_node_new("SpotLight3D", name);
  cw_node_add_child(parent, l);
  cw_node3d_set_position(l, at);
  cw_node3d_look_at(l, aim, (t3_vec3){ 0, 0, 1 });
  cw_node_set(l, "color", cw_val_color(c.r, c.g, c.b, 1));
  cw_node_set(l, "energy", cw_val_float(energy));
  cw_node_set(l, "angle", cw_val_float(angle));
  cw_node_set(l, "penumbra", cw_val_float(penumbra));
  cw_node_set(l, "decay", cw_val_float(2));
  cw_node_set(l, "range", cw_val_float(VW(3600)));
  if (shadow) {
    cw_node_set(l, "shadow", cw_val_bool(true));
    cw_node_set(l, "shadow_size", cw_val_int(2048));
    cw_node_set(l, "shadow_bias", cw_val_float(getenv("BOWLING_SHADOW_BIAS") ? (float)atof(getenv("BOWLING_SHADOW_BIAS")) : 0.0f));
    cw_node_set(l, "shadow_normal_bias", cw_val_float(getenv("BOWLING_SHADOW_NORMAL_BIAS") ? (float)atof(getenv("BOWLING_SHADOW_NORMAL_BIAS")) : 0.0f));
  }
  return l;
}

/* ── the pieces ────────────────────────────────────────────────────────── */

/* the pin's lathe: the profile (tex.c) resampled evenly in height, so the texture's rows are heights; a flat base */
static t3_geometry *pin_geometry(void) {
  enum { N = 160 };
  t3_vec2 pts[N + 1];
  pts[0] = (t3_vec2){ 0, VW(-BW_PIN_H * 0.5f) };
  for (int i = 0; i < N; i++) {
    float h = (float)i / (float)(N - 1);
    int k = 0;
    while (k < BW_PIN_PROFILE_N - 2 && bw_pin_profile[k + 1][0] < h) k++;
    float h0 = bw_pin_profile[k][0], h1 = bw_pin_profile[k + 1][0];
    float f = h1 > h0 ? (h - h0) / (h1 - h0) : 0;
    /* Catmull-Rom through the profile's points: a smooth turned shape */
    float p0 = bw_pin_profile[k > 0 ? k - 1 : 0][1], p1 = bw_pin_profile[k][1], p2 = bw_pin_profile[k + 1][1];
    float p3 = bw_pin_profile[k + 2 < BW_PIN_PROFILE_N ? k + 2 : BW_PIN_PROFILE_N - 1][1];
    float r = 0.5f * (2 * p1 + (-p0 + p2) * f + (2 * p0 - 5 * p1 + 4 * p2 - p3) * f * f + (-p0 + 3 * p1 - 3 * p2 + p3) * f * f * f);
    if (i == N - 1) r = 0;
    /* the crown: round the last stretch off as a dome */
    if (h > 0.95f) r = fminf(r, 0.535f * sqrtf(fmaxf(0, 1 - powf((h - 0.92f) / 0.08f, 2))));
    pts[i + 1] = (t3_vec2){ VW(fmaxf(r, 0) * BW_PIN_R), VW((h - 0.5f) * BW_PIN_H) };
  }
  return t3_lathe_geometry_new(pts, N + 1, 40, 0, 6.2831853f);
}

/* one lane's fixed parts, x0 its centre: the boards, the gutters, the capping either side, the kickbacks, the pit */
static void lane_module(cw_node parent, float x0, bool ours, t3_material *lane_m, t3_material *app_m, t3_material *gut_m, t3_material *cap_m,
                        t3_material *kick_m, t3_material *pit_m, t3_material *curtain_m, t3_material *trim_m) {
  (void)ours;
  /* the boards */
  {
    gb b = { 0 };
    float hx = BW_LANE_W * 0.5f;
    float p[4][3] = { { VW(x0 - hx), 0, VW(BW_FOUL_Z) }, { VW(x0 - hx), 0, VW(BW_LANE_LEN) }, { VW(x0 + hx), 0, VW(BW_LANE_LEN) }, { VW(x0 + hx), 0, VW(BW_FOUL_Z) } };
    float uv[4][2] = { { 0, 1 }, { 0, 0 }, { 1, 0 }, { 1, 1 } };
    gb_quad(&b, p, uv);
    t3_retain(lane_m);
    piece(parent, "Lane", gb_geometry(&b), lane_m, false, true);
  }
  /* the approach, under the gutters' ends too */
  {
    gb b = { 0 };
    float hx = CAP_X + CAP_W;
    float p[4][3] = { { VW(x0 - hx), 0, VW(APPROACH_Z0) }, { VW(x0 - hx), 0, VW(BW_FOUL_Z) }, { VW(x0 + hx), 0, VW(BW_FOUL_Z) }, { VW(x0 + hx), 0, VW(APPROACH_Z0) } };
    float uv[4][2] = { { 0, 0 }, { 0, 1 }, { 1, 1 }, { 1, 0 } };
    gb_quad(&b, p, uv);
    t3_retain(app_m);
    piece(parent, "Approach", gb_geometry(&b), app_m, false, true);
  }
  /* the gutters: the channel sim.c builds, from the foul line to the deck's end */
  {
    gb b = { 0 };
    float half_span = asinf((GW * 0.5f) / G_R);
    for (int s = -1; s <= 1; s += 2) {
      float cx = x0 + (float)s * (BW_LANE_W * 0.5f + GW * 0.5f);
      gb_channel(&b, VW(cx), VW(G_R - G_DEPTH), VW(G_R), -half_span, half_span, VW(BW_FOUL_Z), VW(BW_LANE_LEN), 18, 12);
    }
    t3_retain(gut_m);
    piece(parent, "Gutters", gb_geometry(&b), gut_m, false, true);
  }
  /* the capping beside each gutter, and its bright trim along the top */
  {
    gb b = { 0 }, t = { 0 };
    float z0 = BW_FOUL_Z, z1 = KICK_Z0;
    for (int s = -1; s <= 1; s += 2) {
      float cx = x0 + (float)s * (CAP_X + CAP_W * 0.5f);
      gb_box(&b, VW(cx), VW((CAP_H - G_DEPTH - 12) * 0.5f), VW((z0 + z1) * 0.5f), VW(CAP_W * 0.5f), VW((CAP_H + G_DEPTH + 12) * 0.5f), VW((z1 - z0) * 0.5f), 0);
      gb_box(&t, VW(cx), VW(CAP_H + 1.5f), VW((z0 + z1) * 0.5f), VW(CAP_W * 0.5f - 2), VW(1.5f), VW((z1 - z0) * 0.5f), 0);
    }
    t3_retain(cap_m), t3_retain(trim_m);
    piece(parent, "Capping", gb_geometry(&b), cap_m, true, true);
    piece(parent, "CappingTrim", gb_geometry(&t), trim_m, false, true);
  }
  /* the kickbacks beside the deck and the pit (the pair between our lane and the camera is drawn low, and so is every
   * lane's on the camera's side) */
  {
    gb b = { 0 };
    for (int s = -1; s <= 1; s += 2) {
      float cx = x0 + (float)s * (CAP_X + CAP_W * 0.5f);
      float h = (s < 0 || (cx < 0 && cx > -PITCH)) ? KICK_NEAR_H : KICK_H;
      gb_box(&b, VW(cx), VW((h - BW_PIT_DEPTH) * 0.5f), VW((KICK_Z0 + PIT_Z1) * 0.5f), VW(CAP_W * 0.5f), VW((h + BW_PIT_DEPTH) * 0.5f), VW((PIT_Z1 - KICK_Z0) * 0.5f), 0);
    }
    t3_retain(kick_m);
    piece(parent, "Kickbacks", gb_geometry(&b), kick_m, true, true);
  }
  /* the pit: its floor, the deck's end face, the gutters' ends, and the curtain at the back */
  {
    gb b = { 0 };
    gb_box(&b, VW(x0), VW(-BW_PIT_DEPTH - 10), VW((BW_LANE_LEN + PIT_Z1) * 0.5f), VW(CAP_X), VW(10), VW((PIT_Z1 - BW_LANE_LEN) * 0.5f), 0);
    gb_box(&b, VW(x0), VW(-BW_PIT_DEPTH * 0.5f), VW(BW_LANE_LEN + 4), VW(CAP_X), VW(BW_PIT_DEPTH * 0.5f), VW(4), 0);
    t3_retain(pit_m);
    piece(parent, "Pit", gb_geometry(&b), pit_m, false, true);
    gb c = { 0 };
    gb_box(&c, VW(x0), VW((MASK_Y1 - BW_PIT_DEPTH) * 0.5f), VW(PIT_Z1 + 10), VW(CAP_X + CAP_W), VW((MASK_Y1 + BW_PIT_DEPTH) * 0.5f), VW(10), 0);
    t3_retain(curtain_m);
    piece(parent, "Curtain", gb_geometry(&c), curtain_m, false, true);
  }
}

/* the masking panel over a lane's deck, its art lit from inside, and the light bar under it */
static void masking(cw_node parent, float x0, int style, t3_material *box_m, t3_material *bar_m) {
  float hx = CAP_X + CAP_W;
  gb b = { 0 };
  gb_box(&b, VW(x0), VW((MASK_Y0 + MASK_Y1) * 0.5f), VW(MASK_Z + 40), VW(hx), VW((MASK_Y1 - MASK_Y0) * 0.5f), VW(40), 0);
  t3_retain(box_m);
  piece(parent, "MaskingBox", gb_geometry(&b), box_m, false, true);
  gb f = { 0 };
  float p[4][3] = { { VW(x0 + hx - 6), VW(MASK_Y0 + 6), VW(MASK_Z - 1) }, { VW(x0 + hx - 6), VW(MASK_Y1 - 6), VW(MASK_Z - 1) },
                    { VW(x0 - hx + 6), VW(MASK_Y1 - 6), VW(MASK_Z - 1) }, { VW(x0 - hx + 6), VW(MASK_Y0 + 6), VW(MASK_Z - 1) } };
  float uv[4][2] = { { 1, 1 }, { 1, 0 }, { 0, 0 }, { 0, 1 } };
  gb_quad(&f, p, uv);
  t3_texture *art = texture(bw_tex_panel(style), BW_PANEL_TEX_W, BW_PANEL_TEX_H, false);
  t3_material *m = standard(0.02f, 0.02f, 0.02f, 0.4f, 0);
  m->emissive = (t3_color){ 1, 1, 1 }, m->emissive_intensity = 1.6f;
  t3_material_set_texture(m, T3_EMISSIVE_MAP, art);
  t3_release(art);
  piece(parent, "MaskingArt", gb_geometry(&f), m, false, false);
  /* the light bar under the panel, tucked under its overhang (seen from above it is hidden; it lights the deck) */
  gb l = { 0 };
  gb_box(&l, VW(x0), VW(MASK_Y0 - 4), VW(MASK_Z + 40), VW(hx - 30), VW(3), VW(10), 0);
  t3_retain(bar_m);
  piece(parent, "LightBar", gb_geometry(&l), bar_m, false, false);
}

/* a ball return on the approach between two lanes, with house balls on its rack. Everything stands on what is under
 * it (the grounding gate, tests/bowling-ground.mjs, reads the gaps view_ground() reports): the base on the approach,
 * the rails on the base's top, the balls on the rails, the hood on the base */
#define BR_BASE_H 120.0f
#define BR_RAIL_R 5.0f
#define BR_RAIL_X 30.0f
static void ball_return(cw_node parent, float x, int first_style, t3_material *hood_m, t3_material *rail_m, bool ours) {
  gb b = { 0 };
  const float z0 = -760, z1 = -120, w = 60, lift = ours ? V.raise_px : 0;
  gb_box(&b, VW(x), VW(BR_BASE_H * 0.5f + lift), VW((z0 + z1) * 0.5f), VW(w), VW(BR_BASE_H * 0.5f), VW((z1 - z0) * 0.5f), 0);
  /* the hood over the ball's way out, at the bowler's end, standing on the base */
  gb_box(&b, VW(x), VW(BR_BASE_H + 40 + lift), VW(z1 - 130), VW(w - 4), VW(40), VW(130), 0);
  t3_retain(hood_m);
  cw_node base = piece(parent, "BallReturn", gb_geometry(&b), hood_m, true, true);
  if (ours) V.ret = base, V.ret_x = x, V.ret_z1 = z1, V.ret_w = w;
  ground_add("ball return base", lift);
  gb r = { 0 };
  const float ry = BR_BASE_H + BR_RAIL_R + lift; /* the rails lie on the base's top */
  for (int s = -1; s <= 1; s += 2) {
    float rail[2][3] = { { VW(x + s * BR_RAIL_X), VW(ry), VW(z0 + 20) }, { VW(x + s * BR_RAIL_X), VW(ry), VW(z1 - 280) } };
    gb_tube(&r, (const float (*)[3])rail, 2, VW(BR_RAIL_R), 10);
  }
  t3_retain(rail_m);
  piece(parent, "Rails", gb_geometry(&r), rail_m, true, true);
  ground_add("rails on the base", (ry - BR_RAIL_R) - (BR_BASE_H + lift));
  /* a ball resting on the two rails: its centre where its surface meets the rails' tops' inner edges */
  float d = BR_RAIL_X, rr = BW_BALL_R + BR_RAIL_R;
  float cy = ry + sqrtf(rr * rr - d * d);
  for (int i = 0; i < 3; i++) {
    t3_texture *tx = texture(bw_tex_ball(1 + (first_style + i) % 4), BW_BALL_TEX_W, BW_BALL_TEX_H, false);
    t3_material *m = lacquer(tx, 1, 1, 1, 0.14f, 1, 0.03f);
    cw_node n = piece(parent, "HouseBall", t3_sphere_geometry_new(VW(BW_BALL_R), 48, 32), m, true, true);
    cw_node3d_set_position(n, P3(x, cy, z0 + 70 + (float)i * (BW_BALL_R * 2 + 6)));
    cw_node3d_set_rotation(n, (t3_vec3){ 0.3f * (float)i, 1.7f * (float)i + 0.5f, 0.2f });
    /* the gap between the ball and a rail, along the line between their centres */
    ground_add("house ball on the rails", sqrtf(d * d + (cy - ry) * (cy - ry)) - rr);
  }
}

/* ── building ──────────────────────────────────────────────────────────── */

void view_init(cw_node root) {
  memset(&V, 0, sizeof V);
  V.root = root;
}

static t3_material *M_lane, *M_app, *M_gut, *M_cap, *M_kick, *M_pit, *M_curtain, *M_trim, *M_maskbox, *M_bar, *M_hood, *M_rail;

bool view_build_step(void) {
  switch (V.step++) {
  case 0:
    V.alley = cw_node_new("Node3D", "Alley");
    cw_node_add_child(V.root, V.alley);
    M_lane = lacquer(texture(bw_tex_lane(), BW_LANE_TEX_W, BW_LANE_TEX_H, false), 1, 1, 1, 0.24f, 0.8f, 0.16f);
    return false;
  case 1:
    M_app = lacquer(texture(bw_tex_approach(), BW_APPROACH_TEX_W, BW_APPROACH_TEX_H, false), 1, 1, 1, 0.5f, 0.35f, 0.3f);
    /* the gutters: brushed aluminium, streaked along their run (the streaks vary its tint and roughness), so the lamps
     * and the lit lane spread along them as bright lines; the capping: a lacquered composite in teal with a satin coat;
     * the kickbacks: walnut-stained panels */
    {
      M_gut = standard(0.62f, 0.63f, 0.66f, 1, 1);
      t3_texture *tint = texture(bw_tex_brushed(false), BW_BRUSHED_TEX, BW_BRUSHED_TEX, true);
      t3_material_set_map(M_gut, tint), t3_release(tint);
      uint8_t *rp = bw_tex_brushed(true);
      t3_texture *rt = t3_texture_new(BW_BRUSHED_TEX, BW_BRUSHED_TEX, rp); /* linear: a roughness, not a colour */
      free(rp);
      rt->wrap_s = rt->wrap_t = T3_REPEAT, rt->anisotropy = 8, rt->generate_mipmaps = true;
      t3_material_set_texture(M_gut, T3_ROUGHNESS_MAP, rt), t3_release(rt);
    }
    M_cap = lacquer(NULL, 0.05f, 0.30f, 0.33f, 0.38f, 0.7f, 0.12f);
    M_kick = lacquer(texture(bw_tex_kick(), BW_KICK_TEX_W, BW_KICK_TEX_H, false), 0.42f, 0.26f, 0.18f, 0.5f, 0.3f, 0.45f);
    /* the pit: black cushioning that takes no highlight (the pin light shines into it from in front of the rack) */
    M_pit = t3_mesh_physical_material_new(0xffffff);
    M_pit->color = (t3_color){ 0.006f, 0.006f, 0.007f }, M_pit->roughness = 1, M_pit->specular_intensity = 0;
    M_curtain = t3_mesh_physical_material_new(0xffffff);
    M_curtain->color = (t3_color){ 0.008f, 0.008f, 0.01f }, M_curtain->roughness = 1, M_curtain->sheen = 1;
    M_curtain->sheen_color = (t3_color){ 0.08f, 0.06f, 0.1f }, M_curtain->sheen_roughness = 0.5f;
    /* the capping's edge: brushed steel, rough enough that a lamp spreads along it instead of burning a point */
    M_trim = standard(0.55f, 0.55f, 0.56f, 0.5f, 1);
    M_maskbox = standard(0.10f, 0.09f, 0.12f, 0.6f, 0);
    M_bar = standard(0.1f, 0.1f, 0.1f, 0.5f, 0);
    M_bar->emissive = (t3_color){ 1.0f, 0.92f, 0.8f }, M_bar->emissive_intensity = 1.5f;
    M_hood = lacquer(NULL, 0.10f, 0.03f, 0.06f, 0.3f, 1, 0.05f);
    M_rail = standard(0.85f, 0.85f, 0.88f, 0.15f, 1);
    return false;
  case 2: {
    view_ground_setup();
    /* our lane, and the lanes beside it */
    lane_module(V.alley, 0, true, M_lane, M_app, M_gut, M_cap, M_kick, M_pit, M_curtain, M_trim);
    for (int k = 0; k < NEIGHBOURS; k++)
      lane_module(V.alley, PITCH * (float)NB[k], false, M_lane, M_app, M_gut, M_cap, M_kick, M_pit, M_curtain, M_trim);
    return false;
  }
  case 3: {
    /* the masking panels, the ball returns, the carpet */
    masking(V.alley, 0, 0, M_maskbox, M_bar);
    for (int k = 0; k < NEIGHBOURS; k++) masking(V.alley, PITCH * (float)NB[k], (NB[k] + 3) % 3, M_maskbox, M_bar);
    return false;
  }
  case 4: {
    ball_return(V.alley, PITCH * 0.5f, 0, M_hood, M_rail, true);
    ball_return(V.alley, PITCH * 2.5f, 2, M_hood, M_rail, false);
    ball_return(V.alley, -PITCH * 1.5f, 1, M_hood, M_rail, false);
    t3_texture *ct = texture(bw_tex_carpet(), BW_CARPET_TEX, BW_CARPET_TEX, true);
    ct->repeat = (t3_vec2){ 60, 14 };
    t3_material *cm = standard(1, 1, 1, 1, 0);
    t3_material_set_map(cm, ct), t3_release(ct);
    gb b = { 0 };
    float p[4][3] = { { VW(-PITCH * 3), VW(-2), VW(-5000) }, { VW(-PITCH * 3), VW(-2), VW(APPROACH_Z0) }, { VW(PITCH * 6), VW(-2), VW(APPROACH_Z0) }, { VW(PITCH * 6), VW(-2), VW(-5000) } };
    float uv[4][2] = { { 0, 0 }, { 0, 1 }, { 1, 1 }, { 1, 0 } };
    gb_quad(&b, p, uv);
    piece(V.alley, "Carpet", gb_geometry(&b), cm, false, true);
    /* the ceiling over the lanes (dark acoustic tile) and its lamps: warm panels over each lane, on layer bit 8,
     * which only the reflection probes draw: the lacquer, the gutters and the capping reflect a lit room, not the dark,
     * and the camera, whose aiming view stands higher than a real ceiling would be, looks straight through it. Neither
     * casts a shadow (the lane lamps hang under them). */
    gb c = { 0 }, f = { 0 };
    gb_box(&c, VW(PITCH * 1.5f), VW(1810), VW(1200), VW(PITCH * 4.5f), VW(10), VW(3600), 0);
    for (int k = -1; k <= 4; k++)
      for (int j = 0; j < 5; j++) gb_box(&f, VW(PITCH * (float)k), VW(1795), VW(500 + 900 * (float)j), VW(70), VW(5), VW(160), 0);
    cw_node ceil = piece(V.alley, "Ceiling", gb_geometry(&c), standard(0.05f, 0.045f, 0.05f, 0.95f, 0), false, false);
    cw_node_set(ceil, "layers", cw_val_int(8));
    t3_material *lm = standard(0.1f, 0.1f, 0.1f, 0.5f, 0);
    lm->emissive = (t3_color){ 1.0f, 0.88f, 0.72f }, lm->emissive_intensity = 6.0f;
    cw_node lamps = piece(V.alley, "CeilingLamps", gb_geometry(&f), lm, false, false);
    cw_node_set(lamps, "layers", cw_val_int(8));
    return false;
  }
  case 5: {
    /* the pins: ours, and the neighbours' racks standing (one instanced draw) */
    V.pin_geo = pin_geometry();
    /* BOWLING_PIN_STRIPES_LOW: the pin check's control, the stripes at the height the port first drew them (round the
     * belly, the texture read upside down) */
    /* hard-rock maple under a thick clear lacquer: a sharp coat over a satin white (BOWLING_PIN_LOOK_OLD: the pin check's
     * control, the pins as the port drew them before, see V.old_look) */
    V.pin_mat = V.old_look ? lacquer(texture(bw_tex_pin(getenv("BOWLING_PIN_STRIPES_LOW") != NULL), BW_PIN_TEX_W, BW_PIN_TEX_H, false), 1, 1, 1, 0.36f, 0.5f, 0.22f)
                           : lacquer(texture(bw_tex_pin(getenv("BOWLING_PIN_STRIPES_LOW") != NULL), BW_PIN_TEX_W, BW_PIN_TEX_H, false), 0.88f, 0.87f, 0.85f, 0.42f, 1.0f, 0.05f);
    /* the pins are on layer bit 4: the lane's probe sees them (the boards mirror the rack), the deck's probe does not
     * (a pin never reflects the pin behind it out of a capture taken in front of the rack) */
    const int pin_layers = V.old_look && !V.uncaptured ? 1 : 4;
    for (int i = 0; i < 10; i++) {
      t3_retain(V.pin_geo), t3_retain(V.pin_mat);
      V.pins[i] = piece(V.alley, "Pin", V.pin_geo, V.pin_mat, true, true);
      cw_node_set(V.pins[i], "layers", cw_val_int(pin_layers));
    }
    t3_instanced_mesh *im = t3_instanced_mesh_new(V.pin_geo, V.pin_mat, NEIGHBOURS * 10);
    for (int k = 0; k < NEIGHBOURS; k++)
      for (int i = 0; i < 10; i++) {
        float x, z;
        bw_pin_spot(i, &x, &z);
        t3_mat4 m;
        float yaw = (float)((k * 10 + i) * 37 % 100) * 0.0628f;
        t3_mat4_compose(&m, P3(x + PITCH * (float)NB[k], BW_PIN_H * 0.5f, z), (t3_quat){ 0, sinf(yaw * 0.5f), 0, cosf(yaw * 0.5f) }, (t3_vec3){ 1, 1, 1 });
        t3_instanced_mesh_set_matrix_at(im, k * 10 + i, &m);
        ground_add("neighbour pin on its deck", 0); /* stood at half its height: its base on the deck */
      }
    im->mesh.base.cast_shadow = true, im->mesh.base.receive_shadow = true;
    cw_node n = cw_node_new("Node3D", "NeighbourPins");
    cw_node_add_child(V.alley, n);
    cw_node_set(n, "layers", cw_val_int(pin_layers));
    V.nb_pins = n;
    t3_object *grp = t3_group_new();
    t3_object_add(grp, im);
    cw_node3d_set_object(n, grp);
    t3_release(im), t3_release(grp);
    return false;
  }
  case 6: {
    /* the ball: layer 2, so the lane's mirror (the probe) leaves it out */
    t3_material *bm = lacquer(texture(bw_tex_ball(0), BW_BALL_TEX_W, BW_BALL_TEX_H, false), 1, 1, 1, 0.10f, 1, 0.02f);
    V.ball = piece(V.alley, "Ball", t3_sphere_geometry_new(VW(BW_BALL_R), 64, 48), bm, true, true);
    cw_node_set(V.ball, "layers", cw_val_int(2));
    /* the pinsetter: the sweep, the setting table, the rake */
    gb s = { 0 };
    gb_box(&s, 0, 0, 0, VW(CAP_X - 4), VW(22), VW(8), 0);
    gb_box(&s, 0, VW(26), 0, VW(CAP_X - 4), VW(4), VW(10), 0);
    V.sweep = piece(V.alley, "Sweep", gb_geometry(&s), standard(0.75f, 0.75f, 0.78f, 0.25f, 1), true, true);
    gb t = { 0 };
    gb_box(&t, 0, 0, 0, VW(BW_LANE_W * 0.5f + 20), VW(6), VW(190), 0);
    for (int i = 0; i < 4; i++) gb_box(&t, VW(-160 + 106.0f * (float)i), VW(18), 0, VW(6), VW(12), VW(190), 0);
    V.table = piece(V.alley, "Table", gb_geometry(&t), standard(0.30f, 0.31f, 0.34f, 0.4f, 0.8f), true, true);
    gb r = { 0 };
    gb_box(&r, 0, 0, 0, VW(CAP_X - 4), VW(30), VW(10), 0);
    V.rake = piece(V.alley, "Rake", gb_geometry(&r), standard(0.06f, 0.06f, 0.07f, 0.5f, 0.4f), true, true);
    return false;
  }
  case 7: {
    /* the lamps over our lane (their shadows: the ball's and the pins'), the deck lamp under the masking panel, a
     * lamp over each lane beside ours, and the warm light that swells over the deck */
    const t3_color warm = { 1.0f, 0.90f, 0.78f };
    /* three.c lights a surface with eight spot lights at most, and the shadowed ones must be made first: four shadowed
     * (two lane lamps, the deck lamp, the lamp over the bowlers' end behind the ball returns, which throws their shadows
     * forward onto the approach), then four plain */
    for (int i = 0; i < 2; i++) {
      float z = 1000 + 1350 * (float)i;
      /* a cone that pools on our lane and its gutters and stops short of the next lane, whose lacquer would otherwise
       * mirror the lamp as a hot spot right under the camera */
      V.lamps[i] = spot(V.alley, "LaneLamp", P3(-120, 1500, z), P3(0, 0, z + 200), warm, 1500, 0.52f, 0.85f, true);
    }
    /* the pin light: over the lane in front of the rack, as an alley hangs it, so it lights the pins' faces down to
     * their bases (straight over the deck it lit only their heads: each pin's head shadowed its own neck and its belly
     * its lower half). High enough that the coat's highlight lands on the shoulder, not on the stripes; a little to the
     * right, so each back pin's shadow runs straight back from its base. A small normal bias keeps the shadow off the lit
     * side of the lathe's facets. */
    if (V.old_look) V.deck_light = spot(V.alley, "DeckLamp", P3(0, MASK_Y0 - 20, MASK_Z - 520), P3(0, 0, BW_PIN_ROW_Z + 120), (t3_color){ 1, 0.95f, 0.88f }, 700, 0.75f, 0.6f, true);
    else V.deck_light = spot(V.alley, "DeckLamp", P3(145, 780, BW_PIN_ROW_Z - 400), P3(0, 40, BW_PIN_ROW_Z + 130), (t3_color){ 1, 0.95f, 0.88f }, 1000, 0.5f, 0.6f, true);
    if (!V.old_look && !getenv("BOWLING_SHADOW_NORMAL_BIAS")) cw_node_set(V.deck_light, "shadow_normal_bias", cw_val_float(0.002f));
    spot(V.alley, "ApproachLamp", P3(PITCH * 0.5f, 1500, -1300), P3(PITCH * 0.3f, 0, 0), warm, 1500, 0.8f, 0.7f, true);
    /* the plain lamps light the lanes two and more away only: their cones stop short of our lane, so nothing of ours is
     * lit where its shadow should be (tests/bowling-ground.mjs) */
    static const int FAR[4] = { 2, 3, 4, -1 };
    for (int k = 0; k < 4; k++)
      spot(V.alley, "NeighbourLamp", P3(PITCH * (float)FAR[k], 1700, 2000), P3(PITCH * (float)FAR[k], 0, 2300), warm, 900, FAR[k] == -1 ? 0.24f : 0.45f, 0.6f, false);
    V.glow_light = cw_node_new("OmniLight3D", "DeckGlow");
    cw_node_add_child(V.alley, V.glow_light);
    cw_node3d_set_position(V.glow_light, P3(0, 300, BW_PIN_ROW_Z + 100));
    cw_node_set(V.glow_light, "color", cw_val_color(1, 0.7f, 0.35f, 1));
    cw_node_set(V.glow_light, "energy", cw_val_float(0));
    cw_node_set(V.glow_light, "range", cw_val_float(VW(1600)));
    cw_node_set(V.glow_light, "decay", cw_val_float(2));
    return true;
  }
  default: return true;
  }
}

/* ── every frame ───────────────────────────────────────────────────────── */

static void set_xform(cw_node n, cw_xform3 x) {
  cw_node3d_set_position(n, x.p);
  cw_node3d_set_quaternion(n, x.q);
}

/* the pinsetter's parts come down from out of frame: the higher they are in the cycle, the further above it they are
 * drawn (they rest out of sight, never hanging over the rack) */
static float lift_out(float y, float lo, float hi) {
  float k = (y - lo) / (hi - lo);
  k = k < 0 ? 0 : k > 1 ? 1 : k;
  return y + 1600 * k * k;
}

void view_sync(const bw_sim *s, float dt) {
  if (!cw_node_valid(V.ball)) return;
  V.t += dt;
  /* BOWLING_GROUND_RAISE (the grounding gate's control) draws them 5 cm up; BOWLING_GROUND_HIDE leaves them out (the
   * shadow check's reference picture) */
  cw_xform3 bx = cw_body3d_transform(s->ball);
  bx.p.y += VW(V.raise_px);
  set_xform(V.ball, bx);
  cw_node_set(V.ball, "visible", cw_val_bool(!V.hide));
  if (cw_node_valid(V.ret)) cw_node_set(V.ret, "visible", cw_val_bool(!V.hide));
  if (cw_node_valid(V.nb_pins)) cw_node_set(V.nb_pins, "visible", cw_val_bool(!V.solo));
  for (int i = 0; i < 10; i++) {
    const bw_pin *p = &s->pins[i];
    cw_node_set(V.pins[i], "visible", cw_val_bool(!p->parked && !V.hide && !(V.solo && i > 0)));
    if (!p->parked) {
      cw_xform3 x = cw_body3d_transform(p->body);
      x.p.y += VW(V.raise_px);
      set_xform(V.pins[i], x);
    }
  }
  float sy = lift_out(s->sweep_y, SWEEP_DOWN, SWEEP_UP);
  cw_node3d_set_position(V.sweep, P3(0, sy, BW_PIN_ROW_Z - 110));
  cw_node_set(V.sweep, "visible", cw_val_bool(s->cycling));
  float ty = lift_out(s->table_y, TABLE_DOWN, TABLE_UP + 1);
  cw_node3d_set_position(V.table, P3(0, ty + 6, BW_PIN_ROW_Z + 160));
  cw_node_set(V.table, "visible", cw_val_bool(s->cycling));
  cw_xform3 rx = cw_body3d_transform(s->rake);
  set_xform(V.rake, rx);
  cw_node_set(V.rake, "visible", cw_val_bool(rx.p.y < VW(800)));
  /* the celebration's light: swells over a third of a second, holds, then fades over two (never a flash) */
  if (V.glow_target > 0) {
    V.glow += dt / 0.35f;
    if (V.glow >= 1) V.glow = 1, V.glow_target = 0;
  } else if (V.glow > 0) V.glow = fmaxf(0, V.glow - dt / 2.2f);
  float k = V.glow * V.glow * (3 - 2 * V.glow);
  cw_node_set(V.glow_light, "energy", cw_val_float(k * (V.glow_kind > 1.5f ? 900.0f : 500.0f)));
}

void view_celebrate(int kind) {
  V.glow_target = 1, V.glow_kind = (float)kind;
}

/* A framing: the stretch of the lane from near_z to far_z fitted across the frame's width (with the original's slack),
 * seen from beside the lane on the bowler's left, tilted down by tilt degrees, the look-at point lifted by lift (as a
 * fraction of the original's 300 px at its distance) so the lane sits low in the frame, under the score sheet. */
typedef struct { float near_z, far_z, tilt, lift, cx; } framing;

#define CAM_FOV 42.0f
static const framing AIM_FRAME = { BW_FOUL_Z - 620, BW_BACK_ROW_Z, 52, 1, 0 };
/* the rack close up: from a little in front of the head pin to just past the back row, lower, so a standing pin reads as
 * standing and a falling one as falling, and still high enough to see the whole deck over the near kickback */
static const framing RACK_FRAME = { BW_PIN_ROW_Z - 460, BW_BACK_ROW_Z + 160, 40, 0.7f, -20 };

static float frame_dist(framing f) {
  float half_h = atanf(tanf(CAM_FOV * 0.5f * 3.14159265f / 180.0f) * (1920.0f / 1080.0f));
  float span = ((f.far_z - f.near_z) + 260) * 1.10f;
  return span * 0.5f / tanf(half_h) * cosf(f.tilt * 3.14159265f / 180.0f);
}

static void place(cw_node camera, framing f) {
  float tilt = f.tilt * 3.14159265f / 180.0f;
  float mid_z = (f.near_z + f.far_z) * 0.5f, dist = frame_dist(f);
  float tgt_y = BW_PIN_H * 0.5f;
  /* the original lifted its look-at 300 px at its framing's distance: the same angle at any distance */
  float lift = f.lift * 300.0f * dist / frame_dist(AIM_FRAME);
  cw_node3d_set_position(camera, P3(f.cx - dist, tgt_y + dist * tanf(tilt), mid_z));
  cw_node3d_look_at(camera, P3(f.cx, tgt_y + lift, mid_z), (t3_vec3){ 0, 1, 0 });
  cw_node_set(camera, "fov", cw_val_float(CAM_FOV));
}

static framing mix(framing a, framing b, float t) {
  return (framing){ a.near_z + (b.near_z - a.near_z) * t, a.far_z + (b.far_z - a.far_z) * t, a.tilt + (b.tilt - a.tilt) * t,
                    a.lift + (b.lift - a.lift) * t, a.cx + (b.cx - a.cx) * t };
}

static struct { framing now; float hold; bool was_rolling, set; } CAM;

void view_camera(cw_node camera) {
  CAM.now = AIM_FRAME, CAM.set = true;
  place(camera, AIM_FRAME);
}

void view_camera_update(cw_node camera, const bw_sim *s, float dt) {
  if (!CAM.set) CAM.now = AIM_FRAME, CAM.set = true;
  framing want = AIM_FRAME;
  float bx, by, bz;
  bw_sim_ball_pos(s, &bx, &by, &bz);
  if (s->rolling) {
    /* the camera rides with the ball and closes in on the rack as it arrives: half way down the run it starts to push
     * in, and by the head pin the rack fills the frame */
    float u = (bz - BW_FOUL_Z) / (BW_PIN_ROW_Z - BW_FOUL_Z);
    u = u < 0.25f ? 0 : u > 0.95f ? 1 : (u - 0.25f) / 0.70f;
    want = mix(AIM_FRAME, RACK_FRAME, u * u * (3 - 2 * u));
    /* the ball stays in the frame (a slow ball that stops short is still seen) */
    if (bz > -500 && bz < BW_PIN_ROW_Z && want.near_z > bz - 260) want.near_z = bz - 260;
    CAM.hold = 1.0f;
  } else if (CAM.hold > 0) {
    /* the count: hold on the rack a moment after the ball is counted, then ease back out for the next */
    CAM.hold -= dt;
    want = CAM.now;
  }
  float k = 1 - expf(-dt * (s->rolling ? 5.0f : 3.5f));
  CAM.now = mix(CAM.now, want, k);
  place(camera, CAM.now);
}

/* ── the grounding gate ─────────────────────────────────────────────────── */

static int ground_cam = -1;

void view_ground_setup(void) {
  if (ground_cam >= 0) return;
  V.raise_px = getenv("BOWLING_GROUND_RAISE") ? 0.05f * 90.0f : 0; /* 5 cm in render units */
  V.hide = getenv("BOWLING_GROUND_HIDE") != NULL;
  V.solo = getenv("BOWLING_PIN_SOLO") != NULL;
  V.old_look = getenv("BOWLING_PIN_LOOK_OLD") != NULL;
  V.uncaptured = getenv("BOWLING_PIN_UNCAPTURED") != NULL;
  if (V.uncaptured) {
    cw_node p = cw_node_get(V.root, "Probe");
    if (!cw_node_valid(p)) CW_FATAL("bowling: the scene has no Probe");
    cw_node_set(p, "cull_mask", cw_val_int(9));
  }
  if (V.old_look) {
    /* the control: the lane's probe as it was (its box over the rack too, captured 9.6 units in front of the head pin)
     * and no deck probe */
    cw_node p = cw_node_get(V.root, "Probe"), d = cw_node_get(V.root, "DeckProbe");
    if (!cw_node_valid(p) || !cw_node_valid(d)) CW_FATAL("bowling: the scene has no Probe or DeckProbe");
    cw_node_set(p, "position", cw_val_vec3(0, 4, 26));
    cw_node_set(p, "size", cw_val_vec3(16, 12, 64));
    cw_node_set(p, "origin_offset", cw_val_vec3(0, -2.5f, 6));
    cw_node_free(d);
  }
  ground_cam = getenv("BOWLING_GROUND_CAM") ? atoi(getenv("BOWLING_GROUND_CAM")) : 0;
}

int view_ground_cam(void) { return ground_cam < 0 ? 0 : ground_cam; }
float view_raise_px(void) { return V.raise_px; }
bool view_hidden_props(void) { return V.hide; }

float view_ground_worst(const bw_sim *s, int *n, const char **what) {
  float worst = 0;
  const char *w = "";
  int k = 0;
  for (int i = 0; i < V.nground; i++, k++)
    if (fabsf(V.ground[i].gap) > fabsf(worst)) worst = V.ground[i].gap, w = V.ground[i].what;
  /* the pins standing on the deck and the ball at the foul line, as drawn */
  for (int i = 0; i < 10; i++) {
    const bw_pin *p = &s->pins[i];
    if (p->parked || p->down || p->lifted) continue;
    cw_xform3 x = cw_body3d_transform(p->body);
    float uy = 1 - 2 * (x.q.x * x.q.x + x.q.z * x.q.z);
    if (uy < 0.999f) continue;
    float gap = x.p.y * BW_PPM - BW_PIN_H * 0.5f + V.raise_px;
    k++;
    if (fabsf(gap) > fabsf(worst)) worst = gap, w = "pin on the deck";
  }
  if (!s->rolling) {
    cw_xform3 b = cw_body3d_transform(s->ball);
    float gap = b.p.y * BW_PPM - BW_BALL_R + V.raise_px;
    k++;
    if (fabsf(gap) > fabsf(worst)) worst = gap, w = "ball on the approach";
  }
  *n = k, *what = w;
  return worst;
}

/* the low cameras: 1 behind the rack in the pit, looking back up the lane along the deck; 2 low on the lane beyond
 * the foul line, looking back at the ball and the ball return; 3 level with the head pin, in front of it, close (the
 * pin check, tests/bowling-pin.mjs) */
bool view_ground_camera(cw_node camera) {
  if (ground_cam <= 0) return false;
  if (ground_cam == 1) {
    cw_node3d_set_position(camera, P3(-60, 95, 4330));
    cw_node3d_look_at(camera, P3(0, 20, 3760), (t3_vec3){ 0, 1, 0 });
    cw_node_set(camera, "fov", cw_val_float(36));
  } else if (ground_cam == 3) {
    cw_node3d_set_position(camera, P3(0, BW_PIN_H * 0.5f, BW_PIN_ROW_Z - 700));
    cw_node3d_look_at(camera, P3(0, BW_PIN_H * 0.5f, BW_PIN_ROW_Z), (t3_vec3){ 0, 1, 0 });
    cw_node_set(camera, "fov", cw_val_float(14));
  } else {
    cw_node3d_set_position(camera, P3(150, 110, 1180));
    cw_node3d_look_at(camera, P3(150, 20, 0), (t3_vec3){ 0, 1, 0 });
    cw_node_set(camera, "fov", cw_val_float(40));
  }
  cw_node_set(camera, "near", cw_val_float(0.1f));
  return true;
}

/* the bases the shadow check measures under: the point of each base nearest the camera, in world px, and its radius.
 * Ten pins (cam 1), or the ball and the ball return's base (cam 2). */
int view_ground_bases(const bw_sim *s, float (*out)[4], int cap) {
  int n = 0;
  if (ground_cam == 1) {
    for (int i = 0; i < 10 && n < cap; i++) {
      cw_xform3 x = cw_body3d_transform(s->pins[i].body);
      float r = BW_PIN_R * 0.426f;
      out[n][0] = x.p.x * BW_PPM, out[n][1] = 0, out[n][2] = x.p.z * BW_PPM + r, out[n][3] = r, n++;
    }
  } else if (ground_cam == 2) {
    cw_xform3 b = cw_body3d_transform(s->ball);
    out[n][0] = b.p.x * BW_PPM, out[n][1] = 0, out[n][2] = b.p.z * BW_PPM + BW_BALL_R * 0.2f, out[n][3] = BW_BALL_R * 0.35f, n++;
    /* a flat base (no ground under it to see): its radius negative */
    if (n < cap) out[n][0] = V.ret_x, out[n][1] = 0, out[n][2] = V.ret_z1, out[n][3] = -V.ret_w, n++;
  } else if (ground_cam == 3 && cap >= 2) {
    /* the head pin's foot and crown on its axis: the pin check measures heights on the pin between them */
    cw_xform3 x = cw_body3d_transform(s->pins[0].body);
    float base = x.p.y * BW_PPM - BW_PIN_H * 0.5f;
    out[n][0] = x.p.x * BW_PPM, out[n][1] = base, out[n][2] = x.p.z * BW_PPM, out[n][3] = 1, n++;
    out[n][0] = x.p.x * BW_PPM, out[n][1] = base + BW_PIN_H, out[n][2] = x.p.z * BW_PPM, out[n][3] = 1, n++;
  }
  return n;
}
