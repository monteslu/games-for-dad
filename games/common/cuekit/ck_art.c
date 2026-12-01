/* The cue games' painted textures (ck_art.h). */
#include "ck_art.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define PI 3.14159265f

static uint32_t hash2(int x, int y, uint32_t seed) {
  uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + seed * 2246822519u;
  h = (h ^ (h >> 13)) * 1274126177u;
  return h ^ (h >> 16);
}
static float rnd2(int x, int y, uint32_t seed) { return (float)(hash2(x, y, seed) & 0xffffff) / 16777216.0f; }
static float smooth(float t) { return t * t * (3 - 2 * t); }
/* value noise that tiles every `per` cells (per <= 0: no tiling) */
static float vnoise(float x, float y, uint32_t seed, int per) {
  int xi = (int)floorf(x), yi = (int)floorf(y);
  float fx = smooth(x - (float)xi), fy = smooth(y - (float)yi);
  int x0 = xi, x1 = xi + 1, y0 = yi, y1 = yi + 1;
  if (per > 0) x0 = ((x0 % per) + per) % per, x1 = ((x1 % per) + per) % per, y0 = ((y0 % per) + per) % per, y1 = ((y1 % per) + per) % per;
  float a = rnd2(x0, y0, seed), b = rnd2(x1, y0, seed), c = rnd2(x0, y1, seed), d = rnd2(x1, y1, seed);
  return a + (b - a) * fx + (c - a) * fy + (a - b - c + d) * fx * fy;
}
static float fbm(float x, float y, uint32_t seed, int oct, int per) {
  float s = 0, amp = 0.5f, f = 1;
  for (int i = 0; i < oct; i++) {
    s += vnoise(x * f, y * f, seed + (uint32_t)i * 17u, per > 0 ? per * (int)f : 0) * amp;
    amp *= 0.5f, f *= 2;
  }
  return s;
}
static uint8_t srgb(float v) {
  v = v < 0 ? 0 : v > 1 ? 1 : v;
  float s = v <= 0.0031308f ? v * 12.92f : 1.055f * powf(v, 1.0f / 2.4f) - 0.055f;
  return (uint8_t)(s * 255.0f + 0.5f);
}
static float lin(uint8_t c) {
  float s = (float)c / 255.0f;
  return s <= 0.04045f ? s / 12.92f : powf((s + 0.055f) / 1.055f, 2.4f);
}
static void put(uint8_t *o, float r, float g, float b) { o[0] = srgb(r), o[1] = srgb(g), o[2] = srgb(b), o[3] = 255; }
static float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }

uint8_t *ck_art_cloth(int n, const float rgb[3], uint32_t seed) {
  uint8_t *px = malloc((size_t)n * (size_t)n * 4);
  for (int j = 0; j < n; j++)
    for (int i = 0; i < n; i++) {
      /* the weave: alternating warp and weft a texel apart, faint; slow mottling where the nap lies differently */
      float weave = ((i + j) & 1) ? 0.97f : 1.03f;
      float mot = fbm((float)i / (float)n * 6, (float)j / (float)n * 6, seed, 4, 6);
      float fib = rnd2(i, j, seed + 3) - 0.5f;
      float k = weave * (0.90f + 0.20f * mot) + 0.06f * fib;
      put(px + ((size_t)j * (size_t)n + (size_t)i) * 4, rgb[0] * k, rgb[1] * k, rgb[2] * k);
    }
  return px;
}

uint8_t *ck_art_cloth_normal(int n, uint32_t seed) {
  float *h = malloc(sizeof(float) * (size_t)n * (size_t)n);
  for (int j = 0; j < n; j++)
    for (int i = 0; i < n; i++) {
      /* threads: a twill of raised bumps every 2 texels, plus fibre noise */
      float tw = sinf((float)(i + j) * PI * 0.5f) * 0.5f + 0.5f;
      h[j * n + i] = 0.6f * tw + 0.4f * rnd2(i, j, seed + 11);
    }
  uint8_t *px = malloc((size_t)n * (size_t)n * 4);
  for (int j = 0; j < n; j++)
    for (int i = 0; i < n; i++) {
      float dx = h[j * n + (i + 1) % n] - h[j * n + (i + n - 1) % n];
      float dy = h[((j + 1) % n) * n + i] - h[((j + n - 1) % n) * n + i];
      float nx = -dx * 0.6f, ny = -dy * 0.6f, nz = 1;
      float l = sqrtf(nx * nx + ny * ny + nz * nz);
      uint8_t *o = px + ((size_t)j * (size_t)n + (size_t)i) * 4;
      o[0] = (uint8_t)((nx / l * 0.5f + 0.5f) * 255), o[1] = (uint8_t)((ny / l * 0.5f + 0.5f) * 255), o[2] = (uint8_t)((nz / l * 0.5f + 0.5f) * 255), o[3] = 255;
    }
  free(h);
  return px;
}

/* wood: long grain along u, with figure; k is the brightness multiplier */
static float grain(float u, float v, uint32_t seed, float lines) {
  float warp = fbm(u * 1.5f, v * 9.0f, seed, 4, 0) * 2.2f;
  float ring = v * 38.0f + warp * 3.0f + fbm(u * 0.4f, v * 3.0f, seed + 5, 3, 0) * 6.0f;
  float g = 0.5f + 0.5f * sinf(ring * 6.2831853f);
  g = powf(g, 6.0f);
  float pores = fbm(u * 60.0f, v * 600.0f, seed + 9, 2, 0);
  float fig = fbm(u * 3.0f, v * 3.0f, seed + 3, 3, 0);
  return 1.0f - lines * g - 0.10f * (pores - 0.5f) + 0.12f * (fig - 0.5f);
}

uint8_t *ck_art_wood(int w, int h, const float rgb[3], float lines, int planks, uint32_t seed) {
  uint8_t *px = malloc((size_t)w * (size_t)h * 4);
  for (int j = 0; j < h; j++)
    for (int i = 0; i < w; i++) {
      float u = (float)i / (float)w, v = (float)j / (float)h;
      int plank = planks > 0 ? (int)(v * (float)planks) : 0;
      float tint = planks > 0 ? 0.9f + 0.18f * rnd2(plank, 1, seed) : 1;
      float k = grain(u * 3.0f + (float)plank * 1.7f, v * 1.0f + (float)plank * 0.31f, seed + (uint32_t)plank * 7u, lines) * tint;
      if (planks > 0) {
        float f = v * (float)planks - (float)plank;
        if (f < 0.012f || f > 0.988f) k *= 0.35f;
      }
      put(px + ((size_t)j * (size_t)w + (size_t)i) * 4, rgb[0] * k, rgb[1] * k * 0.98f, rgb[2] * k * 0.95f);
    }
  return px;
}

uint8_t *ck_art_leather(int n, const float rgb[3], uint32_t seed) {
  uint8_t *px = malloc((size_t)n * (size_t)n * 4);
  for (int j = 0; j < n; j++)
    for (int i = 0; i < n; i++) {
      float x = (float)i / (float)n * 24, y = (float)j / (float)n * 24;
      /* pebbles: cells whose edges are creases */
      float c = fbm(x, y, seed, 3, 24);
      float crease = fabsf(vnoise(x * 2.0f, y * 2.0f, seed + 4, 48) - 0.5f) < 0.06f ? 0.75f : 1.0f;
      float k = (0.85f + 0.3f * c) * crease;
      put(px + ((size_t)j * (size_t)n + (size_t)i) * 4, rgb[0] * k, rgb[1] * k, rgb[2] * k);
    }
  return px;
}

uint8_t *ck_art_floor(int n, int boards, uint32_t seed) {
  uint8_t *px = malloc((size_t)n * (size_t)n * 4);
  const float oak[3] = { 0.30f, 0.17f, 0.085f };
  for (int j = 0; j < n; j++)
    for (int i = 0; i < n; i++) {
      float u = (float)i / (float)n, v = (float)j / (float)n;
      int b = (int)(v * (float)boards);
      float f = v * (float)boards - (float)b;
      /* staggered board ends: each row its own offset, boards a third of the tile long */
      float off = rnd2(b, 7, seed);
      float uu = u * 3.0f + off * 3.0f;
      int seg = (int)floorf(uu);
      float fu = uu - (float)seg;
      float tint = 0.82f + 0.3f * rnd2(b, seg, seed + 1);
      float k = grain(uu * 1.4f, f * 0.25f + (float)b * 0.7f + (float)seg * 0.37f, seed + (uint32_t)(b * 31 + seg), 0.28f) * tint;
      if (f < 0.02f || f > 0.98f) k *= 0.30f; /* the seams between boards */
      if (fu < 0.004f || fu > 0.996f) k *= 0.40f;
      put(px + ((size_t)j * (size_t)n + (size_t)i) * 4, oak[0] * k, oak[1] * k, oak[2] * k);
    }
  return px;
}

uint8_t *ck_art_rug(int n, const float field[3], const float border[3], uint32_t seed) {
  static const float GOLD_LINE[3] = { 0.55f, 0.40f, 0.16f };
  uint8_t *px = malloc((size_t)n * (size_t)n * 4);
  for (int j = 0; j < n; j++)
    for (int i = 0; i < n; i++) {
      float u = (float)i / (float)n * 2 - 1, v = (float)j / (float)n * 2 - 1;
      float e = fmaxf(fabsf(u), fabsf(v));
      const float *c = field;
      float k = 1;
      if (e > 0.86f) c = border;
      if (fabsf(e - 0.86f) < 0.014f || fabsf(e - 0.93f) < 0.010f) c = GOLD_LINE; /* gold lines */
      if (e <= 0.86f) {
        /* a lattice of diamonds in the field */
        float du = fabsf(fmodf(fabsf(u) * 7 + fabsf(v) * 7, 2.0f) - 1.0f), dv = fabsf(fmodf(fabsf(u) * 7 - fabsf(v) * 7 + 20, 2.0f) - 1.0f);
        if (du < 0.05f || dv < 0.05f) k = 0.72f;
        float medal = sqrtf(u * u + v * v);
        if (medal < 0.32f && medal > 0.29f) c = border;
      }
      float wool = 0.88f + 0.22f * fbm((float)i * 0.25f, (float)j * 0.25f, seed, 3, 0) + 0.08f * (rnd2(i, j, seed + 2) - 0.5f);
      k *= wool;
      put(px + ((size_t)j * (size_t)n + (size_t)i) * 4, c[0] * k, c[1] * k, c[2] * k);
    }
  return px;
}

uint8_t *ck_art_wallpaper(int n, const float rgb[3], uint32_t seed) {
  uint8_t *px = malloc((size_t)n * (size_t)n * 4);
  for (int j = 0; j < n; j++)
    for (int i = 0; i < n; i++) {
      float u = (float)i / (float)n, v = (float)j / (float)n;
      /* damask: a mirrored motif of lobes, slightly lighter than the field */
      float x = fabsf(u - 0.5f) * 2, y = v;
      float m = sinf(x * 9.0f) * cosf(y * 12.566f) + 0.5f * sinf((x + y) * 18.0f);
      float k = m > 0.55f ? 1.25f : 1.0f;
      k *= 0.9f + 0.2f * fbm((float)i / (float)n * 8, (float)j / (float)n * 8, seed, 3, 8);
      put(px + ((size_t)j * (size_t)n + (size_t)i) * 4, rgb[0] * k, rgb[1] * k, rgb[2] * k);
    }
  return px;
}

/* ── the numbers: a stroke font, each digit polylines in a box 0.62 wide, 1 tall (y up) ───────────── */

typedef struct { float x, y; } pt;
typedef struct { pt p[160]; int n; int starts[8]; int nstarts; } strokes;

static void st_begin(strokes *s) {
  if (s->nstarts < 8) s->starts[s->nstarts++] = s->n;
}
static void st_pt(strokes *s, float x, float y) {
  if (s->n < 160) s->p[s->n++] = (pt){ x, y };
}
/* an elliptical arc from a0 to a1 (radians, counter-clockwise from +x) */
static void st_arc(strokes *s, float cx, float cy, float rx, float ry, float a0, float a1, int segs) {
  for (int i = 0; i <= segs; i++) {
    float a = a0 + (a1 - a0) * (float)i / (float)segs;
    st_pt(s, cx + cosf(a) * rx, cy + sinf(a) * ry);
  }
}

static void digit(strokes *s, int d) {
  const float W = 0.62f;
  switch (d) {
  case 0: st_begin(s), st_arc(s, W / 2, 0.5f, W / 2, 0.5f, 0, 2 * PI, 28); break;
  case 1:
    st_begin(s), st_pt(s, 0.12f, 0.78f), st_pt(s, 0.36f, 1.0f), st_pt(s, 0.36f, 0.0f);
    st_begin(s), st_pt(s, 0.12f, 0.0f), st_pt(s, 0.58f, 0.0f);
    break;
  case 2:
    st_begin(s), st_arc(s, W / 2, 0.72f, W / 2 - 0.01f, 0.28f, PI * 0.95f, -PI * 0.25f, 14);
    st_pt(s, 0.02f, 0.0f), st_pt(s, W, 0.0f);
    break;
  case 3:
    st_begin(s), st_arc(s, W / 2 - 0.02f, 0.76f, W / 2 - 0.04f, 0.24f, PI * 0.85f, -PI * 0.5f, 12);
    st_arc(s, W / 2 - 0.02f, 0.27f, W / 2, 0.27f, PI * 0.5f, -PI * 0.85f, 14);
    break;
  case 4:
    st_begin(s), st_pt(s, 0.46f, 0.0f), st_pt(s, 0.46f, 1.0f), st_pt(s, 0.0f, 0.30f), st_pt(s, W, 0.30f);
    break;
  case 5:
    st_begin(s), st_pt(s, 0.56f, 1.0f), st_pt(s, 0.08f, 1.0f), st_pt(s, 0.04f, 0.56f);
    st_arc(s, W / 2, 0.31f, W / 2, 0.31f, PI * 0.80f, -PI * 0.85f, 18);
    break;
  case 6:
    st_begin(s), st_arc(s, W / 2 + 0.02f, 0.64f, W / 2 - 0.02f, 0.36f, PI * 0.30f, PI, 8);
    st_arc(s, W / 2, 0.45f, W / 2, 0.45f, PI, PI * 1.5f, 6);
    st_arc(s, W / 2, 0.30f, W / 2, 0.30f, PI * 1.5f, PI * 3.5f, 22);
    break;
  case 7: st_begin(s), st_pt(s, 0.0f, 1.0f), st_pt(s, W, 1.0f), st_pt(s, 0.20f, 0.0f); break;
  case 8:
    st_begin(s), st_arc(s, W / 2, 0.76f, W / 2 - 0.05f, 0.24f, 0, 2 * PI, 20);
    st_begin(s), st_arc(s, W / 2, 0.27f, W / 2, 0.27f, 0, 2 * PI, 22);
    break;
  case 9: /* a 6 turned half round */
    digit(s, 6);
    for (int i = 0; i < s->n; i++) s->p[i].x = W - s->p[i].x, s->p[i].y = 1 - s->p[i].y;
    break;
  }
}

static float seg_dist(pt p, pt a, pt b) {
  float vx = b.x - a.x, vy = b.y - a.y, wx = p.x - a.x, wy = p.y - a.y;
  float l2 = vx * vx + vy * vy, t = l2 > 0 ? (wx * vx + wy * vy) / l2 : 0;
  t = clampf(t, 0, 1);
  float dx = wx - vx * t, dy = wy - vy * t;
  return sqrtf(dx * dx + dy * dy);
}
static float strokes_dist(const strokes *s, pt p) {
  float best = 1e9f;
  for (int k = 0; k < s->nstarts; k++) {
    int a = s->starts[k], b = k + 1 < s->nstarts ? s->starts[k + 1] : s->n;
    for (int i = a; i + 1 < b; i++) best = fminf(best, seg_dist(p, s->p[i], s->p[i + 1]));
  }
  return best;
}

/* a number laid out in a circle of radius 1 (centre 0,0): its strokes in that space, and whether to underline it */
static void number_strokes(int num, strokes *s) {
  memset(s, 0, sizeof *s);
  int d[2], nd = 0;
  if (num >= 10) d[nd++] = num / 10;
  d[nd++] = num % 10;
  const float H = 1.05f, gap = 0.16f, W = 0.62f * H;
  float total = (float)nd * W + (float)(nd - 1) * gap;
  float x0 = -total / 2, y0 = -H / 2 + (num == 6 || num == 9 ? 0.08f : 0);
  for (int k = 0; k < nd; k++) {
    strokes one;
    memset(&one, 0, sizeof one);
    digit(&one, d[k]);
    /* copy, keeping the stroke breaks */
    for (int i = 0; i < one.nstarts; i++) {
      st_begin(s);
      int a = one.starts[i], b = i + 1 < one.nstarts ? one.starts[i + 1] : one.n;
      for (int q = a; q < b; q++) st_pt(s, x0 + one.p[q].x * H, y0 + one.p[q].y * H);
    }
    x0 += W + gap;
  }
  if (num == 6 || num == 9) {
    st_begin(s), st_pt(s, -0.30f, -0.66f), st_pt(s, 0.30f, -0.66f);
  }
}

typedef struct { float x, y, z; } v3;
static v3 v3n(v3 a) {
  float l = sqrtf(a.x * a.x + a.y * a.y + a.z * a.z);
  return (v3){ a.x / l, a.y / l, a.z / l };
}
static v3 v3c(v3 a, v3 b) { return (v3){ a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }
static float v3d(v3 a, v3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

/* the direction on the unit sphere of a texel of three.js's SphereGeometry map (row 0 = north pole) */
static v3 sphere_dir(float u, float v) {
  float phi = u * 2 * PI, theta = v * PI;
  return (v3){ -cosf(phi) * sinf(theta), cosf(theta), sinf(phi) * sinf(theta) };
}

/* ink of the number circle around centre n (white disc, dark number) at direction d: returns 0 outside the disc, else
 * 1 + ink (1 white .. 2 ink) */
static float number_at(v3 d, v3 n, const strokes *s, float aa) {
  float c = v3d(d, n);
  if (c <= 0) return 0;
  v3 f = { -n.x, -n.y, -n.z }, up = { 0, 1, 0 };
  v3 r = v3n(v3c(f, up)), u = v3c(r, f);
  /* gnomonic coordinates on the plane tangent at n */
  float x = v3d(d, r) / c, y = v3d(d, u) / c;
  const float R = 0.36f; /* the circle's radius in tangent units */
  float rr = sqrtf(x * x + y * y);
  float disc = clampf((R - rr) / aa + 0.5f, 0, 1);
  if (disc <= 0) return 0;
  float dist = strokes_dist(s, (pt){ x / (R * 0.82f), y / (R * 0.82f) }) * R * 0.82f;
  float ink = clampf((0.040f - dist) / aa + 0.5f, 0, 1);
  return disc * (1 + ink);
}

uint8_t *ck_art_pool_ball(int w, int h, int num, const float rgb[3]) {
  uint8_t *px = malloc((size_t)w * (size_t)h * 4);
  strokes s;
  if (num > 0) number_strokes(num, &s);
  const float white[3] = { 0.86f, 0.84f, 0.78f }; /* ivory, not paper white */
  const float ink[3] = { 0.02f, 0.02f, 0.025f };
  bool stripe = num >= 9;
  float aa = 2.0f * PI / (float)w * 1.2f;
  for (int j = 0; j < h; j++)
    for (int i = 0; i < w; i++) {
      v3 d = sphere_dir(((float)i + 0.5f) / (float)w, ((float)j + 0.5f) / (float)h);
      float c[3];
      const float *base = num == 0 ? white : rgb;
      if (stripe) {
        /* the band: about 52 degrees wide, centred on the equator; soft edged */
        float b = clampf((0.44f - fabsf(d.y)) / aa + 0.5f, 0, 1);
        for (int k = 0; k < 3; k++) c[k] = white[k] + (rgb[k] - white[k]) * b;
      } else
        for (int k = 0; k < 3; k++) c[k] = base[k];
      if (num > 0) {
        float a = number_at(d, (v3){ 1, 0, 0 }, &s, aa);
        if (a <= 0) a = number_at(d, (v3){ -1, 0, 0 }, &s, aa);
        if (a > 0) {
          float disc = a > 1 ? 1 : a, k = a > 1 ? a - 1 : 0;
          for (int q = 0; q < 3; q++) {
            float wc = white[q] + (ink[q] - white[q]) * k;
            c[q] = c[q] + (wc - c[q]) * disc;
          }
        }
      }
      put(px + ((size_t)j * (size_t)w + (size_t)i) * 4, c[0], c[1], c[2]);
    }
  return px;
}

static void sample(const uint8_t *tex, int w, int h, v3 d, float out[3]) {
  float theta = acosf(clampf(d.y, -1, 1));
  float st = sinf(theta);
  float phi = st > 1e-5f ? atan2f(d.z, -d.x) : 0;
  if (phi < 0) phi += 2 * PI;
  float u = phi / (2 * PI) * (float)w - 0.5f, v = theta / PI * (float)h - 0.5f;
  int x0 = (int)floorf(u), y0 = (int)floorf(v);
  float fx = u - (float)x0, fy = v - (float)y0;
  for (int k = 0; k < 3; k++) out[k] = 0;
  for (int q = 0; q < 4; q++) {
    int x = x0 + (q & 1), y = y0 + (q >> 1);
    x = ((x % w) + w) % w, y = y < 0 ? 0 : y >= h ? h - 1 : y;
    float wgt = ((q & 1) ? fx : 1 - fx) * ((q >> 1) ? fy : 1 - fy);
    const uint8_t *p = tex + ((size_t)y * (size_t)w + (size_t)x) * 4;
    for (int k = 0; k < 3; k++) out[k] += lin(p[k]) * wgt;
  }
}

uint8_t *ck_art_ball_chip(const uint8_t *tex, int w, int h, int n) {
  uint8_t *px = calloc((size_t)n * (size_t)n, 4);
  v3 L = v3n((v3){ -0.45f, 0.65f, 0.62f }); /* the lamp: above, left, toward the viewer */
  for (int j = 0; j < n; j++)
    for (int i = 0; i < n; i++) {
      float acc[4] = { 0, 0, 0, 0 };
      for (int sy = 0; sy < 3; sy++)
        for (int sx = 0; sx < 3; sx++) {
          float x = (((float)i + ((float)sx + 0.5f) / 3) / (float)n) * 2 - 1, y = 1 - (((float)j + ((float)sy + 0.5f) / 3) / (float)n) * 2;
          float r2 = x * x + y * y;
          if (r2 >= 0.94f) continue;
          float rr = 0.97f;
          x /= rr, y /= rr;
          float z = sqrtf(fmaxf(0, 1 - x * x - y * y));
          v3 N = { x, y, z };
          /* the ball's own frame: its number (+x) toward the viewer, its +y up */
          v3 d = { z, y, -x };
          float c[3];
          sample(tex, w, h, d, c);
          float diff = fmaxf(0, v3d(N, L)) * 0.85f + 0.22f + 0.08f * (1 - y) * 0.5f;
          v3 H = v3n((v3){ L.x, L.y, L.z + 1 });
          float spec = powf(fmaxf(0, v3d(N, H)), 220.0f) * 3.5f + powf(fmaxf(0, v3d(N, H)), 30.0f) * 0.12f;
          float fres = 0.04f + 0.96f * powf(1 - z, 5);
          /* the room in the coat: warm lamp light above, dark below, the cloth's green at the very bottom */
          float env[3] = { 0.10f + 0.25f * fmaxf(0, y), 0.08f + 0.2f * fmaxf(0, y) + 0.04f * fmaxf(0, -y), 0.06f + 0.14f * fmaxf(0, y) };
          for (int k = 0; k < 3; k++) {
            float v = c[k] * diff * (1 - fres) + env[k] * fres + spec;
            acc[k] += v;
          }
          acc[3] += 1;
        }
      if (acc[3] <= 0) continue;
      uint8_t *o = px + ((size_t)j * (size_t)n + (size_t)i) * 4;
      for (int k = 0; k < 3; k++) {
        float v = acc[k] / acc[3];
        v = v / (1 + v * 0.15f); /* a gentle shoulder so the highlight does not clip flat */
        o[k] = srgb(v);
      }
      o[3] = (uint8_t)(acc[3] / 9.0f * 255.0f + 0.5f);
    }
  return px;
}
