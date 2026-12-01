/* tt_tex: see tt_tex.h. Every painter is deterministic (fixed seeds), so the room is the same on every host. */
#include "tt_tex.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "cartwheel/core.h"

static uint32_t hash2(int x, int y, uint32_t seed)
{
  uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + seed * 2246822519u;
  h = (h ^ (h >> 13)) * 1274126177u;
  return h ^ (h >> 16);
}
static float rnd2(int x, int y, uint32_t seed) { return (float)(hash2(x, y, seed) & 0xffffff) / 16777215.0f; }
static float smooth(float t) { return t * t * (3 - 2 * t); }
static int wrapi(int v, int p) { return p > 0 ? ((v % p) + p) % p : v; }

float tt_noise(float x, float y, int px, int py, uint32_t seed)
{
  int x0 = (int)floorf(x), y0 = (int)floorf(y);
  float fx = smooth(x - (float)x0), fy = smooth(y - (float)y0);
  int xa = wrapi(x0, px), xb = wrapi(x0 + 1, px), ya = wrapi(y0, py), yb = wrapi(y0 + 1, py);
  float a = rnd2(xa, ya, seed), b = rnd2(xb, ya, seed), c = rnd2(xa, yb, seed), d = rnd2(xb, yb, seed);
  return (a + (b - a) * fx) + ((c + (d - c) * fx) - (a + (b - a) * fx)) * fy;
}

float tt_fbm(float x, float y, int px, int py, int oct, uint32_t seed)
{
  float s = 0, amp = 0.5f, norm = 0;
  for (int o = 0; o < oct; o++) {
    s += amp * tt_noise(x, y, px, py, seed + (uint32_t)o * 17u);
    norm += amp;
    x *= 2, y *= 2, px *= 2, py *= 2;
    amp *= 0.5f;
  }
  return s / norm;
}

static uint8_t u8(float v)
{
  v = v < 0 ? 0 : v > 1 ? 1 : v;
  return (uint8_t)lroundf(v * 255.0f);
}
static void rgb_of(uint32_t c, float o[3])
{
  o[0] = (float)((c >> 16) & 255) / 255.0f, o[1] = (float)((c >> 8) & 255) / 255.0f, o[2] = (float)(c & 255) / 255.0f;
}

static t3_texture *make_tex(int n, uint8_t *px, bool srgb)
{
  t3_texture *t = t3_texture_new(n, n, px);
  free(px);
  t->color_space = srgb ? T3_SRGB_COLOR_SPACE : T3_NO_COLOR_SPACE;
  t->anisotropy = 8;
  t->wrap_s = t->wrap_t = T3_REPEAT;
  return t;
}

/* a tangent-space normal map from a height field (tiling), `k` its strength */
static t3_texture *normal_from(const float *h, int n, float k)
{
  uint8_t *px = malloc((size_t)n * (size_t)n * 4);
  for (int y = 0; y < n; y++)
    for (int x = 0; x < n; x++) {
      float l = h[y * n + wrapi(x - 1, n)], r = h[y * n + wrapi(x + 1, n)];
      float u = h[wrapi(y - 1, n) * n + x], d = h[wrapi(y + 1, n) * n + x];
      float nx = (l - r) * k, ny = (d - u) * k, nz = 1;
      float len = sqrtf(nx * nx + ny * ny + nz * nz);
      uint8_t *p = px + 4 * ((size_t)y * (size_t)n + (size_t)x);
      p[0] = u8(nx / len * 0.5f + 0.5f), p[1] = u8(ny / len * 0.5f + 0.5f), p[2] = u8(nz / len * 0.5f + 0.5f), p[3] = 255;
    }
  return make_tex(n, px, false);
}

static t3_texture *rough_from(const float *r, int n)
{
  uint8_t *px = malloc((size_t)n * (size_t)n * 4);
  for (int i = 0; i < n * n; i++) px[4 * i] = 0, px[4 * i + 1] = u8(r[i]), px[4 * i + 2] = 0, px[4 * i + 3] = 255;
  return make_tex(n, px, false);
}

/* baize: a fine woven nap over a gentle mottle; matte everywhere */
tt_surface tt_tex_felt(int n, uint32_t tint)
{
  float base[3];
  rgb_of(tint, base);
  uint8_t *px = malloc((size_t)n * (size_t)n * 4);
  float *h = malloc(sizeof(float) * (size_t)n * (size_t)n);
  for (int y = 0; y < n; y++)
    for (int x = 0; x < n; x++) {
      float u = (float)x / (float)n, v = (float)y / (float)n;
      float mottle = tt_fbm(u * 6, v * 6, 6, 6, 4, 11) - 0.5f;
      float fibre = tt_fbm(u * 96, v * 96, 96, 96, 3, 23) - 0.5f;
      float weave = 0.5f + 0.5f * sinf((float)x * 1.9f) * sinf((float)y * 1.9f);
      float k = 1 + mottle * 0.16f + fibre * 0.22f + (weave - 0.5f) * 0.05f;
      uint8_t *p = px + 4 * ((size_t)y * (size_t)n + (size_t)x);
      for (int c = 0; c < 3; c++) p[c] = u8(base[c] * k);
      p[3] = 255;
      h[y * n + x] = fibre * 0.8f + weave * 0.15f;
    }
  tt_surface s = { make_tex(n, px, true), normal_from(h, n, 1.6f), NULL };
  free(h);
  return s;
}

/* leather: a pebbled grain (cells of a ridged noise), its creases a little darker and rougher */
tt_surface tt_tex_leather(int n, uint32_t tint)
{
  float base[3];
  rgb_of(tint, base);
  uint8_t *px = malloc((size_t)n * (size_t)n * 4);
  float *h = malloc(sizeof(float) * (size_t)n * (size_t)n), *r = malloc(sizeof(float) * (size_t)n * (size_t)n);
  for (int y = 0; y < n; y++)
    for (int x = 0; x < n; x++) {
      float u = (float)x / (float)n, v = (float)y / (float)n;
      float a = tt_fbm(u * 40, v * 40, 40, 40, 3, 5), b = tt_fbm(u * 7, v * 7, 7, 7, 3, 9);
      float ridge = 1 - fabsf(a - 0.5f) * 2; /* 1 on the creases */
      float pebble = powf(ridge, 3);
      float k = 1 - pebble * 0.28f + (b - 0.5f) * 0.25f;
      uint8_t *p = px + 4 * ((size_t)y * (size_t)n + (size_t)x);
      for (int c = 0; c < 3; c++) p[c] = u8(base[c] * k);
      p[3] = 255;
      h[y * n + x] = -pebble;
      r[y * n + x] = 0.38f + pebble * 0.3f + (b - 0.5f) * 0.08f;
    }
  tt_surface s = { make_tex(n, px, true), normal_from(h, n, 2.2f), rough_from(r, n) };
  free(h), free(r);
  return s;
}

/* walnut: long figured grain (along u), dark and warm, with pores */
tt_surface tt_tex_walnut(int n)
{
  static const float DARK[3] = {0.10f, 0.050f, 0.026f}, LIGHT[3] = {0.30f, 0.165f, 0.085f};
  uint8_t *px = malloc((size_t)n * (size_t)n * 4);
  float *h = malloc(sizeof(float) * (size_t)n * (size_t)n), *r = malloc(sizeof(float) * (size_t)n * (size_t)n);
  for (int y = 0; y < n; y++)
    for (int x = 0; x < n; x++) {
      float u = (float)x / (float)n, v = (float)y / (float)n;
      float warp = tt_fbm(u * 3, v * 5, 3, 5, 4, 41);
      float rings = 0.5f + 0.5f * sinf((v * 26 + warp * 6) * 6.2831853f);
      rings = powf(rings, 1.6f);
      float fine = tt_fbm(u * 2, v * 140, 2, 140, 2, 43);
      float pore = tt_noise(u * 220, v * 60, 220, 60, 47) > 0.86f ? 1.0f : 0.0f;
      float t = rings * 0.65f + fine * 0.35f;
      uint8_t *p = px + 4 * ((size_t)y * (size_t)n + (size_t)x);
      for (int c = 0; c < 3; c++) p[c] = u8((DARK[c] + (LIGHT[c] - DARK[c]) * t) * (1 - pore * 0.35f));
      p[3] = 255;
      h[y * n + x] = -pore * 0.5f + fine * 0.2f;
      r[y * n + x] = 0.42f + pore * 0.25f;
    }
  tt_surface s = { make_tex(n, px, true), normal_from(h, n, 1.0f), rough_from(r, n) };
  free(h), free(r);
  return s;
}

/* wallpaper: a deep green damask stripe, a fine gold pinstripe between, printed on paper (matte) */
tt_surface tt_tex_wallpaper(int n)
{
  static const float G0[3] = {0.050f, 0.115f, 0.085f}, G1[3] = {0.075f, 0.160f, 0.115f}, GOLD[3] = {0.42f, 0.32f, 0.14f};
  uint8_t *px = malloc((size_t)n * (size_t)n * 4);
  float *h = malloc(sizeof(float) * (size_t)n * (size_t)n);
  for (int y = 0; y < n; y++)
    for (int x = 0; x < n; x++) {
      float u = (float)x / (float)n, v = (float)y / (float)n;
      /* two stripes a tile, the motif in the wide one: a lozenge of curved petals */
      float su = fmodf(u * 2, 1.0f);
      float col[3];
      bool wide = su > 0.08f && su < 0.92f;
      float mu = (su - 0.5f) * 2.2f, mv = (fmodf(v * 2, 1.0f) - 0.5f) * 2.0f;
      float petal = fabsf(mu) + fabsf(mv) * 0.8f;
      float motif = (petal < 0.62f && petal > 0.40f) || (fabsf(mu) < 0.10f && fabsf(mv) < 0.55f) ||
                    (powf(mu * 1.6f, 2) + powf(mv * 2.6f - 0.0f, 2) < 0.09f);
      float paper = tt_fbm(u * 64, v * 64, 64, 64, 2, 61) - 0.5f;
      for (int c = 0; c < 3; c++) col[c] = (wide ? (motif ? G1[c] : G0[c]) : G0[c] * 0.85f) * (1 + paper * 0.12f);
      if (fabsf(su - 0.04f) < 0.006f || fabsf(su - 0.96f) < 0.006f)
        for (int c = 0; c < 3; c++) col[c] = GOLD[c] * (1 + paper * 0.1f);
      uint8_t *p = px + 4 * ((size_t)y * (size_t)n + (size_t)x);
      for (int c = 0; c < 3; c++) p[c] = u8(col[c]);
      p[3] = 255;
      h[y * n + x] = (wide && motif ? 0.25f : 0) + paper * 0.2f;
    }
  tt_surface s = { make_tex(n, px, true), normal_from(h, n, 1.0f), NULL };
  free(h);
  return s;
}

/* oak floor: four boards a tile, each its own tone and grain, dark seams between, a worn satin finish */
tt_surface tt_tex_floor(int n)
{
  static const float D[3] = {0.16f, 0.090f, 0.045f}, L[3] = {0.36f, 0.215f, 0.11f};
  uint8_t *px = malloc((size_t)n * (size_t)n * 4);
  float *h = malloc(sizeof(float) * (size_t)n * (size_t)n), *r = malloc(sizeof(float) * (size_t)n * (size_t)n);
  for (int y = 0; y < n; y++)
    for (int x = 0; x < n; x++) {
      float u = (float)x / (float)n, v = (float)y / (float)n;
      int board = (int)(u * 4);
      float bu = u * 4 - (float)board;
      float shift = rnd2(board, 0, 71);
      float vv = fmodf(v + shift, 1.0f);
      float end = fabsf(vv - 0.5f) < 0.002f ? 1.0f : 0.0f; /* a butt joint half way */
      float seam = (bu < 0.012f || bu > 0.988f) ? 1.0f : end;
      float grain = tt_fbm(bu * 2 + (float)board * 3, vv * 30, 0, 30, 3, 73 + (uint32_t)board);
      float tone = 0.35f + 0.4f * rnd2(board, (int)(vv * 2), 79) + (grain - 0.5f) * 0.6f;
      uint8_t *p = px + 4 * ((size_t)y * (size_t)n + (size_t)x);
      for (int c = 0; c < 3; c++) p[c] = u8((D[c] + (L[c] - D[c]) * tone) * (1 - seam * 0.7f));
      p[3] = 255;
      h[y * n + x] = -seam + grain * 0.15f;
      r[y * n + x] = 0.5f + seam * 0.3f + (grain - 0.5f) * 0.1f;
    }
  tt_surface s = { make_tex(n, px, true), normal_from(h, n, 2.0f), rough_from(r, n) };
  free(h), free(r);
  return s;
}

/* brushed brass: fine streaks along u */
tt_surface tt_tex_brass(int n)
{
  float *r = malloc(sizeof(float) * (size_t)n * (size_t)n);
  for (int y = 0; y < n; y++)
    for (int x = 0; x < n; x++) {
      float u = (float)x / (float)n, v = (float)y / (float)n;
      r[y * n + x] = 0.28f + (tt_fbm(u * 2, v * 200, 2, 200, 2, 91) - 0.5f) * 0.2f;
    }
  tt_surface s = { NULL, NULL, rough_from(r, n) };
  free(r);
  return s;
}

void tt_tex_repeat(tt_surface *s, float rx, float ry)
{
  t3_texture *t[3] = { s->color, s->normal, s->rough };
  for (int i = 0; i < 3; i++)
    if (t[i]) t[i]->repeat = (t3_vec2){ rx, ry };
}
