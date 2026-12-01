/* cardkit: the card room (ck_room.h). */
#include "ck_room.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "cartwheel/core.h"
#include "ck_card.h"
#include "ck_ground.h"
#include "ck_tex.h"

#define PI_F 3.14159265f

t3_material *ck_std(float r, float g, float b, float rough, float metal) {
  t3_material *m = t3_mesh_standard_material_new(0xffffff);
  m->color = (t3_color){ r, g, b };
  m->roughness = rough, m->metalness = metal;
  return m;
}

cw_node ck_piece(cw_node parent, const char *name, t3_geometry *g, t3_material *m, bool cast, bool receive) {
  t3_mesh *mesh = t3_mesh_new(g, m);
  mesh->base.cast_shadow = cast, mesh->base.receive_shadow = receive;
  cw_node n = cw_node_new("MeshInstance3D", name);
  cw_node_add_child(parent, n);
  if (!cw_mesh3d_set_procedural(n, mesh)) CW_FATAL("ck_piece %s: the engine refused the mesh", name);
  t3_release(mesh), t3_release(g), t3_release(m);
  return n;
}

/* ── geometry ── */
typedef struct { float *pos, *nrm, *uv; uint32_t *idx; int nv, ni, cap_v, cap_i; } mb;
static void mb_init(mb *b, int cv, int ci) {
  memset(b, 0, sizeof *b);
  b->cap_v = cv, b->cap_i = ci;
  b->pos = calloc((size_t)cv * 3, sizeof(float)), b->nrm = calloc((size_t)cv * 3, sizeof(float));
  b->uv = calloc((size_t)cv * 2, sizeof(float)), b->idx = calloc((size_t)ci, sizeof(uint32_t));
  if (!b->pos || !b->nrm || !b->uv || !b->idx) CW_FATAL("ck_room: out of memory");
}
static int mb_v(mb *b, float x, float y, float z, float nx, float ny, float nz, float u, float v) {
  if (b->nv >= b->cap_v) CW_FATAL("ck_room: vertex budget");
  int i = b->nv++;
  b->pos[i * 3] = x, b->pos[i * 3 + 1] = y, b->pos[i * 3 + 2] = z;
  b->nrm[i * 3] = nx, b->nrm[i * 3 + 1] = ny, b->nrm[i * 3 + 2] = nz;
  b->uv[i * 2] = u, b->uv[i * 2 + 1] = v;
  return i;
}
/* a triangle wound so its face looks along its vertices' normals (three.js: counter-clockwise is the front) */
static void mb_tri(mb *b, int a, int c, int d) {
  if (b->ni + 3 > b->cap_i) CW_FATAL("ck_room: index budget");
  const float *pa = b->pos + a * 3, *pc = b->pos + c * 3, *pd = b->pos + d * 3;
  float e1[3] = { pc[0] - pa[0], pc[1] - pa[1], pc[2] - pa[2] }, e2[3] = { pd[0] - pa[0], pd[1] - pa[1], pd[2] - pa[2] };
  float cr[3] = { e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0] };
  float n[3] = { b->nrm[a * 3] + b->nrm[c * 3] + b->nrm[d * 3], b->nrm[a * 3 + 1] + b->nrm[c * 3 + 1] + b->nrm[d * 3 + 1],
                 b->nrm[a * 3 + 2] + b->nrm[c * 3 + 2] + b->nrm[d * 3 + 2] };
  if (cr[0] * n[0] + cr[1] * n[1] + cr[2] * n[2] < 0) { int t = c; c = d; d = t; }
  b->idx[b->ni++] = (uint32_t)a, b->idx[b->ni++] = (uint32_t)c, b->idx[b->ni++] = (uint32_t)d;
}
static t3_geometry *mb_done(mb *b) {
  t3_geometry *g = t3_geometry_new();
  t3_geometry_set_attribute(g, T3_ATTR_POSITION, t3_attribute_new(T3_FLOAT32, b->pos, b->nv, 3));
  t3_geometry_set_attribute(g, T3_ATTR_NORMAL, t3_attribute_new(T3_FLOAT32, b->nrm, b->nv, 3));
  t3_geometry_set_attribute(g, T3_ATTR_UV, t3_attribute_new(T3_FLOAT32, b->uv, b->nv, 2));
  t3_geometry_set_index(g, t3_attribute_new(T3_UINT32, b->idx, b->ni, 1));
  t3_geometry_compute_bounding_sphere(g);
  t3_geometry_compute_bounding_box(g);
  free(b->pos), free(b->nrm), free(b->uv), free(b->idx);
  return g;
}

/* the outline of a rounded rectangle: points and outward normals, closed (the last point is not the first) */
static int outline(float hx, float hz, float rc, int segs, float *px, float *pz, float *nx, float *nz) {
  static const float CX[4] = { 1, -1, -1, 1 }, CZ[4] = { -1, -1, 1, 1 };
  int k = 0;
  for (int c = 0; c < 4; c++)
    for (int s = 0; s <= segs; s++) {
      float a = PI_F * 0.5f * ((float)c + (float)s / (float)segs);
      nx[k] = cosf(a), nz[k] = -sinf(a);
      px[k] = CX[c] * (hx - rc) + rc * nx[k], pz[k] = CZ[c] * (hz - rc) + rc * nz[k];
      k++;
    }
  return k;
}

t3_geometry *ck_sweep_rrect(float hx, float hz, float rc, const float (*prof)[2], int np, int segs, float uv_u) {
  int rim = 4 * (segs + 1);
  float *px = malloc(sizeof(float) * (size_t)rim * 4), *pz = px + rim, *nx = pz + rim, *nz = nx + rim;
  outline(hx, hz, rc, segs, px, pz, nx, nz);
  mb b;
  mb_init(&b, (rim + 1) * np, rim * (np - 1) * 6);
  float along = 0;
  for (int j = 0; j <= rim; j++) {
    int jj = j % rim;
    if (j) {
      int jp = j - 1;
      along += sqrtf((px[jj] - px[jp]) * (px[jj] - px[jp]) + (pz[jj] - pz[jp]) * (pz[jj] - pz[jp]));
    }
    for (int k = 0; k < np; k++) {
      int k0 = k ? k - 1 : 0, k1 = k < np - 1 ? k + 1 : np - 1;
      float dd = prof[k1][0] - prof[k0][0], dy = prof[k1][1] - prof[k0][1];
      float l = sqrtf(dd * dd + dy * dy);
      float pn_d = l > 0 ? -dy / l : 0, pn_y = l > 0 ? dd / l : 1;
      float d = prof[k][0];
      mb_v(&b, px[jj] + nx[jj] * d, prof[k][1], pz[jj] + nz[jj] * d, nx[jj] * pn_d, pn_y, nz[jj] * pn_d, along / uv_u,
           (float)k / (float)(np - 1));
    }
  }
  for (int j = 0; j < rim; j++)
    for (int k = 0; k < np - 1; k++) {
      int a = j * np + k, c = a + 1, d = a + np, e = d + 1;
      mb_tri(&b, a, d, c), mb_tri(&b, c, d, e);
    }
  free(px);
  return mb_done(&b);
}

t3_geometry *ck_rrect_cap(float hx, float hz, float rc, int segs, float y, float uv) {
  int rim = 4 * (segs + 1);
  float *px = malloc(sizeof(float) * (size_t)rim * 4), *pz = px + rim, *nx = pz + rim, *nz = nx + rim;
  outline(hx, hz, rc, segs, px, pz, nx, nz);
  mb b;
  mb_init(&b, rim + 1, rim * 3);
  int c = mb_v(&b, 0, y, 0, 0, 1, 0, 0, 0);
  for (int j = 0; j < rim; j++) mb_v(&b, px[j], y, pz[j], 0, 1, 0, px[j] / uv, -pz[j] / uv);
  for (int j = 0; j < rim; j++) mb_tri(&b, c, 1 + j, 1 + (j + 1) % rim);
  free(px);
  return mb_done(&b);
}

/* a flat ring facing +y */
static t3_geometry *flat_ring(float r0, float r1, int segs) {
  mb b;
  mb_init(&b, (segs + 1) * 2, segs * 6);
  for (int i = 0; i <= segs; i++) {
    float a = 2 * PI_F * (float)i / (float)segs;
    mb_v(&b, cosf(a) * r0, 0, sinf(a) * r0, 0, 1, 0, (float)i / (float)segs, 0);
    mb_v(&b, cosf(a) * r1, 0, sinf(a) * r1, 0, 1, 0, (float)i / (float)segs, 1);
  }
  for (int i = 0; i < segs; i++) {
    int a = i * 2;
    mb_tri(&b, a, a + 1, a + 2), mb_tri(&b, a + 1, a + 3, a + 2);
  }
  return mb_done(&b);
}

static t3_texture *painting_tex(int w, int h) {
  /* an evening landscape in oils: a warm sky over dark hills and a lake, brushy */
  uint8_t *px = malloc((size_t)w * (size_t)h * 4);
  for (int j = 0; j < h; j++)
    for (int i = 0; i < w; i++) {
      float u = ((float)i + 0.5f) / (float)w, v = ((float)j + 0.5f) / (float)h; /* v down */
      float brush = ck_fbm(u * 40, v * 12, 0, 0, 3, 91u) - 0.5f;
      float hill = 0.52f + 0.08f * sinf(u * 7 + 1) + 0.05f * ck_fbm(u * 6, 0.5f, 0, 0, 3, 92u);
      float hill2 = 0.60f + 0.05f * sinf(u * 11 + 4);
      float r, g, b;
      if (v < hill) { /* the sky: amber at the horizon to a dusky blue */
        float k = v / hill;
        r = 0.10f + 0.75f * k * k, g = 0.12f + 0.45f * k * k, b = 0.22f + 0.05f * k;
        float cloud = ck_fbm(u * 5, v * 14, 0, 0, 4, 93u);
        if (cloud > 0.58f) r *= 0.8f, g *= 0.75f, b *= 0.85f;
      } else if (v < hill2) r = 0.06f, g = 0.07f, b = 0.05f;
      else if (v < 0.75f) { /* the lake, the sky's glow in it */
        float k = (v - hill2) / (0.75f - hill2);
        r = 0.45f - 0.3f * k, g = 0.28f - 0.18f * k, b = 0.14f;
      } else r = 0.05f, g = 0.06f, b = 0.035f;
      r += brush * 0.06f, g += brush * 0.05f, b += brush * 0.04f;
      uint8_t *o = px + ((size_t)j * (size_t)w + (size_t)i) * 4;
      o[0] = (uint8_t)(fminf(fmaxf(r, 0), 1) * 255), o[1] = (uint8_t)(fminf(fmaxf(g, 0), 1) * 255);
      o[2] = (uint8_t)(fminf(fmaxf(b, 0), 1) * 255), o[3] = 255;
    }
  t3_texture *t = t3_texture_new(w, h, px);
  free(px);
  t->color_space = T3_SRGB_COLOR_SPACE;
  return t;
}

static cw_node box(cw_node parent, const char *name, t3_vec3 at, t3_vec3 size, t3_material *m, bool cast) {
  cw_node n = ck_piece(parent, name, t3_box_geometry_new(size.x, size.y, size.z, 1, 1, 1), m, cast, true);
  cw_node3d_set_position(n, at);
  return n;
}

static t3_material *mat_from(ck_surface s, float rough) {
  t3_material *m = t3_mesh_physical_material_new(0xffffff);
  m->roughness = rough;
  t3_material_set_texture(m, T3_MAP, s.color);
  if (s.normal) t3_material_set_texture(m, T3_NORMAL_MAP, s.normal);
  t3_release(s.color);
  if (s.normal) t3_release(s.normal);
  return m;
}

static void build_table(cw_node root) {
  const float hx = CK_TABLE_HX, hz = CK_TABLE_HZ, rc = CK_TABLE_HZ;
  /* the baize: matte, a soft sheen of nap at grazing angles */
  {
    ck_surface s = ck_tex_felt(512);
    ck_surface_repeat(&s, 1, 1);
    t3_material *m = mat_from(s, 0.94f);
    m->sheen = 0.8f, m->sheen_roughness = 0.55f, m->sheen_color = (t3_color){ 0.10f, 0.32f, 0.18f };
    m->normal_scale = (t3_vec2){ 0.35f, 0.35f };
    m->specular_intensity = 0.25f;
    ck_piece(root, "Felt", ck_rrect_cap(hx, hz, rc, 32, 0, 4.0f), m, false, true);
  }
  /* the racetrack: polished mahogany under a clear coat, a small lip at the baize */
  {
    const float p[][2] = { { 0, -0.02f }, { 0, 0.04f }, { 0.04f, 0.07f }, { CK_TRACK_W, 0.07f } };
    ck_surface s = ck_tex_wood(512);
    t3_material *m = mat_from(s, 0.32f);
    m->clearcoat = 1, m->clearcoat_roughness = 0.08f;
    ck_piece(root, "Track", ck_sweep_rrect(hx, hz, rc, p, 4, 32, 6.0f), m, false, true);
  }
  /* the rail: a padded vinyl cushion, rounded over, its outer side falling to the apron */
  {
    float p[16][2];
    int n = 0;
    const float d0 = CK_TRACK_W, w = CK_RAIL_W, hgt = 0.95f;
    p[n][0] = d0, p[n][1] = 0.07f, n++;
    for (int i = 1; i <= 12; i++) {
      float t = PI_F * (float)i / 12.0f; /* inner side up, over the crown, down the outside */
      float c = cosf(t), s = sinf(t);
      p[n][0] = d0 + w * 0.5f * (1 - c), p[n][1] = 0.07f + hgt * powf(s, 0.75f) - (t > PI_F * 0.5f ? 0.55f * (1 - s) : 0);
      n++;
    }
    p[n][0] = d0 + w, p[n][1] = -0.75f, n++;
    p[n][0] = d0 + w - 0.06f, p[n][1] = -0.85f, n++;
    ck_surface s = ck_tex_vinyl(512);
    t3_material *m = mat_from(s, 0.42f);
    m->clearcoat = 0.35f, m->clearcoat_roughness = 0.35f;
    m->normal_scale = (t3_vec2){ 0.6f, 0.6f };
    ck_piece(root, "Rail", ck_sweep_rrect(hx, hz, rc, (const float (*)[2])p, n, 32, 1.2f), m, true, true);
  }
  /* the apron under the rail: mahogany, stepping in to the pedestal */
  {
    const float o = CK_TRACK_W + CK_RAIL_W - 0.06f;
    const float p[][2] = { { o, -0.85f }, { o + 0.05f, -0.9f }, { o + 0.05f, -1.7f }, { o - 0.1f, -1.85f }, { o - 1.4f, -1.9f } };
    ck_surface s = ck_tex_wood(256);
    t3_material *m = mat_from(s, 0.4f);
    m->clearcoat = 0.7f, m->clearcoat_roughness = 0.2f;
    ck_piece(root, "Apron", ck_sweep_rrect(hx, hz, rc, p, 5, 32, 6.0f), m, true, true);
    t3_material *u = ck_std(0.05f, 0.03f, 0.02f, 0.8f, 0);
    cw_node under = ck_piece(root, "Under", ck_rrect_cap(hx + o - 1.4f, hz + o - 1.4f, rc + o - 1.4f, 24, 0, 4), u, true, false);
    cw_node3d_set_rotation(under, (t3_vec3){ PI_F, 0, 0 });
    cw_node3d_set_position(under, (t3_vec3){ 0, -1.9f, 0 });
  }
  /* the pedestals: two turned columns on spreading feet */
  for (int side = -1; side <= 1; side += 2) {
    t3_material *m = ck_std(0.16f, 0.05f, 0.025f, 0.35f, 0);
    cw_node c = ck_piece(root, "Column", t3_cylinder_geometry_new(0.9f, 1.3f, 5.0f, 32, 1, false), m, true, true);
    cw_node3d_set_position(c, (t3_vec3){ side * 4.5f, CK_FLOOR_Y + 0.6f + 2.5f, 0 });
    ck_ground_add(c, -2.5f, 2.5f, CK_FLOOR_Y + 0.6f, "Column"); /* on its foot */
    t3_material *f = ck_std(0.14f, 0.045f, 0.022f, 0.35f, 0);
    cw_node foot = ck_piece(root, "Foot", t3_cylinder_geometry_new(2.6f, 3.0f, 0.6f, 40, 1, false), f, true, true);
    cw_node3d_set_position(foot, (t3_vec3){ side * 4.5f, CK_FLOOR_Y + 0.3f, 0 });
    ck_ground_add(foot, -0.3f, 0.3f, CK_FLOOR_Y, "Foot");
  }
}

static void build_room(cw_node root) {
  const float fy = CK_FLOOR_Y, back = -30.0f, side = 38.0f, top = fy + 32.0f;
  {
    ck_surface s = ck_tex_carpet(1024);
    t3_material *m = mat_from(s, 0.95f);
    m->normal_scale = (t3_vec2){ 0.3f, 0.3f };
    cw_node f = ck_piece(root, "Floor", ck_rrect_cap(side, 40, 0.01f, 1, 0, 80.0f / 7.0f), m, false, true);
    cw_node3d_set_position(f, (t3_vec3){ 0, fy, 0 });
  }
  /* the walls: wainscot to 1 m, wallpaper above, a picture rail */
  ck_surface wp = ck_tex_wallpaper(512);
  ck_surface_repeat(&wp, 8, 2);
  t3_material *paper = mat_from(wp, 0.85f);
  ck_surface wd = ck_tex_wood(512);
  ck_surface_repeat(&wd, 4, 1);
  t3_material *wain = mat_from(wd, 0.38f);
  wain->clearcoat = 0.6f, wain->clearcoat_roughness = 0.25f;
  for (int w = 0; w < 3; w++) {
    /* w 0: the back wall; 1, 2: the side walls */
    float len = w == 0 ? side * 2 : 70;
    t3_vec3 at = w == 0 ? (t3_vec3){ 0, 0, back } : (t3_vec3){ w == 1 ? -side : side, 0, back + 35 };
    float yaw = w == 0 ? 0 : w == 1 ? PI_F * 0.5f : -PI_F * 0.5f;
    cw_node wall = cw_node_new("Node3D", "Wall");
    cw_node_add_child(root, wall);
    cw_node3d_set_position(wall, at);
    cw_node3d_set_rotation(wall, (t3_vec3){ 0, yaw, 0 });
    t3_retain(paper);
    cw_node pp = ck_piece(wall, "Paper", t3_plane_geometry_new(len, top - (fy + 10), 1, 1), paper, false, true);
    cw_node3d_set_position(pp, (t3_vec3){ 0, (top + fy + 10) * 0.5f, 0 });
    t3_retain(wain);
    ck_ground_add(box(wall, "Wainscot", (t3_vec3){ 0, fy + 5, 0.15f }, (t3_vec3){ len, 10, 0.3f }, wain, false), -5, 5, fy, "Wainscot");
    t3_retain(wain);
    box(wall, "ChairRail", (t3_vec3){ 0, fy + 10.1f, 0.3f }, (t3_vec3){ len, 0.5f, 0.6f }, wain, false);
    t3_retain(wain);
    ck_ground_add(box(wall, "Skirting", (t3_vec3){ 0, fy + 0.6f, 0.35f }, (t3_vec3){ len, 1.2f, 0.7f }, wain, false), -0.6f, 0.6f, fy, "Skirting");
    /* the wainscot's raised panels */
    for (float x = -len * 0.5f + 4; x < len * 0.5f - 3; x += 7.0f) {
      t3_retain(wain);
      box(wall, "Panel", (t3_vec3){ x + 2.5f, fy + 5.3f, 0.34f }, (t3_vec3){ 5.2f, 6.4f, 0.12f }, wain, false);
    }
  }
  t3_release(paper), t3_release(wain);
  /* the painting over the table, in a gilt frame */
  {
    cw_node pic = cw_node_new("Node3D", "Painting");
    cw_node_add_child(root, pic);
    cw_node3d_set_position(pic, (t3_vec3){ 0, fy + 19.0f, back + 0.2f });
    t3_material *canvas = ck_std(1, 1, 1, 0.7f, 0);
    t3_texture *pt = painting_tex(512, 320);
    t3_material_set_texture(canvas, T3_MAP, pt);
    t3_release(pt);
    cw_node cv = ck_piece(pic, "Canvas", t3_plane_geometry_new(16, 10, 1, 1), canvas, false, true);
    cw_node3d_set_position(cv, (t3_vec3){ 0, 0, 0.25f });
    t3_material *gilt = ck_std(0.80f, 0.58f, 0.26f, 0.32f, 1);
    t3_retain(gilt), t3_retain(gilt), t3_retain(gilt);
    box(pic, "FrameT", (t3_vec3){ 0, 5.5f, 0.35f }, (t3_vec3){ 18, 1.0f, 0.7f }, gilt, true);
    box(pic, "FrameB", (t3_vec3){ 0, -5.5f, 0.35f }, (t3_vec3){ 18, 1.0f, 0.7f }, gilt, true);
    box(pic, "FrameL", (t3_vec3){ -8.5f, 0, 0.35f }, (t3_vec3){ 1.0f, 10, 0.7f }, gilt, true);
    box(pic, "FrameR", (t3_vec3){ 8.5f, 0, 0.35f }, (t3_vec3){ 1.0f, 10, 0.7f }, gilt, true);
  }
  /* two brass sconces with frosted tulip shades (their lights are the scene's Sconce lights) */
  for (int s = -1; s <= 1; s += 2) {
    cw_node sc = cw_node_new("Node3D", "Sconce");
    cw_node_add_child(root, sc);
    cw_node3d_set_position(sc, (t3_vec3){ (float)s * 17.0f, fy + 18.5f, back });
    t3_material *brass = ck_std(0.85f, 0.62f, 0.32f, 0.28f, 1);
    cw_node plate = ck_piece(sc, "Plate", t3_cylinder_geometry_new(0.9f, 0.9f, 0.25f, 32, 1, false), brass, true, true);
    cw_node3d_set_rotation(plate, (t3_vec3){ PI_F * 0.5f, 0, 0 });
    cw_node3d_set_position(plate, (t3_vec3){ 0, 0, 0.12f });
    t3_material *brass2 = ck_std(0.85f, 0.62f, 0.32f, 0.28f, 1);
    cw_node arm = ck_piece(sc, "Arm", t3_cylinder_geometry_new(0.15f, 0.15f, 1.8f, 12, 1, false), brass2, true, true);
    cw_node3d_set_rotation(arm, (t3_vec3){ PI_F * 0.5f, 0, 0 });
    cw_node3d_set_position(arm, (t3_vec3){ 0, 0, 1.0f });
    t3_material *glass = t3_mesh_physical_material_new(0xffffff);
    glass->color = (t3_color){ 1, 0.92f, 0.78f };
    glass->roughness = 0.6f;
    glass->emissive = (t3_color){ 1.0f, 0.72f, 0.42f };
    glass->emissive_intensity = 2.2f;
    cw_node shade = ck_piece(sc, "Shade", t3_cylinder_geometry_new(0.95f, 0.45f, 1.5f, 28, 1, false), glass, false, false);
    cw_node3d_set_position(shade, (t3_vec3){ 0, 0.75f, 1.9f });
  }
  /* the pendant lamp over the table: a green glass shade, white inside, brass cap and cord */
  {
    cw_node lamp = cw_node_new("Node3D", "Pendant");
    cw_node_add_child(root, lamp);
    cw_node3d_set_position(lamp, (t3_vec3){ 0, 14.0f, CK_LAMP_Z });
    t3_material *green = t3_mesh_physical_material_new(0xffffff);
    green->color = (t3_color){ 0.02f, 0.16f, 0.07f };
    green->roughness = 0.18f, green->clearcoat = 1, green->clearcoat_roughness = 0.05f;
    green->side = T3_FRONT_SIDE;
    ck_piece(lamp, "ShadeOut", t3_cylinder_geometry_new(1.1f, 4.2f, 2.2f, 48, 1, true), green, false, false);
    t3_material *inner = ck_std(1, 0.95f, 0.85f, 0.6f, 0);
    inner->side = T3_BACK_SIDE;
    inner->emissive = (t3_color){ 1, 0.85f, 0.62f }, inner->emissive_intensity = 1.6f;
    ck_piece(lamp, "ShadeIn", t3_cylinder_geometry_new(1.08f, 4.17f, 2.18f, 48, 1, true), inner, false, false);
    t3_material *brass = ck_std(0.85f, 0.62f, 0.32f, 0.3f, 1);
    cw_node cap = ck_piece(lamp, "Cap", t3_cylinder_geometry_new(0.5f, 1.15f, 0.5f, 32, 1, false), brass, false, false);
    cw_node3d_set_position(cap, (t3_vec3){ 0, 1.3f, 0 });
    t3_material *cord = ck_std(0.03f, 0.03f, 0.03f, 0.6f, 0);
    cw_node cd = ck_piece(lamp, "Cord", t3_cylinder_geometry_new(0.07f, 0.07f, 20, 8, 1, false), cord, false, false);
    cw_node3d_set_position(cd, (t3_vec3){ 0, 11.5f, 0 });
    t3_material *bulb = t3_mesh_basic_material_new(0xffffff);
    bulb->color = (t3_color){ 6, 5, 3.6f };
    cw_node bl = ck_piece(lamp, "Bulb", t3_sphere_geometry_new(0.55f, 24, 12), bulb, false, false);
    cw_node3d_set_position(bl, (t3_vec3){ 0, -0.2f, 0 });
  }
}

void ck_room_build(ck_room *r, cw_node world) {
  memset(r, 0, sizeof *r);
  r->root = cw_node_new("Node3D", "CardRoom");
  cw_node_add_child(world, r->root);
  build_table(r->root);
  build_room(r->root);
}

float ck_room_deck_top(int cards) { return 0.03f + (float)(cards < 1 ? 1 : cards) * 0.0032f; }

static struct { cw_node body, top; t3_vec3 at; float yaw; int cards; } D;

void ck_room_deck(ck_room *r, t3_vec3 at, float yaw) {
  r->deck_at = at;
  D.at = at, D.yaw = yaw;
  cw_node deck = cw_node_new("Node3D", "Deck");
  cw_node_add_child(r->root, deck);
  r->deck = deck;
  cw_node3d_set_position(deck, at);
  cw_node3d_set_rotation(deck, (t3_vec3){ 0, yaw, 0 });
  t3_texture *edge = ck_tex_deck_edge(256);
  t3_material *side = ck_std(1, 1, 1, 0.75f, 0);
  t3_material_set_texture(side, T3_MAP, edge);
  t3_release(edge);
  t3_material *topm = ck_std(0.93f, 0.91f, 0.86f, 0.7f, 0);
  t3_material *mats[6] = { side, side, topm, topm, side, side };
  t3_geometry *g = t3_box_geometry_new(CK_CARD_W - 0.05f, 1, CK_CARD_H - 0.05f, 1, 1, 1);
  t3_mesh *mesh = t3_mesh_new_multi(g, mats, 6);
  mesh->base.cast_shadow = mesh->base.receive_shadow = true;
  D.body = cw_node_new("MeshInstance3D", "DeckBody");
  cw_node_add_child(deck, D.body);
  cw_mesh3d_set_procedural(D.body, mesh);
  t3_release(mesh), t3_release(g), t3_release(side), t3_release(topm);
  D.top = ck_card_new(deck, "DeckTop", CK_FACE_BACK, CK_FACE_BACK);
  ck_ground_probe(ck_ground_add(deck, 0, 0.2f, 0, "Deck"), (CK_CARD_W - 0.05f) * 0.5f, (CK_CARD_H - 0.05f) * 0.5f);
  ck_room_deck_set(r, 52);
}

void ck_room_deck_set(ck_room *r, int cards) {
  (void)r;
  D.cards = cards;
  bool show = cards > 0;
  cw_node_set(D.body, "visible", cw_val_bool(show && cards > 1));
  cw_node_set(D.top, "visible", cw_val_bool(show));
  float top = ck_room_deck_top(cards);
  float h = top - CK_CARD_T;
  if (h < 0.01f) h = 0.01f;
  cw_node3d_set_scale(D.body, (t3_vec3){ 1, h, 1 });
  cw_node3d_set_position(D.body, (t3_vec3){ 0, h * 0.5f, 0 });
  ck_node_pose(D.top, ck_pose_flat((t3_vec3){ 0, top - CK_CARD_T * 0.5f, 0 }, 0, false));
}

cw_node ck_room_spot(cw_node parent, t3_vec3 at, float r) {
  t3_material *m = ck_std(0.62f, 0.48f, 0.20f, 0.85f, 0);
  cw_node n = ck_piece(parent, "Spot", flat_ring(r - 0.06f, r, 96), m, false, true);
  cw_node3d_set_position(n, (t3_vec3){ at.x, at.y + 0.004f, at.z });
  return n;
}
