/* plants.c: the garden's plants as geometry (plants.h).
 *
 * Flowers are built of three parts: stems (tapered tubes on a gentle curve), blades (a strip that arches from one
 * elevation to another, its cross-section folded or cupped: leaves, petals, florets) and domes (a daisy's disc, a
 * marigold's eye, a viola's). They are bedding plants seen from above: a crowd of heads 12 to 20 cart px across
 * (2 to 4 cm against the 4.3 cm ball) held open to the sky at the top of the clump, on stems 8 to 30 px, a rosette or
 * a pair of strap leaves at the foot, so a planted bed reads as its blooms' colours, not as leaves and soil.
 *
 * Clipped box is a shell of leaf cards over an ellipsoid (each card a sprig of small oval leaves from the sprig
 * texture, alpha cut out, tipped a little out of the surface so the outline is leafy but the mass reads clipped),
 * with a solid core inside so no gap shows through. The cards' normals lean to the shape's own, so the shrub
 * shades as one soft mass and the core's shadow darkens its far side. */
#include "plants.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "course.h"

#define PI 3.14159265358979f

static uint32_t hashu(uint32_t h) {
  h ^= h >> 16, h *= 0x7feb352du, h ^= h >> 15, h *= 0x846ca68bu, h ^= h >> 16;
  return h;
}
static float rn(int a, int b, int s) { return (float)(hashu((uint32_t)a * 73856093u ^ (uint32_t)b * 19349663u ^ (uint32_t)s * 83492791u) & 0xffffff) / 16777215.0f; }

/* ── a vertex buffer: positions, normals, colours, uvs ── */
typedef struct { float *p, *n, *c, *uv; uint32_t *i; int nv, ni, cv, ci; } vb;

static int vb_v(vb *b, const float p[3], const float n[3], const float c[3], float u, float v) {
  if (b->nv == b->cv) {
    b->cv = b->cv ? b->cv * 2 : 4096;
    b->p = realloc(b->p, sizeof(float) * 3 * (size_t)b->cv), b->n = realloc(b->n, sizeof(float) * 3 * (size_t)b->cv);
    b->c = realloc(b->c, sizeof(float) * 3 * (size_t)b->cv), b->uv = realloc(b->uv, sizeof(float) * 2 * (size_t)b->cv);
    if (!b->p || !b->n || !b->c || !b->uv) abort();
  }
  int k = b->nv++;
  float l = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
  if (l < 1e-9f) l = 1;
  for (int j = 0; j < 3; j++) b->p[k * 3 + j] = p[j], b->n[k * 3 + j] = n[j] / l, b->c[k * 3 + j] = c[j];
  b->uv[k * 2] = u, b->uv[k * 2 + 1] = v;
  return k;
}
/* a triangle whose front faces along f */
static void vb_t(vb *b, int a, int c1, int c2, const float f[3]) {
  if (b->ni + 3 > b->ci) {
    b->ci = b->ci ? b->ci * 2 : 8192;
    b->i = realloc(b->i, sizeof(uint32_t) * (size_t)b->ci);
    if (!b->i) abort();
  }
  const float *p = b->p;
  float ux = p[c1 * 3] - p[a * 3], uy = p[c1 * 3 + 1] - p[a * 3 + 1], uz = p[c1 * 3 + 2] - p[a * 3 + 2];
  float vx = p[c2 * 3] - p[a * 3], vy = p[c2 * 3 + 1] - p[a * 3 + 1], vz = p[c2 * 3 + 2] - p[a * 3 + 2];
  float cx = uy * vz - uz * vy, cy = uz * vx - ux * vz, cz = ux * vy - uy * vx;
  bool flip = cx * f[0] + cy * f[1] + cz * f[2] < 0;
  b->i[b->ni++] = (uint32_t)a, b->i[b->ni++] = (uint32_t)(flip ? c2 : c1), b->i[b->ni++] = (uint32_t)(flip ? c1 : c2);
}
/* the geometry, positions scaled by `scale` (cart px to metres for the flowers), with colours and/or uvs */
static t3_geometry *vb_geometry(vb *b, float scale, bool colours, bool uvs) {
  for (int k = 0; k < b->nv * 3; k++) b->p[k] *= scale;
  t3_geometry *g = t3_geometry_new();
  t3_geometry_set_attribute(g, T3_ATTR_POSITION, t3_attribute_new(T3_FLOAT32, b->p, b->nv, 3));
  t3_geometry_set_attribute(g, T3_ATTR_NORMAL, t3_attribute_new(T3_FLOAT32, b->n, b->nv, 3));
  if (colours) t3_geometry_set_attribute(g, T3_ATTR_COLOR, t3_attribute_new(T3_FLOAT32, b->c, b->nv, 3));
  if (uvs) t3_geometry_set_attribute(g, T3_ATTR_UV, t3_attribute_new(T3_FLOAT32, b->uv, b->nv, 2));
  t3_geometry_set_index(g, t3_attribute_new(T3_UINT32, b->i, b->ni, 1));
  t3_geometry_compute_bounding_sphere(g);
  t3_geometry_compute_bounding_box(g);
  free(b->p), free(b->n), free(b->c), free(b->uv), free(b->i);
  memset(b, 0, sizeof *b);
  return g;
}

static void norm3(float v[3]) {
  float l = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
  if (l > 1e-9f) v[0] /= l, v[1] /= l, v[2] /= l;
}
static void cross3(const float a[3], const float b[3], float o[3]) {
  o[0] = a[1] * b[2] - a[2] * b[1], o[1] = a[2] * b[0] - a[0] * b[2], o[2] = a[0] * b[1] - a[1] * b[0];
}
static void mix3(const float a[3], const float b[3], float t, float o[3]) {
  for (int j = 0; j < 3; j++) o[j] = a[j] + (b[j] - a[j]) * t;
}

/* ── flower parts (cart px) ── */

/* a stem from (bx, 0, bz) to t, curving (a quadratic through a point pulled toward the upright), radius r0 to r1 */
static void stem(vb *b, float bx, float bz, const float t[3], float r0, float r1) {
  enum { SEG = 2, SIDES = 4 }; /* seen from above: a stem is a sliver between the heads */
  const float c0[3] = { 0.12f, 0.24f, 0.07f }, c1[3] = { 0.24f, 0.42f, 0.14f };
  float P0[3] = { bx, 0, bz }, P1[3] = { bx + (t[0] - bx) * 0.15f, t[1] * 0.55f, bz + (t[2] - bz) * 0.15f };
  int base = b->nv;
  for (int k = 0; k <= SEG; k++) {
    float s = (float)k / SEG, a0 = (1 - s) * (1 - s), a1 = 2 * s * (1 - s), a2 = s * s;
    float P[3], T[3];
    for (int j = 0; j < 3; j++) P[j] = a0 * P0[j] + a1 * P1[j] + a2 * t[j], T[j] = 2 * (1 - s) * (P1[j] - P0[j]) + 2 * s * (t[j] - P1[j]);
    norm3(T);
    float X[3], ref[3] = { 0, 0, 1 }, Y[3];
    cross3(T, ref, X), norm3(X), cross3(T, X, Y), norm3(Y);
    float r = r0 + (r1 - r0) * s, col[3];
    mix3(c0, c1, s, col);
    for (int q = 0; q < SIDES; q++) {
      float a = (float)q / SIDES * 2 * PI, n[3], p[3];
      for (int j = 0; j < 3; j++) n[j] = X[j] * cosf(a) + Y[j] * sinf(a), p[j] = P[j] + n[j] * r;
      vb_v(b, p, n, col, 0, 0);
    }
  }
  for (int k = 0; k < SEG; k++)
    for (int q = 0; q < SIDES; q++) {
      int a = base + k * SIDES + q, c = base + k * SIDES + (q + 1) % SIDES, d = a + SIDES, e = c + SIDES;
      float f[3];
      for (int j = 0; j < 3; j++) f[j] = b->n[a * 3 + j] + b->n[e * 3 + j];
      vb_t(b, a, c, e, f), vb_t(b, a, e, d, f);
    }
}

enum { SHAPE_LEAF, SHAPE_STRAP, SHAPE_PETAL };
/* a blade from o along horizontal direction (dx, dz): length L, half width W, arching from elevation e0 to e1
 * (radians), its cross-section folded by `fold` (above 0 a ridge down the middle, below 0 cupped), colours c0 at the
 * base to c1 at the tip */
static void blade(vb *b, const float o[3], float dx, float dz, float L, float W, float e0, float e1, float fold, int segs, int shape,
                  const float c0[3], const float c1[3]) {
  float P[3] = { o[0], o[1], o[2] }, side[3] = { -dz, 0, dx };
  int base = b->nv;
  for (int k = 0; k <= segs; k++) {
    float s = (float)k / segs, e = e0 + (e1 - e0) * s;
    if (k > 0) {
      float em = e0 + (e1 - e0) * (s - 0.5f / segs), st = L / segs;
      P[0] += cosf(em) * dx * st, P[1] += sinf(em) * st, P[2] += cosf(em) * dz * st;
    }
    float w;
    if (shape == SHAPE_LEAF) w = W * powf(fmaxf(0, sinf(PI * (0.06f + 0.94f * s))), 0.8f);
    else if (shape == SHAPE_STRAP) w = W * (1 - 0.9f * s * s * s);
    else w = W * (0.30f + 0.70f * sinf(PI * (0.12f + 0.78f * s)));
    float N[3] = { -sinf(e) * dx, cosf(e), -sinf(e) * dz }, col[3];
    mix3(c0, c1, s, col);
    float pl[3], pm[3], pr[3], nl[3], nm[3] = { N[0], N[1], N[2] }, nr[3];
    for (int j = 0; j < 3; j++) {
      pl[j] = P[j] - side[j] * w, pr[j] = P[j] + side[j] * w, pm[j] = P[j] + N[j] * fold * w;
      nl[j] = N[j] - side[j] * fold * 1.2f, nr[j] = N[j] + side[j] * fold * 1.2f;
    }
    /* the edges a little darker than the middle: the blade's own depth */
    float ce[3] = { col[0] * 0.88f, col[1] * 0.88f, col[2] * 0.88f };
    vb_v(b, pl, nl, ce, 0, 0), vb_v(b, pm, nm, col, 0, 0), vb_v(b, pr, nr, ce, 0, 0);
  }
  for (int k = 0; k < segs; k++) {
    int a = base + k * 3, n = a + 3;
    float s = ((float)k + 0.5f) / segs, e = e0 + (e1 - e0) * s;
    float f[3] = { -sinf(e) * dx, cosf(e), -sinf(e) * dz };
    vb_t(b, a, a + 1, n + 1, f), vb_t(b, a, n + 1, n, f);
    vb_t(b, a + 1, a + 2, n + 2, f), vb_t(b, a + 1, n + 2, n + 1, f);
  }
}

/* a dome of radius r and height h on centre c (a disc's eye), colour c0 at its rim to c1 at its top */
static void dome(vb *b, const float c[3], float r, float h, const float c0[3], const float c1[3]) {
  enum { RINGS = 2, SEGS = 7 };
  int base = b->nv;
  for (int k = 0; k <= RINGS; k++) {
    float a = (float)k / RINGS * PI * 0.5f, rr = cosf(a) * r, yy = sinf(a) * h, col[3];
    mix3(c0, c1, (float)k / RINGS, col);
    int segs = k == RINGS ? 1 : SEGS;
    for (int q = 0; q < segs; q++) {
      float t = (float)q / SEGS * 2 * PI;
      float p[3] = { c[0] + cosf(t) * rr, c[1] + yy, c[2] + sinf(t) * rr }, n[3] = { cosf(t) * cosf(a) * h, sinf(a) * r, sinf(t) * cosf(a) * h };
      vb_v(b, p, n, col, 0, 0);
    }
  }
  float up[3] = { 0, 1, 0 };
  for (int k = 0; k < RINGS; k++)
    for (int q = 0; q < SEGS; q++) {
      int a = base + k * SEGS + q, c2 = base + k * SEGS + (q + 1) % SEGS;
      if (k == RINGS - 1) {
        int top = base + RINGS * SEGS;
        vb_t(b, a, c2, top, up);
      } else {
        vb_t(b, a, c2, c2 + SEGS, up), vb_t(b, a, c2 + SEGS, a + SEGS, up);
      }
    }
}

/* ── the four kinds ── */

static const float LEAF0[3] = { 0.10f, 0.24f, 0.07f }, LEAF1[3] = { 0.20f, 0.40f, 0.12f };

/* a rosette of leaves round (x, z): n of them, length L, half width W */
static void rosette(vb *b, float x, float z, int n, float L, float W, float e0, float e1, int shape, const float *c0, const float *c1, int seed) {
  for (int l = 0; l < n; l++) {
    float a = (float)l / n * 2 * PI + rn(l, seed, 31) * 0.7f, len = L * (0.75f + 0.45f * rn(l, seed, 32));
    float o[3] = { x + cosf(a) * 0.5f, 0.15f, z + sinf(a) * 0.5f };
    blade(b, o, cosf(a), sinf(a), len, W * (0.85f + 0.3f * rn(l, seed, 33)), e0 + 0.2f * rn(l, seed, 34), e1, 0.35f, 2, shape, c0, c1);
  }
}

/* a flat open face of n petals round c, each arching from elevation e0 to e1 (a few degrees above level: turned to
 * the sky, what a bedding plant shows from above), length L, half width W, colours c0 at the base to c1 at the tip */
static void open_face(vb *b, const float c[3], int n, float L, float W, float e0, float e1, float rot, int shape, const float *c0,
                      const float *c1, int seed) {
  for (int k = 0; k < n; k++) {
    float pa = rot + (float)k / n * 2 * PI + (rn(k, seed, 71) - 0.5f) * 0.25f, dx = cosf(pa), dz = sinf(pa);
    float o[3] = { c[0] + dx * 0.4f, c[1], c[2] + dz * 0.4f };
    blade(b, o, dx, dz, L * (0.9f + 0.2f * rn(k, seed, 72)), W, e0, e1, -0.25f, 2, shape, c0, c1);
  }
}

t3_geometry *mg_flower_clump(int kind, int seed) {
  vb b;
  memset(&b, 0, sizeof b);
  const float D = PI / 180.0f;
  if (kind == MG_TULIP) {
    /* tulips: open goblets of six broad cupped petals on stout stems, scarlet with a darker base, the cup's inside
     * turned to the sky; two broad blue-green strap leaves each */
    const float g0[3] = { 0.14f, 0.30f, 0.14f }, g1[3] = { 0.28f, 0.48f, 0.24f };
    const float p0[3] = { 0.42f, 0.01f, 0.02f }, p1[3] = { 0.78f, 0.035f, 0.03f }; /* deep enough that the tone curve keeps them red */
    int n = 5 + seed % 3;
    for (int f = 0; f < n; f++) {
      float a = (float)f / n * 2 * PI + rn(f, seed, 1), d = f == 0 ? 0.5f : 5.0f + 3.0f * rn(f, seed, 2);
      float bx = cosf(a) * d, bz = sinf(a) * d, h = 20 + 10 * rn(f, seed, 3);
      float t[3] = { bx + cosf(a) * 2.0f, h, bz + sinf(a) * 2.0f };
      stem(&b, bx, bz, t, 0.7f, 0.55f);
      float rot = rn(f, seed, 4) * 2 * PI;
      for (int k = 0; k < 6; k++) {
        bool outer = k % 2 == 0;
        float pa = rot + (float)k * 60 * D, dx = cosf(pa), dz = sinf(pa);
        float o[3] = { t[0] + dx * (outer ? 0.8f : 0.5f), t[1] - 0.5f, t[2] + dz * (outer ? 0.8f : 0.5f) };
        blade(&b, o, dx, dz, outer ? 8.5f : 7.8f, outer ? 3.1f : 2.8f, 38 * D, 72 * D, -0.45f, 2, SHAPE_PETAL, p0, p1);
      }
      for (int l = 0; l < 2; l++) {
        float la = rn(f, seed, 5 + l) * 2 * PI, o[3] = { bx + cosf(la) * 0.6f, 0.1f, bz + sinf(la) * 0.6f };
        blade(&b, o, cosf(la), sinf(la), 13 + 4 * rn(f, seed, 7 + l), 2.0f, 62 * D, 14 * D, 0.45f, 3, SHAPE_STRAP, g0, g1);
      }
    }
  } else if (kind == MG_MARIGOLD) {
    /* marigolds: a low bushy plant crowded with ruffled golden-orange pompom heads (three rings of petals round a deep
     * orange eye; a paler yellow goes olive under the tone curve in the shade), held up at the top of the foliage */
    const float y0[3] = { 1.0f, 0.20f, 0.0f }, y1[3] = { 1.0f, 0.34f, 0.0f }, o0[3] = { 0.55f, 0.05f, 0.0f }, o1[3] = { 0.80f, 0.11f, 0.0f };
    rosette(&b, 0, 0, 4, 9.0f, 1.9f, 46 * D, 12 * D, SHAPE_LEAF, LEAF0, LEAF1, seed);
    int n = 6 + seed % 3;
    for (int f = 0; f < n; f++) {
      float a = (float)f / n * 2 * PI + rn(f, seed, 11), d = f == 0 ? 0.0f : 3.5f + 4.0f * rn(f, seed, 12);
      float bx = cosf(a) * d, bz = sinf(a) * d, h = 11 + 5 * rn(f, seed, 13);
      float t[3] = { bx + cosf(a) * 2.0f, h, bz + sinf(a) * 2.0f };
      stem(&b, bx, bz, t, 0.5f, 0.4f);
      static const int cnt[3] = { 7, 9, 11 };
      static const float el[3] = { 62, 36, 10 }, len[3] = { 3.0f, 4.0f, 4.8f }, wid[3] = { 1.5f, 1.75f, 1.9f };
      for (int r = 0; r < 3; r++)
        for (int k = 0; k < cnt[r]; k++) {
          float pa = (float)k / cnt[r] * 2 * PI + rn(k, seed + f, 14 + r) * 0.5f + (float)r * 0.3f, dx = cosf(pa), dz = sinf(pa);
          float o[3] = { t[0] + dx * 0.45f * (float)r, t[1] + 1.5f - 0.6f * (float)r, t[2] + dz * 0.45f * (float)r };
          blade(&b, o, dx, dz, len[r], wid[r], el[r] * D, (el[r] - 18) * D, -0.35f, 1, SHAPE_PETAL, r == 0 ? o0 : y0, r == 0 ? o1 : y1);
        }
      float c[3] = { t[0], t[1] + 1.7f, t[2] };
      dome(&b, c, 1.3f, 0.8f, o0, o1);
    }
  } else if (kind == MG_VIOLA) {
    /* violas: a low cushion of rounded leaves covered in flat open faces turned to the sky, five broad petals each,
     * violet with a deep purple centre and a yellow eye */
    const float v0[3] = { 0.22f, 0.04f, 0.42f }, v1[3] = { 0.52f, 0.22f, 0.92f };
    const float eye0[3] = { 0.95f, 0.72f, 0.04f }, eye1[3] = { 1.0f, 0.85f, 0.10f };
    rosette(&b, 0, 0, 4, 8.0f, 2.4f, 40 * D, 8 * D, SHAPE_LEAF, LEAF0, LEAF1, seed);
    int n = 7 + seed % 3;
    for (int f = 0; f < n; f++) {
      float a = (float)f / n * 2 * PI + rn(f, seed, 21), d = f == 0 ? 0.0f : 3.0f + 4.5f * rn(f, seed, 22);
      float bx = cosf(a) * d, bz = sinf(a) * d, h = 8 + 5 * rn(f, seed, 23);
      float t[3] = { bx + cosf(a) * 1.5f, h, bz + sinf(a) * 1.5f };
      stem(&b, bx, bz, t, 0.4f, 0.32f);
      open_face(&b, t, 5, 4.6f, 2.5f, 22 * D, 8 * D, rn(f, seed, 24) * 2 * PI, SHAPE_PETAL, v0, v1, seed * 7 + f);
      float c[3] = { t[0], t[1] + 0.3f, t[2] };
      dome(&b, c, 0.8f, 0.5f, eye0, eye1);
    }
  } else {
    /* daisies: a ring of slim white rays round a domed golden disc, held flat to the sky, a rosette of spoon-shaped
     * leaves */
    const float w0[3] = { 0.86f, 0.86f, 0.78f }, w1[3] = { 1.0f, 0.99f, 0.96f };
    const float d0[3] = { 0.95f, 0.62f, 0.04f }, d1[3] = { 0.85f, 0.50f, 0.03f };
    rosette(&b, 0, 0, 4, 7.5f, 1.8f, 38 * D, 8 * D, SHAPE_PETAL, LEAF0, LEAF1, seed);
    int n = 6 + seed % 3;
    for (int f = 0; f < n; f++) {
      float a = (float)f / n * 2 * PI + rn(f, seed, 41), d = f == 0 ? 0.4f : 3.5f + 4.0f * rn(f, seed, 42);
      float bx = cosf(a) * d, bz = sinf(a) * d, h = 13 + 8 * rn(f, seed, 43);
      float t[3] = { bx + cosf(a) * 1.8f, h, bz + sinf(a) * 1.8f };
      stem(&b, bx, bz, t, 0.4f, 0.32f);
      const int rays = 16;
      for (int k = 0; k < rays; k++) {
        float pa = (float)k / rays * 2 * PI + rn(k, seed + f, 44) * 0.2f, dx = cosf(pa), dz = sinf(pa);
        float o[3] = { t[0] + dx * 1.2f, t[1] + 0.2f, t[2] + dz * 1.2f };
        blade(&b, o, dx, dz, 4.8f + 0.8f * rn(k, seed + f, 45), 0.95f, (16 + 8 * rn(k, seed, 46)) * D, -2 * D, -0.25f, 1, SHAPE_PETAL, w0, w1);
      }
      float c[3] = { t[0], t[1], t[2] };
      dome(&b, c, 1.6f, 1.1f, d0, d1);
    }
  }
  return vb_geometry(&b, MG_S, true, false);
}

/* ── clipped box: leaf cards and a core ── */

/* one card at surface point p (normal n), `card` across, tipped out of the surface; tint lightens new growth */
static void leaf_card(vb *b, const float p[3], const float n[3], float card, int i, int seed, float tint) {
  float ref[3] = { fabsf(n[1]) < 0.9f ? 0.0f : 1.0f, fabsf(n[1]) < 0.9f ? 1.0f : 0.0f, 0 }, t1[3], t2[3];
  cross3(n, ref, t1), norm3(t1), cross3(n, t1, t2);
  float a = rn(i, seed, 1) * 2 * PI, lift = 0.10f + 0.20f * rn(i, seed, 2);
  float T[3], up[3], w[3], cn[3];
  for (int j = 0; j < 3; j++) T[j] = t1[j] * cosf(a) + t2[j] * sinf(a);
  for (int j = 0; j < 3; j++) up[j] = T[j] * cosf(lift) + n[j] * sinf(lift);
  cross3(n, T, w), norm3(w);
  cross3(w, up, cn), norm3(cn);
  if (cn[0] * n[0] + cn[1] * n[1] + cn[2] * n[2] < 0) cn[0] = -cn[0], cn[1] = -cn[1], cn[2] = -cn[2];
  float vn[3];
  for (int j = 0; j < 3; j++) vn[j] = n[j] * 0.78f + cn[j] * 0.22f;
  float k = (0.84f + 0.26f * rn(i, seed, 3)) * tint;
  float col[3] = { k * (1.0f + 0.10f * (tint - 1) * 6), k, k * 0.95f };
  float B[3], q[4][3];
  for (int j = 0; j < 3; j++) B[j] = p[j] - up[j] * card * 0.32f - n[j] * card * 0.04f;
  for (int j = 0; j < 3; j++) {
    q[0][j] = B[j] - w[j] * card * 0.5f, q[1][j] = B[j] + w[j] * card * 0.5f;
    q[2][j] = B[j] + up[j] * card + w[j] * card * 0.5f, q[3][j] = B[j] + up[j] * card - w[j] * card * 0.5f;
  }
  for (int c = 0; c < 4; c++) q[c][1] = fmaxf(q[c][1], 0.0f);
  int v0 = vb_v(b, q[0], vn, col, 0, 0), v1 = vb_v(b, q[1], vn, col, 1, 0), v2 = vb_v(b, q[2], vn, col, 1, 1), v3 = vb_v(b, q[3], vn, col, 0, 1);
  vb_t(b, v0, v1, v2, cn), vb_t(b, v0, v2, v3, cn);
}

t3_geometry *mg_leafball_cards(float rx, float ry, int cards, float card, int seed) {
  vb b;
  memset(&b, 0, sizeof b);
  const float ga = PI * (3 - sqrtf(5));
  for (int i = 0; i < cards; i++) {
    /* directions spread evenly (a Fibonacci sphere) down to just above the foot */
    float yy = 1 - ((float)i + 0.5f) / (float)cards * 1.88f;
    float r = sqrtf(fmaxf(0, 1 - yy * yy)), th = ga * (float)i + (rn(i, seed, 7) - 0.5f) * 0.4f;
    float d[3] = { cosf(th) * r, yy, sinf(th) * r };
    float k = 1.0f + 0.05f * (rn(i, seed, 8) - 0.5f);
    float p[3] = { d[0] * rx * k, ry + d[1] * ry * k, d[2] * rx * k };
    p[1] = fmaxf(p[1], 0.03f * ry);
    float n[3] = { d[0] / rx, d[1] / ry, d[2] / rx };
    norm3(n);
    float tint = 1.0f + 0.10f * fmaxf(0, d[1]);
    leaf_card(&b, p, n, card, i, seed, tint);
  }
  return vb_geometry(&b, 1.0f, true, true);
}

t3_geometry *mg_leafball_core(float rx, float ry) {
  t3_geometry *g = t3_sphere_geometry_new(1.0f, 16, 10); /* hidden inside the cards: its outline never shows */
  t3_attribute *pa = g->attributes[T3_ATTR_POSITION], *na = g->attributes[T3_ATTR_NORMAL], *ua = g->attributes[T3_ATTR_UV];
  float *v = t3_attribute_f32(pa), *nv = t3_attribute_f32(na), *uv = ua ? t3_attribute_f32(ua) : NULL;
  const float k = 0.92f;
  for (int i = 0; i < pa->count; i++) {
    float x = v[i * 3], y = v[i * 3 + 1], z = v[i * 3 + 2];
    v[i * 3] = x * rx * k, v[i * 3 + 1] = ry * k + y * ry * k, v[i * 3 + 2] = z * rx * k;
    float n[3] = { x / rx, y / ry, z / rx };
    norm3(n);
    nv[i * 3] = n[0], nv[i * 3 + 1] = n[1], nv[i * 3 + 2] = n[2];
    if (uv) uv[i * 2] *= 2, uv[i * 2 + 1] *= 1; /* about 1.3 cm leaves round a ball, as on its cards */
  }
  t3_geometry_compute_bounding_sphere(g);
  t3_geometry_compute_bounding_box(g);
  return g;
}

/* ── the hedge: a profile (z, y) round its front, its rounded top and the back's top edge ── */
typedef struct { float len, depth, height, round; } hedge_dims;
/* the profile's point and outward normal at arc length s (0 at the front's foot) */
static void hedge_profile(const hedge_dims *h, float s, float *z, float *y, float *nz, float *ny, float *total) {
  float zf = h->depth * 0.5f, r = h->round, a = h->height - r, arc = PI * 0.5f * r, top = h->depth - 2 * r;
  float segs[5] = { a, arc, top, arc, a };
  float tot = a * 2 + arc * 2 + top;
  if (total) *total = tot;
  if (s < segs[0]) { *z = zf, *y = s, *nz = 1, *ny = 0; return; }
  s -= segs[0];
  if (s < segs[1]) { float t = s / r; *z = zf - r + cosf(t) * r, *y = a + sinf(t) * r, *nz = cosf(t), *ny = sinf(t); return; }
  s -= segs[1];
  if (s < segs[2]) { *z = zf - r - s, *y = h->height, *nz = 0, *ny = 1; return; }
  s -= segs[2];
  if (s < segs[3]) { float t = PI * 0.5f + s / r; *z = -zf + r + cosf(t) * r, *y = a + sinf(t) * r, *nz = cosf(t), *ny = sinf(t); return; }
  s -= segs[3];
  *z = -zf, *y = fmaxf(0, a - s), *nz = -1, *ny = 0;
}

t3_geometry *mg_hedge_cards(float len, float depth, float height, float round, float card, int seed) {
  hedge_dims h = { len, depth, height, round };
  float total;
  float z, y, nz, ny;
  hedge_profile(&h, 0, &z, &y, &nz, &ny, &total);
  /* the back face (never seen from the course) gets none: stop at the back's rounded edge */
  float shown = total - (height - round) * 0.85f;
  float area = len * shown + 2 * depth * height;
  int cards = (int)(area / (card * card * 0.5f) * 1.2f);
  vb b;
  memset(&b, 0, sizeof b);
  int ends = (int)((float)cards * 2 * depth * height / area);
  for (int i = 0; i < cards - ends; i++) {
    float x = (rn(i, seed, 11) - 0.5f) * len, s = rn(i, seed, 12) * shown;
    hedge_profile(&h, s, &z, &y, &nz, &ny, NULL);
    float bump = 1.0f + 0.04f * (rn(i, seed, 13) - 0.5f);
    float p[3] = { x, fmaxf(y * bump, 0.02f * height), z * bump }, n[3] = { 0, ny, nz };
    leaf_card(&b, p, n, card, i, seed, 1.0f + 0.10f * ny);
  }
  for (int i = 0; i < ends; i++) {
    /* the ends: points inside the profile's outline, the normal along the length bent toward the profile's near it */
    float zz = (rn(i, seed, 21) - 0.5f) * depth, yy = rn(i, seed, 22) * height;
    float zr = depth * 0.5f - round, yr = height - round;
    if (fabsf(zz) > zr && yy > yr) {
      float dz = fabsf(zz) - zr, dy = yy - yr;
      if (dz * dz + dy * dy > round * round) continue;
    }
    float sx = i % 2 ? 1.0f : -1.0f;
    float p[3] = { sx * len * 0.5f, fmaxf(yy, 0.02f * height), zz }, n[3] = { sx, 0.2f, zz / depth };
    norm3(n);
    leaf_card(&b, p, n, card, i + cards, seed, 1.0f);
  }
  return vb_geometry(&b, 1.0f, true, true);
}

t3_geometry *mg_hedge_core(float len, float depth, float height, float round) {
  const float in = fminf(depth, height) * 0.06f;
  hedge_dims h = { len - 2 * in, depth - 2 * in, height - in, fmaxf(0.01f, round - in) };
  float total, z, y, nz, ny;
  hedge_profile(&h, 0, &z, &y, &nz, &ny, &total);
  vb b;
  memset(&b, 0, sizeof b);
  const int NS = 24;
  const float col[3] = { 1, 1, 1 };
  int base = b.nv;
  for (int k = 0; k <= NS; k++) {
    float s = total * (float)k / NS;
    hedge_profile(&h, s, &z, &y, &nz, &ny, NULL);
    for (int e = 0; e < 2; e++) {
      float p[3] = { (e ? 0.5f : -0.5f) * h.len, y, z }, n[3] = { 0, ny, nz };
      vb_v(&b, p, n, col, e ? h.len / 0.30f : 0, s / 0.30f); /* 24 leaves a 30 cm map: box leaves about 1.3 cm */
    }
  }
  for (int k = 0; k < NS; k++) {
    int a = base + k * 2;
    float s = total * ((float)k + 0.5f) / NS;
    hedge_profile(&h, s, &z, &y, &nz, &ny, NULL);
    float f[3] = { 0, ny, nz };
    vb_t(&b, a, a + 1, a + 3, f), vb_t(&b, a, a + 3, a + 2, f);
  }
  /* the ends: a fan of the profile */
  for (int e = 0; e < 2; e++) {
    float sx = e ? 0.5f : -0.5f, n[3] = { e ? 1.0f : -1.0f, 0, 0 };
    float c[3] = { sx * h.len, h.height * 0.5f, 0 };
    int ci = vb_v(&b, c, n, col, 0.5f, 0.5f), first = b.nv;
    for (int k = 0; k <= NS; k++) {
      hedge_profile(&h, total * (float)k / NS, &z, &y, &nz, &ny, NULL);
      float p[3] = { sx * h.len, y, z };
      vb_v(&b, p, n, col, z / 0.30f, y / 0.30f);
    }
    for (int k = 0; k < NS; k++) vb_t(&b, ci, first + k, first + k + 1, n);
  }
  return vb_geometry(&b, 1.0f, false, true);
}
