/* bowling's painted surfaces (tex.h). Everything here is procedural: value noise and a few shapes. */
#include "tex.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "bowl.h"

/* the pin's profile (a real pin, 15 in tall and 4.766 in across the belly, divided through) */
const float bw_pin_profile[BW_PIN_PROFILE_N][2] = {
  { 0.000f, 0.426f }, { 0.050f, 0.590f }, { 0.150f, 0.820f }, { 0.225f, 0.948f }, { 0.300f, 1.000f }, { 0.392f, 0.978f },
  { 0.483f, 0.870f }, { 0.575f, 0.640f }, { 0.640f, 0.480f }, { 0.690f, 0.392f }, { 0.740f, 0.400f }, { 0.800f, 0.470f },
  { 0.860f, 0.525f }, { 0.920f, 0.535f }, { 0.966f, 0.440f }, { 1.000f, 0.000f },
};

/* ── noise ─────────────────────────────────────────────────────────────── */

static uint32_t hash3(int x, int y, int z) {
  uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + (uint32_t)z * 2147483647u;
  h = (h ^ (h >> 13)) * 1274126177u;
  return h ^ (h >> 16);
}
static float rnd3(int x, int y, int z) { return (float)(hash3(x, y, z) & 0xffffff) / 16777215.0f; }
static float sm(float t) { return t * t * (3 - 2 * t); }
static float lerp(float a, float b, float t) { return a + (b - a) * t; }
static float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }

static float vnoise3(float x, float y, float z) {
  int ix = (int)floorf(x), iy = (int)floorf(y), iz = (int)floorf(z);
  float fx = sm(x - (float)ix), fy = sm(y - (float)iy), fz = sm(z - (float)iz);
  float a = lerp(lerp(rnd3(ix, iy, iz), rnd3(ix + 1, iy, iz), fx), lerp(rnd3(ix, iy + 1, iz), rnd3(ix + 1, iy + 1, iz), fx), fy);
  float b = lerp(lerp(rnd3(ix, iy, iz + 1), rnd3(ix + 1, iy, iz + 1), fx), lerp(rnd3(ix, iy + 1, iz + 1), rnd3(ix + 1, iy + 1, iz + 1), fx), fy);
  return lerp(a, b, fz);
}
static float fbm3(float x, float y, float z, int oct) {
  float s = 0, a = 0.5f, n = 0;
  for (int i = 0; i < oct; i++) s += a * vnoise3(x, y, z), n += a, x *= 2.03f, y *= 2.03f, z *= 2.03f, a *= 0.5f;
  return s / n;
}

static void put(uint8_t *p, float r, float g, float b) {
  p[0] = (uint8_t)lroundf(clamp01(r) * 255), p[1] = (uint8_t)lroundf(clamp01(g) * 255), p[2] = (uint8_t)lroundf(clamp01(b) * 255), p[3] = 255;
}

/* ── wood ──────────────────────────────────────────────────────────────── */

/* one board's wood at (across 0..1 within the board, along in px), its own seed: streaky grain along the run */
static void wood(float across, float along, int seed, int pine, float *r, float *g, float *b) {
  float base_r = pine ? 0.800f : 0.830f, base_g = pine ? 0.540f : 0.600f, base_b = pine ? 0.300f : 0.380f;
  float tone = (rnd3(seed, 7, pine) - 0.5f) * 0.10f;
  /* the grain: fine lines along the board that wander a little */
  float w = fbm3(across * 3.0f + (float)seed * 1.7f, along * 0.004f, (float)seed, 3);
  float lines = sinf((across * (pine ? 9.0f : 14.0f) + w * 6.0f) * 6.2831853f);
  float grain = pine ? 0.10f * (lines > 0.55f ? 1.0f : 0.0f) + 0.05f * lines : 0.035f * lines;
  float blotch = (fbm3(across * 2 + (float)seed, along * 0.0015f, 3.3f, 3) - 0.5f) * 0.10f;
  float k = 1 + tone + blotch - grain;
  *r = base_r * k, *g = base_g * (k - grain * 0.3f), *b = base_b * (k - grain * 0.6f);
}

static void inlay(float *r, float *g, float *b, float a) {
  /* dark ebony-red inlay over the wood, a: 0..1 */
  *r = lerp(*r, 0.20f, a), *g = lerp(*g, 0.07f, a), *b = lerp(*b, 0.05f, a);
}

/* signed distance to a triangle pointing toward +along (the arrows), in px */
static float tri_mask(float x, float z, float cx, float tip_z, float len, float half_w) {
  if (z > tip_z || z < tip_z - len) return 0;
  float k = (tip_z - z) / len; /* 0 at the tip, 1 at the base */
  float hw = half_w * k;
  float d = hw - fabsf(x - cx);
  return clamp01(d / 1.2f + 0.5f) * clamp01((tip_z - z) / 1.2f) * clamp01((z - (tip_z - len)) / 1.2f);
}

uint8_t *bw_tex_lane(void) {
  const int W = BW_LANE_TEX_W, H = BW_LANE_TEX_H;
  uint8_t *px = malloc((size_t)W * H * 4);
  const float run = BW_LANE_LEN - BW_FOUL_Z;            /* px of lane the texture covers */
  const float board = BW_LANE_W / 39.0f;
  const float ft = (BW_PIN_ROW_Z - BW_FOUL_Z) / 60.0f;  /* this lane's foot along the run (it is 60 ft to the head pin) */
  for (int row = 0; row < H; row++) {
    float along = ((float)row + 0.5f) / (float)H * run; /* px past the foul line */
    for (int col = 0; col < W; col++) {
      float x = ((float)col + 0.5f) / (float)W * BW_LANE_W - BW_LANE_W * 0.5f;
      int bi = (int)((x + BW_LANE_W * 0.5f) / board);
      if (bi > 38) bi = 38;
      float across = (x + BW_LANE_W * 0.5f) / board - (float)bi;
      /* maple to 16 ft and from the deck on, pine between */
      int pine = along > 16.5f * ft && along < (BW_PIN_ROW_Z - BW_FOUL_Z) - 2.5f * ft;
      /* end joints: each board in lengths, staggered */
      float seg_len = pine ? 9 * ft : 5 * ft;
      float off = rnd3(bi, 3, pine) * seg_len;
      int seg = (int)floorf((along + off) / seg_len);
      float r, g, b;
      wood(across, along + (float)seg * 311.0f, bi * 131 + seg * 17, pine, &r, &g, &b);
      /* the seams between boards and the end joints */
      float seam = fminf(across, 1 - across) * board;   /* px to the nearest board edge */
      float dj = fabsf(fmodf(along + off, seg_len));
      dj = fminf(dj, seg_len - dj);
      float dark = 0.22f * clamp01(1.0f - seam / 0.55f) + 0.16f * clamp01(1.0f - dj / 0.7f);
      r *= 1 - dark, g *= 1 - dark * 1.05f, b *= 1 - dark * 1.1f;
      /* the dots at 7 ft: boards 3, 5, 8, 11, 14 from each side */
      static const int dots[] = { 3, 5, 8, 11, 14 };
      for (int i = 0; i < 5; i++)
        for (int s = 0; s < 2; s++) {
          float bx = s ? BW_LANE_W * 0.5f - ((float)dots[i] - 0.5f) * board : -BW_LANE_W * 0.5f + ((float)dots[i] - 0.5f) * board;
          float d = sqrtf((x - bx) * (x - bx) + (along - 7 * ft) * (along - 7 * ft) * 0.6f);
          inlay(&r, &g, &b, clamp01((4.2f - d) / 1.0f));
        }
      /* the seven arrows, boards 5 to 35 by fives, in a chevron (the middle one furthest down the lane) */
      for (int i = 0; i < 7; i++) {
        float bx = -BW_LANE_W * 0.5f + ((float)(5 + 5 * i) - 0.5f) * board;
        float tip = (12.5f + 1.0f * (float)(3 - abs(i - 3))) * ft + 28;
        inlay(&r, &g, &b, tri_mask(x, along, bx, tip, 64, board * 0.85f) * 0.92f);
      }
      /* the pin spots on the deck: a dark ring round each spot */
      for (int i = 0; i < 10; i++) {
        float sx, sz;
        bw_pin_spot(i, &sx, &sz);
        float d = sqrtf((x - sx) * (x - sx) + (along - (sz - BW_FOUL_Z)) * (along - (sz - BW_FOUL_Z)));
        inlay(&r, &g, &b, clamp01((BW_PIN_R * 0.55f - fabsf(d - BW_PIN_R * 0.42f)) / 1.0f) * 0.75f);
      }
      put(&px[((size_t)row * W + col) * 4], r, g, b);
    }
  }
  return px;
}

uint8_t *bw_tex_approach(void) {
  const int W = BW_APPROACH_TEX_W, H = BW_APPROACH_TEX_H;
  uint8_t *px = malloc((size_t)W * H * 4);
  const float half = BW_LANE_W * 0.5f + 156.0f; /* the approach runs under the gutters and the capping */
  const float len = BW_FOUL_Z - (-880.0f);
  const float board = BW_LANE_W / 39.0f;
  const float ft = (BW_PIN_ROW_Z - BW_FOUL_Z) / 60.0f;
  for (int row = 0; row < H; row++) {
    float back = (1 - ((float)row + 0.5f) / (float)H) * len; /* px behind the foul line */
    for (int col = 0; col < W; col++) {
      float x = ((float)col + 0.5f) / (float)W * half * 2 - half;
      float fb = (x + half) / board;
      int bi = (int)floorf(fb);
      float across = fb - (float)bi;
      float seg_len = 7 * ft, off = rnd3(bi, 9, 1) * seg_len;
      int seg = (int)floorf((back + off) / seg_len);
      float r, g, b;
      wood(across, back + (float)seg * 517.0f, bi * 71 + seg * 29 + 5000, 0, &r, &g, &b);
      r = r * 1.02f, g = g * 1.03f, b = b * 1.04f; /* the approach is a paler maple */
      float seam = fminf(across, 1 - across) * board;
      float dj = fabsf(fmodf(back + off, seg_len));
      dj = fminf(dj, seg_len - dj);
      float dark = 0.2f * clamp01(1.0f - seam / 0.55f) + 0.14f * clamp01(1.0f - dj / 0.7f);
      r *= 1 - dark, g *= 1 - dark * 1.05f, b *= 1 - dark * 1.1f;
      /* two rows of dots, at 12 and 15 ft behind the line (scaled to this approach) */
      static const int dots[] = { 3, 5, 8, 11, 14, 20 };
      for (int rr = 0; rr < 2; rr++) {
        float dz = rr ? 0.72f * len : 0.48f * len;
        for (int i = 0; i < 6; i++)
          for (int s = 0; s < 2; s++) {
            if (dots[i] == 20 && s) continue;
            float bx = s ? BW_LANE_W * 0.5f - ((float)dots[i] - 0.5f) * board : -BW_LANE_W * 0.5f + ((float)dots[i] - 0.5f) * board;
            float d = sqrtf((x - bx) * (x - bx) + (back - dz) * (back - dz));
            inlay(&r, &g, &b, clamp01((5.0f - d) / 1.0f));
          }
      }
      /* the foul line: a dark band across the whole approach, at its far end */
      if (back < 9.0f) inlay(&r, &g, &b, clamp01((9.0f - back) / 1.0f) * clamp01(back / 1.0f + 0.2f) * 0.95f);
      put(&px[((size_t)row * W + col) * 4], r, g, b);
    }
  }
  return px;
}

/* ── the ball ──────────────────────────────────────────────────────────── */

uint8_t *bw_tex_ball(int style) {
  const int W = BW_BALL_TEX_W, H = BW_BALL_TEX_H;
  uint8_t *px = malloc((size_t)W * H * 4);
  /* three colours: the shell, the swirl and the pearl veins */
  static const float C[5][3][3] = {
    { { 0.03f, 0.06f, 0.30f }, { 0.36f, 0.10f, 0.62f }, { 0.55f, 0.75f, 1.00f } }, /* cobalt, violet, ice */
    { { 0.30f, 0.02f, 0.03f }, { 0.04f, 0.03f, 0.03f }, { 0.95f, 0.45f, 0.20f } }, /* red, black, flame */
    { { 0.02f, 0.22f, 0.12f }, { 0.01f, 0.06f, 0.05f }, { 0.55f, 0.95f, 0.60f } }, /* green */
    { { 0.45f, 0.22f, 0.02f }, { 0.20f, 0.05f, 0.02f }, { 1.00f, 0.85f, 0.45f } }, /* amber */
    { { 0.02f, 0.25f, 0.30f }, { 0.12f, 0.04f, 0.20f }, { 0.65f, 0.95f, 1.00f } }, /* teal */
  };
  const float (*c)[3] = C[style % 5];
  /* the finger holes: a thumb and two fingers, round the equator at u = 0.25 */
  float hole[3][3];
  const float hs[3][2] = { { 0.25f, 0.5f + 0.10f }, { 0.25f - 0.030f, 0.5f - 0.035f }, { 0.25f + 0.030f, 0.5f - 0.035f } };
  for (int i = 0; i < 3; i++) {
    float lon = hs[i][0] * 6.2831853f, lat = (hs[i][1] - 0.5f) * 3.14159265f;
    hole[i][0] = cosf(lat) * cosf(lon), hole[i][1] = sinf(lat), hole[i][2] = cosf(lat) * sinf(lon);
  }
  const float hr[3] = { 0.150f, 0.118f, 0.118f }; /* angular radii */
  for (int row = 0; row < H; row++) {
    float lat = (0.5f - ((float)row + 0.5f) / (float)H) * 3.14159265f;
    for (int col = 0; col < W; col++) {
      float lon = ((float)col + 0.5f) / (float)W * 6.2831853f;
      float p[3] = { cosf(lat) * cosf(lon), sinf(lat), cosf(lat) * sinf(lon) };
      /* swirls: a domain warped noise on the sphere (no seam) */
      float s = 2.2f + (float)style * 3.1f;
      float wx = fbm3(p[0] * 1.6f + s, p[1] * 1.6f, p[2] * 1.6f, 4), wy = fbm3(p[0] * 1.6f, p[1] * 1.6f + s, p[2] * 1.6f - 2, 4);
      float n = fbm3(p[0] * 2.2f + wx * 3.2f, p[1] * 2.2f + wy * 3.2f, p[2] * 2.2f + s, 5);
      float band = 0.5f + 0.5f * sinf(n * 18.0f);
      float vein = powf(clamp01(1 - fabsf(sinf(n * 31.0f + wx * 4))), 18.0f);
      float r = lerp(c[0][0], c[1][0], band), g = lerp(c[0][1], c[1][1], band), b = lerp(c[0][2], c[1][2], band);
      r = lerp(r, c[2][0], vein * 0.55f), g = lerp(g, c[2][1], vein * 0.55f), b = lerp(b, c[2][2], vein * 0.55f);
      /* sparkle flecks in the shell */
      if (rnd3(col, row, style) > 0.9985f) r += 0.25f, g += 0.25f, b += 0.3f;
      for (int i = 0; i < 3; i++) {
        float d = acosf(fminf(1, p[0] * hole[i][0] + p[1] * hole[i][1] + p[2] * hole[i][2]));
        if (d < hr[i]) {
          float k = d / hr[i];
          float depth = k < 0.78f ? 0.04f : lerp(0.04f, 0.35f, (k - 0.78f) / 0.22f); /* a dark well, a lit bevel */
          r = 0.02f + depth * 0.6f, g = 0.02f + depth * 0.55f, b = 0.025f + depth * 0.6f;
        }
      }
      put(&px[((size_t)row * W + col) * 4], r, g, b);
    }
  }
  return px;
}

/* ── the pin ───────────────────────────────────────────────────────────── */

uint8_t *bw_tex_pin(bool control_low) {
  const int W = BW_PIN_TEX_W, H = BW_PIN_TEX_H;
  uint8_t *px = malloc((size_t)W * H * 4);
  for (int row = 0; row < H; row++) {
    /* row 0 is the top of the picture, which the lathe's v puts at the crown (read the other way up, the stripes
     * land round the belly: the control) */
    float h = 1 - ((float)row + 0.5f) / (float)H;
    if (control_low) h = 1 - h;
    for (int col = 0; col < W; col++) {
      float r = 0.955f, g = 0.950f, b = 0.925f;
      /* a faint wear toward the base */
      float wear = clamp01((0.06f - h) / 0.06f) * 0.10f;
      r -= wear, g -= wear, b -= wear * 0.8f;
      float in = 0;
      for (int s = 0; s < 2; s++) {
        float a0 = s ? BW_PIN_STRIPE_B0 : BW_PIN_STRIPE_A0, a1 = s ? BW_PIN_STRIPE_B1 : BW_PIN_STRIPE_A1;
        float d = fminf(h - a0, a1 - h) * (float)H;
        in = fmaxf(in, clamp01(d + 0.5f));
      }
      r = lerp(r, 0.78f, in), g = lerp(g, 0.07f, in), b = lerp(b, 0.10f, in);
      put(&px[((size_t)row * W + col) * 4], r, g, b);
    }
  }
  return px;
}

/* ── the room ──────────────────────────────────────────────────────────── */

uint8_t *bw_tex_carpet(void) {
  const int N = BW_CARPET_TEX;
  uint8_t *px = malloc((size_t)N * N * 4);
  for (int y = 0; y < N; y++)
    for (int x = 0; x < N; x++) {
      float u = (float)x / N, v = (float)y / N;
      float fib = fbm3(u * 64, v * 64, 1, 2);
      float r = 0.050f + fib * 0.03f, g = 0.040f + fib * 0.025f, b = 0.090f + fib * 0.04f;
      /* a scatter of small shapes: rings and sticks in muted colours, tiling (the grid wraps) */
      int cx = x / 32, cy = y / 32;
      for (int dy = -1; dy <= 1; dy++)
        for (int dx = -1; dx <= 1; dx++) {
          int gx = (cx + dx + 8) % 8, gy = (cy + dy + 8) % 8;
          float ox = (float)((cx + dx) * 32) + 6 + rnd3(gx, gy, 1) * 20, oy = (float)((cy + dy) * 32) + 6 + rnd3(gx, gy, 2) * 20;
          float d = sqrtf(((float)x - ox) * ((float)x - ox) + ((float)y - oy) * ((float)y - oy));
          int kind = (int)(rnd3(gx, gy, 3) * 3);
          static const float pal[3][3] = { { 0.55f, 0.20f, 0.35f }, { 0.15f, 0.40f, 0.55f }, { 0.60f, 0.45f, 0.15f } };
          float a = kind == 0 ? clamp01(1.5f - fabsf(d - 4.5f)) : kind == 1 ? clamp01(3.2f - d) : 0;
          if (kind == 2) {
            float ang = rnd3(gx, gy, 4) * 3.14159f, ddx = (float)x - ox, ddy = (float)y - oy;
            float along = ddx * cosf(ang) + ddy * sinf(ang), acr = -ddx * sinf(ang) + ddy * cosf(ang);
            a = clamp01(1.2f - fabsf(acr)) * clamp01(6 - fabsf(along));
          }
          const float *pc = pal[(int)(rnd3(gx, gy, 5) * 3) % 3];
          r = lerp(r, pc[0] * 0.55f, a * 0.8f), g = lerp(g, pc[1] * 0.55f, a * 0.8f), b = lerp(b, pc[2] * 0.55f, a * 0.8f);
        }
      put(&px[((size_t)y * N + x) * 4], r, g, b);
    }
  return px;
}

uint8_t *bw_tex_panel(int style) {
  const int W = BW_PANEL_TEX_W, H = BW_PANEL_TEX_H;
  uint8_t *px = malloc((size_t)W * H * 4);
  static const float C[3][2][3] = { { { 0.10f, 0.04f, 0.22f }, { 0.95f, 0.55f, 0.20f } },
                                    { { 0.02f, 0.10f, 0.22f }, { 0.35f, 0.80f, 1.00f } },
                                    { { 0.16f, 0.03f, 0.08f }, { 1.00f, 0.75f, 0.35f } } };
  const float (*c)[3] = C[style % 3];
  for (int y = 0; y < H; y++)
    for (int x = 0; x < W; x++) {
      float u = (float)x / W, v = (float)y / H;
      float r = c[0][0] * (0.6f + 0.6f * v), g = c[0][1] * (0.6f + 0.6f * v), b = c[0][2] * (0.6f + 0.6f * v);
      /* sweeping arcs, like a ball's line curving into the pocket */
      float a = 0;
      for (int k = 0; k < 4; k++) {
        float cx = 0.2f + 0.2f * (float)k + (float)style * 0.07f, cy = 1.6f + 0.1f * (float)k;
        float d = sqrtf((u - cx) * (u - cx) * 16 + (v - cy) * (v - cy));
        float ring = 1.25f - 0.08f * (float)k;
        a = fmaxf(a, clamp01(1 - fabsf(d - ring) * 70) * (0.4f + 0.15f * (float)k));
      }
      /* a band of stripes along the foot */
      if (v > 0.82f && v < 0.9f) a = fmaxf(a, 0.35f * (fmodf(u * 40, 1) < 0.5f));
      r = lerp(r, c[1][0], a), g = lerp(g, c[1][1], a), b = lerp(b, c[1][2], a);
      put(&px[((size_t)y * W + x) * 4], r, g, b);
    }
  return px;
}

uint8_t *bw_tex_kick(void) {
  /* the kickbacks' panelling: walnut-stained boards running along the deck (v), a dark seam between boards */
  const int W = BW_KICK_TEX_W, H = BW_KICK_TEX_H, BOARDS = 6;
  uint8_t *px = malloc((size_t)W * H * 4);
  for (int y = 0; y < H; y++)
    for (int x = 0; x < W; x++) {
      float u = (float)x / W * BOARDS;
      int board = (int)u;
      float across = u - (float)board, r, g, b;
      wood(across, (float)y * 3.0f, 40 + board, 0, &r, &g, &b);
      float seam = clamp01(1 - fminf(across, 1 - across) * 60);
      put(&px[((size_t)y * W + x) * 4], lerp(r, 0.1f, seam), lerp(g, 0.06f, seam), lerp(b, 0.04f, seam));
    }
  return px;
}

/* ── brushed metal ─────────────────────────────────────────────────────── */

/* fine streaks along v (the brushing runs along the gutter): the tint (grey, near 1), or with rough the roughness in
 * green (three.js reads green) */
uint8_t *bw_tex_brushed(bool rough_map) {
  uint8_t *px = malloc((size_t)BW_BRUSHED_TEX * BW_BRUSHED_TEX * 4);
  for (int y = 0; y < BW_BRUSHED_TEX; y++)
    for (int x = 0; x < BW_BRUSHED_TEX; x++) {
      float u = (float)x / BW_BRUSHED_TEX, v = (float)y / BW_BRUSHED_TEX;
      /* streaks: fine noise across, stretched a long way along; the texture repeats along v, so its ends must meet */
      float s = 0.6f * vnoise3(u * 180.0f, cosf(v * 6.2831853f) * 2.0f, sinf(v * 6.2831853f) * 2.0f) +
                0.4f * vnoise3(u * 61.0f, cosf(v * 6.2831853f) * 1.2f + 9.0f, sinf(v * 6.2831853f) * 1.2f);
      /* the joint between two sections of gutter, once a repeat (about three feet): a dark seam across the channel with
       * a duller edge either side, so the run reads as fitted metal and its long highlights break at each joint */
      float dv = fminf(v, 1 - v) * BW_BRUSHED_TEX; /* texels from the joint */
      float seam = dv < 1.0f ? 1 : dv < 3 ? 0.4f : 0;
      float tint = (0.90f + 0.10f * s) * (1 - 0.6f * seam);
      float rough = 0.40f + 0.14f * s + 0.35f * seam;
      if (rough_map) put(&px[(y * BW_BRUSHED_TEX + x) * 4], 1, rough, 1);
      else put(&px[(y * BW_BRUSHED_TEX + x) * 4], tint, tint, tint);
    }
  return px;
}
