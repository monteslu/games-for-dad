/* course.c: one hole in 3D (course.h).
 *
 * The green is cut from fields: each pond, bunker and the cup is a signed distance over the hole (negative inside),
 * sampled on a 4 px grid, and every surface is the part of each grid triangle on its side of the right level
 * (marching triangles), so the carpet ends exactly where a pond's stone coping starts, and overlapping ponds merge
 * into one. The walls are prisms of the layout's own shapes: thin ones are oiled timber sleepers, thick ones are
 * raised stone beds planted with box, groundcover and flowers, round ones are stone planters, and the tiny round ones
 * brass pegs, each drawn where the ball meets it (sim.c makes them spheres at half the rail's height, so their
 * footprint at the ball's centre is a little smaller than their radius). */
#include "course.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cartwheel/foliage.h"
#include "geom.h"
#include "plants.h"
#include "cartwheel/skin_shading.h"
#include "sim_internal.h"

#define PI 3.14159265358979f
#define GRID 4.0f      /* px between field samples */
#define COP_OUT 4.0f   /* a pond's coping starts this far outside its edge */
#define COP_IN 12.0f   /* and ends this far inside it, where the water starts */
#define COP_H 1.6f     /* the coping's height over the carpet */
#define WATER_Y -9.0f
#define BED_Y -26.0f /* the pond bed: shallow, so the low sun lights most of it through the water */
#define SAND_Y -1.4f
#define CHAMFER 3.0f
/* px every fixture reaches below the surface it stands on: no seam of light under a wall. MINIGOLF_OLD_FIXTURES=1
 * (the shadow check's before picture) builds them as they were, standing at the surface's height */
static float SINK = 4.0f;
#define BED_RIM 12.0f  /* a stone bed's coping, inward from its outer face */
#define SOIL_DROP 6.0f /* the soil under a bed's coping */
#define POLE_H 250.0f
#define FLAG_W 84.0f
#define FLAG_H 54.0f
#define FLAG_NX 14
#define FLAG_NY 7

#define NF 4
/* a point and its field values: ponds, sand, the cup, and the course itself (above 0 where the ball can go, below
 * 0 in the corners the rails shut off, which are planted) */
typedef struct { float x, y, f[NF]; } fvert;

static struct {
  t3_object *root, *hole;
  const mg_textures *tx;
  t3_material *turf, *push, *timber, *stone, *coping, *sand, *soil, *water, *bed, *ball_mat, *liner, *cupdark, *pole,
      *brass, *leaf, *mound, *flowers[4], *tee, *steel, *face, *chrome, *grip, *dot, *lily, *flag, *lawn[2], *grass, *kerb,
      *boxcard, *moundcard, *endgrain, *wear;
  t3_geometry *g_grass, *g_box, *g_box_core, *g_mound, *g_mound_core, *g_flower[4], *g_dot, *g_lily, *g_hedge, *g_hedge_core;
  int hole_n;
  golf_frame f;
  int nx, ny;
  float sx, sy;
  float *field; /* nx+1 by ny+1 by NF */
  float *wsd;   /* the walls' signed distance at each node */
  float tee_x, tee_y;
  /* the moving parts */
  t3_mesh *ball;
  t3_object *spinner, *putter;
  t3_instanced_mesh *dots;
  t3_attribute *flag_pos;
  t3_mesh *flag_mesh;
  float cup_x, cup_y;
  /* plants gathered while building, made into instanced meshes at the end */
  struct plant { float x, y, h, s, rot; int kind; } *plants;
  int nplants, cap_plants;
} C;

enum { P_BOX, P_MOUND, P_FLOWER0, P_LILY = P_FLOWER0 + 4, P_GRASS, P_HEDGE, P_KINDS };

/* ── small helpers ──────────────────────────────────────────────────── */

static uint32_t hashu(uint32_t h) {
  h ^= h >> 16, h *= 0x7feb352du, h ^= h >> 15, h *= 0x846ca68bu, h ^= h >> 16;
  return h;
}
static float hrnd(int a, int b, int s) { return (float)(hashu((uint32_t)a * 73856093u ^ (uint32_t)b * 19349663u ^ (uint32_t)s * 83492791u) & 0xffffff) / 16777215.0f; }
/* smooth value noise (cells of 1): the patches a bed's second flower grows in */
static float vnoise2(float x, float y, int s) {
  int x0 = (int)floorf(x), y0 = (int)floorf(y);
  float fx = x - (float)x0, fy = y - (float)y0;
  fx = fx * fx * (3 - 2 * fx), fy = fy * fy * (3 - 2 * fy);
  float a = hrnd(x0, y0, s), b = hrnd(x0 + 1, y0, s), c = hrnd(x0, y0 + 1, s), d = hrnd(x0 + 1, y0 + 1, s);
  return a + (b - a) * fx + (c - a) * fy + (a - b - c + d) * fx * fy;
}

static t3_material *surface_mat(const mg_surface *s, float r, float g, float b, float rough) {
  t3_material *m = t3_mesh_standard_material_new(0xffffff);
  m->color = (t3_color){ r, g, b };
  m->roughness = rough, m->metalness = 0;
  if (s->map) t3_material_set_map(m, s->map);
  if (s->normal) t3_material_set_texture(m, T3_NORMAL_MAP, s->normal);
  if (s->rough) t3_material_set_texture(m, T3_ROUGHNESS_MAP, s->rough);
  return m;
}
static t3_material *plain_mat(float r, float g, float b, float rough, float metal) {
  t3_material *m = t3_mesh_standard_material_new(0xffffff);
  m->color = (t3_color){ r, g, b };
  m->roughness = rough, m->metalness = metal;
  return m;
}

/* a triangle whose front faces along (nx, ny, nz): the winding is fixed to match */
static void tri_facing(mg_mb *m, int a, int b, int c, float nx, float ny, float nz) {
  const float *p = m->p;
  float ux = p[b * 3] - p[a * 3], uy = p[b * 3 + 1] - p[a * 3 + 1], uz = p[b * 3 + 2] - p[a * 3 + 2];
  float vx = p[c * 3] - p[a * 3], vy = p[c * 3 + 1] - p[a * 3 + 1], vz = p[c * 3 + 2] - p[a * 3 + 2];
  float cx = uy * vz - uz * vy, cy = uz * vx - ux * vz, cz = ux * vy - uy * vx;
  if (cx * nx + cy * ny + cz * nz < 0) mb_tri(m, a, c, b);
  else mb_tri(m, a, b, c);
}
/* a vertex at cart (px, py, h) */
static int vtx(mg_mb *m, float px, float py, float h, float nx, float ny, float nz, float u, float v) {
  t3_vec3 w = mg_world(px, py, h);
  return mb_vert(m, w.x, w.y, w.z, nx, ny, nz, u, v);
}
/* a quad of four cart points (x, y, h) with one normal */
static void quad(mg_mb *m, const float a[3], const float b[3], const float c[3], const float d[3], float nx, float ny, float nz,
                 const float uv[8]) {
  int i0 = vtx(m, a[0], a[1], a[2], nx, ny, nz, uv[0], uv[1]), i1 = vtx(m, b[0], b[1], b[2], nx, ny, nz, uv[2], uv[3]);
  int i2 = vtx(m, c[0], c[1], c[2], nx, ny, nz, uv[4], uv[5]), i3 = vtx(m, d[0], d[1], d[2], nx, ny, nz, uv[6], uv[7]);
  tri_facing(m, i0, i1, i2, nx, ny, nz);
  tri_facing(m, i0, i2, i3, nx, ny, nz);
}

static const golf_entity *hole_ents(int hole, int *n) {
  const golf_hole_def *hd = &golf_holes[hole - 1];
  *n = hd->count;
  return &golf_entities[hd->first];
}
static const float *ent_pts(const golf_entity *e) { return &golf_points[2 * e->p0]; }

/* ── signed distances ──────────────────────────────────────────────── */

static float sd_entity(const golf_entity *e, float x, float y) {
  if (e->kind == GK_CIRCLE) return hypotf(x - e->x, y - e->y) - e->r;
  if (e->kind == GK_RECT) {
    float dx = fabsf(x - e->x) - e->hw, dy = fabsf(y - e->y) - e->hh;
    float ox = fmaxf(dx, 0), oy = fmaxf(dy, 0);
    return sqrtf(ox * ox + oy * oy) + fminf(fmaxf(dx, dy), 0);
  }
  const float *p = ent_pts(e);
  float px = x - e->x, py = y - e->y, best = 1e18f;
  bool inside = false;
  for (int i = 0, j = e->pn - 1; i < e->pn; j = i++) {
    float xi = p[2 * i], yi = p[2 * i + 1], xj = p[2 * j], yj = p[2 * j + 1];
    if (((yi > py) != (yj > py)) && (px < (xj - xi) * (py - yi) / (yj - yi) + xi)) inside = !inside;
    float ex = xj - xi, ey = yj - yi, l2 = ex * ex + ey * ey;
    float t = l2 > 0 ? fmaxf(0, fminf(1, ((px - xi) * ex + (py - yi) * ey) / l2)) : 0;
    float qx = xi + ex * t - px, qy = yi + ey * t - py;
    best = fminf(best, qx * qx + qy * qy);
  }
  float d = sqrtf(best);
  return inside ? -d : d;
}

static float sd_role(int hole, int role, float x, float y) {
  int n;
  const golf_entity *es = hole_ents(hole, &n);
  float d = 1e9f;
  for (int i = 0; i < n; i++)
    if (es[i].role == role) d = fminf(d, sd_entity(&es[i], x, y));
  return d;
}

float mg_course_water_sd(float x, float y) { return sd_role(C.hole_n, GE_WATER, x, y); }
float mg_course_role_sd(int role, float x, float y) { return sd_role(C.hole_n, role, x, y); }

/* field k is the union of several shapes: the least of their signed distances is exact outside the union but not
 * inside it, where two ponds that touch would leave a seam of zero down their shared edge. Inside, each node takes the
 * distance to the nearest node outside (propagated from those nodes), except next to the real edge, where the exact
 * distance is kept */
static void union_field(int k) {
  int W = C.nx + 1, H = C.ny + 1, N = W * H;
  int *seed = malloc(sizeof(int) * (size_t)N), *queue = malloc(sizeof(int) * (size_t)N * 8);
  char *inq = calloc((size_t)N, 1);
  if (!seed || !queue || !inq) abort();
  int qh = 0, qt = 0, cap = N * 8;
  for (int n = 0; n < N; n++) {
    seed[n] = C.field[(size_t)n * NF + k] >= 0 ? n : -1;
    if (seed[n] == n) queue[qt++ % cap] = n, inq[n] = 1;
  }
  #define NODE_D(a, b) hypotf((float)((a) % W - (b) % W) * C.sx, (float)((a) / W - (b) / W) * C.sy)
  while (qh != qt) {
    int c = queue[qh++ % cap];
    inq[c] = 0;
    int i = c % W, j = c / W;
    for (int dj = -1; dj <= 1; dj++)
      for (int di = -1; di <= 1; di++) {
        int a = i + di, b = j + dj;
        if ((!di && !dj) || a < 0 || b < 0 || a >= W || b >= H) continue;
        int n = b * W + a;
        if (seed[n] == n) continue;
        if (seed[n] < 0 || NODE_D(n, seed[c]) + 1e-3f < NODE_D(n, seed[n])) {
          seed[n] = seed[c];
          if (!inq[n] && qt - qh < cap) queue[qt++ % cap] = n, inq[n] = 1;
        }
      }
  }
  for (int n = 0; n < N; n++) {
    float *v = &C.field[(size_t)n * NF + k];
    if (*v >= 0 || seed[n] < 0) continue;
    float d = NODE_D(n, seed[n]);
    if (d > fmaxf(C.sx, C.sy) * 1.5f) *v = -d;
  }
  #undef NODE_D
  free(seed), free(queue), free(inq);
}

static void fields_build(void) {
  const golf_frame *f = &C.f;
  C.nx = (int)ceilf(f->w / GRID), C.ny = (int)ceilf(f->h / GRID);
  C.sx = f->w / (float)C.nx, C.sy = f->h / (float)C.ny;
  int W = C.nx + 1, H = C.ny + 1, N = W * H;
  free(C.field), free(C.wsd);
  C.field = malloc(sizeof(float) * NF * (size_t)N);
  C.wsd = malloc(sizeof(float) * (size_t)N);
  int *cls = malloc(sizeof(int) * (size_t)N), *queue = malloc(sizeof(int) * (size_t)N);
  if (!C.field || !C.wsd || !cls || !queue) abort();
  for (int j = 0; j < H; j++)
    for (int i = 0; i < W; i++) {
      float x = f->x0 + (float)i * C.sx, y = f->y0 + (float)j * C.sy;
      float *v = &C.field[((size_t)j * W + i) * NF];
      v[0] = sd_role(C.hole_n, GE_WATER, x, y);
      v[1] = sd_role(C.hole_n, GE_SAND, x, y);
      v[2] = C.cup_x >= 0 ? hypotf(x - C.cup_x, y - C.cup_y) - GOLF_CUP_R : 1e9f;
      C.wsd[j * W + i] = sd_role(C.hole_n, GE_WALL, x, y);
      cls[j * W + i] = C.wsd[j * W + i] < 0 ? 0 : -1; /* 0 wall, -1 not yet reached, 1 the course, 2 shut off */
    }
  /* the course: every node the ball could roll to from the tee */
  int qh = 0, qt = 0;
  int ti = (int)lroundf((C.tee_x - f->x0) / C.sx), tj = (int)lroundf((C.tee_y - f->y0) / C.sy);
  if (ti >= 0 && tj >= 0 && ti < W && tj < H && cls[tj * W + ti] == -1) cls[tj * W + ti] = 1, queue[qt++] = tj * W + ti;
  static const int D4[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
  while (qh < qt) {
    int c = queue[qh++], i = c % W, j = c / W;
    for (int d = 0; d < 4; d++) {
      int a = i + D4[d][0], b = j + D4[d][1];
      if (a < 0 || b < 0 || a >= W || b >= H || cls[b * W + a] != -1) continue;
      cls[b * W + a] = 1, queue[qt++] = b * W + a;
    }
  }
  /* the rest is shut off; under a wall each node takes the side of the nearest open node, so the line between the two
   * runs inside the wall, where it is never seen */
  qh = qt = 0;
  for (int k = 0; k < N; k++) {
    if (cls[k] == -1) cls[k] = 2;
    if (cls[k] != 0) queue[qt++] = k;
  }
  while (qh < qt) {
    int c = queue[qh++], i = c % W, j = c / W;
    for (int d = 0; d < 4; d++) {
      int a = i + D4[d][0], b = j + D4[d][1];
      if (a < 0 || b < 0 || a >= W || b >= H || cls[b * W + a] != 0) continue;
      cls[b * W + a] = cls[c] + 10, queue[qt++] = b * W + a; /* 11 / 12: a wall node on the course's side or not */
    }
  }
  for (int k = 0; k < N; k++) C.field[(size_t)k * NF + 3] = (cls[k] % 10 == 1 || cls[k] == 0) ? 1.0f : -1.0f;
  free(cls), free(queue);
  union_field(0);
  union_field(1);
}
static fvert grid_v(int i, int j) {
  fvert v;
  v.x = C.f.x0 + (float)i * C.sx, v.y = C.f.y0 + (float)j * C.sy;
  memcpy(v.f, &C.field[((size_t)j * (C.nx + 1) + i) * NF], sizeof v.f);
  return v;
}

/* one condition of a region: field k above (or below) thr */
typedef struct { int k; float thr; bool above; } cond;

static float cval(const fvert *v, const cond *c) { return c->above ? v->f[c->k] - c->thr : c->thr - v->f[c->k]; }

static int clip(const fvert *in, int n, fvert *out, const cond *c) {
  int m = 0;
  for (int i = 0; i < n; i++) {
    const fvert *a = &in[i], *b = &in[(i + 1) % n];
    float va = cval(a, c), vb = cval(b, c);
    if (va >= 0) out[m++] = *a;
    if ((va >= 0) != (vb >= 0)) {
      float t = va / (va - vb);
      fvert p;
      p.x = a->x + (b->x - a->x) * t, p.y = a->y + (b->y - a->y) * t;
      for (int k = 0; k < NF; k++) p.f[k] = a->f[k] + (b->f[k] - a->f[k]) * t;
      out[m++] = p;
    }
  }
  return m;
}

/* the flat surface at height h where every condition holds, uv in cart px / uvs */
static void region(mg_mb *m, const cond *cs, int nc, float h, float uvs) {
  for (int j = 0; j < C.ny; j++) {
    int run = -1;
    for (int i = 0; i <= C.nx; i++) {
      int state = 0; /* 0 out, 1 full, 2 partial */
      if (i < C.nx) {
        fvert q[4] = { grid_v(i, j), grid_v(i + 1, j), grid_v(i + 1, j + 1), grid_v(i, j + 1) };
        bool all = true, none = false;
        for (int c = 0; c < nc; c++) {
          int pos = 0;
          for (int k = 0; k < 4; k++) pos += cval(&q[k], &cs[c]) > 0;
          if (pos < 4) all = false;
          if (pos == 0) none = true;
        }
        state = none ? 0 : all ? 1 : 2;
        if (state == 2) {
          static const int T[2][3] = { { 0, 1, 2 }, { 0, 2, 3 } };
          for (int t = 0; t < 2; t++) {
            fvert a[12], b[12];
            int n = 3;
            for (int k = 0; k < 3; k++) a[k] = q[T[t][k]];
            for (int c = 0; c < nc && n >= 3; c++) {
              n = clip(a, n, b, &cs[c]);
              memcpy(a, b, sizeof(fvert) * (size_t)n);
            }
            if (n < 3) continue;
            int base = m->nv;
            for (int k = 0; k < n; k++) vtx(m, a[k].x, a[k].y, h, 0, 1, 0, a[k].x / uvs, a[k].y / uvs);
            for (int k = 1; k + 1 < n; k++) tri_facing(m, base, base + k, base + k + 1, 0, 1, 0);
          }
        }
      }
      if (state == 1 && run < 0) run = i;
      if (state != 1 && run >= 0) { /* a run of whole cells: one quad */
        float x0 = C.f.x0 + (float)run * C.sx, x1 = C.f.x0 + (float)i * C.sx;
        float y0 = C.f.y0 + (float)j * C.sy, y1 = y0 + C.sy;
        float a[3] = { x0, y0, h }, b[3] = { x1, y0, h }, c[3] = { x1, y1, h }, d[3] = { x0, y1, h };
        float uv[8] = { x0 / uvs, y0 / uvs, x1 / uvs, y0 / uvs, x1 / uvs, y1 / uvs, x0 / uvs, y1 / uvs };
        quad(m, a, b, c, d, 0, 1, 0, uv);
        run = -1;
      }
    }
  }
}

/* vertical faces along field k's level `lv`, from h0 up to h1, facing toward the lower values (into the shape) or
 * away; only where `extra` holds (NULL: everywhere) */
static void iso_wall(mg_mb *m, int k, float lv, const cond *extra, float h0, float h1, bool toward_lower, float uvs) {
  for (int j = 0; j < C.ny; j++)
    for (int i = 0; i < C.nx; i++) {
      fvert q[4] = { grid_v(i, j), grid_v(i + 1, j), grid_v(i + 1, j + 1), grid_v(i, j + 1) };
      static const int T[2][3] = { { 0, 1, 2 }, { 0, 2, 3 } };
      for (int t = 0; t < 2; t++) {
        const fvert *v[3] = { &q[T[t][0]], &q[T[t][1]], &q[T[t][2]] };
        float pts[2][2];
        int np = 0;
        for (int e = 0; e < 3; e++) {
          const fvert *a = v[e], *b = v[(e + 1) % 3];
          float va = a->f[k] - lv, vb = b->f[k] - lv;
          if ((va >= 0) != (vb >= 0) && np < 2) {
            float tt = va / (va - vb);
            pts[np][0] = a->x + (b->x - a->x) * tt, pts[np][1] = a->y + (b->y - a->y) * tt;
            np++;
          }
        }
        if (np != 2) continue;
        if (extra) {
          float avg = 0;
          for (int e = 0; e < 3; e++) avg += cval(v[e], extra);
          if (avg < 0) continue;
        }
        /* the field's gradient over the triangle */
        float e1x = v[1]->x - v[0]->x, e1y = v[1]->y - v[0]->y, e1v = v[1]->f[k] - v[0]->f[k];
        float e2x = v[2]->x - v[0]->x, e2y = v[2]->y - v[0]->y, e2v = v[2]->f[k] - v[0]->f[k];
        float nx = e1y * e2v - e1v * e2y, ny = e1v * e2x - e1x * e2v, nz = e1x * e2y - e1y * e2x;
        if (fabsf(nz) < 1e-9f) continue;
        float gx = -nx / nz, gy = -ny / nz;
        if (toward_lower) gx = -gx, gy = -gy;
        float gl = sqrtf(gx * gx + gy * gy);
        if (gl < 1e-6f) continue;
        gx /= gl, gy /= gl;
        float a[3] = { pts[0][0], pts[0][1], h1 }, b[3] = { pts[1][0], pts[1][1], h1 }, c[3] = { pts[1][0], pts[1][1], h0 },
              d[3] = { pts[0][0], pts[0][1], h0 };
        float ua = (pts[0][0] + pts[0][1]) / uvs, ub = (pts[1][0] + pts[1][1]) / uvs;
        float uv[8] = { ua, -h1 / uvs, ub, -h1 / uvs, ub, -h0 / uvs, ua, -h0 / uvs };
        quad(m, a, b, c, d, gx, 0, gy, uv);
      }
    }
}

/* ── prisms: the walls ─────────────────────────────────────────────── */

static float poly_area(const float *p, int n) {
  float a = 0;
  for (int i = 0, j = n - 1; i < n; j = i++) a += p[2 * j] * p[2 * i + 1] - p[2 * i] * p[2 * j + 1];
  return a * 0.5f;
}
static float poly_perimeter(const float *p, int n) {
  float l = 0;
  for (int i = 0, j = n - 1; i < n; j = i++) l += hypotf(p[2 * i] - p[2 * j], p[2 * i + 1] - p[2 * j + 1]);
  return l;
}
/* the polygon moved inward by d (mitred) */
static void inset(const float *p, int n, float d, float *out) {
  float s = poly_area(p, n) > 0 ? 1.0f : -1.0f;
  for (int i = 0; i < n; i++) {
    int a = (i + n - 1) % n, b = (i + 1) % n;
    float e0x = p[2 * i] - p[2 * a], e0y = p[2 * i + 1] - p[2 * a + 1], e1x = p[2 * b] - p[2 * i], e1y = p[2 * b + 1] - p[2 * i + 1];
    float l0 = hypotf(e0x, e0y), l1 = hypotf(e1x, e1y);
    if (l0 < 1e-4f) l0 = 1;
    if (l1 < 1e-4f) l1 = 1;
    /* outward normals */
    float n0x = s * e0y / l0, n0y = -s * e0x / l0, n1x = s * e1y / l1, n1y = -s * e1x / l1;
    float mx = n0x + n1x, my = n0y + n1y, ml = hypotf(mx, my);
    if (ml < 1e-4f) mx = n0x, my = n0y, ml = 1;
    mx /= ml, my /= ml;
    float k = d / fmaxf(0.3f, mx * n0x + my * n0y);
    out[2 * i] = p[2 * i] - mx * k, out[2 * i + 1] = p[2 * i + 1] - my * k;
  }
}
static bool in_poly(const float *p, int n, float x, float y) {
  bool in = false;
  for (int i = 0, j = n - 1; i < n; j = i++) {
    float xi = p[2 * i], yi = p[2 * i + 1], xj = p[2 * j], yj = p[2 * j + 1];
    if (((yi > y) != (yj > y)) && (x < (xj - xi) * (y - yi) / (yj - yi) + xi)) in = !in;
  }
  return in;
}
static float edge_dist(const float *p, int n, float x, float y) {
  float best = 1e18f;
  for (int i = 0, j = n - 1; i < n; j = i++) {
    float xi = p[2 * i], yi = p[2 * i + 1], ex = p[2 * j] - xi, ey = p[2 * j + 1] - yi, l2 = ex * ex + ey * ey;
    float t = l2 > 0 ? fmaxf(0, fminf(1, ((x - xi) * ex + (y - yi) * ey) / l2)) : 0;
    best = fminf(best, hypotf(xi + ex * t - x, yi + ey * t - y));
  }
  return best;
}

/* the sides of polygon p (absolute cart px) from h0 to h1 - chamfer, the chamfer, and (top) its top at h1; uv in
 * px / uvs, the top's u along the longest edge (wood grain runs along a sleeper) */
static void prism(mg_mb *side, mg_mb *top, const float *p, int n, float h0, float h1, float ch, float uvs) {
  float s = poly_area(p, n) > 0 ? 1.0f : -1.0f;
  float q[256];
  inset(p, n, ch, q);
  float run = 0;
  float dx = 1, dy = 0, best = 0;
  for (int i = 0; i < n; i++) {
    int j = (i + 1) % n;
    float ex = p[2 * j] - p[2 * i], ey = p[2 * j + 1] - p[2 * i + 1], l = hypotf(ex, ey);
    if (l > best) best = l, dx = ex / l, dy = ey / l;
    if (l < 1e-3f) continue;
    float nx = s * ey / l, ny = -s * ex / l;
    float a[3] = { p[2 * i], p[2 * i + 1], h1 - ch }, b[3] = { p[2 * j], p[2 * j + 1], h1 - ch };
    float c[3] = { p[2 * j], p[2 * j + 1], h0 }, d[3] = { p[2 * i], p[2 * i + 1], h0 };
    float u0 = run / uvs, u1 = (run + l) / uvs;
    float uv[8] = { u0, (h1 - ch) / uvs, u1, (h1 - ch) / uvs, u1, h0 / uvs, u0, h0 / uvs };
    quad(side, a, b, c, d, nx, 0, ny, uv);
    if (ch > 0) {
      float e[3] = { q[2 * i], q[2 * i + 1], h1 }, f[3] = { q[2 * j], q[2 * j + 1], h1 };
      float cuv[8] = { u0, (h1 - ch) / uvs, u1, (h1 - ch) / uvs, u1, (h1 + ch) / uvs, u0, (h1 + ch) / uvs };
      float k = 0.7071f;
      quad(side, a, b, f, e, nx * k, k, ny * k, cuv);
    }
    run += l;
  }
  if (!top) return;
  int tris[256 * 3];
  int nt = golf_triangulate(p, n, tris);
  int base = top->nv;
  for (int i = 0; i < n; i++) {
    float u = (q[2 * i] * dx + q[2 * i + 1] * dy) / uvs, v = (-q[2 * i] * dy + q[2 * i + 1] * dx) / uvs;
    vtx(top, q[2 * i], q[2 * i + 1], h1, 0, 1, 0, u, v);
  }
  for (int t = 0; t < nt; t++) tri_facing(top, base + tris[t * 3], base + tris[t * 3 + 1], base + tris[t * 3 + 2], 0, 1, 0);
}

/* the ring between polygon a and polygon b (b inside a, the same vertex count) at height h */
static void ring(mg_mb *m, const float *a, const float *b, int n, float h, float uvs) {
  for (int i = 0; i < n; i++) {
    int j = (i + 1) % n;
    float p0[3] = { a[2 * i], a[2 * i + 1], h }, p1[3] = { a[2 * j], a[2 * j + 1], h }, p2[3] = { b[2 * j], b[2 * j + 1], h },
          p3[3] = { b[2 * i], b[2 * i + 1], h };
    float uv[8] = { p0[0] / uvs, p0[1] / uvs, p1[0] / uvs, p1[1] / uvs, p2[0] / uvs, p2[1] / uvs, p3[0] / uvs, p3[1] / uvs };
    quad(m, p0, p1, p2, p3, 0, 1, 0, uv);
  }
}
/* vertical faces of polygon p from h0 to h1 facing inward */
static void walls_in(mg_mb *m, const float *p, int n, float h0, float h1, float uvs) {
  float s = poly_area(p, n) > 0 ? 1.0f : -1.0f, run = 0;
  for (int i = 0; i < n; i++) {
    int j = (i + 1) % n;
    float ex = p[2 * j] - p[2 * i], ey = p[2 * j + 1] - p[2 * i + 1], l = hypotf(ex, ey);
    if (l < 1e-3f) continue;
    float nx = -s * ey / l, ny = s * ex / l;
    float a[3] = { p[2 * i], p[2 * i + 1], h1 }, b[3] = { p[2 * j], p[2 * j + 1], h1 }, c[3] = { p[2 * j], p[2 * j + 1], h0 },
          d[3] = { p[2 * i], p[2 * i + 1], h0 };
    float uv[8] = { run / uvs, h1 / uvs, (run + l) / uvs, h1 / uvs, (run + l) / uvs, h0 / uvs, run / uvs, h0 / uvs };
    quad(m, a, b, c, d, nx, 0, ny, uv);
    run += l;
  }
}

static void plant(int kind, float x, float y, float h, float s, float rot) {
  if (C.nplants == C.cap_plants) {
    C.cap_plants = C.cap_plants ? C.cap_plants * 2 : 512;
    C.plants = realloc(C.plants, sizeof *C.plants * (size_t)C.cap_plants);
    if (!C.plants) abort();
  }
  C.plants[C.nplants++] = (struct plant){ x, y, h, s, rot, kind };
}

/* plant a bed (polygon q, its soil at h): box balls, groundcover and flowers, kept `margin` px from the edge */
static void plant_bed(const float *q, int n, float h, int seed) {
  float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f;
  for (int i = 0; i < n; i++) x0 = fminf(x0, q[2 * i]), x1 = fmaxf(x1, q[2 * i]), y0 = fminf(y0, q[2 * i + 1]), y1 = fmaxf(y1, q[2 * i + 1]);
  int palette = seed % 4;
  /* a grid of spots, jittered: what grows at each depends on how deep into the bed it is. A bedding scheme: drifts of
   * two kinds of flowers (the bed's own and, in patches, the next) over a little groundcover, the odd clipped box
   * ball deep inside for shape. MINIGOLF_NO_FLOWERS (tests/minigolf-beds.mjs's control) plants the beds without their
   * flowers. */
  static int no_flowers = -1;
  if (no_flowers < 0) no_flowers = getenv("MINIGOLF_NO_FLOWERS") != NULL;
  float step = 25;
  int gi = 0;
  for (float y = y0 + step * 0.5f; y < y1; y += step)
    for (float x = x0 + step * 0.5f; x < x1; x += step, gi++) {
      float jx = x + (hrnd(gi, seed, 1) - 0.5f) * step * 0.8f, jy = y + (hrnd(gi, seed, 2) - 0.5f) * step * 0.8f;
      if (!in_poly(q, n, jx, jy)) continue;
      float d = edge_dist(q, n, jx, jy);
      if (d < 7) continue;
      float r = hrnd(gi, seed, 3), rot = hrnd(gi, seed, 4) * 2 * PI;
      bool drift = vnoise2(jx / 90.0f, jy / 90.0f, seed) > 0.62f; /* a patch of the second kind */
      if (d > 50 && r < 0.008f) {
        plant(P_BOX, jx, jy, h, 24 + 8 * hrnd(gi, seed, 5), rot);
        continue;
      }
      if (r < 0.14f) plant(P_MOUND, jx, jy, h, 9 + 4 * hrnd(gi, seed, 6), rot);
      if (no_flowers || d < 10 || r < 0.05f || r > 0.95f) continue;
      plant(P_FLOWER0 + (palette + drift) % 4, jx + 2, jy - 1, h, 1.45f + 0.3f * hrnd(gi, seed, 8), rot);
    }
}

/* the fixtures (walls, beds, planters, pegs, the spinning gate, the plinth, the kerbs): each one's vertices in the
 * mesh it was merged into, so the grounding check reads its bottom from what draws */
enum { FX_SLEEPER, FX_BED, FX_PLANTER, FX_PEG, FX_SPINNER, FX_PLINTH, FX_KERB, FX_PART, FX_TYPES };
/* FX_PART: a piece of another fixture drawn in another mesh (a sleeper's sawn ends and worn arrises); parent names it */
typedef struct { int type; const mg_mb *mb; t3_mesh *mesh; int v0, v1, parent; } fixture;
static struct { fixture f[512]; int n; } FXS;
static int fixture_begin(const mg_mb *mb) { return mb->nv; }
static void fixture_end(int type, const mg_mb *mb, int v0) {
  if (FXS.n < 512 && mb->nv > v0) FXS.f[FXS.n++] = (fixture){ type, mb, NULL, v0, mb->nv, -1 };
}
static void fixture_part(const mg_mb *mb, int v0, int parent) {
  if (FXS.n < 512 && mb->nv > v0 && parent >= 0) FXS.f[FXS.n++] = (fixture){ FX_PART, mb, NULL, v0, mb->nv, parent };
}
/* a fixture mesh: not ground (nothing stands on it), its fixtures told which mesh they are in */
static t3_mesh *fmesh(mg_mb *m, t3_material *mat, t3_object *parent, bool cast, bool receive) {
  const mg_mb *tag = m;
  t3_mesh *mesh = mb_mesh(m, mat, parent, cast, receive);
  for (int i = 0; i < FXS.n; i++)
    if (FXS.f[i].mb == tag && !FXS.f[i].mesh) FXS.f[i].mesh = mesh, FXS.f[i].mb = NULL;
  return mesh;
}

/* plant the shut-off corners: on nodes off the course, clear of the walls and the plinth's edge */
static void plant_shut(void) {
  int W = C.nx + 1, gi = 0;
  const float step = 26;
  for (float y = C.f.y0 + step * 0.5f; y < C.f.y0 + C.f.h; y += step)
    for (float x = C.f.x0 + step * 0.5f; x < C.f.x0 + C.f.w; x += step, gi++) {
      float jx = x + (hrnd(gi, C.hole_n, 61) - 0.5f) * step * 0.7f, jy = y + (hrnd(gi, C.hole_n, 63) - 0.5f) * step * 0.7f;
      int i = (int)lroundf((jx - C.f.x0) / C.sx), j = (int)lroundf((jy - C.f.y0) / C.sy);
      if (i < 0 || j < 0 || i > C.nx || j > C.ny) continue;
      if (C.field[((size_t)j * W + i) * NF + 3] > 0 || C.wsd[j * W + i] < 9) continue;
      float edge = fminf(fminf(jx - C.f.x0, C.f.x0 + C.f.w - jx), fminf(jy - C.f.y0, C.f.y0 + C.f.h - jy));
      if (edge < 16) continue;
      float r = hrnd(gi, C.hole_n, 65), rot = hrnd(gi, C.hole_n, 67) * 2 * PI;
      float room = fminf(C.wsd[j * W + i], edge);
      if (room < 16) continue; /* a strip too narrow to plant (the verge outside the outer rails) */
      if (room > 46 && r < 0.015f) {
        plant(P_BOX, jx, jy, -1.5f, 26 + 8 * hrnd(gi, C.hole_n, 69), rot);
        continue;
      }
      if (r < 0.14f) plant(P_MOUND, jx, jy, -1.5f, fminf(room - 2, 9 + 5 * hrnd(gi, C.hole_n, 71)), rot);
      if (room > 14 && r > 0.05f && !getenv("MINIGOLF_NO_FLOWERS"))
        plant(P_FLOWER0 + (C.hole_n + (r > 0.7f)) % 4, jx + 2, jy - 1, -1.5f, 1.4f + 0.3f * hrnd(gi, C.hole_n, 73), rot);
    }
}

/* ── one wall ──────────────────────────────────────────────────────── */

typedef struct { mg_mb timber, endg, wear, stone, coping, soil, brass; } wall_mbs;

/* ── a timber sleeper ──────────────────────────────────────────────────
 * Polygon p (cart px) from h0 to h1: its long faces and top in tm with the grain along each face at real scale (the
 * timber map is 800 px along by 200 across; each sleeper starts at its own place in it, so no two show the same
 * figure), its short faces (sawn ends, no longer than the sleeper is thick) in em on the end-grain map, the top's edges
 * cut by the chamfer in wm, the worn arrises (a bevel on the vertical corners too is here, off: at a corner it split
 * the shadow check's foot sample between the long face and the darker end). em and wm may be tm
 * (the spinning gate: one mesh). Returns nothing; the caller registers tm's range as the fixture. */
#define BEVEL 1.6f
static int sleeper(mg_mb *tm, mg_mb *em, mg_mb *wm, const float *p, int n, float h0, float h1, float thick, int seed) {
  float pb[512];
  signed char kind[256]; /* each edge of pb: 0 long, 1 end, 2 bevel */
  int nb = 0;
  bool bev = false; /* vertical arrises left sharp: the chamfer along the top carries the wear */
  float endlen = fminf(thick, 60.0f) * 1.15f;
  for (int i = 0; i < n; i++) {
    int j = (i + 1) % n, h = (i + n - 1) % n;
    float ex = p[2 * j] - p[2 * i], ey = p[2 * j + 1] - p[2 * i + 1], l = hypotf(ex, ey);
    if (bev) {
      float px = p[2 * i] - p[2 * h], py = p[2 * i + 1] - p[2 * h + 1], pl = hypotf(px, py);
      float bp = fminf(BEVEL, pl * 0.2f), bn = fminf(BEVEL, l * 0.2f);
      pb[2 * nb] = p[2 * i] - px / fmaxf(pl, 1e-3f) * bp, pb[2 * nb + 1] = p[2 * i + 1] - py / fmaxf(pl, 1e-3f) * bp, kind[nb++] = 2;
      pb[2 * nb] = p[2 * i] + ex / fmaxf(l, 1e-3f) * bn, pb[2 * nb + 1] = p[2 * i + 1] + ey / fmaxf(l, 1e-3f) * bn;
      kind[nb++] = l <= endlen ? 1 : 0;
    } else {
      pb[2 * nb] = p[2 * i], pb[2 * nb + 1] = p[2 * i + 1], kind[nb++] = 0;
    }
  }
  float s = poly_area(pb, nb) > 0 ? 1.0f : -1.0f;
  float q[512];
  inset(pb, nb, CHAMFER, q);
  float ou = hrnd(seed, 1, 201), ov = hrnd(seed, 2, 203), oe = hrnd(seed, 3, 205) * 0.3f, run = 0;
  float dx = 1, dy = 0, best = 0;
  for (int i = 0; i < nb; i++) {
    int j = (i + 1) % nb;
    float ex = pb[2 * j] - pb[2 * i], ey = pb[2 * j + 1] - pb[2 * i + 1], l = hypotf(ex, ey);
    if (l > best) best = l, dx = ex / l, dy = ey / l;
    if (l < 1e-3f) continue;
    float nx = s * ey / l, ny = -s * ex / l;
    float a[3] = { pb[2 * i], pb[2 * i + 1], h1 - CHAMFER }, b[3] = { pb[2 * j], pb[2 * j + 1], h1 - CHAMFER };
    float c[3] = { pb[2 * j], pb[2 * j + 1], h0 }, d[3] = { pb[2 * i], pb[2 * i + 1], h0 };
    float u0 = ou + run / 800, u1 = ou + (run + l) / 800, vt = ov + (h1 - CHAMFER - h0) / 200, vb = ov;
    mg_mb *m = kind[i] == 1 ? em : kind[i] == 2 ? wm : tm;
    if (kind[i] == 1 && em != tm) {
      float e0 = 0.25f + oe, e1 = e0 + l / 160;
      float uv[8] = { e0, 0.12f + (h1 - CHAMFER - h0) / 160, e1, 0.12f + (h1 - CHAMFER - h0) / 160, e1, 0.12f, e0, 0.12f };
      quad(m, a, b, c, d, nx, 0, ny, uv);
    } else {
      float uv[8] = { u0, vt, u1, vt, u1, vb, u0, vb };
      quad(m, a, b, c, d, nx, 0, ny, uv);
    }
    /* the chamfer: worn paler than the faces */
    float e[3] = { q[2 * i], q[2 * i + 1], h1 }, f[3] = { q[2 * j], q[2 * j + 1], h1 };
    float cuv[8] = { u0, vt, u1, vt, u1, vt + CHAMFER * 1.4f / 200, u0, vt + CHAMFER * 1.4f / 200 };
    float k = 0.7071f;
    quad(wm, a, b, f, e, nx * k, k, ny * k, cuv);
    run += l;
  }
  int tris[256 * 3];
  int nt = golf_triangulate(pb, nb, tris);
  int base = tm->nv;
  float tu = hrnd(seed, 4, 207), tv = hrnd(seed, 5, 209);
  for (int i = 0; i < nb; i++) {
    float u = tu + (q[2 * i] * dx + q[2 * i + 1] * dy) / 800, v = tv + (-q[2 * i] * dy + q[2 * i + 1] * dx) / 200;
    vtx(tm, q[2 * i], q[2 * i + 1], h1, 0, 1, 0, u, v);
  }
  for (int t = 0; t < nt; t++) tri_facing(tm, base + tris[t * 3], base + tris[t * 3 + 1], base + tris[t * 3 + 2], 0, 1, 0);
  return nb;
}

static void circle_pts(float cx, float cy, float r, int segs, float *out) {
  for (int i = 0; i < segs; i++) {
    float a = (float)i / (float)segs * 2 * PI;
    out[2 * i] = cx + cosf(a) * r, out[2 * i + 1] = cy + sinf(a) * r;
  }
}

static void build_wall(wall_mbs *w, const golf_entity *e, int idx) {
  float pts[256];
  int n = 0;
  float thick;
  if (e->kind == GK_CIRCLE) {
    /* a sphere of radius r at half the rail's height meets the ball (radius R, centre R up) at this distance */
    float dz = GOLF_WALL_H * 0.5f - GOLF_BALL_R, rr = e->r + GOLF_BALL_R;
    float reff = sqrtf(fmaxf(0, rr * rr - dz * dz)) - GOLF_BALL_R;
    if (e->r < 30) { /* a brass peg: a post with a domed top */
      int segs = 20;
      float r = fmaxf(reff, 2.5f), hgt = 40;
      circle_pts(e->x, e->y, r, segs, pts);
      int fv = fixture_begin(&w->brass);
      prism(&w->brass, NULL, pts, segs, -SINK, hgt, 0, 40);
      fixture_end(FX_PEG, &w->brass, fv);
      /* the dome */
      for (int ring_i = 0; ring_i < 4; ring_i++) {
        float a0 = (float)ring_i / 4 * PI * 0.5f, a1 = (float)(ring_i + 1) / 4 * PI * 0.5f;
        for (int i = 0; i < segs; i++) {
          float b0 = (float)i / segs * 2 * PI, b1 = (float)(i + 1) / segs * 2 * PI;
          float p[4][3], nn[4][3];
          float as[4] = { a0, a0, a1, a1 }, bs[4] = { b0, b1, b1, b0 };
          for (int k = 0; k < 4; k++) {
            float rr2 = cosf(as[k]) * r, hh = sinf(as[k]) * r * 0.8f;
            p[k][0] = e->x + cosf(bs[k]) * rr2, p[k][1] = e->y + sinf(bs[k]) * rr2, p[k][2] = hgt + hh;
            nn[k][0] = cosf(bs[k]) * cosf(as[k]), nn[k][1] = sinf(as[k]), nn[k][2] = sinf(bs[k]) * cosf(as[k]);
          }
          int v[4];
          for (int k = 0; k < 4; k++) v[k] = vtx(&w->brass, p[k][0], p[k][1], p[k][2], nn[k][0], nn[k][1], nn[k][2], 0, 0);
          tri_facing(&w->brass, v[0], v[1], v[2], nn[0][0] + nn[2][0], nn[0][1] + nn[2][1], nn[0][2] + nn[2][2]);
          tri_facing(&w->brass, v[0], v[2], v[3], nn[0][0] + nn[2][0], nn[0][1] + nn[2][1], nn[0][2] + nn[2][2]);
        }
      }
      return;
    }
    n = 64;
    circle_pts(e->x, e->y, reff, n, pts);
    thick = reff * 2;
  } else if (e->kind == GK_RECT) {
    n = 4;
    float x0 = e->x - e->hw, x1 = e->x + e->hw, y0 = e->y - e->hh, y1 = e->y + e->hh;
    float p[8] = { x0, y0, x1, y0, x1, y1, x0, y1 };
    memcpy(pts, p, sizeof p);
    thick = 2 * fminf(e->hw, e->hh);
  } else {
    n = e->pn > 64 ? 64 : e->pn;
    const float *p = ent_pts(e);
    for (int i = 0; i < n; i++) pts[2 * i] = e->x + p[2 * i], pts[2 * i + 1] = e->y + p[2 * i + 1];
    thick = 2 * fabsf(poly_area(pts, n)) / fmaxf(1, poly_perimeter(pts, n)) * 2;
  }
  /* a wall crossing a pond stands on the pond's bed, not on the water */
  float base = -SINK;
  for (int i = 0; i <= n && base > BED_Y; i++) {
    float qx = i < n ? pts[2 * i] : 0, qy = i < n ? pts[2 * i + 1] : 0;
    if (i == n) {
      for (int k = 0; k < n; k++) qx += pts[2 * k] / (float)n, qy += pts[2 * k + 1] / (float)n;
    }
    if (sd_role(C.hole_n, GE_WATER, qx, qy) < COP_OUT) base = BED_Y;
  }
  if (thick <= 100) { /* a timber sleeper */
    int fv = fixture_begin(&w->timber), ev = fixture_begin(&w->endg), wv = fixture_begin(&w->wear);
    sleeper(&w->timber, &w->endg, &w->wear, pts, n, base, GOLF_WALL_H, thick, C.hole_n * 97 + idx);
    fixture_end(FX_SLEEPER, &w->timber, fv);
    int parent = FXS.n - 1;
    fixture_part(&w->endg, ev, parent), fixture_part(&w->wear, wv, parent);
    return;
  }
  /* a raised stone bed: stone sides, a coping round the top, soil inside, planted */
  float q[256], q2[256];
  int fv = fixture_begin(&w->stone);
  prism(&w->stone, NULL, pts, n, base, GOLF_WALL_H, CHAMFER, 110);
  fixture_end(e->kind == GK_CIRCLE ? FX_PLANTER : FX_BED, &w->stone, fv);
  inset(pts, n, CHAMFER, q);
  inset(pts, n, BED_RIM, q2);
  ring(&w->coping, q, q2, n, GOLF_WALL_H, 90);
  walls_in(&w->stone, q2, n, GOLF_WALL_H - SOIL_DROP - 2, GOLF_WALL_H, 110);
  int tris[256 * 3], nt = golf_triangulate(q2, n, tris), sb = w->soil.nv;
  for (int i = 0; i < n; i++) vtx(&w->soil, q2[2 * i], q2[2 * i + 1], GOLF_WALL_H - SOIL_DROP, 0, 1, 0, q2[2 * i] / 80, q2[2 * i + 1] / 80);
  for (int t = 0; t < nt; t++) tri_facing(&w->soil, sb + tris[t * 3], sb + tris[t * 3 + 1], sb + tris[t * 3 + 2], 0, 1, 0);
  plant_bed(q2, n, GOLF_WALL_H - SOIL_DROP, C.hole_n * 31 + idx);
}

/* ── the push zones: chevron carpet, its stripes across the push ── */

static void push_zone(mg_mb *m, const golf_entity *e) {
  float a = e->impulse_angle * PI / 180.0f, ux = cosf(a), uy = sinf(a);
  const float h = 0.35f, uvs = 120;
  float pts[160];
  int n;
  if (e->kind == GK_CIRCLE) n = 64, circle_pts(e->x, e->y, e->r, n, pts);
  else if (e->kind == GK_RECT) {
    n = 4;
    float x0 = e->x - e->hw, x1 = e->x + e->hw, y0 = e->y - e->hh, y1 = e->y + e->hh;
    float p[8] = { x0, y0, x1, y0, x1, y1, x0, y1 };
    memcpy(pts, p, sizeof p);
  } else {
    n = e->pn > 64 ? 64 : e->pn;
    const float *p = ent_pts(e);
    for (int i = 0; i < n; i++) pts[2 * i] = e->x + p[2 * i], pts[2 * i + 1] = e->y + p[2 * i + 1];
  }
  int tris[160 * 3], nt = golf_triangulate(pts, n, tris), base = m->nv;
  for (int i = 0; i < n; i++) {
    float x = pts[2 * i], y = pts[2 * i + 1];
    /* the chevrons point toward +u: u along the push */
    vtx(m, x, y, h, 0, 1, 0, (x * ux + y * uy) / uvs, (-x * uy + y * ux) / uvs);
  }
  for (int t = 0; t < nt; t++) tri_facing(m, base + tris[t * 3], base + tris[t * 3 + 1], base + tris[t * 3 + 2], 0, 1, 0);
}

/* ── shared geometries (made once) ─────────────────────────────────── */

/* a lily pad: a disc with its notch, radius 1 m, floating: its underside at 0 (the water's surface) and its top a
 * little above it with a rim between, so the water never draws over the pad (a pad flat on the surface fought it for
 * depth and showed smeared under the ripples) */
static t3_geometry *lily_geometry(void) {
  mg_mb m;
  mb_init(&m);
  const float T = 0.06f;
  int c = mb_vert(&m, 0, T * 1.3f, 0, 0, 1, 0, 0.5f, 0.5f);
  for (int i = 0; i <= 28; i++) {
    float a = 0.22f + (float)i / 28 * (2 * PI - 0.44f);
    mb_vert(&m, cosf(a), T, sinf(a), 0, 1, 0, 0.5f + cosf(a) * 0.5f, 0.5f + sinf(a) * 0.5f);
  }
  for (int i = 0; i < 28; i++) tri_facing(&m, c, c + 1 + i, c + 2 + i, 0, 1, 0);
  for (int i = 0; i < 28; i++) {
    float a0 = 0.22f + (float)i / 28 * (2 * PI - 0.44f), a1 = 0.22f + (float)(i + 1) / 28 * (2 * PI - 0.44f), am = (a0 + a1) * 0.5f;
    float p0[3] = { cosf(a0), T, sinf(a0) }, p1[3] = { cosf(a1), T, sinf(a1) }, p2[3] = { cosf(a1), 0, sinf(a1) }, p3[3] = { cosf(a0), 0, sinf(a0) };
    int v0 = mb_vert(&m, p0[0], p0[1], p0[2], cosf(a0), 0, sinf(a0), 0, 0), v1 = mb_vert(&m, p1[0], p1[1], p1[2], cosf(a1), 0, sinf(a1), 0, 0);
    int v2 = mb_vert(&m, p2[0], p2[1], p2[2], cosf(a1), 0, sinf(a1), 0, 0), v3 = mb_vert(&m, p3[0], p3[1], p3[2], cosf(a0), 0, sinf(a0), 0, 0);
    tri_facing(&m, v0, v1, v2, cosf(am), 0, sinf(am)), tri_facing(&m, v0, v2, v3, cosf(am), 0, sinf(am));
  }
  t3_geometry *g = mb_geometry(&m);
  mb_free(&m);
  return g;
}

/* a tuft of lawn grass: five blades from one root, bending out, dark at the root and light at the tips (metres) */
static t3_geometry *grass_geometry(void) {
  enum { B = 6 };
  float pos[B * 5 * 3], nrm[B * 5 * 3], col[B * 5 * 3];
  uint32_t idx[B * 9];
  int nv = 0, ni = 0;
  const float S = MG_S;
  for (int b = 0; b < B; b++) {
    float a = (float)b / B * 2 * PI + hrnd(b, 3, 1), h = (13 + 9 * hrnd(b, 3, 2)) * S, w = 1.1f * S, out = (3 + 4 * hrnd(b, 3, 3)) * S;
    float ex = cosf(a), ez = sinf(a), sx = -ez, sz = ex;
    float ox = ex * 1.2f * S, oz = ez * 1.2f * S;
    float P[5][3] = { { ox - sx * w, 0, oz - sz * w }, { ox + sx * w, 0, oz + sz * w }, { ox + ex * out * 0.35f + sx * w * 0.7f, h * 0.55f, oz + ez * out * 0.35f + sz * w * 0.7f },
                      { ox + ex * out * 0.35f - sx * w * 0.7f, h * 0.55f, oz + ez * out * 0.35f - sz * w * 0.7f }, { ox + ex * out, h, oz + ez * out } };
    float C3[5] = { 0.0f, 0.0f, 0.55f, 0.55f, 1.0f };
    for (int k = 0; k < 5; k++) {
      pos[nv * 3] = P[k][0], pos[nv * 3 + 1] = P[k][1], pos[nv * 3 + 2] = P[k][2];
      /* normals bent up: a blade lit like the lawn it is part of */
      nrm[nv * 3] = ex * 0.3f, nrm[nv * 3 + 1] = 0.95f, nrm[nv * 3 + 2] = ez * 0.3f;
      float t = C3[k];
      col[nv * 3] = 0.10f + 0.16f * t, col[nv * 3 + 1] = 0.22f + 0.24f * t, col[nv * 3 + 2] = 0.06f + 0.05f * t;
      nv++;
    }
    int o = nv - 5;
    idx[ni++] = o, idx[ni++] = o + 1, idx[ni++] = o + 2, idx[ni++] = o, idx[ni++] = o + 2, idx[ni++] = o + 3;
    idx[ni++] = o + 3, idx[ni++] = o + 2, idx[ni++] = o + 4;
  }
  t3_geometry *g = t3_geometry_new();
  t3_geometry_set_attribute(g, T3_ATTR_POSITION, t3_attribute_new(T3_FLOAT32, pos, nv, 3));
  t3_geometry_set_attribute(g, T3_ATTR_NORMAL, t3_attribute_new(T3_FLOAT32, nrm, nv, 3));
  t3_geometry_set_attribute(g, T3_ATTR_COLOR, t3_attribute_new(T3_FLOAT32, col, nv, 3));
  t3_geometry_set_index(g, t3_attribute_new(T3_UINT32, idx, ni, 1));
  t3_geometry_compute_bounding_sphere(g);
  t3_geometry_compute_bounding_box(g);
  return g;
}

/* ── grounding: every placed prop stands on the surface drawn under it ──
 * The surfaces that face up (normal y above 0.3) of every mesh a prop can stand on are kept as triangles, binned on a
 * 2D grid; a prop's foot is put where a ray down its axis first meets them, using its geometry's real bottom (the
 * bounding box's min y after its scale), never a fixed height. mg_course_grounding() measures it again from the
 * instances as they will draw. */
#define GBIN 0.06f /* metres a bin */
typedef struct { float a[3], b[3], c[3]; } gtri;
static struct { gtri *t; int n, cap; int *bin_first, *bin_next; int bx, bz; float x0, z0; } GR;

static void ground_reset(void) { GR.n = 0; }
static void ground_add(const mg_mb *m) {
  for (int i = 0; i + 2 < m->ni; i += 3) {
    const float *a = &m->p[m->idx[i] * 3], *b = &m->p[m->idx[i + 1] * 3], *c = &m->p[m->idx[i + 2] * 3];
    float ux = b[0] - a[0], uy = b[1] - a[1], uz = b[2] - a[2], vx = c[0] - a[0], vy = c[1] - a[1], vz = c[2] - a[2];
    float nx = uy * vz - uz * vy, ny = uz * vx - ux * vz, nz = ux * vy - uy * vx, l = sqrtf(nx * nx + ny * ny + nz * nz);
    if (l < 1e-12f || ny / l < 0.3f) continue;
    if (GR.n == GR.cap) {
      GR.cap = GR.cap ? GR.cap * 2 : 8192;
      GR.t = realloc(GR.t, sizeof(gtri) * (size_t)GR.cap);
      if (!GR.t) abort();
    }
    gtri *t = &GR.t[GR.n++];
    memcpy(t->a, a, sizeof t->a), memcpy(t->b, b, sizeof t->b), memcpy(t->c, c, sizeof t->c);
  }
}
static t3_mesh *gmesh(mg_mb *m, t3_material *mat, t3_object *parent, bool cast, bool receive) {
  ground_add(m);
  return mb_mesh(m, mat, parent, cast, receive);
}
static void ground_index(void) {
  float x0 = 1e9f, x1 = -1e9f, z0 = 1e9f, z1 = -1e9f;
  for (int i = 0; i < GR.n; i++) {
    const float *v[3] = { GR.t[i].a, GR.t[i].b, GR.t[i].c };
    for (int k = 0; k < 3; k++) x0 = fminf(x0, v[k][0]), x1 = fmaxf(x1, v[k][0]), z0 = fminf(z0, v[k][2]), z1 = fmaxf(z1, v[k][2]);
  }
  GR.x0 = x0, GR.z0 = z0, GR.bx = (int)((x1 - x0) / GBIN) + 1, GR.bz = (int)((z1 - z0) / GBIN) + 1;
  free(GR.bin_first), free(GR.bin_next);
  GR.bin_first = malloc(sizeof(int) * (size_t)GR.bx * (size_t)GR.bz);
  /* a triangle can sit in many bins: links are (bin entry -> triangle) pairs */
  int cap = GR.n * 4 + 16, used = 0;
  int *tri = malloc(sizeof(int) * (size_t)cap);
  GR.bin_next = malloc(sizeof(int) * (size_t)cap);
  if (!GR.bin_first || !tri || !GR.bin_next) abort();
  for (int i = 0; i < GR.bx * GR.bz; i++) GR.bin_first[i] = -1;
  for (int i = 0; i < GR.n; i++) {
    const float *v[3] = { GR.t[i].a, GR.t[i].b, GR.t[i].c };
    float a0 = fminf(v[0][0], fminf(v[1][0], v[2][0])), a1 = fmaxf(v[0][0], fmaxf(v[1][0], v[2][0]));
    float b0 = fminf(v[0][2], fminf(v[1][2], v[2][2])), b1 = fmaxf(v[0][2], fmaxf(v[1][2], v[2][2]));
    for (int bz = (int)((b0 - GR.z0) / GBIN); bz <= (int)((b1 - GR.z0) / GBIN); bz++)
      for (int bx = (int)((a0 - GR.x0) / GBIN); bx <= (int)((a1 - GR.x0) / GBIN); bx++) {
        if (used == cap) {
          cap *= 2;
          tri = realloc(tri, sizeof(int) * (size_t)cap), GR.bin_next = realloc(GR.bin_next, sizeof(int) * (size_t)cap);
          if (!tri || !GR.bin_next) abort();
        }
        int b = bz * GR.bx + bx;
        tri[used] = i, GR.bin_next[used] = GR.bin_first[b], GR.bin_first[b] = used, used++;
      }
  }
  /* bin_next holds the chain; keep the triangle of each link in the upper half of one array */
  int *links = malloc(sizeof(int) * (size_t)used * 2);
  if (!links) abort();
  for (int i = 0; i < used; i++) links[i * 2] = tri[i], links[i * 2 + 1] = GR.bin_next[i];
  free(tri), free(GR.bin_next);
  GR.bin_next = links;
}
/* the highest upward surface at world (x, z); false when there is none */
static bool ground_at(float x, float z, float *y) {
  int bx = (int)((x - GR.x0) / GBIN), bz = (int)((z - GR.z0) / GBIN);
  if (bx < 0 || bz < 0 || bx >= GR.bx || bz >= GR.bz) return false;
  bool hit = false;
  float best = -1e9f;
  for (int l = GR.bin_first[bz * GR.bx + bx]; l >= 0; l = GR.bin_next[l * 2 + 1]) {
    const gtri *t = &GR.t[GR.bin_next[l * 2]];
    float d = (t->b[2] - t->c[2]) * (t->a[0] - t->c[0]) + (t->c[0] - t->b[0]) * (t->a[2] - t->c[2]);
    if (fabsf(d) < 1e-14f) continue;
    float w0 = ((t->b[2] - t->c[2]) * (x - t->c[0]) + (t->c[0] - t->b[0]) * (z - t->c[2])) / d;
    float w1 = ((t->c[2] - t->a[2]) * (x - t->c[0]) + (t->a[0] - t->c[0]) * (z - t->c[2])) / d;
    float w2 = 1 - w0 - w1;
    if (w0 < -1e-5f || w1 < -1e-5f || w2 < -1e-5f) continue;
    float h = w0 * t->a[1] + w1 * t->b[1] + w2 * t->c[1];
    if (h > best) best = h, hit = true;
  }
  if (hit) *y = best;
  return hit;
}

/* the instanced props of the hole being shown, for the grounding check */
#define MAX_PROP_MESHES (2 * P_KINDS + 1)
static struct { t3_instanced_mesh *im[MAX_PROP_MESHES]; int kind[MAX_PROP_MESHES]; int n; t3_mesh *tee; } PR;
static mg_grounding GRD;

/* ── the garden round the course ──────────────────────────────────── */

#define LAWN_Y (-GOLF_FLOOR_T)

/* the lawn in mown stripes, a paved path along the near side, a planted border and a box hedge along the far side,
 * box balls and flowers on the lawn at the sides, grass everywhere the lawn shows */
static void build_garden(void) {
  const golf_frame *f = &C.f;
  float fx0 = f->x0, fy0 = f->y0, fx1 = f->x0 + f->w, fy1 = f->y0 + f->h;
  mg_mb lawn[2], path, kerb, soil;
  mb_init(&lawn[0]), mb_init(&lawn[1]), mb_init(&path), mb_init(&kerb), mb_init(&soil);
  const float M = 7000, SW = 150; /* out to about 13 m: the lawn meets the far tree line (sky.c) under any camera */
  float lx0 = fx0 - M, lx1 = fx1 + M, ly0 = fy0 - M, ly1 = fy1 + M;
  /* stripes run across the view; the plinth stands on them */
  int k = 0;
  for (float x = floorf(lx0 / SW) * SW; x < lx1; x += SW, k++) {
    float a[3] = { x, ly0, LAWN_Y }, b[3] = { x + SW, ly0, LAWN_Y }, c[3] = { x + SW, ly1, LAWN_Y }, d[3] = { x, ly1, LAWN_Y };
    float uv[8] = { x / 220, ly0 / 220, (x + SW) / 220, ly0 / 220, (x + SW) / 220, ly1 / 220, x / 220, ly1 / 220 };
    quad(&lawn[k & 1], a, b, c, d, 0, 1, 0, uv);
  }
  /* the path: paving flush with the lawn, a kerb either side */
  float py0 = fy1 + 70, py1 = fy1 + 250, px0 = fx0 - 900, px1 = fx1 + 900;
  {
    float o[8] = { px0, py0, px1, py0, px1, py1, px0, py1 };
    int fv = fixture_begin(&kerb);
    prism(&kerb, &path, o, 4, LAWN_Y - SINK, LAWN_Y + 2.5f, 1.0f, 120);
    fixture_end(FX_KERB, &kerb, fv);
  }
  /* the far border: a stone kerb round a bed of soil, planted; a hedge of box behind it */
  float by0 = fy0 - 330, by1 = fy0 - 60, bx0 = fx0 - 900, bx1 = fx1 + 900;
  {
    float o[8] = { bx0, by0, bx1, by0, bx1, by1, bx0, by1 }, q[8];
    int fv = fixture_begin(&kerb);
    prism(&kerb, NULL, o, 4, LAWN_Y - SINK, LAWN_Y + 8, 1.5f, 120);
    fixture_end(FX_KERB, &kerb, fv);
    inset(o, 4, 14, q);
    float o2[8];
    inset(o, 4, 1.5f, o2);
    ring(&kerb, o2, q, 4, LAWN_Y + 8, 90);
    walls_in(&kerb, q, 4, LAWN_Y + 2, LAWN_Y + 8, 120);
    float a[3] = { q[0], q[1], LAWN_Y + 4 }, b[3] = { q[2], q[3], LAWN_Y + 4 }, c[3] = { q[4], q[5], LAWN_Y + 4 }, d[3] = { q[6], q[7], LAWN_Y + 4 };
    float uv[8] = { q[0] / 80, q[1] / 80, q[2] / 80, q[3] / 80, q[4] / 80, q[5] / 80, q[6] / 80, q[7] / 80 };
    quad(&soil, a, b, c, d, 0, 1, 0, uv);
    /* planted as far as any camera looks along it (the gameplay view, the low art views); bare soil beyond */
    float px0b = fmaxf(q[0], fx0 - 700), px1b = fminf(q[2], fx1 + 700);
    float bed[8] = { px0b, q[1] + 146, px1b, q[3] + 146, px1b, q[5], px0b, q[7] };
    plant_bed(bed, 4, LAWN_Y + 4, C.hole_n * 7 + 3);
    /* the ends past that: groundcover alone */
    for (int side = 0; side < 2; side++) {
      float sx0 = side ? px1b : q[0], sx1 = side ? q[2] : px0b;
      int k = 0;
      for (float y = q[1] + 146 + 14; y < q[5] - 12; y += 28)
        for (float x = sx0 + 14; x < sx1 - 12; x += 28, k++)
          plant(P_MOUND, x + (hrnd(k, side, 81) - 0.5f) * 14, y + (hrnd(k, side, 83) - 0.5f) * 14, LAWN_Y + 4, 11 + 4 * hrnd(k, side, 85), hrnd(k, side, 87) * 6.28f);
    }
    /* the hedge: clipped box 150 px (28 cm) tall and 130 deep along the back of the border, its top rounded */
    const float HL = bx1 - bx0 - 60, HD = 130, HH = 150, HR = 36;
    if (C.g_hedge) t3_release(C.g_hedge), t3_release(C.g_hedge_core);
    C.g_hedge = mg_hedge_cards(HL * MG_S, HD * MG_S, HH * MG_S, HR * MG_S, 13 * MG_S, C.hole_n + 3);
    C.g_hedge_core = mg_hedge_core(HL * MG_S, HD * MG_S, HH * MG_S, HR * MG_S);
    plant(P_HEDGE, (bx0 + bx1) * 0.5f, by0 + 14 + HD * 0.5f + 4, LAWN_Y + 4, 1.0f, 0);
  }
  /* box balls and flowers on the lawn either side of the course */
  for (int side = 0; side < 2; side++) {
    float x0 = side ? fx1 + 90 : fx0 - 520, x1 = side ? fx1 + 520 : fx0 - 90;
    for (int i = 0; i < 9; i++) {
      float x = x0 + hrnd(i, side, C.hole_n + 11) * (x1 - x0), y = fy0 + hrnd(i, side, C.hole_n + 13) * (fy1 - fy0);
      if (i % 3 == 0) plant(P_BOX, x, y, LAWN_Y, 40 + 24 * hrnd(i, side, 5), hrnd(i, side, 6) * 6.28f);
      else
        for (int c = 0; c < 6; c++)
          plant(P_FLOWER0 + (i + side) % 4, x + 26 * cosf((float)c * 1.05f), y + 26 * sinf((float)c * 1.05f), LAWN_Y, 0.9f + 0.3f * hrnd(i, c, 7),
                hrnd(i, c, 8) * 6.28f);
    }
  }
  /* grass: tufts on a jittered grid over the lawn in view, none on the plinth, the path or the border */
  const float G2 = 18;
  int gi = 0;
  for (float y = fy0 - 700; y < fy1 + 620; y += G2)
    for (float x = fx0 - 1000; x < fx1 + 1000; x += G2, gi++) {
      float jx = x + (hrnd(gi, 1, 51) - 0.5f) * G2, jy = y + (hrnd(gi, 1, 53) - 0.5f) * G2;
      if (jx > fx0 - 6 && jx < fx1 + 6 && jy > fy0 - 6 && jy < fy1 + 6) continue;
      if (jy > py0 - 4 && jy < py1 + 4 && jx > px0 - 4 && jx < px1 + 4) continue;
      if (jy > by0 - 4 && jy < by1 + 4 && jx > bx0 - 4 && jx < bx1 + 4) continue;
      plant(P_GRASS, jx, jy, LAWN_Y, 0.8f + 0.5f * hrnd(gi, 1, 55), hrnd(gi, 1, 57) * 6.28f);
    }
  gmesh(&lawn[0], C.lawn[0], C.hole, false, true);
  gmesh(&lawn[1], C.lawn[1], C.hole, false, true);
  gmesh(&path, C.coping, C.hole, false, true);
  fmesh(&kerb, C.stone, C.hole, true, true);
  gmesh(&soil, C.soil, C.hole, false, true);
  mb_free(&lawn[0]), mb_free(&lawn[1]), mb_free(&path), mb_free(&kerb), mb_free(&soil);
}

/* ── init ──────────────────────────────────────────────────────────── */

void mg_course_init(t3_object *root, const mg_textures *tx) {
  memset(&C, 0, sizeof C);
  C.root = root, C.tx = tx;
  C.turf = surface_mat(&tx->turf, 1, 1, 1, 1);
  C.push = surface_mat(&tx->chevron, 1.10f, 1.18f, 0.92f, 1);
  C.timber = surface_mat(&tx->timber, 1, 1, 1, 1);
  C.stone = surface_mat(&tx->stone, 1, 1, 1, 1);
  C.coping = surface_mat(&tx->paving, 1.05f, 1.0f, 0.95f, 1);
  C.sand = surface_mat(&tx->sand, 1, 1, 1, 1);
  C.soil = surface_mat(&tx->soil, 1, 1, 1, 1);
  C.bed = surface_mat(&tx->pebble, 1.45f, 1.40f, 1.22f, 1);
  /* the inside of a shrub, seen between its leaf cards: the same small leaves a little deeper in, the cards' own
   * green (a grey one read as gravel through a far hedge) */
  C.leaf = surface_mat(&tx->leaf, 0.85f, 0.90f, 0.80f, 1);
  C.mound = surface_mat(&tx->leaf, 0.88f, 0.98f, 0.78f, 1);
  C.leaf->normal_scale = C.mound->normal_scale = (t3_vec2){ 0.5f, 0.5f };
  /* the sawn ends of the sleepers, and the worn arrises (the chamfers, rubbed paler and duller by hands and balls) */
  C.endgrain = surface_mat(&tx->endgrain, 1, 1, 1, 1);
  C.wear = surface_mat(&tx->timber, 1.08f, 1.06f, 1.02f, 1);
  C.wear->normal_scale = (t3_vec2){ 0.6f, 0.6f };
  {
    /* the pond: clear water over the pebbles, tinted green with depth, rippled by the breeze */
    t3_material *m = t3_mesh_physical_material_new(0xffffff);
    m->color = (t3_color){ 0.24f, 0.62f, 0.66f };
    m->roughness = 0.05f, m->metalness = 0;
    m->transmission = 0.93f, m->ior = 1.333f, m->thickness = 0.05f; /* a little body of its own: teal over the bed */
    m->attenuation_color = (t3_color){ 0.52f, 0.80f, 0.84f }, m->attenuation_distance = 0.16f;
    t3_material_set_texture(m, T3_NORMAL_MAP, tx->ripple);
    m->normal_scale = (t3_vec2){ 1.0f, 1.0f };
    /* the sky in it: a touch more than a flat mirror's 2 % at the gameplay camera's steep angle, so the pond reads as
     * a lit surface over its bed rather than a hole */
    m->specular_intensity = 1.0f, m->env_map_intensity = 3.0f;
    C.water = m;
  }
  {
    t3_material *m = t3_mesh_physical_material_new(0xffffff);
    m->color = (t3_color){ 0.92f, 0.92f, 0.90f };
    m->roughness = 0.38f, m->clearcoat = 1.0f, m->clearcoat_roughness = 0.12f;
    t3_material_set_texture(m, T3_NORMAL_MAP, tx->ball.normal);
    m->normal_scale = (t3_vec2){ 0.9f, 0.9f };
    C.ball_mat = m;
  }
  C.liner = plain_mat(0.88f, 0.88f, 0.86f, 0.45f, 0);
  C.liner->side = T3_BACK_SIDE;
  C.cupdark = plain_mat(0.05f, 0.05f, 0.05f, 0.8f, 0);
  C.cupdark->side = T3_BACK_SIDE;
  {
    t3_material *m = t3_mesh_physical_material_new(0xffffff); /* a lacquered fibreglass pin */
    m->color = (t3_color){ 0.95f, 0.93f, 0.85f };
    m->roughness = 0.3f, m->clearcoat = 1, m->clearcoat_roughness = 0.1f;
    C.pole = m;
  }
  C.brass = plain_mat(0.92f, 0.70f, 0.38f, 0.28f, 1);
  C.tee = plain_mat(0.06f, 0.16f, 0.08f, 0.75f, 0); /* a rubber tee mat */
  C.steel = plain_mat(0.78f, 0.78f, 0.80f, 0.32f, 1);
  C.face = plain_mat(0.05f, 0.05f, 0.06f, 0.6f, 0);
  C.chrome = plain_mat(0.92f, 0.92f, 0.94f, 0.12f, 1);
  C.grip = plain_mat(0.04f, 0.04f, 0.045f, 0.7f, 0);
  {
    t3_material *m = t3_mesh_basic_material_new(0xffffff);
    m->transparent = true, m->opacity = 0.7f, m->depth_write = false;
    C.dot = m;
  }
  {
    t3_material *m = t3_mesh_physical_material_new(0xffffff);
    m->color = (t3_color){ 0.07f, 0.20f, 0.05f };
    m->roughness = 0.45f, m->clearcoat = 0.5f, m->clearcoat_roughness = 0.35f;
    m->side = T3_DOUBLE_SIDE;
    C.lily = m;
  }
  cw_foliage_desc fd = cw_foliage_default();
  fd.wind = cw_wind_default();
  fd.wind.strength = 0.006f, fd.wind.frequency = 0.6f, fd.wind.gust = 0.5f, fd.wind.gust_scale = 3;
  fd.two_sided_lighting = true;
  for (int i = 0; i < 4; i++) {
    C.g_flower[i] = mg_flower_clump(i, 17 + i);
    t3_material *m = plain_mat(1, 1, 1, 0.8f, 0); /* petals are matte: a glossier one washes its colour with the sky */
    m->vertex_colors = true, m->side = T3_DOUBLE_SIDE;
    cw_foliage_apply_mesh(m, C.g_flower[i], &fd);
    C.flowers[i] = m;
  }
  C.lawn[0] = surface_mat(&tx->lawn, 1.0f, 1.0f, 1.0f, 1);
  C.lawn[1] = surface_mat(&tx->lawn, 1.22f, 1.20f, 1.05f, 1);
  {
    cw_foliage_desc gd = cw_foliage_default();
    gd.wind = cw_wind_default();
    gd.wind.strength = 0.004f, gd.wind.frequency = 0.7f, gd.wind.gust = 0.6f, gd.wind.gust_scale = 2;
    gd.two_sided_lighting = true, gd.shadow_at_root = true;
    C.g_grass = grass_geometry();
    t3_material *m = plain_mat(1, 1, 1, 0.8f, 0);
    m->vertex_colors = true, m->side = T3_DOUBLE_SIDE;
    cw_foliage_apply_mesh(m, C.g_grass, &gd);
    C.grass = m;
  }
  /* clipped box and groundcover: leaf cards over a dark core. The cards are cut out of the sprig texture (alpha to
   * coverage under the MSAA, so their edges are smooth and do not crawl), lit the same on both faces, and light
   * through them from behind glows green (the skin shading part's translucency, a thin leaf's). The box barely moves
   * in the breeze; the groundcover a little more. */
  {
    cw_foliage_desc fd = cw_foliage_default();
    fd.wind = cw_wind_default();
    fd.wind.strength = 0.0012f, fd.wind.frequency = 0.5f, fd.wind.gust = 0.4f, fd.wind.gust_scale = 3;
    fd.smooth_alpha = true, fd.two_sided_lighting = true;
    cw_skin_shading_desc sd = cw_skin_shading_default();
    sd.scatter = (t3_color){ 0.45f, 0.85f, 0.20f };
    sd.wrap = 0.25f, sd.translucency = 0.15f, sd.distortion = 0.2f, sd.power = 4.0f, sd.ambient = 0.02f;
    for (int i = 0; i < 2; i++) {
      /* physical for its specular intensity: a leaf's sheen is weak, so cards seen edge-on never flash white */
      t3_material *m = t3_mesh_physical_material_new(0xffffff);
      m->color = (t3_color){ i ? 0.96f : 1.0f, i ? 1.10f : 1.0f, i ? 0.82f : 1.0f };
      m->roughness = 1, m->metalness = 0, m->specular_intensity = 0.06f;
      t3_material_set_map(m, tx->sprig.map);
      t3_material_set_texture(m, T3_NORMAL_MAP, tx->sprig.normal);
      t3_material_set_texture(m, T3_ROUGHNESS_MAP, tx->sprig.rough);
      m->alpha_test = 0.4f, m->side = T3_DOUBLE_SIDE, m->vertex_colors = true;
      m->normal_scale = (t3_vec2){ 0.5f, 0.5f };
      fd.height = i ? 0.03f : 0.12f;
      if (!cw_foliage_apply(m, &fd)) CW_FATAL("minigolf: the leaf cards take no foliage");
      if (!cw_skin_shading_apply(m, &sd)) CW_FATAL("minigolf: the leaf cards take no translucency");
      if (i) C.moundcard = m;
      else C.boxcard = m;
    }
  }
  C.g_box = mg_leafball_cards(1.0f, 0.86f, 360, 0.30f, 5);
  C.g_box_core = mg_leafball_core(1.0f, 0.86f);
  C.g_mound = mg_leafball_cards(1.0f, 0.52f, 80, 0.50f, 9);
  C.g_mound_core = mg_leafball_core(1.0f, 0.52f);
  C.g_lily = lily_geometry();
  C.g_dot = t3_circle_geometry_new(1.0f, 20);
  t3_mat4 rx = { { 1, 0, 0, 0, 0, 0, -1, 0, 0, 1, 0, 0, 0, 0, 0, 1 } };
  t3_geometry_apply_matrix4(C.g_dot, &rx);
}

golf_frame mg_course_frame(void) { return C.f; }

/* ── the parts that move ───────────────────────────────────────────── */

static t3_mesh *mesh_of(t3_object *parent, t3_geometry *g, t3_material *m, bool cast, bool receive) {
  t3_mesh *mesh = t3_mesh_new(g, m);
  T3_OBJ(mesh)->cast_shadow = cast, T3_OBJ(mesh)->receive_shadow = receive;
  t3_object_add(parent, mesh);
  t3_release(mesh);
  return mesh;
}

static void build_cup_and_flag(void) {
  float cx = C.cup_x, cy = C.cup_y;
  t3_object *cup = t3_group_new();
  t3_object_add(C.hole, cup);
  t3_release(cup);
  t3_vec3 w = mg_world(cx, cy, 0);
  t3_object_set_position(cup, w.x, 0, w.z);
  const float S = MG_S, liner = 14;
  /* the liner's white rim, then the dark cup under it, and its floor */
  t3_geometry *g = t3_cylinder_geometry_new(GOLF_CUP_R * S, GOLF_CUP_R * S, liner * S, 48, 1, true);
  t3_mesh *m = mesh_of(cup, g, C.liner, false, true);
  t3_release(g);
  t3_object_set_position(m, 0, -liner * 0.5f * S, 0);
  g = t3_cylinder_geometry_new(GOLF_CUP_R * S, GOLF_CUP_R * S, (MG_CUP_DEPTH - liner) * S, 48, 1, true);
  m = mesh_of(cup, g, C.cupdark, false, true);
  t3_release(g);
  t3_object_set_position(m, 0, -(liner + (MG_CUP_DEPTH - liner) * 0.5f) * S, 0);
  g = t3_circle_geometry_new(GOLF_CUP_R * S, 48);
  t3_mat4 rx = { { 1, 0, 0, 0, 0, 0, -1, 0, 0, 1, 0, 0, 0, 0, 0, 1 } };
  t3_geometry_apply_matrix4(g, &rx);
  t3_material *floor = plain_mat(0.04f, 0.04f, 0.04f, 0.9f, 0);
  floor->side = T3_DOUBLE_SIDE;
  m = mesh_of(cup, g, floor, false, true);
  t3_release(g), t3_release(floor);
  t3_object_set_position(m, 0, -MG_CUP_DEPTH * S, 0);
  /* the pin, standing in the cup's middle (the ball drops before it could touch it: the cup takes it at 2.2 radii) */
  g = t3_cylinder_geometry_new(2.6f * S, 2.6f * S, (POLE_H + MG_CUP_DEPTH) * S, 16, 1, false);
  m = mesh_of(cup, g, C.pole, true, true);
  t3_release(g);
  t3_object_set_position(m, 0, (POLE_H - MG_CUP_DEPTH) * 0.5f * S, 0);
  g = t3_sphere_geometry_new(3.6f * S, 12, 8);
  m = mesh_of(cup, g, C.brass, true, true);
  t3_release(g);
  t3_object_set_position(m, 0, POLE_H * S, 0);
  /* the flag: a cloth with the hole's number, a grid the wind moves (pose_set) */
  {
    float *pos = malloc(sizeof(float) * 3 * (FLAG_NX + 1) * (FLAG_NY + 1)), *nrm = malloc(sizeof(float) * 3 * (FLAG_NX + 1) * (FLAG_NY + 1));
    float *uv = malloc(sizeof(float) * 2 * (FLAG_NX + 1) * (FLAG_NY + 1));
    uint32_t *idx = malloc(sizeof(uint32_t) * 6 * FLAG_NX * FLAG_NY);
    if (!pos || !nrm || !uv || !idx) abort();
    int k = 0;
    for (int j = 0; j <= FLAG_NY; j++)
      for (int i = 0; i <= FLAG_NX; i++, k++) {
        pos[k * 3] = (float)i / FLAG_NX * FLAG_W * S, pos[k * 3 + 1] = (POLE_H - 4 - (float)j / FLAG_NY * FLAG_H) * S, pos[k * 3 + 2] = 0;
        nrm[k * 3] = 0, nrm[k * 3 + 1] = 0, nrm[k * 3 + 2] = 1;
        uv[k * 2] = (float)i / FLAG_NX, uv[k * 2 + 1] = 1 - (float)j / FLAG_NY; /* the texture is flipY: its top row at v = 1 */
      }
    int n = 0;
    for (int j = 0; j < FLAG_NY; j++)
      for (int i = 0; i < FLAG_NX; i++) {
        uint32_t a = (uint32_t)(j * (FLAG_NX + 1) + i), b = a + 1, c = a + FLAG_NX + 1, d = c + 1;
        idx[n++] = a, idx[n++] = c, idx[n++] = b, idx[n++] = b, idx[n++] = c, idx[n++] = d;
      }
    t3_geometry *fg = t3_geometry_new();
    C.flag_pos = t3_attribute_new(T3_FLOAT32, pos, k, 3);
    C.flag_pos->usage = T3_DYNAMIC_DRAW;
    t3_geometry_set_attribute(fg, T3_ATTR_POSITION, C.flag_pos);
    t3_geometry_set_attribute(fg, T3_ATTR_NORMAL, t3_attribute_new(T3_FLOAT32, nrm, k, 3));
    t3_geometry_set_attribute(fg, T3_ATTR_UV, t3_attribute_new(T3_FLOAT32, uv, k, 2));
    t3_geometry_set_index(fg, t3_attribute_new(T3_UINT32, idx, n, 1));
    t3_geometry_compute_bounding_sphere(fg);
    t3_geometry_compute_bounding_box(fg);
    free(pos), free(nrm), free(uv), free(idx);
    if (C.flag) t3_release(C.flag);
    C.flag = plain_mat(1, 1, 1, 0.92f, 0);
    C.flag->side = T3_DOUBLE_SIDE;
    t3_texture *ft = mg_flag_texture(C.hole_n);
    t3_material_set_map(C.flag, ft);
    t3_release(ft);
    C.flag_mesh = mesh_of(cup, fg, C.flag, true, true);
    t3_release(fg);
    t3_object_set_position(C.flag_mesh, 2.4f * S, 0, 0);
  }
}

static void build_ball_and_putter(float tee_x, float tee_y) {
  const float S = MG_S;
  t3_geometry *g = t3_sphere_geometry_new(GOLF_BALL_R * S, 48, 32);
  C.ball = mesh_of(C.hole, g, C.ball_mat, true, true);
  t3_release(g);
  /* the tee mat */
  g = t3_cylinder_geometry_new(26 * S, 27 * S, 0.6f * S, 40, 1, false);
  t3_mesh *m = mesh_of(C.hole, g, C.tee, false, true);
  t3_release(g);
  PR.tee = m;
  t3_vec3 w = mg_world(tee_x, tee_y, 0.3f);
  t3_object_set_position(m, w.x, w.y, w.z);
  /* the putter: a steel blade with a dark face insert, a chrome shaft leaning back to the hands, a rubber grip; local
   * +z is the way it putts, the face's centre at the origin's height of the ball's centre */
  C.putter = t3_group_new();
  t3_object_add(C.hole, C.putter);
  t3_release(C.putter);
  g = t3_box_geometry_new(58 * S, 15 * S, 16 * S, 1, 1, 1);
  m = mesh_of(C.putter, g, C.steel, true, true);
  t3_release(g);
  t3_object_set_position(m, 0, 7.5f * S, -8 * S);
  g = t3_box_geometry_new(40 * S, 9 * S, 0.8f * S, 1, 1, 1);
  m = mesh_of(C.putter, g, C.face, false, true);
  t3_release(g);
  t3_object_set_position(m, 0, 7.5f * S, 0.4f * S);
  const float lean = 0.30f, len = 470;
  float hx = -24 * S, hy = 14 * S, hz = -10 * S;
  t3_object *shaft = t3_group_new();
  t3_object_add(C.putter, shaft);
  t3_release(shaft);
  t3_object_set_position(shaft, hx, hy, hz);
  t3_object_set_rotation(shaft, -lean, 0, 0.12f);
  g = t3_cylinder_geometry_new(2.4f * S, 2.4f * S, len * S, 12, 1, false);
  /* the shaft and grip cast no shadow: their top leaves the picture (no hands are drawn), and under the low sun their
   * shadow was a long thin black line across the rails and the lawn with nothing in view to cast it. The head casts. */
  m = mesh_of(shaft, g, C.chrome, false, true);
  t3_release(g);
  t3_object_set_position(m, 0, len * 0.5f * S, 0);
  g = t3_cylinder_geometry_new(4.6f * S, 3.6f * S, 150 * S, 12, 1, false);
  m = mesh_of(shaft, g, C.grip, false, true);
  t3_release(g);
  t3_object_set_position(m, 0, (len - 75) * S, 0);
  /* the guide: dots along the line the putt starts on */
  C.dots = t3_instanced_mesh_new(C.g_dot, C.dot, 9);
  T3_OBJ(C.dots)->cast_shadow = false, T3_OBJ(C.dots)->receive_shadow = false;
  t3_object_add(C.hole, C.dots);
  t3_release(C.dots);
}

static void build_spinner(const golf_entity *e) {
  C.spinner = t3_group_new();
  t3_object_add(C.hole, C.spinner);
  t3_release(C.spinner);
  t3_vec3 w = mg_world(e->x, e->y, 0);
  t3_object_set_position(C.spinner, w.x, 0, w.z);
  mg_mb m;
  mb_init(&m);
  float p[8] = { -e->hw, -e->hh, e->hw, -e->hh, e->hw, e->hh, -e->hw, e->hh };
  int fv = fixture_begin(&m);
  sleeper(&m, &m, &m, p, 4, -2.0f, GOLF_WALL_H, 2 * fminf(e->hw, e->hh), 777);
  fixture_end(FX_SPINNER, &m, fv);
  t3_mesh *mesh = fmesh(&m, C.timber, C.spinner, true, true);
  (void)mesh;
  mb_free(&m);
  /* its hub: a brass cap on the pivot */
  t3_geometry *g = t3_cylinder_geometry_new(9 * MG_S, 11 * MG_S, 6 * MG_S, 24, 1, false);
  t3_mesh *hub = mesh_of(C.spinner, g, C.brass, true, true);
  t3_release(g);
  t3_object_set_position(hub, 0, (GOLF_WALL_H + 3) * MG_S, 0);
}

/* ── a hole ───────────────────────────────────────────────────────── */


/* the plants gathered while building, as instanced meshes: one a kind, two for the shrubs (their leaf cards, which
 * cast no shadow of their own, and the solid core inside them, which does: the shrub's shadow is its mass, its far
 * side darkened by its own core) */
static void flush_plants(void) {
  ground_index();
  PR.n = 0;
  int counts[P_KINDS] = { 0 };
  for (int i = 0; i < C.nplants; i++) counts[C.plants[i].kind]++;
  for (int k = 0; k < P_KINDS; k++) {
    if (!counts[k]) continue;
    t3_geometry *gs[2] = { NULL, NULL };
    t3_material *ms[2] = { NULL, NULL };
    bool cast[2] = { k != P_LILY && k != P_GRASS, true };
    if (k == P_BOX) gs[0] = C.g_box, ms[0] = C.boxcard, gs[1] = C.g_box_core, ms[1] = C.leaf, cast[0] = false;
    else if (k == P_MOUND) gs[0] = C.g_mound, ms[0] = C.moundcard, gs[1] = C.g_mound_core, ms[1] = C.mound, cast[0] = false;
    else if (k == P_HEDGE) gs[0] = C.g_hedge, ms[0] = C.boxcard, gs[1] = C.g_hedge_core, ms[1] = C.leaf, cast[0] = false;
    else if (k == P_GRASS) gs[0] = C.g_grass, ms[0] = C.grass;
    else if (k == P_LILY) gs[0] = C.g_lily, ms[0] = C.lily;
    else gs[0] = C.g_flower[k - P_FLOWER0], ms[0] = C.flowers[k - P_FLOWER0];
    for (int layer = 0; layer < 2 && gs[layer]; layer++) {
      t3_geometry *g = gs[layer];
      t3_instanced_mesh *im = t3_instanced_mesh_new(g, ms[layer], counts[k]);
      T3_OBJ(im)->cast_shadow = cast[layer], T3_OBJ(im)->receive_shadow = true;
      int n = 0;
      for (int i = 0; i < C.nplants; i++) {
        const struct plant *p = &C.plants[i];
        if (p->kind != k) continue;
        t3_vec3 w = mg_world(p->x, p->y, p->h);
        /* flowers, grass and the hedge are made in metres; the round shrubs and pads at unit size, scaled in px */
        float s = ((k >= P_FLOWER0 && k < P_LILY) || k == P_GRASS || k == P_HEDGE) ? p->s : p->s * MG_S;
        /* the foot on the surface under it: its geometry's bottom, scaled, exactly at that height */
        float gy;
        /* MINIGOLF_GROUND_FIXED (the grounding check's second control): the old placement, each origin at a fixed height */
        static int fixed = -1;
        if (fixed < 0) fixed = getenv("MINIGOLF_GROUND_FIXED") != NULL;
        if (!fixed && ground_at(w.x, w.z, &gy)) w.y = gy - g->bounding_box.min.y * s;
        t3_mat4 mat;
        t3_mat4_compose(&mat, w, t3_quat_from_axis_angle((t3_vec3){ 0, 1, 0 }, p->rot), (t3_vec3){ s, s, s });
        t3_instanced_mesh_set_matrix_at(im, n++, &mat);
      }
      PR.im[PR.n] = im, PR.kind[PR.n++] = k;
      t3_object_add(C.hole, im);
      t3_release(im);
    }
  }
  C.nplants = 0;
}

const char *mg_course_prop_name(int kind) {
  static const char *N[P_KINDS] = { "box ball", "groundcover", "red flowers", "yellow flowers", "violet flowers", "white flowers", "lily pad", "grass tuft", "hedge" };
  static const char *F[FX_TYPES] = { "timber sleeper", "stone bed", "stone planter", "brass peg", "spinning gate", "plinth", "kerb", "sleeper end or arris" };
  return kind < 0 ? "tee mat" : kind >= 100 && kind - 100 < FX_TYPES ? F[kind - 100] : kind < P_KINDS ? N[kind] : "?";
}
const mg_grounding *mg_course_grounding(void) { return &GRD; }

/* the shadow check's probe: the nth fixture of a type, its foot's extreme points toward and away from the sun */
bool mg_course_probe(int type, int nth, float sx, float sz, mg_probe *out) {
  float sl = sqrtf(sx * sx + sz * sz);
  if (sl < 1e-6f) return false;
  sx /= sl, sz /= sl;
  for (int f = 0, k = 0; f < FXS.n; f++) {
    const fixture *fx = &FXS.f[f];
    if (fx->type != type || !fx->mesh || k++ != nth) continue;
    const float *v = t3_attribute_f32(fx->mesh->geometry->attributes[T3_ATTR_POSITION]);
    float miny = 1e9f, maxy = -1e9f, cx = 0, cz = 0;
    for (int i = fx->v0; i < fx->v1; i++) miny = fminf(miny, v[i * 3 + 1]), maxy = fmaxf(maxy, v[i * 3 + 1]), cx += v[i * 3], cz += v[i * 3 + 2];
    cx /= (float)(fx->v1 - fx->v0), cz /= (float)(fx->v1 - fx->v0);
    float best_s = -1e9f, best_l = -1e9f, best_f = -1e9f, reach_f = 0;
    for (int i = fx->v0; i < fx->v1; i++)
      if (v[i * 3 + 1] <= miny + 0.5f * MG_S) reach_f = fmaxf(reach_f, -(v[i * 3] - cx) * sz + (v[i * 3 + 2] - cz) * sx);
    for (int i = fx->v0; i < fx->v1; i++) {
      if (v[i * 3 + 1] > miny + 0.5f * MG_S) continue;
      float dx = v[i * 3] - cx, dz = v[i * 3 + 2] - cz, ds = -(dx * sx + dz * sz), dl = dx * sx + dz * sz;
      /* a round planter's foot points furthest toward and away from the sun lie at its sides, behind its own curve
       * from the probe's camera: take them from the half of the foot that faces the camera */
      if (type == FX_PLANTER && -dx * sz + dz * sx < 0.5f * reach_f) ds = dl = -1e9f;
      if (ds > best_s) best_s = ds, out->shade_x = v[i * 3] / MG_S, out->shade_y = v[i * 3 + 2] / MG_S;
      if (dl > best_l) best_l = dl, out->lit_x = v[i * 3] / MG_S, out->lit_y = v[i * 3 + 2] / MG_S;
      float df = -dx * sz + dz * sx; /* across the sun: where the probe's camera stands */
      if (df > best_f) best_f = df, out->front_x = v[i * 3] / MG_S, out->front_y = v[i * 3 + 2] / MG_S;
    }
    out->cx = cx / MG_S, out->cy = cz / MG_S;
    /* the ground the foot stands on, just outside its front point: at a planter's middle the highest surface is its
     * own soil, which put the probe's foot points up on its rim */
    float gy = 0, ox = out->front_x - out->cx, oz = out->front_y - out->cy, ol = sqrtf(ox * ox + oz * oz);
    if (ol < 1e-3f || !ground_at((out->front_x + ox / ol * 4) * MG_S, (out->front_y + oz / ol * 4) * MG_S, &gy)) ground_at(cx, cz, &gy);
    out->ground_h = gy / MG_S, out->top_h = maxy / MG_S;
    return true;
  }
  return false;
}

static void measure_one(float tx, float ty, float tz, float bottom, int kind) {
  float gy;
  GRD.props++;
  if (!ground_at(tx, tz, &gy)) {
    GRD.missing++;
    return;
  }
  float gap = fabsf(bottom - gy) * 1000.0f;
  if (gap > GRD.max_gap_mm) GRD.max_gap_mm = gap, GRD.worst_kind = kind, GRD.worst_x = tx / MG_S, GRD.worst_y = tz / MG_S;
  (void)ty;
}
/* measure every prop from what will draw: each instance's matrix and its geometry's bounding box */
static void measure_grounding(void) {
  memset(&GRD, 0, sizeof GRD);
  for (int m = 0; m < PR.n; m++) {
    t3_instanced_mesh *im = PR.im[m];
    const t3_geometry *g = ((t3_mesh *)im)->geometry;
    for (int i = 0; i < im->count; i++) {
      t3_mat4 mat;
      t3_instanced_mesh_get_matrix_at(im, i, &mat);
      const float *e = mat.e;
      float sy = sqrtf(e[4] * e[4] + e[5] * e[5] + e[6] * e[6]);
      measure_one(e[12], e[13], e[14], e[13] + g->bounding_box.min.y * sy, PR.kind[m]);
    }
  }
  /* the fixtures: the lowest of each one's drawn vertices against the surface under its foot, sampled at its bottom
   * vertices moved 2 px in toward its middle (inside its footprint) */
  for (int f = 0; f < FXS.n; f++) {
    const fixture *fx = &FXS.f[f];
    /* a piece of a sleeper drawn in another mesh (its ends, its chamfers) stands and moves with the sleeper, which is
     * measured; the chamfers have no foot of their own */
    if (!fx->mesh || fx->type == FX_PART) continue;
    const float *v = t3_attribute_f32(fx->mesh->geometry->attributes[T3_ATTR_POSITION]);
    float ox = 0, oz = 0;
    if (fx->type == FX_SPINNER && C.spinner) ox = C.spinner->position.x, oz = C.spinner->position.z;
    float miny = 1e9f, cx = 0, cz = 0;
    for (int i = fx->v0; i < fx->v1; i++) miny = fminf(miny, v[i * 3 + 1]), cx += v[i * 3], cz += v[i * 3 + 2];
    cx /= (float)(fx->v1 - fx->v0), cz /= (float)(fx->v1 - fx->v0);
    float worst = -1e9f;
    bool any = false;
    for (int i = fx->v0; i < fx->v1; i++) {
      if (v[i * 3 + 1] > miny + 0.5f * MG_S) continue;
      float dx = cx - v[i * 3], dz = cz - v[i * 3 + 2], l = sqrtf(dx * dx + dz * dz), k = l > 1e-6f ? fminf(2.0f * MG_S, l) / l : 0;
      float gy;
      if (!ground_at(ox + v[i * 3] + dx * k, oz + v[i * 3 + 2] + dz * k, &gy)) continue;
      any = true;
      worst = fmaxf(worst, miny - gy); /* above 0: the foot is over the surface there */
    }
    GRD.props++, GRD.fixtures++;
    if (!any) { GRD.missing++; continue; }
    float gap = fmaxf(0, worst) * 1000.0f; /* reaching under the surface is how a fixture stands; only a gap counts */
    if (gap > GRD.max_gap_mm) GRD.max_gap_mm = gap, GRD.worst_kind = 100 + fx->type, GRD.worst_x = (ox + cx) / MG_S, GRD.worst_y = (oz + cz) / MG_S;
  }
  if (PR.tee) {
    const t3_object *o = T3_OBJ(PR.tee);
    const t3_geometry *g = PR.tee->geometry;
    measure_one(o->position.x, o->position.y, o->position.z, o->position.y + g->bounding_box.min.y, -1);
  }
}

void mg_course_build(int hole) {
  if (C.hole) t3_object_remove(C.root, C.hole);
  C.hole = t3_group_new();
  t3_object_add(C.root, C.hole);
  t3_release(C.hole);
  C.hole_n = hole;
  ground_reset();
  PR.n = 0, PR.tee = NULL, FXS.n = 0;
  SINK = getenv("MINIGOLF_OLD_FIXTURES") ? 0.0f : 4.0f;
  C.f = golf_hole_frame(hole);
  C.spinner = NULL;
  int n;
  const golf_entity *es = hole_ents(hole, &n);
  C.cup_x = C.cup_y = -1;
  float tee_x = 400, tee_y = 540;
  for (int i = 0; i < n; i++) {
    if (es[i].role == GE_CUP) C.cup_x = es[i].x, C.cup_y = es[i].y;
    if (es[i].role == GE_TEE) tee_x = es[i].x, tee_y = es[i].y;
  }
  C.tee_x = tee_x, C.tee_y = tee_y;
  fields_build();
  const golf_frame *f = &C.f;
  mg_mb turf, cop, water, bed, sand, push, stonew;
  mb_init(&turf), mb_init(&cop), mb_init(&water), mb_init(&bed), mb_init(&sand), mb_init(&push), mb_init(&stonew);
  /* the carpet: clear of the ponds' copings, the bunkers and the cup */
  cond carpet[4] = { { 0, COP_OUT, true }, { 1, 0, true }, { 2, 0, true }, { 3, 0, true } };
  region(&turf, carpet, 4, 0, 160);
  /* the corners the rails shut off: mulch, planted */
  mg_mb mulch;
  mb_init(&mulch);
  cond shut[1] = { { 3, 0, false } };
  region(&mulch, shut, 1, -1.5f, 80);
  plant_shut();
  /* the ponds: a stone coping, the water, the pebble bed, the walls between */
  cond coping[2] = { { 0, COP_OUT, false }, { 0, -COP_IN, true } };
  region(&cop, coping, 2, COP_H, 90);
  cond wet[1] = { { 0, -COP_IN, false } };
  region(&water, wet, 1, WATER_Y, 150);
  region(&bed, wet, 1, BED_Y, 70);
  iso_wall(&stonew, 0, COP_OUT, NULL, 0, COP_H, false, 110);
  iso_wall(&stonew, 0, -COP_IN, NULL, BED_Y, COP_H, true, 110);
  /* the bunkers, a little under the carpet's pile */
  cond sandy[3] = { { 1, 0, false }, { 0, COP_OUT, true }, { 2, 0, true } };
  region(&sand, sandy, 3, SAND_Y, 110);
  cond dry = { 0, COP_OUT, true };
  iso_wall(&turf, 1, 0, &dry, SAND_Y, 0, true, 160);
  /* the plinth: stone faces down to the lawn, a coping round its top */
  {
    float x0 = f->x0, y0 = f->y0, x1 = f->x0 + f->w, y1 = f->y0 + f->h;
    float o[8] = { x0, y0, x1, y0, x1, y1, x0, y1 };
    float in[8] = { x0 + 12, y0 + 12, x1 - 12, y0 + 12, x1 - 12, y1 - 12, x0 + 12, y1 - 12 };
    int fv = fixture_begin(&stonew);
    prism(&stonew, NULL, o, 4, -GOLF_FLOOR_T - SINK, 2.0f, 1.5f, 110);
    fixture_end(FX_PLINTH, &stonew, fv);
    float o2[8];
    inset(o, 4, 1.5f, o2);
    ring(&cop, o2, in, 4, 2.0f, 90);
    walls_in(&cop, in, 4, 0, 2.0f, 90);
  }
  /* the walls, the push zones and the spinner */
  wall_mbs w;
  memset(&w, 0, sizeof w);
  mb_init(&w.timber), mb_init(&w.endg), mb_init(&w.wear), mb_init(&w.stone), mb_init(&w.coping), mb_init(&w.soil), mb_init(&w.brass);
  for (int i = 0; i < n; i++) {
    const golf_entity *e = &es[i];
    if (e->role == GE_WALL) build_wall(&w, e, i);
    else if (e->role == GE_PUSH) push_zone(&push, e);
    else if (e->role == GE_SPINNER) build_spinner(e);
  }
  /* lily pads on the wider ponds: on the water, never under the coping */
  for (int i = 0, placed = 0; i < 400 && placed < 4; i++) {
    float x = f->x0 + hrnd(i, hole, 41) * f->w, y = f->y0 + hrnd(i, hole, 43) * f->h;
    float d = sd_role(hole, GE_WATER, x, y);
    if (d < -(COP_IN + 34)) {
      plant(P_LILY, x, y, WATER_Y + 0.4f, 14 + 8 * hrnd(i, hole, 45), hrnd(i, hole, 47) * 2 * PI);
      placed++;
    }
  }
  gmesh(&turf, C.turf, C.hole, false, true);
  gmesh(&cop, C.coping, C.hole, true, true);
  fmesh(&stonew, C.stone, C.hole, true, true);
  gmesh(&water, C.water, C.hole, false, false);
  gmesh(&bed, C.bed, C.hole, false, true);
  gmesh(&sand, C.sand, C.hole, false, true);
  gmesh(&mulch, C.soil, C.hole, false, true);
  mb_free(&mulch);
  gmesh(&push, C.push, C.hole, false, true);
  fmesh(&w.timber, C.timber, C.hole, true, true);
  fmesh(&w.endg, C.endgrain, C.hole, true, true);
  fmesh(&w.wear, C.wear, C.hole, true, true);
  fmesh(&w.stone, C.stone, C.hole, true, true);
  gmesh(&w.coping, C.coping, C.hole, true, true);
  gmesh(&w.soil, C.soil, C.hole, false, true);
  fmesh(&w.brass, C.brass, C.hole, true, true);
  mb_free(&turf), mb_free(&cop), mb_free(&water), mb_free(&bed), mb_free(&sand), mb_free(&push), mb_free(&stonew);
  mb_free(&w.timber), mb_free(&w.endg), mb_free(&w.wear), mb_free(&w.stone), mb_free(&w.coping), mb_free(&w.soil), mb_free(&w.brass);
  build_garden();
  flush_plants();
  if (C.cup_x >= 0) build_cup_and_flag();
  build_ball_and_putter(tee_x, tee_y);
  /* the grounding check's controls (tests/minigolf-grounding.mjs), which it must catch: MINIGOLF_GROUND_CONTROL=1 raises
   * one flower clump 5 cm, =2 one fixture */
  const char *gc = getenv("MINIGOLF_GROUND_CONTROL");
  if (gc && atoi(gc) == 1)
    for (int m = 0; m < PR.n; m++)
      if (PR.kind[m] >= P_FLOWER0 && PR.kind[m] < P_LILY && PR.im[m]->count) {
        t3_mat4 mat;
        t3_instanced_mesh_get_matrix_at(PR.im[m], 0, &mat);
        mat.e[13] += 0.05f;
        t3_instanced_mesh_set_matrix_at(PR.im[m], 0, &mat);
        break;
      }
  /* =2: one fixture lifted 5 cm in the mesh that draws it: the one MINIGOLF_PROBE names, else the first sleeper or bed */
  int pt = -1, pn = 0, seen = 0;
  const char *pe = getenv("MINIGOLF_PROBE"); /* the fixture the shadow check looks at, when it names one */
  if (pe && sscanf(pe, "%d,%d", &pt, &pn) != 2) pt = -1;
  if (gc && atoi(gc) == 2)
    for (int f = 0; f < FXS.n; f++)
      if (FXS.f[f].mesh && (pt >= 0 ? FXS.f[f].type == pt && seen++ == pn : (FXS.f[f].type == FX_SLEEPER || FXS.f[f].type == FX_BED))) {
        t3_attribute *pa = FXS.f[f].mesh->geometry->attributes[T3_ATTR_POSITION];
        float *v = t3_attribute_f32(pa);
        for (int i = FXS.f[f].v0; i < FXS.f[f].v1; i++) v[i * 3 + 1] += 0.05f;
        pa->version++;
        /* and its pieces in the other meshes (a sleeper's ends and arrises): the whole sleeper rises */
        for (int g = 0; g < FXS.n; g++)
          if (FXS.f[g].parent == f && FXS.f[g].mesh) {
            t3_attribute *qa = FXS.f[g].mesh->geometry->attributes[T3_ATTR_POSITION];
            float *qv = t3_attribute_f32(qa);
            for (int i = FXS.f[g].v0; i < FXS.f[g].v1; i++) qv[i * 3 + 1] += 0.05f;
            qa->version++;
          }
        break;
      }
  measure_grounding();
}

/* ── each frame ───────────────────────────────────────────────────── */

void mg_course_pose_set(const mg_course_pose *p) {
  const float S = MG_S;
  float bx = p->ball_x, by = p->ball_y, bh = p->ball_h;
  t3_quat q = { p->ball_q[0], p->ball_q[1], p->ball_q[2], p->ball_q[3] };
  if (p->sink > 0 && C.cup_x >= 0) {
    /* into the cup: it drops beside the pin, against the wall on the side it came in from */
    float k = p->sink, e = k * k;
    float off = GOLF_CUP_R - GOLF_BALL_R - 1.0f;
    float tx = C.cup_x - p->sink_dx * off, ty = C.cup_y - p->sink_dy * off;
    float sx = C.cup_x - p->sink_dx * (GOLF_CUP_R - 2), sy = C.cup_y - p->sink_dy * (GOLF_CUP_R - 2);
    bx = sx + (tx - sx) * fminf(1, k * 3), by = sy + (ty - sy) * fminf(1, k * 3);
    bh = GOLF_BALL_R + (-MG_CUP_DEPTH + GOLF_BALL_R - GOLF_BALL_R) * e;
  }
  t3_vec3 w = mg_world(bx, by, bh);
  t3_object_set_position(C.ball, w.x, w.y, w.z);
  t3_object_set_quaternion(C.ball, q);
  if (C.spinner) t3_object_set_rotation(C.spinner, 0, p->spinner_angle, 0);
  /* the putter: drawn back by the pull, swung through on the putt */
  bool show = p->aim_on || (p->swing > 0 && p->swing < 1.7f);
  T3_OBJ(C.putter)->visible = show;
  T3_OBJ(C.dots)->visible = p->aim_on;
  if (show) {
    float dx = cosf(p->aim_angle), dy = sinf(p->aim_angle);
    float back = 4 + p->aim_pull * 0.4f;
    if (p->swing > 0) back = p->swing <= 1 ? (4 + p->aim_pull * 0.4f) * (1 - p->swing) : -(p->swing - 1) * 60;
    /* the head never goes into a rail: drawn back only as far as its whole sole stays clear of the walls; a ball
     * against a rail behind it has the putter lifted over the rail's top instead */
    float lift = 0;
    if (back > 0) {
      float want = back, got = -1;
      for (float b = want; b >= 0; b -= 2.0f) {
        bool clear = true;
        for (int i = 0; i < 2 && clear; i++)
          for (int j = -2; j <= 2 && clear; j++) {
            float d = GOLF_BALL_R + b + (float)i * 17, l = (float)j * 14.5f;
            float qx = p->ball_x - dx * d - dy * l, qy = p->ball_y - dy * d + dx * l;
            if (mg_course_role_sd(GE_WALL, qx, qy) < 1.5f) clear = false;
          }
        if (clear) { got = b; break; }
      }
      if (got >= 0) back = got;
      else lift = GOLF_WALL_H + 2;
    }
    float px = p->ball_x - dx * (GOLF_BALL_R + back), py = p->ball_y - dy * (GOLF_BALL_R + back);
    t3_vec3 pw = mg_world(px, py, lift);
    t3_object_set_position(C.putter, pw.x, pw.y + 0.5f * S, pw.z);
    t3_object_set_rotation(C.putter, 0, atan2f(dx, dy), 0);
  }
  if (p->aim_on) {
    float dx = cosf(p->aim_angle), dy = sinf(p->aim_angle);
    for (int i = 0; i < 9; i++) {
      float d = (float)(i + 1) * 26 + GOLF_BALL_R, r = (4.4f - 0.28f * (float)i) * S;
      t3_vec3 dw = mg_world(p->ball_x + dx * d, p->ball_y + dy * d, 0.8f);
      t3_mat4 m;
      t3_mat4_compose(&m, dw, t3_quat_identity(), (t3_vec3){ r, r, r });
      t3_instanced_mesh_set_matrix_at(C.dots, i, &m);
    }
    C.dots->instance_matrix->version++;
  }
  /* the flag in the breeze: a travelling wave, more at the free end */
  if (C.flag_pos) {
    float *v = t3_attribute_f32(C.flag_pos);
    float t = p->time;
    for (int j = 0, k = 0; j <= FLAG_NY; j++)
      for (int i = 0; i <= FLAG_NX; i++, k++) {
        float u = (float)i / FLAG_NX;
        float wave = sinf(u * 5.5f - t * 4.2f + (float)j * 0.15f) * (6 + 4 * sinf(t * 0.7f)) * u;
        v[k * 3] = (u * FLAG_W - fabsf(wave) * 0.15f) * S;
        v[k * 3 + 2] = wave * S;
      }
    C.flag_pos->version++;
  }
  /* the ripples drift with the breeze */
  if (C.tx->ripple) {
    C.tx->ripple->offset = (t3_vec2){ p->time * 0.013f, p->time * 0.007f };
  }
}
