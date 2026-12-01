/* cardkit: the card room's painted surfaces (ck_tex.h). */
#include "ck_tex.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "cartwheel/core.h"

static uint32_t hash2(int x, int y, uint32_t seed) {
  uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + seed * 2246822519u;
  h = (h ^ (h >> 13)) * 1274126177u;
  return h ^ (h >> 16);
}
static float rnd2(int x, int y, uint32_t seed) { return (float)(hash2(x, y, seed) & 0xffffff) / 16777216.0f; }
static float smooth(float t) { return t * t * (3 - 2 * t); }
static int wrapi(int a, int p) { return p > 0 ? ((a % p) + p) % p : a; }
/* value noise on a torus of period (px, py) cells (0: no wrap) */
static float vnoise(float x, float y, int px, int py, uint32_t seed) {
  int xi = (int)floorf(x), yi = (int)floorf(y);
  float fx = smooth(x - (float)xi), fy = smooth(y - (float)yi);
  int x0 = wrapi(xi, px), x1 = wrapi(xi + 1, px), y0 = wrapi(yi, py), y1 = wrapi(yi + 1, py);
  float a = rnd2(x0, y0, seed), b = rnd2(x1, y0, seed), c = rnd2(x0, y1, seed), d = rnd2(x1, y1, seed);
  return a + (b - a) * fx + (c - a) * fy + (a - b - c + d) * fx * fy;
}
float ck_fbm(float x, float y, int px, int py, int oct, uint32_t seed) {
  float s = 0, amp = 0.5f;
  for (int i = 0; i < oct; i++) {
    s += vnoise(x, y, px, py, seed + (uint32_t)i * 17u) * amp;
    x *= 2, y *= 2, px *= 2, py *= 2, amp *= 0.5f;
  }
  return s;
}
static uint8_t srgb8(float v) {
  v = v < 0 ? 0 : v > 1 ? 1 : v;
  return (uint8_t)(powf(v, 1.0f / 2.2f) * 255.0f + 0.5f);
}
static float lin(uint32_t rgb, int sh) { return powf((float)((rgb >> sh) & 255) / 255.0f, 2.2f); }

typedef void (*painter)(float u, float v, int n, float rgb[3], float *height, void *user);

static t3_texture *make_tex(int n, const uint8_t *px, bool srgb_space) {
  t3_texture *t = t3_texture_new(n, n, px);
  if (!t) CW_FATAL("ck_tex: no texture (%d x %d)", n, n);
  if (srgb_space) t->color_space = T3_SRGB_COLOR_SPACE;
  t->anisotropy = 8;
  t->wrap_s = t->wrap_t = T3_REPEAT;
  return t;
}

/* paint n x n texels; the normal map from the height field's slopes (strength: height units per texel) */
static ck_surface paint(int n, painter fn, void *user, float strength) {
  uint8_t *col = malloc((size_t)n * (size_t)n * 4);
  float *h = malloc(sizeof(float) * (size_t)n * (size_t)n);
  if (!col || !h) CW_FATAL("ck_tex: out of memory");
  for (int j = 0; j < n; j++)
    for (int i = 0; i < n; i++) {
      float rgb[3] = { 0, 0, 0 }, hh = 0;
      fn(((float)i + 0.5f) / (float)n, ((float)j + 0.5f) / (float)n, n, rgb, &hh, user);
      uint8_t *o = col + ((size_t)j * (size_t)n + (size_t)i) * 4;
      o[0] = srgb8(rgb[0]), o[1] = srgb8(rgb[1]), o[2] = srgb8(rgb[2]), o[3] = 255;
      h[j * n + i] = hh;
    }
  ck_surface s = { make_tex(n, col, true), NULL };
  if (strength > 0) {
    uint8_t *nm = malloc((size_t)n * (size_t)n * 4);
    for (int j = 0; j < n; j++)
      for (int i = 0; i < n; i++) {
        float dx = (h[j * n + (i + 1) % n] - h[j * n + (i + n - 1) % n]) * strength;
        float dy = (h[((j + 1) % n) * n + i] - h[((j + n - 1) % n) * n + i]) * strength;
        float l = sqrtf(dx * dx + dy * dy + 1);
        uint8_t *o = nm + ((size_t)j * (size_t)n + (size_t)i) * 4;
        /* rows run down the image and the texture is flipped on upload: +v is up, so the y slope keeps its sign */
        o[0] = (uint8_t)lroundf((-dx / l * 0.5f + 0.5f) * 255), o[1] = (uint8_t)lroundf((dy / l * 0.5f + 0.5f) * 255);
        o[2] = (uint8_t)lroundf((1 / l * 0.5f + 0.5f) * 255), o[3] = 255;
      }
    s.normal = make_tex(n, nm, false);
    free(nm);
  }
  free(col), free(h);
  return s;
}

void ck_tex_repeat(t3_texture *t, float rx, float ry) {
  if (!t) return;
  t->wrap_s = t->wrap_t = T3_REPEAT;
  t->repeat = (t3_vec2){ rx, ry };
}
void ck_surface_repeat(ck_surface *s, float rx, float ry) { ck_tex_repeat(s->color, rx, ry), ck_tex_repeat(s->normal, rx, ry); }

/* ── baize: a dense felt, fibres every way, a faint cloudy dye ── */
static void felt(float u, float v, int n, float rgb[3], float *h, void *user) {
  (void)user, (void)n;
  float cloud = ck_fbm(u * 6, v * 6, 6, 6, 4, 11u);
  float fib = ck_fbm(u * 96, v * 96, 96, 96, 2, 12u), fib2 = ck_fbm(u * 220, v * 220, 220, 220, 1, 13u);
  float k = 0.86f + 0.16f * (cloud - 0.5f) + 0.22f * (fib - 0.5f) + 0.14f * (fib2 - 0.5f);
  rgb[0] = 0.018f * k, rgb[1] = 0.165f * k, rgb[2] = 0.075f * k;
  *h = fib * 0.6f + fib2 * 0.4f;
}
ck_surface ck_tex_felt(int n) { return paint(n, felt, NULL, 2.5f); }

/* ── the rail's vinyl: oxblood, a pebble grain (cells), a soft sheen ── */
static void vinyl(float u, float v, int n, float rgb[3], float *h, void *user) {
  (void)user, (void)n;
  const int C = 48; /* pebbles across */
  float x = u * C, y = v * C, best = 9, second = 9;
  int xi = (int)floorf(x), yi = (int)floorf(y);
  for (int dy = -1; dy <= 1; dy++)
    for (int dx = -1; dx <= 1; dx++) {
      int cx = xi + dx, cy = yi + dy;
      float px = (float)cx + rnd2(wrapi(cx, C), wrapi(cy, C), 21u), py = (float)cy + rnd2(wrapi(cx, C), wrapi(cy, C), 22u);
      float d = (px - x) * (px - x) + (py - y) * (py - y);
      if (d < best) second = best, best = d;
      else if (d < second) second = d;
    }
  float edge = sqrtf(second) - sqrtf(best); /* 0 at the creases between pebbles */
  float crease = 1 - expf(-edge * 9);
  float cloud = ck_fbm(u * 5, v * 5, 5, 5, 3, 23u);
  float k = 0.82f + 0.18f * crease + 0.12f * (cloud - 0.5f);
  rgb[0] = 0.095f * k, rgb[1] = 0.022f * k, rgb[2] = 0.020f * k;
  *h = crease;
}
ck_surface ck_tex_vinyl(int n) { return paint(n, vinyl, NULL, 1.6f); }

/* ── mahogany: long grain along u, dark late-wood lines, a ribbon figure ── */
static void wood(float u, float v, int n, float rgb[3], float *h, void *user) {
  (void)user, (void)n;
  float warp = ck_fbm(u * 2, v * 8, 2, 8, 4, 31u) * 2.4f;
  float ring = v * 22.0f + warp * 2.5f;
  float g = 0.5f + 0.5f * sinf(ring * 6.2831853f);
  g = powf(g, 5.0f);
  float pores = ck_fbm(u * 64, v * 512, 64, 512, 2, 32u);
  float fig = 0.5f + 0.5f * sinf(u * 6.2831853f * 6 + ck_fbm(u * 4, v * 4, 4, 4, 3, 33u) * 6);
  float k = 1.0f - 0.42f * g - 0.16f * (pores - 0.5f) + 0.10f * (fig - 0.5f);
  rgb[0] = 0.205f * k, rgb[1] = 0.062f * k, rgb[2] = 0.030f * k;
  *h = -g * 0.4f - pores * 0.2f;
}
ck_surface ck_tex_wood(int n) { return paint(n, wood, NULL, 0.8f); }

/* ── carpet: a burgundy field, a gold and green lattice of medallions, woven texture ── */
static void carpet(float u, float v, int n, float rgb[3], float *h, void *user) {
  (void)user, (void)n;
  const float T = 4; /* motifs across the tile */
  float x = u * T, y = v * T;
  float fx = x - floorf(x) - 0.5f, fy = y - floorf(y) - 0.5f;
  float r = sqrtf(fx * fx + fy * fy);
  float diamond = fabsf(fx) + fabsf(fy);
  float a = atan2f(fy, fx);
  float petals = 0.5f + 0.5f * cosf(a * 8);
  float base[3] = { 0.16f, 0.018f, 0.025f };
  float gold[3] = { 0.42f, 0.27f, 0.07f }, green[3] = { 0.02f, 0.10f, 0.07f }, ink[3] = { 0.035f, 0.01f, 0.012f };
  float c[3];
  memcpy(c, base, sizeof c);
  float m;
  if (r < 0.10f + 0.06f * petals) memcpy(c, gold, sizeof c);           /* the medallion's flower */
  else if (fabsf(r - 0.24f) < 0.025f) memcpy(c, gold, sizeof c);       /* its ring */
  else if (r < 0.24f) memcpy(c, green, sizeof c);                       /* inside the ring */
  else if (fabsf(diamond - 0.5f) < 0.03f) memcpy(c, ink, sizeof c);    /* the lattice between */
  else if ((m = fabsf(diamond - 0.42f)) < 0.012f) memcpy(c, gold, sizeof c);
  float weave = 0.5f + 0.5f * sinf(u * 6.2831853f * 384) * sinf(v * 6.2831853f * 384);
  float wear = ck_fbm(u * 8, v * 8, 8, 8, 3, 41u);
  float k = 0.82f + 0.2f * weave + 0.16f * (wear - 0.5f);
  rgb[0] = c[0] * k, rgb[1] = c[1] * k, rgb[2] = c[2] * k;
  *h = weave;
}
ck_surface ck_tex_carpet(int n) { return paint(n, carpet, NULL, 1.2f); }

/* ── wallpaper: deep green, a damask motif in a slightly lighter, satin green between fine gold stripes ── */
static void paper(float u, float v, int n, float rgb[3], float *h, void *user) {
  (void)user, (void)n;
  float x = u * 3, y = v * 2;
  float fx = x - floorf(x) - 0.5f, fy = y - floorf(y) - 0.5f;
  if (((int)floorf(y)) & 1) fx = x + 0.5f - floorf(x + 0.5f) - 0.5f;
  /* a damask: an onion dome made of a lobed profile */
  float w = 0.22f * (1 - fabsf(fy) * 2) * (0.7f + 0.3f * cosf(fy * 18)) + 0.03f * sinf(fy * 40);
  bool motif = fabsf(fx) < w && fabsf(fy) < 0.45f;
  float stripe = fabsf(u * 12 - floorf(u * 12) - 0.5f);
  float c[3] = { 0.020f, 0.052f, 0.036f };
  if (motif) c[0] = 0.034f, c[1] = 0.082f, c[2] = 0.056f;
  if (stripe > 0.485f) c[0] = 0.30f, c[1] = 0.21f, c[2] = 0.07f;
  float cloud = ck_fbm(u * 6, v * 6, 6, 6, 3, 51u);
  float k = 0.9f + 0.2f * (cloud - 0.5f);
  rgb[0] = c[0] * k, rgb[1] = c[1] * k, rgb[2] = c[2] * k;
  *h = motif ? 0.6f : 0;
}
ck_surface ck_tex_wallpaper(int n) { return paint(n, paper, NULL, 0.4f); }

/* ── chips ── */
typedef struct { uint32_t rgb; } chip_user;
static void chip_face(float u, float v, int n, float rgb[3], float *h, void *user) {
  (void)n;
  uint32_t c = ((chip_user *)user)->rgb;
  float x = u - 0.5f, y = v - 0.5f, r = sqrtf(x * x + y * y) * 2; /* 0 centre .. 1 rim */
  float a = atan2f(y, x);
  float base[3] = { lin(c, 16), lin(c, 8), lin(c, 0) };
  float white[3] = { 0.86f, 0.84f, 0.80f };
  const float *col = base;
  bool insert = r > 0.80f && fmodf(a / 6.2831853f * 6 + 6.25f, 1.0f) < 0.5f; /* six edge spots */
  if (insert) col = white;
  if (fabsf(r - 0.66f) < 0.025f) col = white;                         /* the inlay's ring */
  if (r < 0.62f) {                                                     /* the inlay: a paler disc with a fine border */
    float pale[3] = { base[0] * 0.55f + 0.30f, base[1] * 0.55f + 0.30f, base[2] * 0.55f + 0.28f };
    rgb[0] = pale[0], rgb[1] = pale[1], rgb[2] = pale[2];
    float hatch = 0.5f + 0.5f * sinf(r * 140);
    rgb[0] *= 0.94f + 0.06f * hatch, rgb[1] *= 0.94f + 0.06f * hatch, rgb[2] *= 0.94f + 0.06f * hatch;
    *h = 0.2f;
    return;
  }
  float grain = ck_fbm(u * 64, v * 64, 64, 64, 2, 61u);
  float k = 0.92f + 0.12f * (grain - 0.5f);
  rgb[0] = col[0] * k, rgb[1] = col[1] * k, rgb[2] = col[2] * k;
  *h = r > 0.97f ? -0.5f : 0;
}
t3_texture *ck_tex_chip_face(int n, uint32_t rgb) {
  chip_user u = { rgb };
  ck_surface s = paint(n, chip_face, &u, 0);
  s.color->wrap_s = s.color->wrap_t = T3_CLAMP_TO_EDGE;
  return s.color;
}
static void chip_rim(float u, float v, int n, float rgb[3], float *h, void *user) {
  (void)n;
  uint32_t c = ((chip_user *)user)->rgb;
  float base[3] = { lin(c, 16), lin(c, 8), lin(c, 0) };
  bool insert = fmodf(u * 6, 1.0f) < 0.5f && v > 0.12f && v < 0.88f;
  float k = 0.95f;
  if (v < 0.07f || v > 0.93f) k = 0.45f; /* the seam between two chips */
  if (insert) rgb[0] = 0.84f * k, rgb[1] = 0.82f * k, rgb[2] = 0.78f * k;
  else rgb[0] = base[0] * k, rgb[1] = base[1] * k, rgb[2] = base[2] * k;
  *h = 0;
}
t3_texture *ck_tex_chip_rim(int n, uint32_t rgb) {
  chip_user u = { rgb };
  return paint(n, chip_rim, &u, 0).color;
}

static void deck_edge(float u, float v, int n, float rgb[3], float *h, void *user) {
  (void)user, (void)u;
  int layer = (int)floorf(v * (float)n / 2);
  float k = 0.80f + 0.16f * rnd2(layer, 0, 71u);
  if (((int)floorf(v * (float)n)) % 2 == 0) k *= 0.82f;
  rgb[0] = 0.92f * k, rgb[1] = 0.90f * k, rgb[2] = 0.84f * k;
  *h = 0;
}
t3_texture *ck_tex_deck_edge(int n) { return paint(n, deck_edge, NULL, 0).color; }
