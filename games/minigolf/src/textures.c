/* textures.c: the course's surfaces, painted by code at load. Every map tiles (the noise is periodic), albedo is
 * sRGB, normals are tangent space (+Y up, OpenGL convention), roughness sits in green as r187 reads it. */
#include "textures.h"

#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define PI 3.14159265358979f

/* ── periodic value noise ── */
static uint32_t hash3(int x, int y, int s) {
  uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + (uint32_t)s * 2246822519u;
  h = (h ^ (h >> 13)) * 1274126177u;
  return h ^ (h >> 16);
}
static float rnd(int x, int y, int s) { return (float)(hash3(x, y, s) & 0xffffff) / 16777215.0f; }
static float smooth(float t) { return t * t * (3 - 2 * t); }
/* value noise on a grid of `period` cells, wrapping */
static float vnoise(float x, float y, int period, int seed) {
  int x0 = (int)floorf(x), y0 = (int)floorf(y);
  float fx = smooth(x - (float)x0), fy = smooth(y - (float)y0);
  int a = ((x0 % period) + period) % period, b = ((y0 % period) + period) % period;
  int a1 = (a + 1) % period, b1 = (b + 1) % period;
  float v00 = rnd(a, b, seed), v10 = rnd(a1, b, seed), v01 = rnd(a, b1, seed), v11 = rnd(a1, b1, seed);
  return (v00 + (v10 - v00) * fx) + ((v01 + (v11 - v01) * fx) - (v00 + (v10 - v00) * fx)) * fy;
}
/* fBm over [0,1)^2 that tiles: octave o has base_period << o cells */
static float fbm(float u, float v, int base, int oct, int seed) {
  float s = 0, a = 0.5f, n = 0;
  for (int o = 0; o < oct; o++) {
    int p = base << o;
    s += a * vnoise(u * (float)p, v * (float)p, p, seed + o * 31);
    n += a;
    a *= 0.5f;
  }
  return s / n;
}

static uint8_t u8(float v) { return (uint8_t)(v <= 0 ? 0 : v >= 1 ? 255 : (int)(v * 255.0f + 0.5f)); }

typedef struct { int w, h; float *hgt; uint8_t *alb, *rgh; } canvas;
static canvas cv_new(int w, int h) {
  canvas c = { w, h, calloc((size_t)w * h, sizeof(float)), calloc((size_t)w * h * 4, 1), calloc((size_t)w * h * 4, 1) };
  if (!c.hgt || !c.alb || !c.rgh) abort();
  return c;
}
static void cv_free(canvas *c) { free(c->hgt), free(c->alb), free(c->rgh); }
static void put(canvas *c, int x, int y, float r, float g, float b, float h, float rough) {
  size_t i = (size_t)y * c->w + x;
  c->alb[i * 4] = u8(r), c->alb[i * 4 + 1] = u8(g), c->alb[i * 4 + 2] = u8(b), c->alb[i * 4 + 3] = 255;
  c->hgt[i] = h;
  c->rgh[i * 4] = 0, c->rgh[i * 4 + 1] = u8(rough), c->rgh[i * 4 + 2] = 0, c->rgh[i * 4 + 3] = 255;
}

static t3_texture *tex(int w, int h, const uint8_t *px, bool srgb) {
  t3_texture *t = t3_texture_new(w, h, px);
  t->wrap_s = t->wrap_t = T3_REPEAT;
  t->anisotropy = 8;
  t->color_space = srgb ? T3_SRGB_COLOR_SPACE : T3_NO_COLOR_SPACE;
  return t;
}
/* normals from the height field (wrapping), `k` = height units per texel of slope */
static t3_texture *normals_of(const canvas *c, float k) {
  uint8_t *n = malloc((size_t)c->w * c->h * 4);
  if (!n) abort();
  for (int y = 0; y < c->h; y++)
    for (int x = 0; x < c->w; x++) {
      int xl = (x + c->w - 1) % c->w, xr = (x + 1) % c->w, yu = (y + c->h - 1) % c->h, yd = (y + 1) % c->h;
      float dx = (c->hgt[y * c->w + xr] - c->hgt[y * c->w + xl]) * k;
      float dy = (c->hgt[yd * c->w + x] - c->hgt[yu * c->w + x]) * k;
      float nx = -dx, ny = dy, nz = 1;
      float l = sqrtf(nx * nx + ny * ny + nz * nz);
      size_t i = ((size_t)y * c->w + x) * 4;
      n[i] = u8(nx / l * 0.5f + 0.5f), n[i + 1] = u8(ny / l * 0.5f + 0.5f), n[i + 2] = u8(nz / l * 0.5f + 0.5f), n[i + 3] = 255;
    }
  t3_texture *t = tex(c->w, c->h, n, false);
  free(n);
  return t;
}
static mg_surface finish(canvas *c, float nk) {
  mg_surface s = { tex(c->w, c->h, c->alb, true), normals_of(c, nk), tex(c->w, c->h, c->rgh, false) };
  cv_free(c);
  return s;
}

/* ── the carpet: dense short fibres, a faint nap and the mottle of wear ── */
static void carpet(canvas *c, float r0, float g0, float b0, int seed, float (*pattern)(float u, float v)) {
  for (int y = 0; y < c->h; y++)
    for (int x = 0; x < c->w; x++) {
      float u = (float)x / c->w, v = (float)y / c->h;
      float fib = rnd(x, y, seed) * 0.6f + rnd(x / 2, y / 2, seed + 1) * 0.4f; /* each tuft */
      float nap = fbm(u, v, 8, 4, seed + 7);                                 /* the nap, brushed one way */
      float wear = fbm(u, v, 3, 3, seed + 11);
      float p = pattern ? pattern(u, v) : 0;
      float k = 0.80f + 0.30f * fib + 0.22f * (nap - 0.5f) + 0.16f * (wear - 0.5f) - 0.16f * p;
      put(c, x, y, r0 * k, g0 * k * (1 + 0.04f * (fib - 0.5f)), b0 * k, fib * 0.8f + nap * 0.6f - p * 0.5f, 0.92f + 0.06f * fib);
    }
}
static float chevrons(float u, float v) {
  /* chevrons pointing toward +u (the push direction): rows of V's across v */
  float w = fmodf(v * 4.0f, 1.0f);
  float tri = fabsf(w - 0.5f) * 2.0f; /* 0 at the V's middle */
  float d = fmodf(u * 4.0f + tri * 0.5f + 1.0f, 1.0f);
  float band = d < 0.34f ? 1.0f : 0.0f;
  float edge = fminf(1, fminf(d, fabsf(0.34f - d)) * 40.0f);
  return band * edge;
}

/* ── hardwood: grain along u, growth rings, a few knots; oiled ── */
static void timber(canvas *c) {
  for (int y = 0; y < c->h; y++)
    for (int x = 0; x < c->w; x++) {
      float u = (float)x / c->w, v = (float)y / c->h;
      float warp = fbm(u * 0.25f, v, 2, 3, 41) * 3.0f;
      float ring = sinf((v * 9.0f + warp) * 2 * PI);
      float streak = fbm(u, v * 0.0625f * 16, 1, 1, 0) * 0 + rnd(0, y, 43) * 0.5f + fbm(u * 0.5f, v, 1, 4, 47) * 0.5f;
      float fine = rnd(x / 6, y, 45);
      float k = 0.72f + 0.12f * ring + 0.14f * (streak - 0.5f) + 0.05f * (fine - 0.5f);
      put(c, x, y, 0.46f * k, 0.27f * k, 0.14f * k, ring * 0.3f + fine * 0.4f, 0.42f + 0.12f * fine + 0.06f * (1 - ring));
    }
}

/* ── sandstone blocks in courses, mortar joints ── */
static void stone(canvas *c, bool flags) {
  for (int y = 0; y < c->h; y++)
    for (int x = 0; x < c->w; x++) {
      float u = (float)x / c->w, v = (float)y / c->h;
      int rows = flags ? 3 : 4;
      float rv = v * rows;
      int row = (int)rv;
      float off = (row % 2) ? 0.5f : 0.0f;
      float cols = flags ? 3.0f : 2.0f;
      float ru = fmodf(u * cols + off + rnd(row, 0, 53) * 0.3f, cols) ;
      int col = (int)ru;
      float fu = ru - (float)col, fv = rv - (float)row;
      float joint = fminf(fminf(fu, 1 - fu) * 6.0f * (flags ? 0.6f : 1.0f), fminf(fv, 1 - fv) * 3.0f);
      joint = fminf(1, joint * 6.0f);
      float tone = rnd(col + row * 7, row, 57);
      float grit = rnd(x, y, 59), cloud = fbm(u, v, 6, 4, 61);
      float k = 0.78f + 0.16f * (tone - 0.5f) + 0.14f * (cloud - 0.5f) + 0.08f * (grit - 0.5f);
      float r = 0.80f * k, g = 0.66f * k, b = 0.48f * k;
      if (flags) r = 0.66f * k, g = 0.62f * k, b = 0.56f * k;
      float mr = 0.42f, mg = 0.40f, mb = 0.36f;
      float j = joint;
      put(c, x, y, mr + (r - mr) * j, mg + (g - mg) * j, mb + (b - mb) * j, j * (0.8f + 0.2f * cloud) + grit * 0.08f,
          0.86f - 0.05f * j + 0.06f * grit);
    }
}

static void sand(canvas *c) {
  for (int y = 0; y < c->h; y++)
    for (int x = 0; x < c->w; x++) {
      float u = (float)x / c->w, v = (float)y / c->h;
      float g = rnd(x, y, 71), g2 = rnd(x / 2, y / 2, 73), ripple = fbm(u, v, 4, 3, 77);
      float k = 0.86f + 0.14f * (g - 0.5f) + 0.10f * (g2 - 0.5f) + 0.08f * (ripple - 0.5f);
      float dark = g > 0.97f ? 0.6f : 1.0f;
      put(c, x, y, 0.86f * k * dark, 0.76f * k * dark, 0.56f * k * dark, g * 0.5f + g2 * 0.5f + ripple, 0.97f);
    }
}

static void bark(canvas *c) {
  for (int y = 0; y < c->h; y++)
    for (int x = 0; x < c->w; x++) {
      float u = (float)x / c->w, v = (float)y / c->h;
      float ridge = fbm(u, v * 0.25f, 8, 4, 81);
      float crack = fabsf(sinf((u * 10 + fbm(u, v, 2, 3, 83) * 2) * PI));
      float k = 0.5f + 0.4f * ridge * crack;
      put(c, x, y, 0.36f * k, 0.30f * k, 0.24f * k, ridge * crack, 0.95f);
    }
}

static void soil(canvas *c) {
  for (int y = 0; y < c->h; y++)
    for (int x = 0; x < c->w; x++) {
      float u = (float)x / c->w, v = (float)y / c->h;
      float g = rnd(x, y, 91), clump = fbm(u, v, 6, 4, 93);
      float k = 0.6f + 0.3f * clump + 0.2f * (g - 0.5f);
      put(c, x, y, 0.24f * k, 0.17f * k, 0.11f * k, clump + g * 0.3f, 0.97f);
    }
}


/* ── the lawn: fine blades in every direction, a little clover, thatch showing between ── */
static void lawn(canvas *c) {
  for (int y = 0; y < c->h; y++)
    for (int x = 0; x < c->w; x++) {
      float u = (float)x / c->w, v = (float)y / c->h;
      float blade = rnd(x, y / 3, 111) * 0.6f + rnd(x / 3, y, 113) * 0.4f;
      float patch = fbm(u, v, 4, 4, 115), clover = fbm(u, v, 16, 2, 117);
      float thatch = rnd(x, y, 119) > 0.93f ? 1.0f : 0.0f;
      float k = 0.70f + 0.36f * blade + 0.20f * (patch - 0.5f);
      float r = 0.19f * k, g = 0.40f * k, b = 0.11f * k;
      if (clover > 0.68f) r *= 0.85f, g *= 1.08f, b *= 1.2f;
      if (thatch > 0) r = 0.36f * k, g = 0.32f * k, b = 0.16f * k;
      put(c, x, y, r, g, b, blade * 0.9f + patch * 0.3f, 0.88f + 0.08f * blade);
    }
}

/* ── leaves: small overlapping ovals (a cell noise), each lit across its own dome ── */
static void leaf(canvas *c) {
  const int cells = 24;
  for (int y = 0; y < c->h; y++)
    for (int x = 0; x < c->w; x++) {
      float u = (float)x / c->w * cells, v = (float)y / c->h * cells;
      int cu = (int)floorf(u), cv = (int)floorf(v);
      float best = 9, tone = 0;
      for (int j = -1; j <= 1; j++)
        for (int i = -1; i <= 1; i++) {
          int a = ((cu + i) % cells + cells) % cells, b = ((cv + j) % cells + cells) % cells;
          float px = (float)(cu + i) + rnd(a, b, 121), py = (float)(cv + j) + rnd(a, b, 123);
          float ang = rnd(a, b, 125) * PI;
          float dx = u - px, dy = v - py;
          float ex = dx * cosf(ang) + dy * sinf(ang), ey = -dx * sinf(ang) + dy * cosf(ang);
          float d = ex * ex * 1.0f + ey * ey * 3.2f;
          if (d < best) best = d, tone = rnd(a, b, 127);
        }
      float dome = fmaxf(0, 1 - best * 1.4f);
      float k = 0.55f + 0.35f * dome + 0.18f * (tone - 0.5f);
      put(c, x, y, 0.13f * k, 0.30f * k, 0.08f * k, dome, 0.48f + 0.3f * (1 - dome));
    }
}

/* ── the pond bed: pebbles (cells) in dark silt ── */
static void pebble(canvas *c) {
  const int cells = 14;
  for (int y = 0; y < c->h; y++)
    for (int x = 0; x < c->w; x++) {
      float u = (float)x / c->w * cells, v = (float)y / c->h * cells;
      int cu = (int)floorf(u), cv = (int)floorf(v);
      float d1 = 9, d2 = 9, tone = 0;
      for (int j = -1; j <= 1; j++)
        for (int i = -1; i <= 1; i++) {
          int a = ((cu + i) % cells + cells) % cells, b = ((cv + j) % cells + cells) % cells;
          float dx = u - ((float)(cu + i) + rnd(a, b, 131)), dy = v - ((float)(cv + j) + rnd(a, b, 133));
          float d = dx * dx + dy * dy;
          if (d < d1) d2 = d1, d1 = d, tone = rnd(a, b, 135);
          else if (d < d2) d2 = d;
        }
      float edge = fminf(1, (sqrtf(d2) - sqrtf(d1)) * 5.0f);
      float k = (0.45f + 0.4f * tone) * (0.35f + 0.65f * edge);
      put(c, x, y, 0.50f * k, 0.46f * k, 0.38f * k, edge * (0.6f + 0.4f * tone), 0.5f + 0.4f * (1 - edge));
    }
}

/* ── ripples: two octaves of stretched noise as a height field ── */
static t3_texture *ripples(int n) {
  canvas c = cv_new(n, n);
  for (int y = 0; y < n; y++)
    for (int x = 0; x < n; x++) {
      float u = (float)x / n, v = (float)y / n;
      float h = fbm(u, v, 4, 5, 141) + 0.5f * fbm(u, v, 8, 3, 143);
      c.hgt[y * n + x] = h;
    }
  t3_texture *t = normals_of(&c, 6.0f);
  cv_free(&c);
  return t;
}

/* ── the ball's dimples: ~330 shallow cups spread evenly (a Fibonacci sphere), as a normal map over the sphere's
 * longitude (u) and latitude (v) ── */
static t3_texture *dimples(int w, int h) {
  enum { N = 336 };
  float dx[N], dy[N], dz[N];
  const float ga = PI * (3 - sqrtf(5));
  for (int i = 0; i < N; i++) {
    float y = 1 - (i + 0.5f) * 2.0f / N, r = sqrtf(1 - y * y), th = ga * (float)i;
    dx[i] = cosf(th) * r, dy[i] = y, dz[i] = sinf(th) * r;
  }
  const float dimple_r = 0.105f; /* chord radius of one dimple on the unit sphere */
  uint8_t *px = malloc((size_t)w * h * 4);
  if (!px) abort();
  for (int y = 0; y < h; y++) {
    /* three.js SphereGeometry: v from the top pole (phi 0) to the bottom; u round from -x */
    float phi = PI * ((float)y + 0.5f) / (float)h;
    for (int x = 0; x < w; x++) {
      float theta = 2 * PI * ((float)x + 0.5f) / (float)w;
      float sx = -cosf(theta) * sinf(phi), sy = cosf(phi), sz = sinf(theta) * sinf(phi);
      /* tangent frame of SphereGeometry's uv: T along +u, B along +v (toward the top: flipY'd texture) */
      float tx = sinf(theta), ty = 0, tz = cosf(theta);
      float bx = sy * tz - sz * ty, by = sz * tx - sx * tz, bz = sx * ty - sy * tx; /* N x T */
      float best = 9, bi = -1;
      for (int i = 0; i < N; i++) {
        float ex = sx - dx[i], ey = sy - dy[i], ez = sz - dz[i];
        float d2 = ex * ex + ey * ey + ez * ez;
        if (d2 < best) best = d2, bi = (float)i;
      }
      float nx = 0, ny = 0, nz = 1;
      float d = sqrtf(best);
      if (d < dimple_r && bi >= 0) {
        int i = (int)bi;
        /* the bowl's slope points from the dimple centre outward; steepest near the rim */
        float ex = sx - dx[i], ey = sy - dy[i], ez = sz - dz[i];
        float t = d / dimple_r;
        float slope = 0.9f * t * sqrtf(fmaxf(0, 1 - t * t * 0.85f));
        float l = d > 1e-6f ? 1.0f / d : 0;
        float gu = (ex * tx + ey * ty + ez * tz) * l, gv = (ex * bx + ey * by + ez * bz) * l;
        nx = -gu * slope, ny = -gv * slope, nz = 1;
        float nl = sqrtf(nx * nx + ny * ny + nz * nz);
        nx /= nl, ny /= nl, nz /= nl;
      }
      size_t k = ((size_t)y * w + x) * 4;
      px[k] = u8(nx * 0.5f + 0.5f), px[k + 1] = u8(ny * 0.5f + 0.5f), px[k + 2] = u8(nz * 0.5f + 0.5f), px[k + 3] = 255;
    }
  }
  t3_texture *t = tex(w, h, px, false);
  t->wrap_t = T3_CLAMP_TO_EDGE;
  free(px);
  return t;
}

void mg_textures_build(mg_textures *t) {
  memset(t, 0, sizeof *t);
  canvas c;
  c = cv_new(512, 512), carpet(&c, 0.16f, 0.42f, 0.13f, 3, NULL), t->turf = finish(&c, 1.4f);
  c = cv_new(512, 512), carpet(&c, 0.16f, 0.42f, 0.13f, 3, chevrons), t->chevron = finish(&c, 1.4f);
  c = cv_new(512, 256), timber(&c), t->timber = finish(&c, 1.0f);
  c = cv_new(512, 512), stone(&c, false), t->stone = finish(&c, 2.2f);
  c = cv_new(512, 512), stone(&c, true), t->paving = finish(&c, 2.0f);
  c = cv_new(256, 256), sand(&c), t->sand = finish(&c, 1.2f);
  c = cv_new(256, 256), bark(&c), t->bark = finish(&c, 2.5f);
  c = cv_new(256, 256), soil(&c), t->soil = finish(&c, 2.0f);
  c = cv_new(512, 512), lawn(&c), t->lawn = finish(&c, 1.6f);
  c = cv_new(256, 256), leaf(&c), t->leaf = finish(&c, 3.0f);
  c = cv_new(256, 256), pebble(&c), t->pebble = finish(&c, 3.0f);
  t->ripple = ripples(256);
  t->ball.normal = dimples(1024, 512);
}

/* ── the flag: a cotton pennant, warm red, the hole's number in cream, drawn with round strokes ── */
static const char *const DIGIT[10] = {
  /* strokes on a 4x6 grid, point pairs "x0y0x1y1" */
  "0040404646060600", "10202026", "00404043430303060646", "0040404646060343", "000303434046", "40000003034343464606", "40000006064646434303", "00404016", "00404046460606000343", "43030300004040464606",
};
static void seg(uint8_t *px, int w, int h, float x0, float y0, float x1, float y1, float r) {
  for (int y = 0; y < h; y++)
    for (int x = 0; x < w; x++) {
      float ex = x1 - x0, ey = y1 - y0, l2 = ex * ex + ey * ey;
      float t = l2 > 0 ? fmaxf(0, fminf(1, (((float)x - x0) * ex + ((float)y - y0) * ey) / l2)) : 0;
      float qx = x0 + ex * t - (float)x, qy = y0 + ey * t - (float)y;
      float d = sqrtf(qx * qx + qy * qy);
      float a = fmaxf(0, fminf(1, r - d + 0.5f));
      if (a <= 0) continue;
      size_t k = ((size_t)y * w + x) * 4;
      px[k] = (uint8_t)(px[k] + (u8(0.96f) - px[k]) * a);
      px[k + 1] = (uint8_t)(px[k + 1] + (u8(0.92f) - px[k + 1]) * a);
      px[k + 2] = (uint8_t)(px[k + 2] + (u8(0.80f) - px[k + 2]) * a);
    }
}
t3_texture *mg_flag_texture(int hole) {
  const int w = 256, h = 160;
  uint8_t *px = malloc((size_t)w * h * 4);
  if (!px) abort();
  for (int y = 0; y < h; y++)
    for (int x = 0; x < w; x++) {
      float weave = 0.92f + 0.08f * (float)(((x / 2) + (y / 2)) % 2) + 0.06f * (rnd(x, y, 101) - 0.5f);
      size_t k = ((size_t)y * w + x) * 4;
      px[k] = u8(0.72f * weave), px[k + 1] = u8(0.10f * weave), px[k + 2] = u8(0.08f * weave), px[k + 3] = 255;
    }
  char num[4];
  int n = 0;
  if (hole >= 10) num[n++] = (char)('0' + hole / 10);
  num[n++] = (char)('0' + hole % 10);
  float cw = 52, ch = 96, gap = 24, total = (float)n * cw + (float)(n - 1) * gap;
  float ox = (float)w * 0.5f - total * 0.5f, oy = (float)h * 0.5f - ch * 0.5f;
  for (int d = 0; d < n; d++) {
    const char *s = DIGIT[num[d] - '0'];
    for (size_t i = 0; i + 3 < strlen(s); i += 4) {
      float x0 = ox + (float)(s[i] - '0') * cw / 4, y0 = oy + (float)(s[i + 1] - '0') * ch / 6;
      float x1 = ox + (float)(s[i + 2] - '0') * cw / 4, y1 = oy + (float)(s[i + 3] - '0') * ch / 6;
      seg(px, w, h, x0, y0, x1, y1, 7.5f);
    }
    ox += cw + gap;
  }
  t3_texture *t = t3_texture_new(w, h, px);
  t->color_space = T3_SRGB_COLOR_SPACE;
  free(px);
  return t;
}
