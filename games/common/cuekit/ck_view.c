/* The cue games' shared 3D pieces (ck_view.h). */
#include "ck_view.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cartwheel/debug.h"
#include "cartwheel/gpu.h"
#include "cartwheel/pick3d.h"
#include "cartwheel/pipeline.h"
#include "cartwheel/render3d.h"
#include "ck_art.h"
#include "ck_shot.h"

/* ── helpers ─────────────────────────────────────────────────────────── */

float ck_lin(float c) {
  float s = c / 255.0f;
  return s <= 0.04045f ? s / 12.92f : powf((s + 0.055f) / 1.055f, 2.4f);
}

t3_texture *ck_tex(uint8_t *px, int w, int h, bool srgb, bool repeat, float rep_u, float rep_v) {
  t3_texture *t = t3_texture_new(w, h, px);
  free(px);
  if (srgb) t->color_space = T3_SRGB_COLOR_SPACE;
  t->anisotropy = 8;
  if (repeat) t->wrap_s = t->wrap_t = T3_REPEAT, t->repeat = (t3_vec2){ rep_u, rep_v };
  return t;
}

cw_node ck_piece(cw_node parent, const char *name, t3_geometry *g, t3_material *m, bool cast, bool receive) {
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

t3_material *ck_std(float r, float g, float b, float rough, float metal) {
  t3_material *m = t3_mesh_standard_material_new(0xffffff);
  m->color = (t3_color){ r, g, b };
  m->roughness = rough, m->metalness = metal;
  return m;
}

t3_material *ck_coat(float r, float g, float b, float rough, float coat, float coat_rough) {
  t3_material *m = t3_mesh_physical_material_new(0xffffff);
  m->color = (t3_color){ r, g, b };
  m->roughness = rough, m->metalness = 0;
  m->clearcoat = coat, m->clearcoat_roughness = coat_rough;
  return m;
}

static t3_geometry *geo_from(float *pos, float *nrm, float *uv, int nv, unsigned *idx, int ni) {
  t3_geometry *g = t3_geometry_new();
  t3_geometry_set_attribute(g, T3_ATTR_POSITION, t3_attribute_new(T3_FLOAT32, pos, nv, 3));
  t3_geometry_set_attribute(g, T3_ATTR_NORMAL, t3_attribute_new(T3_FLOAT32, nrm, nv, 3));
  t3_geometry_set_attribute(g, T3_ATTR_UV, t3_attribute_new(T3_FLOAT32, uv, nv, 2));
  t3_geometry_set_index(g, t3_attribute_new(T3_UINT32, idx, ni, 1));
  t3_geometry_compute_bounding_sphere(g);
  t3_geometry_compute_bounding_box(g);
  free(pos), free(nrm), free(uv), free(idx);
  return g;
}

t3_geometry *ck_prism(const float (*p)[2], int n, float x0, float x1, float u_per_m) {
  /* sides: each profile edge its own quad (flat normals: crisp creases); caps: a fan (convex profiles) */
  int nv = n * 4 + n * 2, ni = n * 6 + (n - 2) * 3 * 2;
  float *pos = malloc(sizeof(float) * 3 * (size_t)nv), *nrm = malloc(sizeof(float) * 3 * (size_t)nv), *uv = malloc(sizeof(float) * 2 * (size_t)nv);
  unsigned *idx = malloc(sizeof(unsigned) * (size_t)ni);
  int v = 0, k = 0;
  float along = 0;
  for (int i = 0; i < n; i++) {
    const float *a = p[i], *b = p[(i + 1) % n];
    float dz = b[0] - a[0], dy = b[1] - a[1], l = sqrtf(dz * dz + dy * dy);
    /* outward normal of an edge of a counter-clockwise profile (z right, y up seen from +x) */
    float nz = dy / l, ny = -dz / l;
    const float *pts[4] = { a, b, b, a };
    float xs[4] = { x0, x0, x1, x1 }, vs[4] = { along, along + l, along + l, along };
    for (int q = 0; q < 4; q++) {
      pos[v * 3] = xs[q], pos[v * 3 + 1] = pts[q][1], pos[v * 3 + 2] = pts[q][0];
      nrm[v * 3] = 0, nrm[v * 3 + 1] = ny, nrm[v * 3 + 2] = nz;
      uv[v * 2] = xs[q] * u_per_m, uv[v * 2 + 1] = vs[q] * u_per_m;
      v++;
    }
    unsigned s = (unsigned)(v - 4);
    /* seen from outside: a (x0) -> b (x0) -> b (x1) -> a (x1) */
    idx[k++] = s, idx[k++] = s + 2, idx[k++] = s + 1;
    idx[k++] = s, idx[k++] = s + 3, idx[k++] = s + 2;
    along += l;
  }
  for (int end = 0; end < 2; end++) {
    unsigned s = (unsigned)v;
    float x = end ? x1 : x0, nx = end ? 1.0f : -1.0f;
    for (int i = 0; i < n; i++) {
      pos[v * 3] = x, pos[v * 3 + 1] = p[i][1], pos[v * 3 + 2] = p[i][0];
      nrm[v * 3] = nx, nrm[v * 3 + 1] = 0, nrm[v * 3 + 2] = 0;
      uv[v * 2] = p[i][0] * u_per_m, uv[v * 2 + 1] = p[i][1] * u_per_m;
      v++;
    }
    for (int i = 1; i + 1 < n; i++) {
      if (end) idx[k++] = s, idx[k++] = s + (unsigned)i + 1, idx[k++] = s + (unsigned)i;
      else idx[k++] = s, idx[k++] = s + (unsigned)i, idx[k++] = s + (unsigned)i + 1;
    }
  }
  return geo_from(pos, nrm, uv, v, idx, k);
}

t3_geometry *ck_holed_plane(float x0, float x1, float z0, float z1, float y, float cell, const float *hx, const float *hz, int nholes, float hr,
                            float inner_x, float inner_z, float uv_per_m) {
  int nx = (int)ceilf((x1 - x0) / cell), nz = (int)ceilf((z1 - z0) / cell);
  int nv = (nx + 1) * (nz + 1);
  float *pos = malloc(sizeof(float) * 3 * (size_t)nv), *nrm = malloc(sizeof(float) * 3 * (size_t)nv), *uv = malloc(sizeof(float) * 2 * (size_t)nv);
  unsigned *idx = malloc(sizeof(unsigned) * 6 * (size_t)nx * (size_t)nz);
  bool *in_hole = malloc((size_t)nv);
  for (int j = 0; j <= nz; j++)
    for (int i = 0; i <= nx; i++) {
      int v = j * (nx + 1) + i;
      float x = x0 + (x1 - x0) * (float)i / (float)nx, z = z0 + (z1 - z0) * (float)j / (float)nz;
      in_hole[v] = false;
      for (int h = 0; h < nholes; h++) {
        float dx = x - hx[h], dz = z - hz[h], d = sqrtf(dx * dx + dz * dz);
        if (d < hr) {
          if (d < 1e-6f) dx = 1, dz = 0, d = 1;
          x = hx[h] + dx / d * hr, z = hz[h] + dz / d * hr;
          in_hole[v] = true;
        }
      }
      pos[v * 3] = x, pos[v * 3 + 1] = y, pos[v * 3 + 2] = z;
      nrm[v * 3] = 0, nrm[v * 3 + 1] = 1, nrm[v * 3 + 2] = 0;
      uv[v * 2] = x * uv_per_m, uv[v * 2 + 1] = z * uv_per_m;
    }
  int k = 0;
  for (int j = 0; j < nz; j++)
    for (int i = 0; i < nx; i++) {
      unsigned a = (unsigned)(j * (nx + 1) + i), b = a + 1, c = a + (unsigned)(nx + 1), d = c + 1;
      if (in_hole[a] && in_hole[b] && in_hole[c] && in_hole[d]) continue;
      if (inner_x > 0) {
        float cx = (pos[a * 3] + pos[d * 3]) * 0.5f, cz = (pos[a * 3 + 2] + pos[d * 3 + 2]) * 0.5f;
        if (fabsf(cx) < inner_x && fabsf(cz) < inner_z) continue;
      }
      /* counter-clockwise seen from above (+y): a (x0,z0) c (x0,z1) b (x1,z0) */
      idx[k++] = a, idx[k++] = c, idx[k++] = b;
      idx[k++] = b, idx[k++] = c, idx[k++] = d;
    }
  free(in_hole);
  return geo_from(pos, nrm, uv, nv, idx, k);
}

t3_geometry *ck_lathe(const float (*p)[2], int n, int segs) {
  t3_vec2 *pts = malloc(sizeof(t3_vec2) * (size_t)n);
  for (int i = 0; i < n; i++) pts[i] = (t3_vec2){ p[i][0], p[i][1] };
  t3_geometry *g = t3_lathe_geometry_new(pts, n, segs, 0, 6.2831853f);
  free(pts);
  return g;
}

t3_quat ck_quat_y_to(t3_vec3 v) {
  /* shortest arc from (0,1,0) to v */
  float d = v.y;
  if (d < -0.99999f) return (t3_quat){ 1, 0, 0, 0 };
  t3_vec3 c = { v.z, 0, -v.x }; /* (0,1,0) x v */
  t3_quat q = { c.x, c.y, c.z, 1 + d };
  float l = sqrtf(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
  return (t3_quat){ q.x / l, q.y / l, q.z / l, q.w / l };
}

static float ck_ground_last_on = -1e9f; /* box_at registers its box as standing on this (once), when set */
static cw_node box_at(cw_node parent, const char *name, float w, float h, float d, t3_material *m, t3_vec3 at, bool cast, bool receive) {
  cw_node n;
  if (ck_ground_last_on > -1e8f) n = ck_piece_on(parent, name, t3_box_geometry_new(w, h, d, 1, 1, 1), m, cast, receive, ck_ground_last_on), ck_ground_last_on = -1e9f;
  else n = ck_piece(parent, name, t3_box_geometry_new(w, h, d, 1, 1, 1), m, cast, receive);
  cw_node3d_set_position(n, at);
  return n;
}

/* ── the hall ────────────────────────────────────────────────────────── */

static t3_geometry *plane_y(float w, float d) {
  t3_geometry *g = t3_plane_geometry_new(w, d, 1, 1);
  t3_mat4 rx = { { 1, 0, 0, 0, 0, 0, -1, 0, 0, 1, 0, 0, 0, 0, 0, 1 } };
  t3_geometry_apply_matrix4(g, &rx);
  return g;
}

void ck_room_build(cw_node root, const ck_room_desc *d) {
  cw_node room = cw_node_new("Node3D", "Hall");
  cw_node_add_child(root, room);
  float fy = d->floor_y;
  /* the floor: oiled oak boards, a satin finish */
  {
    t3_material *m = ck_coat(1, 1, 1, 0.55f, 0.35f, 0.35f);
    float tile = 2.4f;
    t3_material_set_map(m, ck_tex(ck_art_floor(1024, 8, 0xf100u), 1024, 1024, true, true, d->room_hx * 2 / tile, d->room_hz * 2 / tile));
    t3_release(m->map);
    cw_node n = ck_piece(room, "Floor", plane_y(d->room_hx * 2, d->room_hz * 2), m, false, true);
    cw_node3d_set_position(n, (t3_vec3){ 0, fy, 0 });
  }
  /* the rug under the table: wool, matte */
  {
    float rx = d->table_hx + 0.75f, rz = d->table_hz + 0.75f;
    t3_material *m = ck_std(1, 1, 1, 0.95f, 0);
    t3_material_set_map(m, ck_tex(ck_art_rug(1024, d->rug_field, d->rug_border, 0x2a6u), 1024, 1024, true, false, 1, 1));
    t3_release(m->map);
    cw_node n = ck_piece_on(room, "Rug", t3_box_geometry_new(rx * 2, 0.012f, rz * 2, 1, 1, 1), m, false, true, fy);
    cw_node3d_set_position(n, (t3_vec3){ 0, fy + 0.006f, 0 });
  }
  /* the walls: wainscot panels of dark walnut to the chair rail, damask paper above */
  {
    const float H = 3.0f, wain = 1.05f;
    const float walnut[3] = { 0.075f, 0.036f, 0.018f };
    for (int side = 0; side < 4; side++) {
      bool along_x = side < 2;
      float len = along_x ? d->room_hx * 2 : d->room_hz * 2;
      float off = along_x ? d->room_hz : d->room_hx;
      float sgn = (side & 1) ? 1.0f : -1.0f;
      cw_node wall = cw_node_new("Node3D", "Wall");
      cw_node_add_child(room, wall);
      /* each wall built facing +z at z = 0, then turned into place */
      float yaw = along_x ? (sgn < 0 ? 0.0f : 3.14159265f) : (sgn < 0 ? 1.5707963f : -1.5707963f);
      cw_node3d_set_rotation(wall, (t3_vec3){ 0, yaw, 0 });
      cw_node3d_set_position(wall, along_x ? (t3_vec3){ 0, fy, sgn * off } : (t3_vec3){ sgn * off, fy, 0 });
      t3_material *pm = ck_std(1, 1, 1, 0.9f, 0);
      t3_material_set_map(pm, ck_tex(ck_art_wallpaper(256, d->wall_rgb, 0x3e1u + (uint32_t)side), 256, 256, true, true, len / 0.6f, (H - wain) / 0.6f));
      t3_release(pm->map);
      cw_node paper = ck_piece(wall, "Paper", t3_plane_geometry_new(len, H - wain, 1, 1), pm, false, true);
      cw_node3d_set_position(paper, (t3_vec3){ 0, wain + (H - wain) / 2, 0 });
      t3_material *wm = ck_coat(1, 1, 1, 0.5f, 0.6f, 0.25f);
      t3_material_set_map(wm, ck_tex(ck_art_wood(512, 256, walnut, 0.3f, 0, 0x77u + (uint32_t)side), 512, 256, true, true, len / 1.2f, 1));
      t3_release(wm->map);
      ck_ground_last_on = fy;
      box_at(wall, "Wainscot", len, wain, 0.04f, wm, (t3_vec3){ 0, wain / 2, 0.02f }, false, true);
      /* the chair rail and the skirting */
      box_at(wall, "ChairRail", len, 0.05f, 0.06f, ck_coat(walnut[0] * 0.8f, walnut[1] * 0.8f, walnut[2] * 0.8f, 0.4f, 0.8f, 0.2f), (t3_vec3){ 0, wain, 0.03f }, false, true);
      ck_ground_last_on = fy;
      box_at(wall, "Skirting", len, 0.14f, 0.06f, ck_coat(walnut[0] * 0.6f, walnut[1] * 0.6f, walnut[2] * 0.6f, 0.45f, 0.6f, 0.3f), (t3_vec3){ 0, 0.07f, 0.03f }, false, true);
      /* raised panels on the wainscot */
      int np = (int)(len / 0.9f);
      for (int i = 0; i < np; i++) {
        float x = -len / 2 + (len / (float)np) * ((float)i + 0.5f);
        box_at(wall, "Panel", len / (float)np - 0.14f, wain - 0.32f, 0.016f, ck_coat(walnut[0] * 1.15f, walnut[1] * 1.1f, walnut[2] * 1.05f, 0.45f, 0.6f, 0.25f),
               (t3_vec3){ x, wain / 2, 0.046f }, false, true);
      }
    }
  }
  /* a cue rack on the far wall, cues standing in it */
  {
    cw_node rack = cw_node_new("Node3D", "CueRack");
    cw_node_add_child(room, rack);
    cw_node3d_set_position(rack, (t3_vec3){ -0.9f, fy, -d->room_hz + 0.06f });
    const float walnut[3] = { 0.12f, 0.06f, 0.03f };
    t3_material *m = ck_coat(1, 1, 1, 0.45f, 0.8f, 0.15f);
    t3_material_set_map(m, ck_tex(ck_art_wood(256, 128, walnut, 0.3f, 0, 0x99u), 256, 128, true, false, 1, 1));
    t3_release(m->map);
    box_at(rack, "Back", 1.1f, 1.5f, 0.03f, m, (t3_vec3){ 0, 1.15f, 0.0f }, true, true);
    box_at(rack, "Shelf", 1.1f, 0.04f, 0.12f, ck_coat(walnut[0], walnut[1], walnut[2], 0.45f, 0.8f, 0.15f), (t3_vec3){ 0, 0.42f, 0.06f }, true, true);
    for (int i = 0; i < 6; i++) {
      ck_cue c;
      ck_cue_build(&c, rack, 1);
      float x = -0.45f + 0.18f * (float)i;
      /* the butt on the shelf, the cue leaning back into the clip */
      ck_cue_pose(&c, (t3_vec3){ x, 0.44f + c.len * 0.998f, 0.035f }, 0, 0.0001f, -1.5207963f, 0, true);
      ck_ground_add(c.butt, c.butt_geo, 0, fy + 0.44f, "RackCue");
    }
  }
}

/* ── the environment ─────────────────────────────────────────────────── */

static struct {
  ck_room_desc d;
  t3_scene *scene;
  t3_pmrem_generator *pmrem;
  t3_render_target *env;
  bool pending, ready;
} ENV;

static void emissive_box(t3_scene *s, float w, float h, float d, t3_vec3 at, float r, float g, float b, bool inside) {
  t3_material *m = t3_mesh_basic_material_new(0xffffff);
  m->color = (t3_color){ r, g, b };
  m->tone_mapped = false;
  if (inside) m->side = T3_BACK_SIDE;
  t3_geometry *geo = t3_box_geometry_new(w, h, d, 1, 1, 1);
  t3_mesh *mesh = t3_mesh_new(geo, m);
  mesh->base.position = at;
  t3_object_add(&s->base, mesh);
  t3_release(mesh), t3_release(geo), t3_release(m);
}

/* a flat elliptical glow facing down (half axes rx along x, rz along z) whose brightness falls from the middle to the rim
 * in `layers` nested rings, each a little lower than the one round it so the brighter middle is the one seen from below */
static void emissive_soft(t3_scene *s, float rx, float rz, t3_vec3 at, float r, float g, float b, int layers) {
  for (int k = 0; k < layers; k++) {
    float f = 1.0f - (float)k / (float)layers;              /* this ring's size, 1 the rim */
    float e = layers == 1 ? 1.0f : 0.18f + 0.82f * (1.0f - f * f * f);
    t3_material *m = t3_mesh_basic_material_new(0xffffff);
    m->color = (t3_color){ r * e, g * e, b * e };
    m->tone_mapped = false;
    float sx = rx * f, sz = rz * f, rr = fminf(sx, sz);
    /* a stadium: the round ends' radius is the short half axis, a straight run between them */
    float run = fmaxf(0.0f, sx - rr);
    t3_geometry *geo = t3_cylinder_geometry_new(rr, rr, 0.004f, 48, 1, false);
    for (int end = -1; end <= 1; end += 2) {
      if (run <= 0 && end > 0) break;
      t3_mesh *mesh = t3_mesh_new(geo, m);
      mesh->base.position = (t3_vec3){ at.x + (float)end * run, at.y - 0.002f * (float)k, at.z };
      t3_object_add(&s->base, mesh);
      t3_release(mesh);
    }
    if (run > 0) {
      t3_geometry *bar = t3_box_geometry_new(run * 2, 0.004f, rr * 2, 1, 1, 1);
      t3_mesh *mesh = t3_mesh_new(bar, m);
      mesh->base.position = (t3_vec3){ at.x, at.y - 0.002f * (float)k, at.z };
      t3_object_add(&s->base, mesh);
      t3_release(mesh), t3_release(bar);
    }
    t3_release(geo), t3_release(m);
  }
}

static void env_build(void) {
  const ck_room_desc *d = &ENV.d;
  t3_scene *s = t3_scene_new();
  float fy = d->floor_y, H = 3.0f;
  /* the room: walls warm and dim (paper and wainscot), the floor darker, the ceiling darkest */
  emissive_box(s, d->room_hx * 2, H, d->room_hz * 2, (t3_vec3){ 0, fy + H / 2, 0 }, 0.010f, 0.0065f, 0.004f, true);
  emissive_box(s, d->room_hx * 2 - 0.02f, 0.01f, d->room_hz * 2 - 0.02f, (t3_vec3){ 0, fy + 0.01f, 0 }, 0.006f, 0.0035f, 0.002f, false);
  emissive_box(s, d->room_hx * 2 - 0.02f, 0.01f, d->room_hz * 2 - 0.02f, (t3_vec3){ 0, fy + H - 0.01f, 0 }, 0.008f, 0.006f, 0.005f, false);
  /* the lamp over the table, as the lacquer sees it: ONE soft diffuser, round over a single shade and a long rounded bar
   * over a row of them (a square or a row of separate mouths reads on every ball as a pair of eyes). Its glow falls off
   * from the middle to the rim, so the highlight on a ball is soft-edged; the shade's dim green glass rings it. */
  {
    float lo = d->lamp_x[0], hi = d->lamp_x[0];
    for (int i = 1; i < d->lamps; i++) lo = fminf(lo, d->lamp_x[i]), hi = fmaxf(hi, d->lamp_x[i]);
    /* one shade: a wide round mouth; a row: a slim bar, so the fixture sends the cloth about the light its separate
     * mouths did (the environment's light is unshadowed: more of it would wash the balls' contact shadows out) */
    const float shade = d->lamps > 1 ? 0.12f : 0.24f, glow = d->lamps > 1 ? 5.0f / 9.0f : 1.0f;
    float rx = (hi - lo) / 2 + shade, rz = shade, cx = (lo + hi) / 2, y = fy + d->lamp_y - 0.12f;
    emissive_soft(s, rx + 0.03f, rz + 0.03f, (t3_vec3){ cx, y + 0.04f, 0 }, 0.05f, 0.12f, 0.06f, 1);
    emissive_soft(s, rx, rz, (t3_vec3){ cx, y, 0 }, 9.0f * glow, 7.4f * glow, 5.2f * glow, 7);
  }
  /* the cloth under the lamps, bright in their pool; the rails' dark wood round it */
  emissive_box(s, d->table_hx * 2, 0.01f, d->table_hz * 2, (t3_vec3){ 0, d->cloth_y - 0.03f, 0 }, 0.05f, 0.03f, 0.02f, false);
  emissive_box(s, d->table_hx * 2 - 0.2f, 0.012f, d->table_hz * 2 - 0.2f, (t3_vec3){ 0, d->cloth_y - 0.02f, 0 }, d->cloth_rgb[0] * 0.5f,
               d->cloth_rgb[1] * 0.5f, d->cloth_rgb[2] * 0.5f, false);
  /* wall sconces, a warm glow on each long wall, and a soft red neon over the bar */
  for (int i = -1; i <= 1; i += 2)
    for (int k = -1; k <= 1; k++) {
      emissive_box(s, 0.12f, 0.2f, 0.04f, (t3_vec3){ (float)k * d->room_hx * 0.6f, fy + 1.9f, (float)i * (d->room_hz - 0.05f) }, 1.2f, 0.85f, 0.5f, false);
    }
  emissive_box(s, 0.04f, 0.08f, 1.2f, (t3_vec3){ d->room_hx - 0.05f, fy + 2.1f, 0.6f }, 2.6f, 0.35f, 0.25f, false);
  emissive_box(s, 0.04f, 0.6f, 0.9f, (t3_vec3){ -d->room_hx + 0.05f, fy + 1.7f, -0.4f }, 0.25f, 0.30f, 0.38f, false); /* a window, night blue */
  ENV.scene = s;
}

static bool env_active(const cw_pass_ctx *ctx, void *u) {
  (void)ctx, (void)u;
  return ENV.pending;
}
static void env_exec(cw_pass_ctx *ctx, void *u) {
  (void)u;
  t3_renderer *r = ctx->renderer;
  if (!r) return;
  ENV.pending = false;
  bool wgpu = cw_gpu_backend() == CW_GPU_WEBGPU;
  if (wgpu) t3_renderer_set_external_encoder(r, 0); /* the PMREM submits its own buffers, as the engine's sky pass */
  if (!ENV.pmrem) ENV.pmrem = t3_pmrem_generator_new(r);
  if (!ENV.scene) env_build();
  ENV.env = t3_pmrem_from_scene_ex(ENV.pmrem, ENV.scene, 0.02f, 0.05f, 30.0f,
                                   &(t3_pmrem_scene_options){ .size = 256, .position = { 0, ENV.d.cloth_y + 0.05f, 0 } });
  if (!wgpu) t3_renderer_reset_bindings(r);
  if (ENV.env) {
    t3_scene_set_environment(ctx->scene3d ? ctx->scene3d : cw_render3d_scene(ctx->tree), ENV.env->texture);
    ENV.ready = true;
  }
}

void ck_env_init(cw_tree *tree, const ck_room_desc *d) {
  ENV.d = *d;
  ENV.pending = true;
  cw_pipeline_add_pass(cw_pipeline_of(tree), &(cw_pass_desc){ .name = "ck_env", .phase = CW_PHASE_SHADOW, .order = 50, .active = env_active,
                                                             .execute = env_exec, .webgpu = true });
}

bool ck_env_ready(void) { return ENV.ready; }

void ck_env_aim(t3_material *m, t3_vec3 at, t3_vec3 lamp) {
  float dx = lamp.x - at.x, dy = lamp.y - at.y, dz = lamp.z - at.z, l = sqrtf(dx * dx + dy * dy + dz * dz);
  if (l < 1e-5f) return;
  dx /= l, dy /= l, dz /= l;
  /* the rotation applies to a material's own environment map only (with the scene's, the scene's rotation is used):
   * the prefiltered hall becomes the material's own once it exists */
  if (!ENV.env) return;
  if (m->env_map != ENV.env->texture) t3_material_set_texture(m, T3_ENV_MAP, ENV.env->texture);
  /* XYZ order: Rz then Rx takes +y to (-sin z, cos z cos x, cos z sin x) */
  m->env_map_rotation = (t3_euler){ atan2f(dz, dy), 0, -asinf(dx), T3_XYZ };
}

/* ── the cue ─────────────────────────────────────────────────────────── */

void ck_cue_build(ck_cue *c, cw_node parent, float s) {
  memset(c, 0, sizeof *c);
  c->scale = s;
  c->node = cw_node_new("Node3D", "Cue");
  cw_node_add_child(parent, c->node);
  /* along +y from the tip (y = 0) to the butt; radii and lengths of a real cue, metres */
  const float tip = 0.009f, fer = 0.022f, shaft = 0.70f, joint = 0.022f, fore = 0.36f, wrap = 0.26f, sleeve = 0.085f, bump = 0.012f;
  float y = 0;
  struct { float len, r0, r1; t3_material *m; } part[8];
  const float maple[3] = { ck_lin(254), ck_lin(232), ck_lin(214) };
  t3_material *shaft_m = ck_coat(maple[0], maple[1], maple[2], 0.35f, 0.7f, 0.12f);
  c->shaft = shaft_m;
  t3_retain(shaft_m);
  const float ebony[3] = { 0.028f, 0.020f, 0.016f };
  t3_material *ebony_m = ck_coat(1, 1, 1, 0.3f, 1.0f, 0.06f);
  t3_material_set_map(ebony_m, ck_tex(ck_art_wood(256, 64, ebony, 0.35f, 0, 0x51u), 256, 64, true, false, 1, 1));
  t3_release(ebony_m->map);
  part[0] = (typeof(part[0])){ tip, 0.0062f, 0.0064f, ck_std(0.10f, 0.22f, 0.45f, 0.95f, 0) };              /* leather, chalked blue */
  part[1] = (typeof(part[1])){ fer, 0.0064f, 0.0066f, ck_coat(0.80f, 0.78f, 0.72f, 0.3f, 0.6f, 0.1f) };     /* the ferrule */
  part[2] = (typeof(part[2])){ shaft, 0.0066f, 0.0102f, shaft_m };                                          /* maple */
  part[3] = (typeof(part[3])){ joint, 0.0106f, 0.0106f, ck_std(0.85f, 0.85f, 0.88f, 0.22f, 1) };            /* a steel joint */
  part[4] = (typeof(part[4])){ fore, 0.0106f, 0.0122f, ebony_m };                                           /* the ebony forearm */
  part[5] = (typeof(part[5])){ wrap, 0.0126f, 0.0130f, ck_std(0.030f, 0.030f, 0.032f, 0.75f, 0) };          /* linen wrap */
  part[6] = (typeof(part[6])){ sleeve, 0.0132f, 0.0140f, ebony_m };                                         /* the butt sleeve */
  part[7] = (typeof(part[7])){ bump, 0.0138f, 0.0128f, ck_std(0.02f, 0.02f, 0.02f, 0.8f, 0) };              /* the rubber bumper */
  t3_retain(ebony_m);
  for (int i = 0; i < 8; i++) {
    const float p[][2] = { { 0.0001f, y * s }, { part[i].r0 * s, y * s }, { part[i].r1 * s, (y + part[i].len) * s }, { 0.0001f, (y + part[i].len) * s } };
    t3_geometry *g = ck_lathe(p, 4, 20);
    if (i == 7) c->butt_geo = g, t3_retain(g);
    cw_node pn = ck_piece(c->node, "CuePart", g, part[i].m, true, true);
    if (i == 7) c->butt = pn;
    y += part[i].len;
  }
  /* inlays: four mother-of-pearl points on the forearm and a ring at the sleeve */
  for (int k = 0; k < 4; k++) {
    float a = (float)k * 1.5707963f;
    cw_node n = ck_piece(c->node, "Inlay", t3_box_geometry_new(0.004f * s, 0.07f * s, 0.004f * s, 1, 1, 1), ck_coat(0.85f, 0.86f, 0.9f, 0.2f, 1, 0.05f), false, false);
    float yy = (tip + fer + shaft + joint + fore - 0.07f) * s, rr = 0.0118f * s;
    cw_node3d_set_position(n, (t3_vec3){ cosf(a) * rr, yy, sinf(a) * rr });
    cw_node3d_set_rotation(n, (t3_vec3){ 0, -a, 0 });
  }
  c->len = y * s;
}

void ck_cue_pose(ck_cue *c, t3_vec3 tip, float dx, float dz, float elev, float power, bool show) {
  cw_node_set(c->node, "visible", cw_val_bool(show));
  if (!show) return;
  float l = sqrtf(dx * dx + dz * dz);
  if (l < 1e-6f) dx = 1, dz = 0, l = 1;
  dx /= l, dz /= l;
  /* back from the tip, raised at the butt */
  t3_vec3 back = { -dx * cosf(elev), sinf(elev), -dz * cosf(elev) };
  cw_node3d_set_position(c->node, tip);
  cw_node3d_set_quaternion(c->node, ck_quat_y_to(back));
  float rgb[3];
  ck_stick_color(power, rgb);
  c->shaft->color = (t3_color){ ck_lin(rgb[0] * 255), ck_lin(rgb[1] * 255), ck_lin(rgb[2] * 255) };
}

/* ── mapping ─────────────────────────────────────────────────────────── */

bool ck_to_canvas(cw_node cam, float cw, float ch, t3_vec3 p, float *x, float *y) {
  float depth;
  cw_vec2 s = cw_camera3d_world_to_screen(cam, (cw_rect){ 0, 0, cw, ch }, p, &depth);
  *x = s.x, *y = s.y;
  return depth > 0;
}

bool ck_from_canvas(cw_node cam, float cw, float ch, float cx, float cy, float plane_y, float *x, float *z) {
  cw_ray3d r = cw_camera3d_screen_ray(cam, (cw_rect){ 0, 0, cw, ch }, (cw_vec2){ cx, cy });
  if (fabsf(r.direction.y) < 1e-5f) return false;
  float t = (plane_y - r.origin.y) / r.direction.y;
  if (t < 0) return false;
  *x = r.origin.x + r.direction.x * t, *z = r.origin.z + r.direction.z * t;
  return true;
}

void ck_cue_clear(t3_vec3 *tip, float dx, float dz, float hw, float hh, float top_y, float *elev) {
  float l = sqrtf(dx * dx + dz * dz);
  if (l < 1e-6f) return;
  dx /= l, dz /= l;
  float bx = -dx, bz = -dz; /* the way the cue runs back from the tip */
  if (fabsf(tip->x) >= hw || fabsf(tip->z) >= hh) {
    /* drawn back past the cushion: the tip rides over the rail */
    if (tip->y < top_y) tip->y = top_y;
    return;
  }
  float t = 1e9f;
  if (bx > 1e-5f) t = fminf(t, (hw - tip->x) / bx);
  if (bx < -1e-5f) t = fminf(t, (-hw - tip->x) / bx);
  if (bz > 1e-5f) t = fminf(t, (hh - tip->z) / bz);
  if (bz < -1e-5f) t = fminf(t, (-hh - tip->z) / bz);
  float need = atan2f(top_y - tip->y, fmaxf(t, 0.004f));
  if (need > *elev) *elev = fminf(need, 1.2f);
}

/* ── grounding ───────────────────────────────────────────────────────── */

#define CK_GROUND_MAX 160
static struct {
  struct { cw_node node; t3_box3 box; float radius, support; bool active; char name[24]; } it[CK_GROUND_MAX];
  int n;
  cw_node cam;
} GR;

int ck_ground_add(cw_node n, t3_geometry *g, float radius, float support_y, const char *name) {
  if (GR.n >= CK_GROUND_MAX) return -1;
  int i = GR.n++;
  GR.it[i].node = n, GR.it[i].radius = radius, GR.it[i].support = support_y, GR.it[i].active = true;
  if (g) {
    if (!g->has_bounding_box) t3_geometry_compute_bounding_box(g);
    GR.it[i].box = g->bounding_box;
  }
  snprintf(GR.it[i].name, sizeof GR.it[i].name, "%s", name);
  return i;
}

void ck_ground_set(int i, float support_y, bool active) {
  if (i < 0 || i >= GR.n) return;
  GR.it[i].support = support_y, GR.it[i].active = active;
}

cw_node ck_piece_on(cw_node parent, const char *name, t3_geometry *g, t3_material *m, bool cast, bool receive, float support_y) {
  t3_retain(g);
  cw_node n = ck_piece(parent, name, g, m, cast, receive);
  ck_ground_add(n, g, 0, support_y, name);
  t3_release(g);
  return n;
}

/* the lowest point of a registered prop, world y (its box's corners through its global transform; a sphere: its centre
 * less its scaled radius) */
static float ground_bottom(int i) {
  const t3_mat4 *m = cw_node3d_global_transform(GR.it[i].node);
  if (!m) return 0;
  const float *e = m->e;
  if (GR.it[i].radius > 0) {
    float sy = sqrtf(e[4] * e[4] + e[5] * e[5] + e[6] * e[6]);
    return e[13] - GR.it[i].radius * sy;
  }
  float lo = 1e9f;
  for (int c = 0; c < 8; c++) {
    t3_box3 b = GR.it[i].box;
    float x = c & 1 ? b.max.x : b.min.x, y = c & 2 ? b.max.y : b.min.y, z = c & 4 ? b.max.z : b.min.z;
    float wy = e[1] * x + e[5] * y + e[9] * z + e[13];
    if (wy < lo) lo = wy;
  }
  return lo;
}

float ck_ground_worst(int *worst) {
  float hi = -1e9f;
  int w = -1;
  for (int i = 0; i < GR.n; i++) {
    if (!GR.it[i].active || !cw_node_visible_in_tree(GR.it[i].node)) continue;
    float gap = ground_bottom(i) - GR.it[i].support;
    if (gap > hi) hi = gap, w = i;
  }
  if (worst) *worst = w;
  return hi;
}

/* the channel's `ground`: every active prop's gap over what it stands on (mm; above 0 hovers, below 0 sits in it) */
static void cmd_ground(int argc, const char **argv, cw_reply *r) {
  (void)argc, (void)argv;
  int w;
  float hi = ck_ground_worst(&w);
  cw_reply_printf(r, "{\"props\":%d,\"max_hover_mm\":%.3f,\"worst\":", GR.n, hi * 1000);
  cw_reply_str(r, w >= 0 ? GR.it[w].name : "");
  cw_reply_printf(r, ",\"items\":[");
  bool first = true;
  for (int i = 0; i < GR.n; i++) {
    if (!GR.it[i].active || !cw_node_visible_in_tree(GR.it[i].node)) continue;
    cw_reply_printf(r, "%s{\"name\":", first ? "" : ",");
    cw_reply_str(r, GR.it[i].name);
    const t3_mat4 *m = cw_node3d_global_transform(GR.it[i].node);
    cw_reply_printf(r, ",\"gap_mm\":%.3f,\"x\":%.4f,\"y\":%.4f,\"z\":%.4f,\"r\":%.4f,\"support\":%.4f}", (ground_bottom(i) - GR.it[i].support) * 1000,
                    m ? m->e[12] : 0, m ? m->e[13] : 0, m ? m->e[14] : 0, GR.it[i].radius, GR.it[i].support);
    first = false;
  }
  cw_reply_printf(r, "]}");
}

/* the channel's `cam ex ey ez tx ty tz`: park the camera (the grounding check's low views); `cam off` gives it back */
static bool cam_parked;
static t3_vec3 cam_eye, cam_at;
static void cmd_cam(int argc, const char **argv, cw_reply *r) {
  if (argc == 2 && !strcmp(argv[1], "off")) {
    cam_parked = false;
    cw_reply_printf(r, "{\"parked\":false}");
    return;
  }
  if (argc != 7) {
    cw_reply_error(r, "usage: cam ex ey ez tx ty tz | cam off");
    return;
  }
  cam_eye = (t3_vec3){ (float)atof(argv[1]), (float)atof(argv[2]), (float)atof(argv[3]) };
  cam_at = (t3_vec3){ (float)atof(argv[4]), (float)atof(argv[5]), (float)atof(argv[6]) };
  cam_parked = true;
  ck_ground_camera_apply();
  cw_reply_printf(r, "{\"parked\":true}");
}

void ck_ground_camera_apply(void) {
  if (!cam_parked || !cw_node_valid(GR.cam)) return;
  cw_node3d_set_position(GR.cam, cam_eye);
  cw_node3d_look_at(GR.cam, cam_at, (t3_vec3){ 0, 1, 0 });
}
bool ck_ground_camera_parked(void) { return cam_parked; }

static void cmd_raise(int argc, const char **argv, cw_reply *r);
static void cmd_project(int argc, const char **argv, cw_reply *r);
void ck_ground_debug(cw_node camera) {
  GR.cam = camera;
  cw_debug_command("ground", "ground: every prop's gap over the surface it stands on (mm)", cmd_ground);
  cw_debug_command("raise", "raise <prop name> <metres>: lift a prop (the grounding gate's control)", cmd_raise);
  cw_debug_command("project", "project x y z: a world point on the 1920 x 1080 canvas", cmd_project);
  cw_debug_command("cam", "cam ex ey ez tx ty tz | cam off: park the camera (the grounding check's low views)", cmd_cam);
}

/* the channel's `raise <name> <metres>`: lift the first prop of that name (the grounding gate's control: a raised
 * prop must fail it) */
static void cmd_raise(int argc, const char **argv, cw_reply *r) {
  if (argc != 3) {
    cw_reply_error(r, "usage: raise <prop name> <metres>");
    return;
  }
  for (int i = 0; i < GR.n; i++)
    if (!strcmp(GR.it[i].name, argv[1])) {
      t3_vec3 p = cw_node3d_position(GR.it[i].node);
      cw_node3d_set_position(GR.it[i].node, (t3_vec3){ p.x, p.y + (float)atof(argv[2]), p.z });
      cw_reply_printf(r, "{\"raised\":");
      cw_reply_str(r, GR.it[i].name);
      cw_reply_printf(r, "}");
      return;
    }
  cw_reply_error(r, "no prop named %s", argv[1]);
}

/* the channel's `project x y z`: a world point on the canvas (1920 x 1080), for the grounding check's samples */
static void cmd_project(int argc, const char **argv, cw_reply *r) {
  if (argc != 4) {
    cw_reply_error(r, "usage: project x y z");
    return;
  }
  float x, y;
  bool front = ck_to_canvas(GR.cam, 1920, 1080, (t3_vec3){ (float)atof(argv[1]), (float)atof(argv[2]), (float)atof(argv[3]) }, &x, &y);
  cw_reply_printf(r, "{\"x\":%.2f,\"y\":%.2f,\"front\":%s}", x, y, front ? "true" : "false");
}
