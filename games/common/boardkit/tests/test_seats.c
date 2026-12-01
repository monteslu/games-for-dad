/* bk_seat_areas: fewer seats, bigger tableaus (pure math, no window, no GPU).
 *
 * Checks, over a sweep of rooms (wide, tall, square), area shapes, gaps, caps, weights and every arrangement at one
 * to four seats: every area lies inside the room, no two overlap, each keeps its shape (w:h) and its scale is its
 * size over the four-seat size, and the cap holds. A seat never shrinks when seats leave (scale at n-1 >= at n),
 * and in the usual table shapes two seats are clearly bigger than four (at least 1.3 times). A heavier seat (the
 * person against a CPU) gets more room than the others when the row is short of width.
 *
 * A strip under a board that cannot grow taller grows its content by reflowing into a wider shape (shape[k]).
 *
 * CONTROLS that must fail: the four fixed seat slots games used before (each seat in its quadrant whatever the
 * count) fail the "two seats are bigger" check; an area moved onto its neighbour fails the overlap check. */
#include <math.h>
#include <string.h>

#include "boardkit/bk_view.h"
#include "check.h"

static bool inside(const bk_rect *s, const bk_rect *r) {
  const float e = 1e-3f * (s->w + s->h);
  return r->x >= s->x - e && r->y >= s->y - e && r->x + r->w <= s->x + s->w + e && r->y + r->h <= s->y + s->h + e;
}
static bool overlap(const bk_rect *a, const bk_rect *b) {
  const float e = 1e-3f;
  return a->x + e < b->x + b->w && b->x + e < a->x + a->w && a->y + e < b->y + b->h && b->y + e < a->y + a->h;
}
/* every rule an area set must keep; returns the number broken */
static int broken(const bk_seat_layout *L, int n, const bk_seat_area *a) {
  int bad = 0;
  for (int i = 0; i < n; i++) {
    bad += !inside(&L->space, &a[i].r);
    bad += fabsf(a[i].r.w - L->w * a[i].scale) > 1e-3f * L->w * a[i].scale;
    bad += fabsf(a[i].r.h - L->h * a[i].scale) > 1e-3f * L->h * a[i].scale;
    bad += L->max_scale > 0 && a[i].scale > L->max_scale * 1.0001f;
    bad += !(a[i].scale > 0);
    for (int j = 0; j < i; j++) bad += overlap(&a[i].r, &a[j].r);
  }
  return bad;
}
static float smallest(int n, const bk_seat_area *a) {
  float s = 1e9f;
  for (int i = 0; i < n; i++) if (a[i].scale < s) s = a[i].scale;
  return s;
}

int main(void) {
  const bk_rect rooms[] = { { 0, 0, 1920, 1080 }, { 100, 50, 600, 1000 }, { -8, -4, 16, 9 }, { 0, 0, 500, 500 }, { 1400, 120, 500, 900 } };
  const float shapes[][2] = { { 4, 3 }, { 3, 4 }, { 11.6f, 7.4f }, { 420, 140 }, { 1, 1 } };
  const float gaps[] = { 0, 0.02f }; /* times the room's width */
  const float caps[] = { 0, 1.6f };
  int cases = 0, bad = 0, shrank = 0;
  for (size_t r = 0; r < sizeof rooms / sizeof rooms[0]; r++)
    for (size_t sh = 0; sh < sizeof shapes / sizeof shapes[0]; sh++)
      for (size_t g = 0; g < 2; g++)
        for (size_t c = 0; c < 2; c++)
          for (int arr = BK_SEATS_AUTO; arr <= BK_SEATS_COLUMN + 2; arr++)
            for (int wt = 0; wt < 2; wt++) {
              bk_seat_layout L = { .space = rooms[r], .w = shapes[sh][0], .h = shapes[sh][1], .gap = gaps[g] * rooms[r].w,
                                   .max_scale = caps[c], .align_x = 0.5f, .align_y = 0.5f };
              /* arrangements: AUTO, ROW, COLUMN, then cols 2 */
              if (arr <= BK_SEATS_COLUMN) L.arrange = arr; else L.cols = 2;
              if (wt) L.weight[0] = 1.4f;
              /* sizes in room units: the four-seat size is what four seats get in AUTO */
              float prev = 0;
              for (int n = 4; n >= 1; n--) {
                bk_seat_area a[4];
                float s = bk_seat_areas(&L, n, a);
                cases++;
                int b = broken(&L, n, a);
                if (b) { bad += b; printf("     broken: room %zu shape %zu gap %zu cap %zu arr %d wt %d n %d\n", r, sh, g, c, arr, wt, n); }
                if (fabsf(s - smallest(n, a)) > 1e-4f * s) bad++;
                if (s < prev * 0.9999f) { shrank++; printf("     shrank: room %zu shape %zu arr %d n %d: %.3f < %.3f\n", r, sh, arr, n, s, prev); }
                prev = s;
              }
            }
  CHECK(bad == 0, "%d layouts: every area inside its room, none overlapping, its shape kept, the cap held", cases);
  CHECK(shrank == 0, "a seat never shrinks when another seat leaves");

  /* the usual table: the room right of a shared board (a third of a 16:9 screen), seat areas of a player board's shape */
  bk_seat_layout side = { .space = { 1280, 0, 640, 1080 }, .w = 4, .h = 3, .gap = 16, .align_x = 0.5f, .align_y = 0.5f };
  bk_seat_area a4[4], a3[4], a2[4];
  float s4 = bk_seat_areas(&side, 4, a4), s3 = bk_seat_areas(&side, 3, a3), s2 = bk_seat_areas(&side, 2, a2);
  CHECK(s2 >= 1.3f * s4 && s3 > s4, "beside the board: two seats %.0f%% and three %.0f%% of the four-seat size (four %.1f)", 100 * s2 / s4, 100 * s3 / s4, s4);
  /* the whole lower band of the screen under a board: one row */
  bk_seat_layout band = { .space = { 0, 760, 1920, 320 }, .w = 420, .h = 260, .gap = 20, .align_x = 0.5f, .align_y = 0.5f };
  float b4 = bk_seat_areas(&band, 4, a4), b2 = bk_seat_areas(&band, 2, a2);
  CHECK(b2 > b4 && b2 * band.h >= band.space.h * 0.999f, "under the board: two seats %.0f%% of four, as tall as the band", 100 * b2 / b4);
  /* a person's seat with weight 1.5 in a row that is short of width */
  bk_seat_layout pw = { .space = { 0, 0, 1200, 900 }, .w = 4, .h = 3, .gap = 10, .arrange = BK_SEATS_ROW, .weight = { 1.5f }, .align_x = 0.5f, .align_y = 0.5f };
  bk_seat_area ap[4];
  bk_seat_areas(&pw, 2, ap);
  CHECK(ap[0].scale > 1.3f * ap[1].scale && broken(&pw, 2, ap) == 0, "the person's seat (weight 1.5) gets %.2f times the other's size", ap[0].scale / ap[1].scale);
  /* a strip under a board, as tall at two seats as at four: the content grows by taking a wider, flatter shape */
  bk_seat_layout strip = { .space = { 0, 912, 1920, 160 }, .w = 466, .h = 160, .gap = 10, .arrange = BK_SEATS_ROW, .align_x = 0.5f, .align_y = 1,
                           .nshapes = 2, .shape = { { 700, 120 }, { 560, 139 } } };
  bk_seat_area st[4];
  int sbad = 0;
  float st_s[5] = { 0 };
  for (int n = 4; n >= 1; n--) {
    st_s[n] = bk_seat_areas(&strip, n, st);
    for (int i = 0; i < n; i++) {
      float sw = st[i].shape ? strip.shape[st[i].shape - 1].w : strip.w, sh = st[i].shape ? strip.shape[st[i].shape - 1].h : strip.h;
      sbad += !inside(&strip.space, &st[i].r) || st[i].shape != st[0].shape || fabsf(st[i].r.w - sw * st[i].scale) > 1e-3f * sw || fabsf(st[i].r.h - sh * st[i].scale) > 1e-3f * sh;
      for (int j = 0; j < i; j++) sbad += overlap(&st[i].r, &st[j].r);
    }
  }
  bk_seat_areas(&strip, 2, st);
  CHECK(sbad == 0 && st_s[2] >= 1.3f * st_s[4] && st_s[3] > st_s[4] && st[0].shape == 1 && st_s[4] >= 0.999f,
        "a strip under the board: content at two seats %.0f%% and three %.0f%% of four, in the wider shape", 100 * st_s[2] / st_s[4], 100 * st_s[3] / st_s[4]);
  bk_seat_layout none = side;
  CHECK(bk_seat_areas(&none, 0, a4) == 0 && bk_seat_areas(&none, 5, a4) == 0, "no seats or five seats: no layout");

  /* CONTROL: the four fixed slots (quadrants of the room) used at two seats are no bigger than at four */
  bk_seat_area fixed[4];
  for (int i = 0; i < 4; i++) {
    float cw = (side.space.w - side.gap) / 2, ch = (side.space.h - side.gap) / 2;
    float s = fminf(cw / side.w, ch / side.h);
    fixed[i] = (bk_seat_area){ { side.space.x + (i % 2) * (cw + side.gap), side.space.y + (i / 2) * (ch + side.gap), side.w * s, side.h * s }, s };
  }
  CONTROL(!(fixed[0].scale >= 1.3f * s4 && broken(&side, 2, fixed) == 0) && broken(&side, 2, fixed) == 0,
          "fixed four-seat slots at two seats fail the bigger-tableau check");
  /* CONTROL: the same strip with no other shape cannot grow at two seats */
  bk_seat_layout flat = strip;
  flat.nshapes = 0;
  CONTROL(!(bk_seat_areas(&flat, 2, st) >= 1.3f * bk_seat_areas(&flat, 4, st)), "a strip that cannot reflow fails the bigger-content check");
  /* CONTROL: an area moved onto its neighbour is caught */
  bk_seat_area moved[4];
  bk_seat_areas(&side, 3, moved);
  moved[1].r.x = moved[0].r.x + moved[0].r.w * 0.5f, moved[1].r.y = moved[0].r.y + moved[0].r.h * 0.5f;
  CONTROL(broken(&side, 3, moved) > 0, "an area moved onto its neighbour fails the overlap check");
  return DONE("seats");
}
