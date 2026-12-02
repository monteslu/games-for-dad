/* tt_room: see tt_room.h. Everything is built here at load with the mesh builder in tt_geo.c, dressed in the
 * surfaces of tt_tex.c (painted ones, and photographed wood). Sizes are a real card table's: a 86 cm square of baize
 * at 74.5 cm, a padded rail 7.5 cm wide, chairs with their seats at 46 cm. */
#include "tt_room.h"

#include <math.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#include "cartwheel/core.h"
#include "cartwheel/debug.h"
#include "tt_geo.h"
#include "tt_tex.h"

#define PI_F 3.14159265f

/* ── small helpers ── */

static t3_material *mat_std(uint32_t rgb, float rough, float metal)
{
  t3_material *m = t3_mesh_standard_material_new(rgb);
  m->roughness = rough, m->metalness = metal;
  return m;
}

static t3_material *mat_surface(const tt_surface *s, t3_color tint, float rough, float metal, bool physical)
{
  t3_material *m = physical ? t3_mesh_physical_material_new(0xffffff) : t3_mesh_standard_material_new(0xffffff);
  m->color = tint;
  m->roughness = rough, m->metalness = metal;
  if (s->color) t3_material_set_texture(m, T3_MAP, s->color);
  if (s->normal) t3_material_set_texture(m, T3_NORMAL_MAP, s->normal);
  if (s->rough) t3_material_set_texture(m, T3_ROUGHNESS_MAP, s->rough);
  if (s->shared) m->roughness = 1.0f; /* (a photographed roughness map is the roughness: three multiplies the two) */
  return m;
}

static void surface_release(tt_surface *s)
{
  if (s->shared) return; /* the resources keep them */
  if (s->color) t3_release(s->color);
  if (s->normal) t3_release(s->normal);
  if (s->rough) t3_release(s->rough);
  memset(s, 0, sizeof *s);
}

cw_node tt_piece(cw_node parent, const char *name, t3_geometry *g, t3_material *m, bool cast, bool receive)
{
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

/* ── grounding: every placed prop names what holds it up, and tt_room_ground_check measures it each frame ── */
enum { G_BOTTOM, G_TOP, G_BACK }; /* its lowest point on a support, its highest at the ceiling, its back on the north wall */
static struct { cw_node node, parent; float local_min, support, tol; int kind; const char *name; } GP[64];
static int NGP;
static cw_node RAISE[4];
static int NRAISE;
static bool RAISED;

/* tt_piece, and the prop's contact registered: support is the world height (G_BOTTOM, G_TOP) or z (G_BACK) it must
 * meet; tol how far it may sink into it (a cushion in its frame); floating by more than 2 mm always fails */
static cw_node gpiece(cw_node parent, const char *name, t3_geometry *g, t3_material *m, bool cast, bool receive, int kind,
                      float support, float tol)
{
  t3_geometry_compute_bounding_box(g);
  float lm = kind == G_BOTTOM ? g->bounding_box.min.y : kind == G_TOP ? g->bounding_box.max.y : g->bounding_box.min.z;
  cw_node n = tt_piece(parent, name, g, m, cast, receive);
  if (NGP >= 64) CW_FATAL("tricktable: more than 64 grounded props");
  GP[NGP].node = n, GP[NGP].parent = parent, GP[NGP].local_min = lm, GP[NGP].support = support, GP[NGP].tol = tol;
  GP[NGP].kind = kind, GP[NGP].name = name;
  NGP++;
  return n;
}

int tt_room_ground_check(char *worst, int cap)
{
  /* TT_TEST_RAISE=1 (the control): the probed props lifted 5 cm off what holds them */
  if (cw_test_env("TT_TEST_RAISE") && !RAISED) {
    for (int i = 0; i < NRAISE; i++) {
      t3_vec3 p = cw_node3d_position(RAISE[i]);
      p.y += 0.05f;
      cw_node3d_set_position(RAISE[i], p);
    }
    RAISED = true;
  }
  int bad = 0;
  float worst_gap = 0;
  for (int i = 0; i < NGP; i++) {
    t3_vec3 a = cw_node3d_position(GP[i].node), b = cw_node3d_position(GP[i].parent);
    float at = GP[i].kind == G_BACK ? a.z + b.z + GP[i].local_min : a.y + b.y + GP[i].local_min;
    float gap = GP[i].kind == G_TOP ? GP[i].support - at : at - GP[i].support; /* > 0: off its support */
    if (gap > 0.002f || gap < -GP[i].tol - 0.002f) {
      bad++;
      if (fabsf(gap) > worst_gap && worst) {
        worst_gap = fabsf(gap);
        snprintf(worst, (size_t)cap, "%s %.1f mm", GP[i].name, gap * 1000);
      }
    }
  }
  return bad;
}

int tt_room_props(void) { return NGP; }

/* points round a rounded rectangle (counter-clockwise seen from +y), with each point's outward normal */
static int rrect_ring(float hx, float hz, float rc, int cs, float (*p)[2], float (*n)[2])
{
  static const float CX[4] = {1, -1, -1, 1}, CZ[4] = {-1, -1, 1, 1};
  int k = 0;
  for (int c = 0; c < 4; c++)
    for (int s = 0; s <= cs; s++) {
      /* corner c's arc: from angle (c * 90 - 90 + 90) .. : top right starts pointing +x, turning toward -z */
      float a = PI_F * 0.5f * ((float)c + (float)s / (float)cs);
      float nx = cosf(a), nz = -sinf(a);
      p[k][0] = CX[c] * (hx - rc) + rc * nx, p[k][1] = CZ[c] * (hz - rc) + rc * nz;
      n[k][0] = nx, n[k][1] = nz;
      k++;
    }
  return k;
}

t3_geometry *tt_sweep_rrect(float hx, float hz, float rc, const float (*prof)[2], int np, int corner_segs, float y0, float uv_scale)
{
  int nr = 4 * (corner_segs + 1);
  float (*p)[2] = malloc(sizeof(float) * 2 * (size_t)nr), (*n)[2] = malloc(sizeof(float) * 2 * (size_t)nr);
  rrect_ring(hx, hz, rc, corner_segs, p, n);
  int nv = (nr + 1) * np;
  float *pos = malloc(sizeof(float) * 3 * (size_t)nv), *nrm = malloc(sizeof(float) * 3 * (size_t)nv), *uv = malloc(sizeof(float) * 2 * (size_t)nv);
  unsigned *idx = malloc(sizeof(unsigned) * 6 * (size_t)nr * (size_t)(np - 1));
  /* the length along the ring (u) and along the profile (v), for the texture */
  float *ru = malloc(sizeof(float) * (size_t)(nr + 1)), *pv = malloc(sizeof(float) * (size_t)np);
  ru[0] = 0;
  for (int i = 1; i <= nr; i++) {
    int a = i - 1, b = i % nr;
    ru[i] = ru[i - 1] + hypotf(p[b][0] - p[a][0], p[b][1] - p[a][1]);
  }
  pv[0] = 0;
  for (int j = 1; j < np; j++) pv[j] = pv[j - 1] + hypotf(prof[j][0] - prof[j - 1][0], prof[j][1] - prof[j - 1][1]);
  int v = 0;
  for (int i = 0; i <= nr; i++) {
    int r = i % nr;
    for (int j = 0; j < np; j++) {
      float d = prof[j][0], y = prof[j][1];
      /* the profile's own normal in its (d, y) plane: perpendicular to the segment, pointing out of the solid */
      int a = j > 0 ? j - 1 : 0, b = j < np - 1 ? j + 1 : np - 1;
      float td = prof[b][0] - prof[a][0], ty = prof[b][1] - prof[a][1];
      /* the profile runs inner to outer over the top: outside is on its left as it goes (up at the crown, out down the
       * outer face). (ty, -td) pointed into the solid: the rail and the frame were lit from inside and read near black) */
      float nd = -ty, ny = td;
      float l = hypotf(nd, ny);
      if (l < 1e-9f) l = 1;
      nd /= l, ny /= l;
      pos[v * 3] = p[r][0] + n[r][0] * d, pos[v * 3 + 1] = y0 + y, pos[v * 3 + 2] = p[r][1] + n[r][1] * d;
      nrm[v * 3] = n[r][0] * nd, nrm[v * 3 + 1] = ny, nrm[v * 3 + 2] = n[r][1] * nd;
      uv[v * 2] = ru[i] * uv_scale, uv[v * 2 + 1] = pv[j] * uv_scale;
      v++;
    }
  }
  int k = 0;
  for (int i = 0; i < nr; i++)
    for (int j = 0; j < np - 1; j++) {
      unsigned a = (unsigned)(i * np + j), b = a + 1, c = a + (unsigned)np, d = c + 1;
      idx[k++] = a, idx[k++] = b, idx[k++] = c;
      idx[k++] = b, idx[k++] = d, idx[k++] = c;
    }
  t3_geometry *g = t3_geometry_new();
  t3_geometry_set_attribute(g, T3_ATTR_POSITION, t3_attribute_new(T3_FLOAT32, pos, nv, 3));
  t3_geometry_set_attribute(g, T3_ATTR_NORMAL, t3_attribute_new(T3_FLOAT32, nrm, nv, 3));
  t3_geometry_set_attribute(g, T3_ATTR_UV, t3_attribute_new(T3_FLOAT32, uv, nv, 2));
  t3_geometry_set_index(g, t3_attribute_new(T3_UINT32, idx, k, 1));
  t3_geometry_compute_bounding_sphere(g);
  t3_geometry_compute_bounding_box(g);
  free(p), free(n), free(pos), free(nrm), free(uv), free(idx), free(ru), free(pv);
  return g;
}

t3_geometry *tt_rrect_cap(float hx, float hz, float rc, int corner_segs, float y, float uv_scale)
{
  int nr = 4 * (corner_segs + 1);
  float (*p)[2] = malloc(sizeof(float) * 2 * (size_t)nr), (*n)[2] = malloc(sizeof(float) * 2 * (size_t)nr);
  rrect_ring(hx, hz, rc, corner_segs, p, n);
  int nv = nr + 1;
  float *pos = malloc(sizeof(float) * 3 * (size_t)nv), *nrm = malloc(sizeof(float) * 3 * (size_t)nv), *uv = malloc(sizeof(float) * 2 * (size_t)nv);
  unsigned *idx = malloc(sizeof(unsigned) * 3 * (size_t)nr);
  pos[0] = 0, pos[1] = y, pos[2] = 0;
  for (int i = 0; i < nv; i++) nrm[i * 3] = 0, nrm[i * 3 + 1] = 1, nrm[i * 3 + 2] = 0;
  uv[0] = 0.5f * uv_scale, uv[1] = 0.5f * uv_scale;
  for (int i = 0; i < nr; i++) {
    pos[(i + 1) * 3] = p[i][0], pos[(i + 1) * 3 + 1] = y, pos[(i + 1) * 3 + 2] = p[i][1];
    uv[(i + 1) * 2] = (p[i][0] / (2 * hx) + 0.5f) * uv_scale, uv[(i + 1) * 2 + 1] = (0.5f - p[i][1] / (2 * hz)) * uv_scale;
  }
  int k = 0;
  for (int i = 0; i < nr; i++) {
    /* counter-clockwise seen from above (the ring runs counter-clockwise from above) */
    idx[k++] = 0, idx[k++] = (unsigned)(1 + i), idx[k++] = (unsigned)(1 + (i + 1) % nr);
  }
  t3_geometry *g = t3_geometry_new();
  t3_geometry_set_attribute(g, T3_ATTR_POSITION, t3_attribute_new(T3_FLOAT32, pos, nv, 3));
  t3_geometry_set_attribute(g, T3_ATTR_NORMAL, t3_attribute_new(T3_FLOAT32, nrm, nv, 3));
  t3_geometry_set_attribute(g, T3_ATTR_UV, t3_attribute_new(T3_FLOAT32, uv, nv, 2));
  t3_geometry_set_index(g, t3_attribute_new(T3_UINT32, idx, k, 1));
  t3_geometry_compute_bounding_sphere(g);
  t3_geometry_compute_bounding_box(g);
  free(p), free(n), free(pos), free(nrm), free(uv), free(idx);
  return g;
}

/* a turned profile (radius, height) round the vertical axis, listed bottom to top */
static t3_geometry *lathe(const float (*p)[2], int n, int segs)
{
  t3_vec2 *pts = malloc(sizeof(t3_vec2) * (size_t)n);
  for (int i = 0; i < n; i++) pts[i] = (t3_vec2){p[i][0], p[i][1]};
  t3_geometry *g = t3_lathe_geometry_new(pts, n, segs, 0, 2 * PI_F);
  free(pts);
  return g;
}

/* a lathe's uv in metres over `tile`: u along the profile (the grain runs up a turned leg, as it does in the
 * blank it was turned from), v round it */
static void lathe_retile(t3_geometry *g, const float (*p)[2], int n, int segs, float tile)
{
  float *len = malloc(sizeof(float) * (size_t)n), rmax = 0;
  len[0] = 0;
  for (int j = 1; j < n; j++) len[j] = len[j - 1] + hypotf(p[j][0] - p[j - 1][0], p[j][1] - p[j - 1][1]);
  for (int j = 0; j < n; j++) rmax = fmaxf(rmax, p[j][0]);
  t3_attribute *uv = g->attributes[T3_ATTR_UV];
  if (uv->count != (segs + 1) * n) CW_FATAL("tricktable: a lathe of %d points and %d sides has %d vertices", n, segs, uv->count);
  float *f = (float *)uv->array;
  for (int i = 0; i <= segs; i++)
    for (int j = 0; j < n; j++) {
      f[(i * n + j) * 2] = len[j] / tile;
      f[(i * n + j) * 2 + 1] = (float)i / (float)segs * 2 * PI_F * rmax / tile;
    }
  free(len);
}

static t3_geometry *plane_y(float w, float d, float uv_w, float uv_d)
{
  t3_geometry *g = t3_plane_geometry_new(w, d, 1, 1);
  t3_geometry_rotate_x(g, -PI_F * 0.5f);
  t3_attribute *uv = g->attributes[T3_ATTR_UV];
  float *f = (float *)uv->array;
  for (int k = 0; k < uv->count; k++) f[k * 2] *= uv_w, f[k * 2 + 1] *= uv_d;
  return g;
}

/* a wall: a vertical plane facing `face` (+x, -x, +z), from y0 to y1, its uv in metres times `uvk` */
static t3_geometry *wall_plane(float len, float y0, float y1, float uvk)
{
  t3_geometry *g = t3_plane_geometry_new(len, y1 - y0, 1, 1);
  t3_geometry_translate(g, 0, (y0 + y1) * 0.5f, 0);
  t3_attribute *uv = g->attributes[T3_ATTR_UV];
  float *f = (float *)uv->array;
  for (int k = 0; k < uv->count; k++) f[k * 2] *= len * uvk, f[k * 2 + 1] *= (y1 - y0) * uvk;
  return g;
}

static cw_node place(cw_node n, float x, float y, float z, float yaw)
{
  cw_node3d_set_position(n, (t3_vec3){x, y, z});
  cw_node3d_set_rotation(n, (t3_vec3){0, yaw, 0});
  return n;
}

/* ── the room ── */

#define ROOM_W 3.2f   /* half width (x) */
#define ROOM_N 2.4f   /* the north wall's distance */
#define ROOM_S 2.6f   /* the south wall (behind you) */
#define ROOM_H 3.0f
#define WAINSCOT 0.95f  /* the chair rail */
#define PANEL_Y0 0.12f  /* the baseboard's top */

static void build_shell(cw_node w)
{
  /* a herringbone parquet floor (the photograph is 3.4 m square) */
  tt_surface fl = tt_tex_file("parquet");
  float fw = 2 * ROOM_W, fd = ROOM_N + ROOM_S;
  t3_geometry *g = plane_y(fw, fd, fw / 3.4f, fd / 3.4f);
  t3_geometry_translate(g, 0, 0, (ROOM_S - ROOM_N) * 0.5f);
  /* (stained darker and warmer than the bare oak photographed) */
  gpiece(w, "Floor", g, mat_surface(&fl, (t3_color){0.62f, 0.5f, 0.42f}, 1, 0, false), false, true, G_BOTTOM, 0, 0);
  surface_release(&fl);

  /* walls: damask paper over raised-panel wainscoting, a chair rail between, a baseboard at the foot */
  tt_surface paper = tt_tex_wallpaper(512), panels = tt_tex_file("panels"), wal = tt_tex_file("wood");
  struct { float x, z, yaw, len; } W[3] = {
    {0, -ROOM_N, 0, 2 * ROOM_W},                            /* north, facing +z */
    {-ROOM_W, (ROOM_S - ROOM_N) * 0.5f, PI_F * 0.5f, fd},   /* west, facing +x */
    {ROOM_W, (ROOM_S - ROOM_N) * 0.5f, -PI_F * 0.5f, fd},   /* east, facing -x */
  };
  for (int i = 0; i < 3; i++) {
    cw_node wall = cw_node_new("Node3D", "Wall");
    cw_node_add_child(w, wall);
    place(wall, W[i].x, 0, W[i].z, W[i].yaw);
    tt_piece(wall, "Paper", wall_plane(W[i].len, WAINSCOT + 0.05f, ROOM_H, 1.0f / 0.7f), mat_surface(&paper, (t3_color){1, 1, 1}, 0.9f, 0, false), false, true);
    /* the wainscot: two rows of raised panels (the photograph is 2.1 m square, five rows of two panels: two rows here,
     * from the baseboard to the chair rail, at that size) */
    t3_geometry *pg = wall_plane(W[i].len, PANEL_Y0, WAINSCOT, 0.4f / (WAINSCOT - PANEL_Y0));
    t3_geometry_translate(pg, 0, 0, 0.012f);
    t3_material *pm = mat_surface(&panels, (t3_color){1, 1, 1}, 1, 0, true);
    pm->clearcoat = 0.35f, pm->clearcoat_roughness = 0.3f; /* an old waxed finish */
    tt_piece(wall, "Panels", pg, pm, false, true);
    gb b = {0};
    gb_uv_tile(2.0f); /* (the furniture wood's photograph is 2 m square) */
    gb_box(&b, 0, PANEL_Y0 * 0.5f, 0.02f, W[i].len * 0.5f, PANEL_Y0 * 0.5f, 0.012f, 0); /* baseboard */
    gb_box(&b, 0, WAINSCOT + 0.02f, 0.03f, W[i].len * 0.5f, 0.03f, 0.03f, 0);          /* the chair rail's cap */
    gb_uv_tile(0);
    t3_material *wm = mat_surface(&wal, (t3_color){1, 1, 1}, 1, 0, true);
    wm->clearcoat = 0.5f, wm->clearcoat_roughness = 0.25f;
    gpiece(wall, "Wainscot", gb_geometry(&b), wm, true, true, G_BOTTOM, 0, 0);
  }
  /* the ceiling: warm plaster, dark at this distance from the lamp */
  t3_geometry *cg = plane_y(fw, fd, 1, 1);
  t3_geometry_rotate_x(cg, PI_F);
  t3_geometry_translate(cg, 0, ROOM_H, (ROOM_S - ROOM_N) * 0.5f);
  tt_piece(w, "Ceiling", cg, mat_std(0x8a7f72, 0.95f, 0), false, true);

  /* a sideboard against the north wall: polished dark wood, brass pulls */
  {
    cw_node sb = cw_node_new("Node3D", "Sideboard");
    cw_node_add_child(w, sb);
    place(sb, 0.0f, 0, -ROOM_N + 0.236f, 0);
    RAISE[NRAISE++] = sb;
    gb b = {0};
    gb_uv_tile(2.0f);
    gb_box(&b, 0, 0.47f, 0, 0.80f, 0.36f, 0.22f, 0);          /* the case */
    gb_box(&b, 0, 0.845f, 0.005f, 0.83f, 0.015f, 0.235f, 0);  /* the top, overhanging */
    for (int i = -1; i <= 1; i++) gb_box(&b, (float)i * 0.53f, 0.47f, 0.224f, 0.25f, 0.32f, 0.006f, 0); /* doors */
    for (int i = 0; i < 4; i++) gb_box(&b, i < 2 ? -0.74f : 0.74f, 0.055f, i & 1 ? 0.18f : -0.18f, 0.025f, 0.055f, 0.025f, 0); /* feet */
    gb_uv_tile(0);
    t3_material *sm = mat_surface(&wal, (t3_color){1, 1, 1}, 1, 0, true);
    sm->clearcoat = 0.7f, sm->clearcoat_roughness = 0.18f; /* french polish */
    gpiece(sb, "Sideboard", gb_geometry(&b), sm, true, true, G_BOTTOM, 0, 0);
    gb p = {0};
    for (int i = -1; i <= 1; i++) gb_box(&p, (float)i * 0.53f + 0.17f, 0.52f, 0.236f, 0.006f, 0.04f, 0.008f, 0);
    tt_piece(sb, "Pulls", gb_geometry(&p), mat_std(0xc9a05a, 0.3f, 1), true, true);
    /* a decanter and two glasses on it: clear glass, amber in the decanter */
    const float dec[][2] = {{0, 0}, {0.05f, 0}, {0.055f, 0.01f}, {0.058f, 0.10f}, {0.045f, 0.15f}, {0.018f, 0.19f}, {0.016f, 0.23f}, {0.022f, 0.24f}, {0, 0.245f}};
    t3_material *glass = t3_mesh_physical_material_new(0xffffff);
    glass->roughness = 0.05f, glass->opacity = 0.22f, glass->clearcoat = 1.0f, glass->clearcoat_roughness = 0.02f, glass->depth_write = false;
    glass->transparent = true;
    cw_node d = gpiece(sb, "Decanter", lathe(dec, 9, 32), glass, true, true, G_BOTTOM, 0.86f, 0);
    cw_node3d_set_position(d, (t3_vec3){-0.45f, 0.86f, 0.0f});
    const float liq[][2] = {{0, 0.004f}, {0.048f, 0.004f}, {0.053f, 0.012f}, {0.055f, 0.09f}, {0, 0.09f}};
    cw_node l = gpiece(sb, "Whisky", lathe(liq, 5, 32), mat_std(0x6a2c08, 0.1f, 0), false, true, G_BOTTOM, 0.864f, 0);
    cw_node3d_set_position(l, (t3_vec3){-0.45f, 0.86f, 0.0f});
    const float gl[][2] = {{0, 0}, {0.036f, 0}, {0.038f, 0.008f}, {0.040f, 0.085f}, {0.036f, 0.085f}, {0.034f, 0.012f}, {0, 0.012f}};
    for (int i = 0; i < 2; i++) {
      t3_material *gm = t3_material_clone(glass);
      cw_node gn = gpiece(sb, "Glass", lathe(gl, 7, 28), gm, true, true, G_BOTTOM, 0.86f, 0);
      cw_node3d_set_position(gn, (t3_vec3){-0.25f + 0.1f * (float)i, 0.86f, 0.05f - 0.07f * (float)i});
    }
  }
  /* a framed picture over it: an evening landscape in oils (painted here), in a gilt frame */
  {
    cw_node pic = cw_node_new("Node3D", "Picture");
    cw_node_add_child(w, pic);
    place(pic, 0.0f, 1.62f, -ROOM_N, 0);
    int n = 256;
    uint8_t *px = malloc((size_t)n * (size_t)n * 4);
    for (int y = 0; y < n; y++)
      for (int x = 0; x < n; x++) {
        float u = (float)x / (float)n, v = (float)y / (float)n;
        float hill = 0.55f + 0.12f * tt_fbm(u * 3, 0.5f, 3, 1, 3, 101) - 0.05f * sinf(u * 6);
        float r, g, b;
        if (v < hill) { /* sky: dusk, warm at the horizon */
          float t = v / hill;
          r = 0.20f + 0.55f * t, g = 0.22f + 0.35f * t, b = 0.32f + 0.05f * t;
          float cloud = tt_fbm(u * 5, v * 9, 5, 9, 4, 103);
          r += (cloud - 0.5f) * 0.12f, g += (cloud - 0.5f) * 0.1f, b += (cloud - 0.5f) * 0.08f;
        } else { /* land: dark fields */
          float f = tt_fbm(u * 8, v * 8, 8, 8, 4, 107);
          r = 0.10f + 0.08f * f, g = 0.12f + 0.10f * f, b = 0.06f + 0.04f * f;
        }
        float brush = tt_fbm(u * 60, v * 20, 60, 20, 2, 109) - 0.5f; /* brush strokes */
        uint8_t *p = px + 4 * ((size_t)y * (size_t)n + (size_t)x);
        p[0] = (uint8_t)fminf(255, fmaxf(0, (r + brush * 0.06f) * 255));
        p[1] = (uint8_t)fminf(255, fmaxf(0, (g + brush * 0.06f) * 255));
        p[2] = (uint8_t)fminf(255, fmaxf(0, (b + brush * 0.06f) * 255));
        p[3] = 255;
      }
    t3_texture *t = t3_texture_new(n, n, px);
    free(px);
    t->color_space = T3_SRGB_COLOR_SPACE;
    t3_material *cm = mat_std(0xffffff, 0.7f, 0);
    t3_material_set_texture(cm, T3_MAP, t);
    t3_release(t);
    t3_geometry *cg2 = t3_plane_geometry_new(0.9f, 0.6f, 1, 1);
    t3_geometry_translate(cg2, 0, 0, 0.012f);
    tt_piece(pic, "Canvas", cg2, cm, false, true);
    gb f = {0};
    gb_box(&f, 0, 0.345f, 0.02f, 0.52f, 0.045f, 0.02f, 0);
    gb_box(&f, 0, -0.345f, 0.02f, 0.52f, 0.045f, 0.02f, 0);
    gb_box(&f, -0.495f, 0, 0.02f, 0.045f, 0.30f, 0.02f, 0);
    gb_box(&f, 0.495f, 0, 0.02f, 0.045f, 0.30f, 0.02f, 0);
    gpiece(pic, "PictureFrame", gb_geometry(&f), mat_std(0xb08a3c, 0.35f, 1), true, true, G_BACK, -ROOM_N, 0);
  }
  surface_release(&paper);
}

/* the lamp over the table: a brass cone shade on a rod from the ceiling, a frosted bulb in it; and two sconces */
static void build_lamps(cw_node w)
{
  cw_node lamp = cw_node_new("Node3D", "Pendant");
  cw_node_add_child(w, lamp);
  place(lamp, 0, TT_LAMP_Y, 0, 0);
  const float shade[][2] = {{0.24f, 0}, {0.245f, 0.004f}, {0.20f, 0.06f}, {0.12f, 0.15f}, {0.05f, 0.19f}, {0.03f, 0.205f}, {0.012f, 0.215f}};
  t3_material *brass = mat_std(0xc79a4e, 0.28f, 1);
  brass->side = T3_DOUBLE_SIDE;
  tt_piece(lamp, "Shade", lathe(shade, 7, 64), brass, false, false);
  /* the inside: white enamel, lit by the bulb */
  const float inner[][2] = {{0.236f, 0.002f}, {0.196f, 0.058f}, {0.118f, 0.146f}, {0.048f, 0.186f}};
  t3_material *enamel = mat_std(0xf2eee4, 0.5f, 0);
  enamel->side = T3_BACK_SIDE;
  enamel->emissive = (t3_color){1.0f, 0.86f, 0.64f}, enamel->emissive_intensity = 0.6f;
  tt_piece(lamp, "ShadeInside", lathe(inner, 4, 64), enamel, false, false);
  t3_material *bulb = mat_std(0xfff2dc, 0.4f, 0);
  bulb->emissive = (t3_color){1.0f, 0.88f, 0.68f}, bulb->emissive_intensity = 6.0f;
  cw_node bn = tt_piece(lamp, "Bulb", t3_sphere_geometry_new(0.045f, 24, 16), bulb, false, false);
  cw_node3d_set_position(bn, (t3_vec3){0, 0.07f, 0});
  t3_geometry *rod = t3_cylinder_geometry_new(0.006f, 0.006f, ROOM_H - TT_LAMP_Y - 0.2f, 12, 1, false);
  t3_geometry_translate(rod, 0, 0.2f + (ROOM_H - TT_LAMP_Y - 0.2f) * 0.5f, 0);
  gpiece(lamp, "PendantRod", rod, mat_std(0xc79a4e, 0.3f, 1), true, false, G_TOP, ROOM_H, 0.01f);
  t3_geometry *cup = t3_cylinder_geometry_new(0.06f, 0.06f, 0.03f, 24, 1, false);
  t3_geometry_translate(cup, 0, ROOM_H - TT_LAMP_Y - 0.015f, 0);
  tt_piece(lamp, "Canopy", cup, mat_std(0xc79a4e, 0.3f, 1), false, false);

  for (int i = 0; i < 2; i++) {
    cw_node s = cw_node_new("Node3D", "Sconce");
    cw_node_add_child(w, s);
    place(s, i ? 1.45f : -1.45f, 1.72f, -ROOM_N + 0.0f, 0);
    gb b = {0};
    gb_box(&b, 0, 0, 0.008f, 0.04f, 0.09f, 0.008f, 0);
    gb_box(&b, 0, -0.03f, 0.06f, 0.008f, 0.008f, 0.055f, 0);
    gpiece(s, "SconceBracket", gb_geometry(&b), mat_std(0xc79a4e, 0.3f, 1), false, true, G_BACK, -ROOM_N, 0);
    const float sh[][2] = {{0.075f, -0.02f}, {0.05f, 0.11f}};
    t3_material *fab = mat_std(0xf3e3c4, 0.9f, 0);
    fab->side = T3_DOUBLE_SIDE;
    fab->emissive = (t3_color){1.0f, 0.78f, 0.5f}, fab->emissive_intensity = 1.6f;
    cw_node sn = tt_piece(s, "Shade", lathe(sh, 2, 32), fab, false, false);
    cw_node3d_set_position(sn, (t3_vec3){0, 0.0f, 0.12f});
  }
}

/* ── the table ── */

static void build_table(cw_node w, const tt_room_desc *d)
{
  cw_node t = cw_node_new("Node3D", "Table");
  cw_node_add_child(w, t);
  RAISE[NRAISE++] = t;
  const float rc = 0.05f;
  /* the baize */
  tt_surface felt = tt_tex_felt(1024, d->felt);
  /* (dyed cloth takes in light: the deep baize under the lamp, not a lit sign) */
  t3_material *fm = mat_surface(&felt, (t3_color){0.78f, 0.78f, 0.78f}, 0.97f, 0, true);
  fm->sheen = 0.4f, fm->sheen_roughness = 0.6f;
  {
    float r = (float)((d->felt >> 16) & 255) / 255.0f, g = (float)((d->felt >> 8) & 255) / 255.0f, b = (float)(d->felt & 255) / 255.0f;
    fm->sheen_color = (t3_color){r * 0.7f, g * 0.7f, b * 0.7f}; /* the nap catches the light in its own colour */
  }
  fm->normal_scale = (t3_vec2){0.6f, 0.6f};
  tt_piece(t, "Baize", tt_rrect_cap(TT_FELT_HALF, TT_FELT_HALF, rc, 8, TT_FELT_Y, 3.0f), fm, false, true);
  surface_release(&felt);
  /* the padded rail: leather over a bolster, its inside edge meeting the baize */
  const float rail[][2] = {{-0.002f, -0.004f}, {0.000f, 0.006f}, {0.004f, 0.018f}, {0.013f, 0.028f}, {0.030f, TT_RAIL_H},
                           {0.048f, TT_RAIL_H - 0.002f}, {0.064f, 0.024f}, {0.073f, 0.012f}, {TT_RAIL_W, 0.0f}, {TT_RAIL_W, -0.012f}};
  tt_surface lea = tt_tex_leather(512, d->leather);
  t3_material *lm = mat_surface(&lea, (t3_color){1, 1, 1}, 1, 0, true); /* (the map is the roughness, 0.38 to 0.68: satin) */
  lm->clearcoat = 0.35f, lm->clearcoat_roughness = 0.35f;
  lm->normal_scale = (t3_vec2){0.45f, 0.45f}; /* (a fine pebble: at full strength the grain read as bark) */
  gpiece(t, "TableRail", tt_sweep_rrect(TT_FELT_HALF, TT_FELT_HALF, rc, rail, 10, 8, TT_FELT_Y, 6.0f), lm, true, true, G_BOTTOM, TT_FELT_Y - 0.012f, 0.002f);
  surface_release(&lea);
  /* the wooden frame under the rail and the apron */
  const float frame[][2] = {{TT_RAIL_W - 0.002f, -0.012f}, {TT_RAIL_W + 0.006f, -0.014f}, {TT_RAIL_W + 0.008f, -0.024f}, {TT_RAIL_W + 0.004f, -0.032f},
                            {TT_RAIL_W - 0.004f, -0.036f}, {TT_RAIL_W - 0.006f, -0.115f}, {TT_RAIL_W - 0.010f, -0.12f}, {0.03f, -0.12f}};
  tt_surface wal = tt_tex_file("wood");
  t3_material *wm = mat_surface(&wal, (t3_color){1, 1, 1}, 1, 0, true);
  wm->clearcoat = 0.6f, wm->clearcoat_roughness = 0.2f;
  gpiece(t, "TableFrame", tt_sweep_rrect(TT_FELT_HALF, TT_FELT_HALF, rc, frame, 8, 8, TT_FELT_Y, 0.5f), wm, true, true, G_BOTTOM, TT_FELT_Y - 0.12f, 0);
  /* turned legs at the corners */
  const float leg[][2] = {{0.022f, 0}, {0.026f, 0.02f}, {0.020f, 0.05f}, {0.018f, 0.25f}, {0.026f, 0.32f}, {0.018f, 0.36f},
                          {0.024f, 0.42f}, {0.032f, 0.47f}, {0.032f, 0.62f}, {0.0f, 0.625f}};
  float lx = TT_FELT_HALF + TT_RAIL_W - 0.05f, ly = 0; /* on the floor; the profile's top (0.625) meets the apron's foot */
  for (int i = 0; i < 4; i++) {
    t3_material *m = t3_material_clone(wm);
    t3_geometry *lgeo = lathe(leg, 10, 24);
    lathe_retile(lgeo, leg, 10, 24, 2.0f);
    cw_node lg = gpiece(t, "TableLeg", lgeo, m, true, true, G_BOTTOM, 0, 0);
    cw_node3d_set_position(lg, (t3_vec3){i & 1 ? lx : -lx, ly, i & 2 ? lx : -lx});
  }
  /* (wm is the frame's: tt_piece gave its reference to the frame's mesh. A release here freed it under that mesh, and
   * about one native WebGPU run in twenty then died in a double free) */
  surface_release(&wal);
}

/* a chair: a polished wood frame, a buttoned leather seat, a back with a curved top rail; built facing +z */
static t3_geometry *chair_wood(void)
{
  gb b = {0};
  gb_uv_tile(2.0f);
  const float sx = 0.22f, sz = 0.21f, sh = 0.43f;
  for (int i = 0; i < 4; i++) {
    float x = i & 1 ? sx - 0.02f : -sx + 0.02f, z = i & 2 ? sz - 0.02f : -sz + 0.02f;
    gb_box(&b, x, sh * 0.5f, z, 0.018f, sh * 0.5f, 0.018f, 0);
  }
  gb_box(&b, 0, sh - 0.03f, -sz + 0.02f, sx, 0.03f, 0.015f, 0); /* seat rails */
  gb_box(&b, 0, sh - 0.03f, sz - 0.02f, sx, 0.03f, 0.015f, 0);
  gb_box(&b, -sx + 0.02f, sh - 0.03f, 0, 0.015f, 0.03f, sz, 0);
  gb_box(&b, sx - 0.02f, sh - 0.03f, 0, 0.015f, 0.03f, sz, 0);
  gb_box(&b, 0, 0.12f, 0, sx - 0.02f, 0.01f, 0.01f, 0); /* a stretcher */
  /* the back: two posts leaning back, a curved top rail and a splat */
  for (int i = 0; i < 2; i++) gb_box(&b, i ? sx - 0.025f : -sx + 0.025f, sh + 0.25f, -sz + 0.005f, 0.02f, 0.25f, 0.02f, 0);
  for (int k = 0; k < 8; k++) { /* the top rail, bowed back */
    float a = -0.5f + (float)k / 7.0f, x = a * 2 * (sx - 0.03f);
    gb_box(&b, x, sh + 0.47f, -sz - 0.01f - 0.03f * (1 - 4 * a * a), sx / 7.0f + 0.004f, 0.035f, 0.018f, 0);
  }
  gb_box(&b, 0, sh + 0.26f, -sz + 0.0f, 0.07f, 0.18f, 0.01f, 0);
  gb_box(&b, 0, sh + 0.07f, -sz + 0.005f, sx - 0.03f, 0.02f, 0.012f, 0);
  gb_uv_tile(0);
  return gb_geometry(&b);
}

static const float CHAIR_TURN[3] = {-0.06f, 0.04f, 0.07f};
static void build_chairs(cw_node w, const tt_room_desc *d)
{
  tt_surface wal = tt_tex_file("wood"), lea = tt_tex_leather(256, d->chair_leather ? d->chair_leather : 0x4a2416);
  t3_material *wm = mat_surface(&wal, (t3_color){1, 1, 1}, 1, 0, true);
  wm->clearcoat = 0.5f, wm->clearcoat_roughness = 0.25f;
  t3_material *lm = mat_surface(&lea, (t3_color){1, 1, 1}, 1, 0, true);
  lm->clearcoat = 0.3f, lm->clearcoat_roughness = 0.35f;
  /* the seat cushion: a rounded pad, its side tucked under it (listed from its top edge down, as tt_sweep_rrect takes a
   * profile: outside on the left as it goes, which also faces its triangles out) */
  const float pad[][2] = {{0.0f, 0.048f}, {-0.004f, 0.046f}, {-0.012f, 0.038f}, {-0.018f, 0.02f}, {-0.02f, -0.01f}};
  static const struct { float x, z, yaw; } AT[3] = {{-TT_CHAIR_D, 0, PI_F * 0.5f}, {0, -TT_CHAIR_D, 0}, {TT_CHAIR_D, 0, -PI_F * 0.5f}};
  for (int i = 0; i < 3; i++) {
    cw_node c = cw_node_new("Node3D", "Chair");
    cw_node_add_child(w, c);
    place(c, AT[i].x, 0, AT[i].z, AT[i].yaw + CHAIR_TURN[i]);
    if (i == 0) RAISE[NRAISE++] = c;
    t3_material *m1 = t3_material_clone(wm), *m2 = t3_material_clone(lm);
    gpiece(c, "Chair", chair_wood(), m1, true, true, G_BOTTOM, 0, 0);
    t3_geometry *seat = tt_sweep_rrect(0.2f, 0.19f, 0.05f, pad, 5, 6, 0.43f, 4.0f);
    gpiece(c, "ChairSeat", seat, m2, true, true, G_BOTTOM, 0.43f, 0.012f);
    t3_material *m3 = t3_material_clone(lm);
    tt_piece(c, "SeatTop", tt_rrect_cap(0.20f, 0.19f, 0.05f, 6, 0.478f, 1.0f), m3, true, true);
  }
  t3_release(wm), t3_release(lm);
  surface_release(&wal), surface_release(&lea);
}

bool tt_room_probe(int k, t3_vec3 *base, float *half_w, t3_vec3 *from)
{
  switch (k) {
  case 0: { /* the west chair's leg nearest you */
    float a = PI_F * 0.5f + CHAIR_TURN[0], best = -9;
    for (int i = 0; i < 4; i++) {
      float lx = i & 1 ? 0.2f : -0.2f, lz = i & 2 ? 0.19f : -0.19f;
      t3_vec3 p = {-TT_CHAIR_D + lx * cosf(a) + lz * sinf(a), 0, -lx * sinf(a) + lz * cosf(a)};
      if (p.z > best) best = p.z, *base = p;
    }
    *half_w = 0.018f, *from = (t3_vec3){0, 0, 1};
    return true;
  }
  case 1: /* a table leg (south-west) */
    *base = (t3_vec3){-(TT_FELT_HALF + TT_RAIL_W - 0.05f), 0, TT_FELT_HALF + TT_RAIL_W - 0.05f};
    *half_w = 0.022f, *from = (t3_vec3){-0.28f, 0, 0.96f};
    return true;
  case 2: /* the sideboard's front right foot */
    *base = (t3_vec3){0.74f, 0, -ROOM_N + 0.236f + 0.18f};
    *half_w = 0.025f, *from = (t3_vec3){0, 0, 1};
    return true;
  default: return false;
  }
}

void tt_room_build(cw_node world, const tt_room_desc *d)
{
  build_shell(world);
  build_lamps(world);
  build_table(world, d);
  build_chairs(world, d);
}
