/* Eight Ball's view (eb_view.h). Table px convert to metres at EB_PPM; the cloth's top is 10 px up (eb_table.c). */
#include "eb_view.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "ck_art.h"
#include "ck_view.h"
#include "eb_geom.h"

#define M(px) ((float)((px) / EB_PPM))
#define CLOTH_PX 10.0        /* the cloth's top */
#define CUSH_TOP_PX 44.0     /* the cushion's top (the physics cushion's height) */
#define CAP_PX 47.0          /* the rail cap's top */
#define RW_PX 66.0           /* the rail cap's width beyond the cushion */
#define HOLE_PX 47.0         /* the pocket's opening (EB_POCKET_R is the capture radius: 44) */
#define APRON_M 0.19f        /* the apron's depth under the cap */
#define TABLE_H_M 0.80f      /* the cloth over the floor */

/* the standard set (the original's balls.lua), sRGB */
static const float COLORS[9][3] = { { 0.94f, 0.92f, 0.86f }, { 0.98f, 0.80f, 0.09f }, { 0.09f, 0.24f, 0.78f }, { 0.88f, 0.11f, 0.11f }, { 0.38f, 0.11f, 0.56f },
                                    { 0.96f, 0.45f, 0.06f }, { 0.05f, 0.45f, 0.20f }, { 0.50f, 0.11f, 0.13f }, { 0.06f, 0.06f, 0.07f } };

typedef struct ball_view {
  cw_node node;
  bool was_pocketed;
  float drop_t;          /* seconds since it fell (the drop animation), < 0: resting */
  t3_vec3 from;          /* where it was when it fell */
  t3_quat rot;
  int pocket, slot;      /* the pocket it rests in, and its place there */
  bool hidden;
  int gi;                /* its entry in the grounding check */
  t3_material *mat;
} ball_view;

static struct {
  cw_node root, camera;
  ball_view b[16];
  cw_texture chip[16];
  ck_cue cue;
  bool cue_shown;
  float strike_t;        /* seconds since the last strike (the cue's follow-through), < 0 none */
  double strike_angle, strike_power;
  t3_vec3 strike_from;
  int in_pocket[6];
  int last_racks, last_shots;
  double cue_x, cue_z; /* where the cue ball stood before the strike */
} V;

static float cloth_y(void) { return M(CLOTH_PX); }
static float ball_y(void) { return M(CLOTH_PX + EB_BALL_R); }

static t3_material *cloth_mat(float rep) {
  t3_material *m = t3_mesh_physical_material_new(0xffffff);
  m->roughness = 0.92f, m->metalness = 0;
  m->sheen = 1.0f, m->sheen_roughness = 0.55f, m->sheen_color = (t3_color){ 0.10f, 0.30f, 0.16f };
  const float green[3] = { 0.010f, 0.105f, 0.038f };
  t3_material_set_map(m, ck_tex(ck_art_cloth(512, green, 0xc107u), 512, 512, true, true, rep, rep));
  t3_release(m->map);
  m->normal_map = ck_tex(ck_art_cloth_normal(256, 0xc108u), 256, 256, false, true, rep * 4, rep * 4);
  m->normal_scale = (t3_vec2){ 0.35f, 0.35f };
  return m;
}

static t3_material *mahogany(float rep_u, float rep_v) {
  const float red_brown[3] = { 0.085f, 0.022f, 0.011f };
  t3_material *m = ck_coat(1, 1, 1, 0.42f, 0.7f, 0.12f);
  t3_material_set_map(m, ck_tex(ck_art_wood(1024, 256, red_brown, 0.32f, 0, 0x3a40u), 1024, 256, true, true, rep_u, rep_v));
  t3_release(m->map);
  return m;
}

static void build_table(cw_node t) {
  const double W = EB_W, H = EB_H, R = EB_RAIL;
  float hx[6], hz[6];
  for (int i = 0; i < 6; i++) hx[i] = M(EB_POCKETS[i].x), hz[i] = M(EB_POCKETS[i].z);
  /* the bed's cloth, cut round the pockets */
  {
    t3_material *m = cloth_mat(1.0f);
    ck_piece(t, "Cloth", ck_holed_plane(M(-W - R), M(W + R), M(-H - R), M(H + R), cloth_y(), M(5), hx, hz, 6, M(HOLE_PX), 0, 0, 1.6f), m, false, true);
  }
  /* the cushions: rubber under cloth, their noses at ball height; each segment ends at its pockets' mouths */
  {
    const float prof[][2] = { { M(R), M(CLOTH_PX) }, { M(R), M(CUSH_TOP_PX) }, { M(2), M(40) }, { M(-2), M(31) }, { M(0), M(CLOTH_PX) } };
    double side_end = sqrt(HOLE_PX * HOLE_PX - 4.0 * 4.0), corner_end = HOLE_PX;
    struct { double a0, a1, at; float yaw; } seg[6] = {
      { side_end, W - corner_end, H, 0 }, { -(W - corner_end), -side_end, H, 0 },          /* the near long side (+z) */
      { side_end, W - corner_end, H, 3.14159265f }, { -(W - corner_end), -side_end, H, 3.14159265f }, /* the far side */
      { -(H - corner_end), H - corner_end, W, 1.5707963f }, { -(H - corner_end), H - corner_end, W, -1.5707963f },
    };
    for (int i = 0; i < 6; i++) {
      t3_material *m = cloth_mat(1.0f);
      cw_node n = ck_piece(t, "Cushion", ck_prism(prof, 5, M(seg[i].a0), M(seg[i].a1), 1.6f), m, true, true);
      float yaw = seg[i].yaw;
      /* the profile's +z faces out: place the nose line on the cushion's edge of the bed */
      t3_vec3 at = { 0, 0, M(seg[i].at) };
      if (fabsf(yaw - 3.14159265f) < 0.01f) at = (t3_vec3){ 0, 0, -M(seg[i].at) };
      else if (yaw > 1) at = (t3_vec3){ M(seg[i].at), 0, 0 };
      else if (yaw < -1) at = (t3_vec3){ -M(seg[i].at), 0, 0 };
      cw_node3d_set_position(n, at);
      cw_node3d_set_rotation(n, (t3_vec3){ 0, yaw, 0 });
    }
  }
  /* the rail cap: lacquered mahogany, four strips round the cushions, holed at the pockets */
  {
    double ox = W + R + RW_PX, oz = H + R + RW_PX;
    struct { double x0, x1, z0, z1; } st[4] = { { -ox, ox, -oz, -(H + R) }, { -ox, ox, H + R, oz }, { -ox, -(W + R), -(H + R), H + R }, { W + R, ox, -(H + R), H + R } };
    for (int i = 0; i < 4; i++) {
      t3_material *m = mahogany(1, 1);
      ck_piece(t, "RailCap", ck_holed_plane(M(st[i].x0), M(st[i].x1), M(st[i].z0), M(st[i].z1), M(CAP_PX), M(4), hx, hz, 6, M(HOLE_PX), 0, 0, 0.55f), m, true, true);
    }
    float top = M(CAP_PX);
    const float edge[][2] = { { 0, top - APRON_M }, { 0.010f, top - APRON_M }, { 0.010f, top - 0.012f }, { 0.004f, top - 0.002f }, { -0.008f, top }, { -0.008f, top - APRON_M } };
    struct { float len, at; float yaw; } ap[4] = { { M(ox * 2), M(oz), 0 }, { M(ox * 2), M(oz), 3.14159265f }, { M(oz * 2), M(ox), 1.5707963f }, { M(oz * 2), M(ox), -1.5707963f } };
    for (int i = 0; i < 4; i++) {
      cw_node n = ck_piece(t, "Apron", ck_prism(edge, 6, -ap[i].len / 2 - 0.010f, ap[i].len / 2 + 0.010f, 0.55f), mahogany(1, 1), true, true);
      float yaw = ap[i].yaw;
      t3_vec3 at = i == 0 ? (t3_vec3){ 0, 0, ap[i].at } : i == 1 ? (t3_vec3){ 0, 0, -ap[i].at } : i == 2 ? (t3_vec3){ ap[i].at, 0, 0 } : (t3_vec3){ -ap[i].at, 0, 0 };
      cw_node3d_set_position(n, at);
      cw_node3d_set_rotation(n, (t3_vec3){ 0, yaw, 0 });
    }
    /* the body under the bed (the slate's frame), dark, set back from the apron */
    t3_material *bm = ck_std(0.035f, 0.018f, 0.010f, 0.6f, 0);
    /* the legs: six turned posts, their feet on the rug; the body (under the pockets' cups) sits on them */
    float floor = cloth_y() - TABLE_H_M;
    float leg_top = top - APRON_M - 0.12f;
    float body_top = cloth_y() - 0.135f, body_bot = leg_top - 0.03f;
    cw_node body = ck_piece_on(t, "Body", t3_box_geometry_new(M(ox * 2) - 0.06f, body_top - body_bot, M(oz * 2) - 0.06f, 1, 1, 1), bm, true, true, leg_top);
    cw_node3d_set_position(body, (t3_vec3){ 0, (body_top + body_bot) / 2, 0 });
    const float lp[][2] = { { 0.001f, 0 },     { 0.075f, 0 },         { 0.075f, 0.05f },      { 0.060f, 0.07f },        { 0.050f, 0.20f },
                            { 0.065f, 0.30f }, { 0.055f, 0.36f },     { 0.045f, 0.46f },      { 0.060f, 0.50f },        { 0.070f, leg_top - floor },
                            { 0.001f, leg_top - floor } };
    for (int i = 0; i < 6; i++) {
      float x = (i % 3 - 1) * (M(ox) - 0.12f), z = (i < 3 ? -1 : 1) * (M(oz) - 0.12f);
      cw_node n = ck_piece_on(t, "Leg", ck_lathe(lp, 11, 28), mahogany(1, 2), true, true, floor + 0.012f);
      cw_node3d_set_position(n, (t3_vec3){ x, floor, z });
    }
  }
  /* the diamonds: mother-of-pearl sights set into the cap, three between each pair of pockets */
  {
    double mid = R + RW_PX * 0.5;
    for (int s = -1; s <= 1; s += 2) {
      for (int k = 1; k <= 7; k++) {
        if (k == 4) continue;
        double x = -W + W * 2 * k / 8.0;
        cw_node n = ck_piece(t, "Diamond", t3_cylinder_geometry_new(M(5), M(5), 0.002f, 4, 1, false), ck_coat(0.80f, 0.82f, 0.86f, 0.25f, 1, 0.05f), false, true);
        cw_node3d_set_position(n, (t3_vec3){ M(x), M(CAP_PX) + 0.0004f, (float)s * M(H + mid) });
        cw_node3d_set_scale(n, (t3_vec3){ 1.6f, 1, 0.8f });
      }
      for (int k = 1; k <= 3; k++) {
        double z = -H + H * 2 * k / 4.0;
        cw_node n = ck_piece(t, "Diamond", t3_cylinder_geometry_new(M(5), M(5), 0.002f, 4, 1, false), ck_coat(0.80f, 0.82f, 0.86f, 0.25f, 1, 0.05f), false, true);
        cw_node3d_set_position(n, (t3_vec3){ (float)s * M(W + mid), M(CAP_PX) + 0.0004f, M(z) });
        cw_node3d_set_scale(n, (t3_vec3){ 0.8f, 1, 1.6f });
      }
    }
  }
  /* the pockets: a leather lip round each opening and a deep leather cup under it that keeps the balls */
  {
    t3_material *leather = ck_std(0.006f, 0.0055f, 0.005f, 0.95f, 0);
    leather->env_map_intensity = 0.05f;
    for (int i = 0; i < 6; i++) {
      float x = hx[i], z = hz[i], r = M(HOLE_PX);
      /* the shaft down through the rail and the bed, then the cup */
      const float cup[][2] = { { r * 0.15f, -0.13f }, { r * 0.85f, -0.125f }, { r * 1.0f, -0.10f }, { r, M(CAP_PX) - cloth_y() - 0.002f } };
      t3_retain(leather);
      t3_material *inner = leather;
      cw_node n = ck_piece(t, "Pocket", ck_lathe(cup, 4, 36), inner, false, true);
      cw_node3d_set_position(n, (t3_vec3){ x, cloth_y(), z });
      /* the lathe faces outward: the inside is what shows, so draw both sides */
      inner->side = T3_DOUBLE_SIDE;
      cw_node lip = ck_piece(t, "PocketLip", t3_torus_geometry_new(r + M(3), M(4), 10, 40, 6.2831853f), ck_coat(0.02f, 0.018f, 0.017f, 0.4f, 0.8f, 0.2f), true, true);
      cw_node3d_set_position(lip, (t3_vec3){ x, M(CAP_PX), z });
      cw_node3d_set_rotation(lip, (t3_vec3){ 1.5707963f, 0, 0 });
    }
    t3_release(leather);
  }
}

static void build_balls(cw_node root) {
  for (int n = 0; n < 16; n++) {
    float rgb[3] = { 0, 0, 0 };
    const float *c = COLORS[n > 8 ? n - 8 : n];
    for (int k = 0; k < 3; k++) rgb[k] = ck_lin(c[k] * 255);
    const int TW = 512, TH = 256;
    uint8_t *px = ck_art_pool_ball(TW, TH, n, rgb);
    uint8_t *chip = ck_art_ball_chip(px, TW, TH, 96);
    V.chip[n] = cw_texture_from_pixels(96, 96, chip, &(cw_texture_desc){ .filter = CW_FILTER_LINEAR });
    free(chip);
    t3_material *m = t3_mesh_physical_material_new(0xffffff);
    m->roughness = 0.12f, m->metalness = 0;
    m->clearcoat = 1.0f, m->clearcoat_roughness = 0.03f;
    m->specular_intensity = 1.0f;
    t3_material_set_map(m, ck_tex(px, TW, TH, true, false, 1, 1));
    t3_release(m->map);
    V.b[n].mat = m;
    V.b[n].node = ck_piece(root, "Ball", t3_sphere_geometry_new(M(EB_BALL_R), 48, 32), m, true, true);
    V.b[n].drop_t = -1, V.b[n].pocket = -1;
    V.b[n].gi = ck_ground_add(V.b[n].node, NULL, M(EB_BALL_R), cloth_y(), "Ball");
  }
}

void eb_view_build(cw_node root, cw_node camera) {
  memset(&V, 0, sizeof V);
  V.root = root, V.camera = camera;
  V.strike_t = -1;
  V.last_shots = 0;
  cw_node table = cw_node_new("Node3D", "Table");
  cw_node_add_child(root, table);
  build_table(table);
  build_balls(root);
  ck_cue_build(&V.cue, root, 1.35f);
  ck_cue_pose(&V.cue, (t3_vec3){ 0, 0, 0 }, 1, 0, 0, 0, false);
}

cw_texture eb_view_chip(int n) { return V.chip[n & 15]; }
bool eb_view_cue_shown(void) { return V.cue_shown; }

static float ease(float t) { return t < 0 ? 0 : t > 1 ? 1 : t * t * (3 - 2 * t); }

void eb_view_sync(const eb_game *g, float alpha, float dt, bool show_cue) {
  const eb_table *t = &g->t;
  /* a new rack: every ball back on the table, the pockets empty */
  if (g->racks != V.last_racks) {
    V.last_racks = g->racks;
    memset(V.in_pocket, 0, sizeof V.in_pocket);
    for (int i = 0; i < 16; i++) V.b[i].was_pocketed = false, V.b[i].drop_t = -1, V.b[i].pocket = -1;
  }
  for (int i = 0; i < 16; i++) {
    const eb_ball *b = &t->b[i];
    ball_view *v = &V.b[i];
    int n = b->num;
    ball_view *bv = &V.b[n]; /* the view is keyed by the ball's number */
    (void)v;
    if (b->pocketed && !bv->was_pocketed) {
      /* it just fell: from where it was seen last into its pocket's cup */
      bv->was_pocketed = true;
      bv->pocket = b->sunk_pocket;
      bv->drop_t = 0;
      bv->from = (t3_vec3){ M(b->x), ball_y(), M(b->z) };
      if (bv->pocket >= 0) bv->slot = V.in_pocket[bv->pocket]++;
    }
    if (!b->pocketed && bv->was_pocketed) bv->was_pocketed = false, bv->drop_t = -1, bv->pocket = -1; /* placed again */
    if (!b->pocketed) {
      cw_xform3 x = eb_table_pose(t, i, alpha);
      cw_node3d_set_position(bv->node, x.p);
      cw_node3d_set_quaternion(bv->node, x.q);
      /* the lamp's bar runs along the table over its middle: its nearest stretch is straight over the ball's x */
      ck_env_aim(bv->mat, x.p, (t3_vec3){ fmaxf(-0.85f, fminf(0.85f, x.p.x)), cloth_y() + 0.93f, 0 });
      bv->rot = x.q;
      ck_ground_set(bv->gi, cloth_y(), true);
      cw_node_set(bv->node, "visible", cw_val_bool(true));
      continue;
    }
    ck_ground_set(bv->gi, cloth_y() - 0.127f, bv->pocket >= 0 && bv->drop_t > 0.6f && bv->slot < 3);
    if (bv->pocket < 0) { /* off the table: gone */
      cw_node_set(bv->node, "visible", cw_val_bool(false));
      continue;
    }
    /* the drop: a quick slide to the mouth's centre, then down into the cup; the cue ball stays out of sight in its
     * pocket until it is placed again */
    bv->drop_t += dt;
    float k = ease(bv->drop_t / 0.30f);
    float px = M(EB_POCKETS[bv->pocket].x), pz = M(EB_POCKETS[bv->pocket].z);
    /* balls rest in the cup side by side toward the table's outside */
    float out_x = px > 0.01f ? 1.0f : px < -0.01f ? -1.0f : 0, out_z = pz > 0 ? 1.0f : -1.0f;
    float ol = sqrtf(out_x * out_x + out_z * out_z);
    float slot = (float)(bv->slot % 3) * M(EB_BALL_R) * 0.9f;
    t3_vec3 rest = { px + out_x / ol * slot * 0.5f, cloth_y() - 0.127f + M(EB_BALL_R) + (float)(bv->slot / 3) * M(EB_BALL_R) * 1.6f, pz + out_z / ol * slot * 0.5f };
    t3_vec3 p;
    if (bv->drop_t < 0.30f) {
      p = (t3_vec3){ bv->from.x + (px - bv->from.x) * k, bv->from.y - 0.02f * k * k, bv->from.z + (pz - bv->from.z) * k };
    } else {
      float k2 = ease((bv->drop_t - 0.30f) / 0.25f);
      p = (t3_vec3){ px + (rest.x - px) * k2, ball_y() - 0.02f + (rest.y - ball_y() + 0.02f) * k2 * k2, pz + (rest.z - pz) * k2 };
    }
    cw_node3d_set_position(bv->node, p);
    cw_node_set(bv->node, "visible", cw_val_bool(true));
  }
  /* the cue: behind the cue ball while the player aims; after a strike it follows through and is put away */
  if (g->phase != EB_ROLL) V.cue_x = t->b[0].x, V.cue_z = t->b[0].z;
  bool struck = g->shots > V.last_shots;
  V.last_shots = g->shots;
  if (struck) { /* a strike since the last frame (the tick that struck may not be the last one) */
    V.strike_t = 0, V.strike_angle = g->fired_angle, V.strike_power = g->fired_power;
    V.strike_from = (t3_vec3){ M(V.cue_x), ball_y(), M(V.cue_z) };
  }
  const eb_ball *cue = &t->b[0];
  bool aiming = show_cue && g->phase == EB_AIM && g->turn == EB_PLAYER && !cue->pocketed && (g->pad_used || g->shot.dragging);
  if (aiming) {
    V.strike_t = -1;
    double a = g->shot.angle, back = 30 + g->shot.pull * 0.45;
    t3_vec3 tip = { M(cue->x - cos(a) * back), ball_y(), M(cue->z - sin(a) * back) };
    float elev = 0.12f;
    ck_cue_clear(&tip, (float)cos(a), (float)sin(a), M(EB_W), M(EB_H), M(CAP_PX) + 0.012f, &elev);
    ck_cue_pose(&V.cue, tip, (float)cos(a), (float)sin(a), elev, g->shot.pull / fmax(1, g->shot.pull_max), true);
    V.cue_shown = true;
  } else if (V.strike_t >= 0 && V.strike_t < 0.9f) {
    V.strike_t += dt;
    double a = V.strike_angle;
    double back0 = 30 + V.strike_power * g->shot.pull_max * 0.45, back1 = EB_BALL_R + 2;
    float k = ease(V.strike_t / 0.07f);
    double back = back0 + (back1 - back0) * k;
    t3_vec3 tip = { V.strike_from.x - (float)cos(a) * M(back), ball_y(), V.strike_from.z - (float)sin(a) * M(back) };
    float elev = 0.12f;
    ck_cue_clear(&tip, (float)cos(a), (float)sin(a), M(EB_W), M(EB_H), M(CAP_PX) + 0.012f, &elev);
    ck_cue_pose(&V.cue, tip, (float)cos(a), (float)sin(a), elev, (float)V.strike_power, true);
    V.cue_shown = true;
  } else {
    ck_cue_pose(&V.cue, (t3_vec3){ 0, 0, 0 }, 1, 0, 0, 0, false);
    V.cue_shown = false;
  }
}

bool eb_view_to_canvas(float w, float h, double x, double z, float *cx, float *cy) {
  return ck_to_canvas(V.camera, w, h, (t3_vec3){ M(x), ball_y(), M(z) }, cx, cy);
}

bool eb_view_from_canvas(float w, float h, float cx, float cy, double *x, double *z) {
  float wx, wz;
  if (!ck_from_canvas(V.camera, w, h, cx, cy, ball_y(), &wx, &wz)) return false;
  *x = wx * EB_PPM, *z = wz * EB_PPM;
  return true;
}

double eb_view_pull_max(float w, float h) {
  float tx, ty, mx, my;
  if (!eb_view_to_canvas(w, h, 0, -EB_H, &tx, &ty) || !eb_view_to_canvas(w, h, 0, 0, &mx, &my)) return EB_H;
  double per = fabs(my - ty) / EB_H;
  if (per < 1e-4) return EB_H;
  return fmax(120, ty / per);
}
