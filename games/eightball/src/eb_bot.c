/* Eight Ball's CPU (eb_bot.h): a port of the original's bot.lua, in doubles and table pixels like the original. */
#include "eb_bot.h"

#include <math.h>

#include "eb_rules.h"

const eb_pt EB_POCKETS[6] = { { -EB_W, -EB_H }, { 0, -EB_H - 4 }, { EB_W, -EB_H }, { -EB_W, EB_H }, { 0, EB_H + 4 }, { EB_W, EB_H } };

static double dist(double ax, double az, double bx, double bz) { return sqrt((bx - ax) * (bx - ax) + (bz - az) * (bz - az)); }

/* is the straight line from a to b clear of every other ball */
static bool path_clear(const eb_bot_ball *balls, int n, double ax, double az, double bx, double bz, int ignore, double r) {
  double dx = bx - ax, dz = bz - az, len = sqrt(dx * dx + dz * dz);
  if (len < 1e-6) return true;
  double ux = dx / len, uz = dz / len;
  for (int i = 0; i < n; i++) {
    const eb_bot_ball *b = &balls[i];
    if (b->pocketed || i == ignore) continue;
    double px = b->x - ax, pz = b->z - az, t = px * ux + pz * uz;
    if (t > 0 && t < len) {
      double cx = ax + ux * t, cz = az + uz * t;
      if (dist(cx, cz, b->x, b->z) < r * 2.02) return false;
    }
  }
  return true;
}

static int bot_group(int num) { return num == 8 ? EB_EIGHT : num <= 7 ? EB_SOLIDS : EB_STRIPES; }
static bool legal_for(int num, int target) { return (target == EB_NONE && num != 8) || bot_group(num) == target; }

eb_bot_shot eb_bot_choose(const eb_bot_ball *balls, int n, eb_pt cue, int target, eb_rng_fn rng, void *u) {
  const double r = EB_BALL_R;
  bool have = false;
  double best_score = 0, best_angle = 0, best_cut = 0, best_len = 0;
  int best_ball = -1;
  for (int i = 0; i < n; i++) {
    const eb_bot_ball *b = &balls[i];
    if (b->pocketed || b->num == 0 || !legal_for(b->num, target)) continue;
    for (int k = 0; k < 6; k++) {
      eb_pt p = EB_POCKETS[k];
      /* the ghost ball: where the cue ball must be at contact to send this ball at the pocket */
      double pdx = p.x - b->x, pdz = p.z - b->z, plen = sqrt(pdx * pdx + pdz * pdz);
      if (plen <= 1e-6) continue;
      double gx = b->x - (pdx / plen) * r * 2, gz = b->z - (pdz / plen) * r * 2;
      double c2g = dist(cue.x, cue.z, gx, gz);
      if (c2g <= r) continue;
      double ax = (gx - cue.x) / c2g, az = (gz - cue.z) / c2g;
      double cut = ax * (pdx / plen) + az * (pdz / plen); /* straight-on is easy, thin is hard */
      if (cut > 0.15 && path_clear(balls, n, cue.x, cue.z, gx, gz, i, r) && path_clear(balls, n, b->x, b->z, p.x, p.z, i, r)) {
        double score = (c2g + plen) / 400 + (1 - cut) * 3; /* lower is better */
        if (!have || score < best_score) {
          have = true, best_score = score, best_ball = b->num, best_angle = atan2(az, ax), best_cut = cut, best_len = c2g + plen;
        }
      }
    }
  }
  eb_bot_shot s = { 0 };
  if (!have) return s;
  /* miss like a person: the error grows with how thin the cut is and how far the whole shot travels */
  double hardness = (1 - best_cut) * 1.6 + best_len / 1600;
  double err = (rng(u) * 2 - 1) * EB_BOT_SKILL * (0.5 + hardness);
  /* enough to reach, more for a long shot, never a wild smash */
  double power = fmin(0.92, 0.34 + best_len / 1700);
  s.angle = best_angle + err, s.power = power, s.target = best_ball, s.ok = true;
  return s;
}

eb_bot_shot eb_bot_safety(const eb_bot_ball *balls, int n, eb_pt cue, int target, eb_rng_fn rng, void *u) {
  int best = -1;
  double best_d = 0;
  for (int i = 0; i < n; i++) {
    const eb_bot_ball *b = &balls[i];
    if (b->pocketed || b->num == 0 || !legal_for(b->num, target)) continue;
    double d = dist(cue.x, cue.z, b->x, b->z);
    if (best < 0 || d < best_d) best_d = d, best = i;
  }
  eb_bot_shot s = { 0 };
  if (best < 0) return s;
  double a = atan2(balls[best].z - cue.z, balls[best].x - cue.x);
  s.angle = a + (rng(u) * 2 - 1) * 0.03, s.power = 0.42, s.target = balls[best].num, s.ok = true;
  return s;
}

eb_pt eb_bot_place(const eb_bot_ball *balls, int n, int target) {
  const double r = EB_BALL_R;
  int cand[16], nc = 0;
  for (int i = 0; i < n && nc < 16; i++) {
    const eb_bot_ball *b = &balls[i];
    if (!b->pocketed && b->num != 0 && legal_for(b->num, target)) cand[nc++] = i;
  }
  eb_pt fallback = { -EB_W * 0.5, 0 };
  if (!nc) return fallback;
  /* a few spots across the table; keep the one with the best clear lines to the candidates */
  static const double XS[4] = { -EB_W * 0.55, -EB_W * 0.2, 0, EB_W * 0.2 }, ZS[3] = { -EB_H * 0.5, 0, EB_H * 0.5 };
  bool have = false;
  double best_score = 0;
  eb_pt best = fallback;
  for (int xi = 0; xi < 4; xi++)
    for (int zi = 0; zi < 3; zi++) {
      double sx = XS[xi], sz = ZS[zi];
      if (!eb_on_table(sx, sz)) continue;
      double score = 0;
      for (int c = 0; c < nc; c++) {
        const eb_bot_ball *b = &balls[cand[c]];
        if (path_clear(balls, n, sx, sz, b->x, b->z, cand[c], r)) score += 1 / (1 + dist(sx, sz, b->x, b->z) / 300);
      }
      if (!have || score > best_score) have = true, best_score = score, best = (eb_pt){ sx, sz };
    }
  return best;
}
