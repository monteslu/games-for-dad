/* bowling's rules, ported from the original Lua game's scoreGame, scoreSheet and endOfBall. */
#include "rules.h"

#include <stdio.h>
#include <string.h>

int bw_score(const int *rs, int n, int frames[10]) {
  int total = 0, i = 0;
  for (int f = 0; f < 10; f++) frames[f] = -1;
  for (int f = 0; f < 10; f++) {
    if (i >= n) break;
    int a = rs[i];
#ifdef BOWLING_RULES_BROKEN
    /* the rules check's control: a strike's bonus forgets its second ball (tests/bowling-rules.mjs must fail) */
    if (a == 10) {
      bool hb = i + 1 < n;
      total += 10 + (hb ? rs[i + 1] : 0);
      frames[f] = hb && i + 2 < n ? total : -1;
      i += 1;
      continue;
    }
#endif
    if (a == 10) { /* strike */
      bool hb = i + 1 < n, hc = i + 2 < n;
      total += 10 + (hb ? rs[i + 1] : 0) + (hc ? rs[i + 2] : 0);
      frames[f] = hb && hc ? total : -1;
      i += 1;
    } else {
      if (i + 1 >= n) break;
      int b = rs[i + 1];
      if (a + b == 10) { /* spare */
        bool hc = i + 2 < n;
        total += 10 + (hc ? rs[i + 2] : 0);
        frames[f] = hc ? total : -1;
      } else {
        total += a + b;
        frames[f] = total;
      }
      i += 2;
    }
  }
  return total;
}

static void mark(char *m, int v) {
  if (v == 10) strcpy(m, "X");
  else if (v == 0) strcpy(m, "-");
  else snprintf(m, 3, "%d", v);
}

void bw_sheet(const int *rs, int n, bw_sheet_frame out[10]) {
  memset(out, 0, sizeof(bw_sheet_frame) * 10);
  for (int f = 0; f < 10; f++) out[f].total = -1;
  int i = 0, total = 0;
  for (int f = 0; f < 10; f++) {
    if (i >= n) break;
    int a = rs[i];
    bw_sheet_frame *e = &out[f];
    if (f < 9) {
      if (a == 10) {
        strcpy(e->marks[0], "X");
        bool hb = i + 1 < n, hc = i + 2 < n;
        total += 10 + (hb ? rs[i + 1] : 0) + (hc ? rs[i + 2] : 0);
        if (hb && hc) e->total = total;
        i += 1;
      } else {
        mark(e->marks[0], a);
        if (i + 1 >= n) break;
        int b = rs[i + 1];
        if (a + b == 10) {
          strcpy(e->marks[1], "/");
          bool hc = i + 2 < n;
          total += 10 + (hc ? rs[i + 2] : 0);
          if (hc) e->total = total;
        } else {
          mark(e->marks[1], b);
          total += a + b;
          e->total = total;
        }
        i += 2;
      }
    } else {
      /* the tenth: three boxes in delivery order; a strike is an X wherever it lands, a spare a / against the ball
       * before it in that pair */
      bool hb = i + 1 < n, hc = i + 2 < n;
      int b = hb ? rs[i + 1] : 0, c = hc ? rs[i + 2] : 0;
      mark(e->marks[0], a);
      if (hb) {
        if (a == 10) mark(e->marks[1], b);
        else if (a + b == 10) strcpy(e->marks[1], "/");
        else mark(e->marks[1], b);
      }
      if (hc) {
        /* after a strike and a short second ball the third closes a spare, even when the second took nothing */
        if (a == 10 && b < 10 && b + c == 10) strcpy(e->marks[2], "/");
        else if (c == 10) strcpy(e->marks[2], "X");
        else mark(e->marks[2], c);
      }
      int needs = (a == 10 || (hb && a + b == 10)) ? 3 : 2;
      int have = 1 + (hb ? 1 : 0) + (hc ? 1 : 0);
      if (have >= needs) {
        total += a + b + c;
        e->total = total;
      }
    }
  }
}

void bw_game_new(bw_game *g) {
  memset(g, 0, sizeof *g);
  g->frame = 1, g->ball = 1, g->standing_at_frame_start = 10;
}

bw_ball_result bw_end_of_ball(bw_game *g, int down) {
  bw_ball_result r = { 0 };
  int knocked = down - (10 - g->standing_at_frame_start);
  if (knocked < 0) knocked = 0;
  r.knocked = knocked;
  if (g->nrolls < BW_MAX_ROLLS) g->rolls[g->nrolls++] = knocked;
  if (knocked == 10 && g->ball == 1) r.strike = true;
  else if (down == 10) {
    /* the whole rack down: a strike on the first ball (handled above), a spare after it; in the tenth a fill ball
     * that clears a fresh rack is a strike too */
    if (g->ball == 1) r.strike = true;
    else if (g->frame == 10 && g->standing_at_frame_start == 10) r.strike = true;
    else r.spare = true;
  }
  if (g->frame == 10) {
    /* the tenth runs on its own rules: a strike or a spare earns fill balls, and the rack is reset for them */
    if (down == 10) r.rack = BW_RACK_NEW, g->standing_at_frame_start = 10;
    else r.rack = BW_RACK_CLEAR_DEADWOOD, g->standing_at_frame_start = 10 - down;
    g->ball++;
    /* has the tenth earned a third ball? its first ball a strike, or its first two a spare. (The original asked
     * whether the last two rolls made ten, which ended the game after a strike and a short second ball, and could
     * read the ninth frame's last ball as part of the tenth.) */
    int first = g->nrolls - (g->ball - 1);
    int t0 = g->rolls[first], t1 = g->ball - 1 >= 2 ? g->rolls[first + 1] : -1;
    bool earned = t0 == 10 || (t1 >= 0 && t0 + t1 == 10);
    if (g->ball > (earned ? 3 : 2)) {
      g->done = true;
      r.rack = BW_RACK_DONE;
    }
  } else if (g->ball == 1 && down < 10) {
    g->ball = 2;
    g->standing_at_frame_start = 10 - down;
    r.rack = BW_RACK_CLEAR_DEADWOOD;
  } else {
    g->frame++;
    g->ball = 1;
    g->standing_at_frame_start = 10;
    r.rack = BW_RACK_NEW;
  }
  return r;
}
