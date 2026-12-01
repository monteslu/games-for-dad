/* poker_rules_check: replays a trace of an ORIGINAL games-for-dad poker cart (tests/poker-rules/<game>-<seed>.txt,
 * written by tests/poker-rules.mjs from tests/poker-rules-driver.lua) through the C rules and compares every frame.
 *
 *   poker_rules_check <trace.txt>        exit 0 when every frame matches, 1 at the first difference
 *
 * Trace lines:
 *   game <jacks|stud5|stud7|eval> <seed>
 *   i <frame> <buttons> <pointer 0|1> <target>     the raw input from this frame on (buttons: a b left right up down bits)
 *   s <frame> <snapshot>                           the game's state after this frame's update, when it changed
 *   e <hand5> <key> <mask> <strength> <hand5> <compare>    (eval) one hand through evaluate / strength / compare
 *   b <hand7> <key> <mask>                                  (eval) best five of seven
 *
 * POKER_RULES_BREAK (controls that must fail some trace): "wheel" (A-2-3-4-5 is not a straight), "kickers" (ties
 * ignore kickers), "raise" (the dealer never raises), "charge" (a dealer raise charges the player at once),
 * "debounce" (the 9-frame debounce off), "kickfix" (seven card's showdown as the game ships it: all five cards). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../jacksorbetter/src/rules.h"
#include "stud.h"

extern int ck_poker_break;
extern int st_stud_break;
int ck_debounce_break; /* ck_input.c reads it when built with CK_INPUT_BREAK */

static uint32_t hs;
static uint32_t host_random(void *u) {
  (void)u;
  hs = (uint32_t)(((uint64_t)hs * 1103515245u + 12345u) % 2147483648u);
  return hs % 1073741824u + 1;
}

static void card_str(char *o, ck_card c, bool held, bool flying, int up) {
  if (c == CK_NO_CARD) {
    strcpy(o, "--");
    return;
  }
  ck_card_id(c, o);
  if (held) strcat(o, "h");
  if (flying) strcat(o, "f");
  if (up == 1) strcat(o, "u");
}
static void line_str(char *o, const char *s) {
  if (!s || !s[0]) {
    strcpy(o, "-");
    return;
  }
  for (; *s; s++) *o++ = *s == ' ' ? '_' : *s;
  *o = 0;
}
static void mask_str(char *o, uint8_t m, int n) {
  for (int i = 0; i < n; i++) o[i] = (m >> i) & 1 ? '1' : '0';
  o[n] = 0;
}

static const char *const JB_STATES[] = { "idle", "dealing", "holding", "drawing", "result" };
static const char *const ST_STATES[] = { "idle", "dealing", "decide", "dealer_act", "street_deal", "showdown", "showdown_run", "result" };
static const char *const MOODS[] = { "-", "win", "loss" };
static const char *const FACES[] = { "normal", "smirk", "angry" };

static void snap_jb(const jb_game *g, char *o) {
  char cs[5][8], rt[64], rl[64], rm[8];
  for (int i = 0; i < 5; i++) card_str(cs[i], g->hand[i].card, g->hand[i].held, g->hand[i].flying, 0);
  jb_result_text(g, rt, sizeof rt);
  line_str(rl, rt);
  if (g->have_result) mask_str(rm, g->result_mask, 5);
  else strcpy(rm, "-");
  sprintf(o, "%s %d %d %s,%s,%s,%s,%s %s %s %d %s %s %s", JB_STATES[g->state], g->bankroll, g->focus, cs[0], cs[1], cs[2],
          cs[3], cs[4], rl, rm, g->last_win, MOODS[g->mood], g->refill_msg ? "true" : "false",
          g->confirm_held ? "true" : "false");
}

static void snap_st(const st_game *g, char *o) {
  char ps[128] = "", ds[128] = "", menu[64] = "", dl[80], al[64], rt[80], wp[16], wd[16];
  for (int i = 0; i < g->n; i++) {
    char c[8];
    card_str(c, g->p[i].card, false, g->p[i].flying, g->p[i].face_up);
    if (i) strcat(ps, ",");
    strcat(ps, c);
    card_str(c, g->d[i].card, false, g->d[i].flying, g->d[i].face_up);
    if (i) strcat(ds, ",");
    strcat(ds, c);
  }
  for (int i = 0; i < g->nmenu; i++) {
    char l[24], *w = l;
    st_item_label(&g->menu[i], l, sizeof l);
    if (i) strcat(menu, ",");
    char nos[24], *q = nos;
    for (; *w; w++)
      if (*w != ' ') *q++ = *w;
    *q = 0;
    strcat(menu, nos);
  }
  if (!g->nmenu) strcpy(menu, "-");
  line_str(dl, g->dealer_line);
  line_str(al, g->action_line);
  line_str(rt, g->result_text);
  bool any = g->ring_p || g->ring_d;
  if (g->ring_p) mask_str(wp, g->win_p, g->n);
  else strcpy(wp, "-");
  if (g->ring_d) mask_str(wd, g->win_d, g->n);
  else strcpy(wd, "-");
  (void)any;
  sprintf(o, "%s %d %d %d %d %d %s %s %s %s %s %s %s %s %s %s %s %s %s", ST_STATES[g->state], g->bankroll, g->staked, g->street,
          g->focus, g->pending_bet, g->raised_this_street ? "true" : "false", ps, ds, menu, dl, al, rt, wp, wd, MOODS[g->mood],
          FACES[g->face], g->refill_msg ? "true" : "false", g->confirm_held ? "true" : "false");
}

static ck_card parse_card(const char *s) {
  const char *R = "23456789TJQKA", *S = "CDHS";
  return CK_CARD((int)(strchr(R, s[0]) - R) + 2, (int)(strchr(S, s[1]) - S));
}
static int parse_hand(const char *s, ck_card *out) {
  int n = 0;
  while (*s) {
    out[n++] = parse_card(s);
    s += 2;
    if (*s == ',') s++;
  }
  return n;
}

int main(int argc, char **argv) {
  if (argc < 2) {
    fprintf(stderr, "usage: poker_rules_check <trace.txt>\n");
    return 2;
  }
  const char *brk = getenv("POKER_RULES_BREAK");
  if (brk && !strcmp(brk, "wheel")) ck_poker_break = 1;
  if (brk && !strcmp(brk, "kickers")) ck_poker_break = 2;
  if (brk && !strcmp(brk, "raise")) st_stud_break = 1;
  if (brk && !strcmp(brk, "charge")) st_stud_break = 2;
  if (brk && !strcmp(brk, "debounce")) ck_debounce_break = 1;
  st_compat_contributing_only = !(brk && !strcmp(brk, "kickfix"));
  FILE *f = fopen(argv[1], "r");
  if (!f) {
    fprintf(stderr, "cannot open %s\n", argv[1]);
    return 2;
  }
  static char line[4096], got[4096];
  char game[16] = "";
  static jb_game jb;
  static st_game st;
  hs = 12345;
  int64_t frame = 0;
  uint32_t down = 0;
  int ptr = 0, target = CK_TAP_MISS;
  char prev[4096] = "";
  long lines = 0, frames_checked = 0, hands = 0;
  int lineno = 0;
  /* the pending expected snapshot */
  while (fgets(line, sizeof line, f)) {
    lineno++;
    line[strcspn(line, "\n")] = 0;
    if (!strncmp(line, "game ", 5)) {
      sscanf(line, "game %15s", game);
      if (!strcmp(game, "jacks")) jb_init(&jb, host_random, NULL);
      else if (!strcmp(game, "stud5")) st_init(&st, 5, host_random, NULL);
      else if (!strcmp(game, "stud7")) st_init(&st, 7, host_random, NULL);
      continue;
    }
    if (line[0] == 'e' && line[1] == ' ') {
      char a[32], k[16], m[8], str_[64], b[32];
      int cmp;
      if (sscanf(line, "e %31s %15s %7s %63s %31s %d", a, k, m, str_, b, &cmp) != 6) goto bad;
      ck_card ha[5], hb[5];
      parse_hand(a, ha), parse_hand(b, hb);
      uint8_t mask;
      ck_hand key = ck_poker_eval(ha, &mask);
      int sv[6], n = ck_poker_strength(ha, sv);
      char ms[8], ss[64] = "";
      mask_str(ms, mask, 5);
      for (int i = 0; i < n; i++) sprintf(ss + strlen(ss), i ? ",%d" : "%d", sv[i]);
      int c = ck_poker_compare(ha, hb);
      if (strcmp(k, ck_hand_key(key)) || strcmp(m, ms) || strcmp(str_, ss) || c != cmp) {
        printf("FAIL line %d: %s\n  C: %s %s %s %d\n", lineno, line, ck_hand_key(key), ms, ss, c);
        return 1;
      }
      lines++;
      continue;
    }
    if (line[0] == 'b') {
      char h[40], k[16], m[12];
      if (sscanf(line, "b %39s %15s %11s", h, k, m) != 3) goto bad;
      ck_card hh[7];
      int n = parse_hand(h, hh);
      uint8_t mask;
      ck_hand key = ck_poker_best5(hh, n, &mask, NULL);
      char ms[12];
      mask_str(ms, mask, n);
      if (strcmp(k, ck_hand_key(key)) || strcmp(m, ms)) {
        printf("FAIL line %d: %s\n  C: %s %s\n", lineno, line, ck_hand_key(key), ms);
        return 1;
      }
      lines++;
      continue;
    }
    if (!strncmp(line, "end ", 4)) line[0] = 'n', memmove(line + 2, line + 4, strlen(line + 4) + 1);
    if (line[0] == 'i' || line[0] == 's' || line[0] == 'n') {
      long fr;
      if (sscanf(line + 2, "%ld", &fr) != 1) goto bad;
      /* run the frames before this one: none of them may change the state */
      while (frame + 1 < fr || (line[0] != 'i' && frame < fr)) {
        frame++;
        if (!strcmp(game, "jacks")) jb_tick(&jb, down, ptr, target, 1.0 / 60), snap_jb(&jb, got);
        else st_tick(&st, down, ptr, target, 1.0 / 60), snap_st(&st, got);
        frames_checked++;
        if (strcmp(got, prev)) {
          const char *want = line[0] == 's' && frame == fr ? strchr(line + 2, ' ') + 1 : NULL;
          if (!want || strcmp(want, got)) {
            printf("FAIL frame %ld (trace line %d)\n  want: %s\n  C:    %s\n", (long)frame, lineno,
                   want ? want : "(no change)", got);
            return 1;
          }
          strcpy(prev, got);
        } else if (line[0] == 's' && frame == fr) {
          printf("FAIL frame %ld (trace line %d): the original changed, C did not\n  want: %s\n  C:    %s\n", (long)frame,
                 lineno, strchr(line + 2, ' ') + 1, got);
          return 1;
        }
      }
      if (line[0] == 'i') {
        int t;
        unsigned d;
        if (sscanf(line, "i %ld %u %d %d", &fr, &d, &ptr, &t) != 4) goto bad;
        down = d, target = t;
      }
      lines++;
      continue;
    }
    continue;
  bad:
    printf("FAIL bad trace line %d: %s\n", lineno, line);
    return 1;
  }
  fclose(f);
  if (!strcmp(game, "jacks")) hands = jb.hands;
  else if (game[0] == 's') hands = st.hands;
  printf("ok   %s: %ld lines, %ld frames, %ld hands\n", argv[1], lines, frames_checked, hands);
  return 0;
}
