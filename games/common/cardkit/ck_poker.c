/* cardkit: poker hands (ck_poker.h), ported from the originals' common/lib/poker.lua. */
#include "ck_poker.h"

#include <string.h>

#ifdef CK_POKER_BREAK
/* the rules traces' control (tests/poker-rules.mjs): a build with this set must fail them */
int ck_poker_break = 0; /* 1: the wheel (A-2-3-4-5) is not a straight; 2: kickers ignored in ties */
#endif

static const char *const NAMES[CK_HAND_KINDS] = { "HIGH CARD", "PAIR", "JACKS OR BETTER", "TWO PAIR", "THREE OF A KIND",
                                                  "STRAIGHT", "FLUSH", "FULL HOUSE", "FOUR OF A KIND", "STRAIGHT FLUSH",
                                                  "ROYAL FLUSH" };
static const char *const KEYS[CK_HAND_KINDS] = { "high", "pair", "jacksup", "twopair", "trips", "straight",
                                                 "flush", "boat", "quads", "sflush", "royal" };
/* the showdown category: a pair of jacks is still a pair */
static const int CAT_RANK[CK_HAND_KINDS] = { 1, 2, 2, 3, 4, 5, 6, 7, 8, 9, 10 };
static const int MULT[CK_HAND_KINDS] = { 0, 0, 1, 2, 3, 4, 6, 9, 25, 50, 250 };

const char *ck_hand_name(ck_hand h) { return (unsigned)h < CK_HAND_KINDS ? NAMES[h] : "?"; }
const char *ck_hand_key(ck_hand h) { return (unsigned)h < CK_HAND_KINDS ? KEYS[h] : "?"; }
int ck_jacks_multiplier(ck_hand h) { return (unsigned)h < CK_HAND_KINDS ? MULT[h] : 0; }
ck_hand ck_paytable_row(int i) { return (ck_hand)(CK_ROYAL - i); }

static void sort_ints(int *v, int n) {
  for (int i = 1; i < n; i++)
    for (int j = i; j > 0 && v[j - 1] > v[j]; j--) {
      int t = v[j];
      v[j] = v[j - 1];
      v[j - 1] = t;
    }
}

static uint8_t of_count(const ck_card hand[5], const int counts[15], int n) {
  uint8_t m = 0;
  for (int i = 0; i < 5; i++)
    if (counts[CK_RANK(hand[i])] == n) m |= (uint8_t)(1u << i);
  return m;
}

ck_hand ck_poker_eval(const ck_card hand[5], uint8_t *mask) {
  int vals[5], suits[4] = { 0 }, counts[15] = { 0 };
  for (int i = 0; i < 5; i++) {
    vals[i] = CK_RANK(hand[i]);
    suits[CK_SUIT(hand[i])]++;
    counts[CK_RANK(hand[i])]++;
  }
  sort_ints(vals, 5);
  bool flush = false;
  for (int s = 0; s < 4; s++) flush |= suits[s] == 5;
  bool straight = false, distinct = true;
  int high = vals[4];
  for (int i = 1; i < 5; i++) distinct &= vals[i] != vals[i - 1];
  if (distinct) {
    if (vals[4] - vals[0] == 4) straight = true;
    else if (vals[4] == 14 && vals[3] == 5 && vals[0] == 2) {
#ifdef CK_POKER_BREAK
      if (ck_poker_break != 1)
#endif
        straight = true, high = 5; /* the wheel: five high */
    }
  }
  int npairs = 0, pair_high = 0;
  bool trips = false, quads = false;
  for (int r = 2; r <= 14; r++) {
    if (counts[r] == 2) npairs++, pair_high = r > pair_high ? r : pair_high;
    if (counts[r] == 3) trips = true;
    if (counts[r] == 4) quads = true;
  }
  uint8_t all = 0x1f;
  ck_hand k;
  uint8_t m;
  if (straight && flush && high == 14) k = CK_ROYAL, m = all;
  else if (straight && flush) k = CK_SFLUSH, m = all;
  else if (quads) k = CK_QUADS, m = of_count(hand, counts, 4);
  else if (trips && npairs == 1) k = CK_BOAT, m = all;
  else if (flush) k = CK_FLUSH, m = all;
  else if (straight) k = CK_STRAIGHT, m = all;
  else if (trips) k = CK_TRIPS, m = of_count(hand, counts, 3);
  else if (npairs == 2) k = CK_TWOPAIR, m = of_count(hand, counts, 2);
  else if (npairs == 1 && pair_high >= 11) k = CK_JACKSUP, m = of_count(hand, counts, 2);
  else if (npairs == 1) k = CK_PAIR, m = of_count(hand, counts, 2);
  else { /* high card: the single best card, the first of equals */
    int bi = 0, bv = 0;
    for (int i = 0; i < 5; i++)
      if (CK_RANK(hand[i]) > bv) bv = CK_RANK(hand[i]), bi = i;
    k = CK_HIGH, m = (uint8_t)(1u << bi);
  }
  if (mask) *mask = m;
  return k;
}

int ck_poker_strength(const ck_card hand[5], int out[6]) {
  ck_hand key = ck_poker_eval(hand, NULL);
  out[0] = CAT_RANK[key];
  if (key == CK_STRAIGHT || key == CK_SFLUSH || key == CK_ROYAL) {
    int vs[5];
    for (int i = 0; i < 5; i++) vs[i] = CK_RANK(hand[i]);
    sort_ints(vs, 5);
    out[1] = (vs[4] == 14 && vs[3] == 5) ? 5 : vs[4]; /* the wheel */
    return 2;
  }
  int counts[15] = { 0 };
  for (int i = 0; i < 5; i++) counts[CK_RANK(hand[i])]++;
  int n = 1;
  /* groups by size, then by rank: quads > trips > pairs > kickers */
  for (int size = 4; size >= 1; size--)
    for (int r = 14; r >= 2; r--)
      if (counts[r] == size)
        for (int k = 0; k < size; k++) out[n++] = r;
#ifdef CK_POKER_BREAK
  if (ck_poker_break == 2) return 2;
#endif
  return n;
}

int ck_poker_compare(const ck_card a[5], const ck_card b[5]) {
  int sa[6], sb[6];
  int na = ck_poker_strength(a, sa), nb = ck_poker_strength(b, sb);
  int n = na > nb ? na : nb;
  for (int i = 0; i < n; i++) {
    int x = i < na ? sa[i] : 0, y = i < nb ? sb[i] : 0;
    if (x != y) return x > y ? 1 : -1;
  }
  return 0;
}

ck_hand ck_poker_best5(const ck_card *hand, int n, uint8_t *mask, ck_card best[5]) {
  if (n <= 5) {
    if (best) memcpy(best, hand, 5);
    return ck_poker_eval(hand, mask);
  }
  ck_card bsub[5];
  int bmap[5] = { 0 }, idx[5] = { 0, 1, 2, 3, 4 };
  bool have = false;
  for (;;) {
    ck_card sub[5];
    for (int k = 0; k < 5; k++) sub[k] = hand[idx[k]];
    if (!have || ck_poker_compare(sub, bsub) > 0) {
      memcpy(bsub, sub, 5);
      memcpy(bmap, idx, sizeof bmap);
      have = true;
    }
    int i = 4;
    while (i >= 0 && idx[i] == n - (5 - i)) i--;
    if (i < 0) break;
    idx[i]++;
    for (int j = i + 1; j < 5; j++) idx[j] = idx[j - 1] + 1;
  }
  uint8_t m5;
  ck_hand k = ck_poker_eval(bsub, &m5);
  uint8_t m = 0;
  for (int j = 0; j < 5; j++)
    if (m5 & (1u << j)) m |= (uint8_t)(1u << bmap[j]);
  if (mask) *mask = m;
  if (best) memcpy(best, bsub, 5);
  return k;
}

/* The originals' compare over fewer than five cards (seven card stud compared only the cards that make each hand;
 * stud.c st_compat_contributing_only): no straight or flush can form, the rest is the same. Only the rules traces
 * use it. */
static int strength_n(const ck_card *h, int n, int out[6]) {
  if (n == 5) return ck_poker_strength(h, out);
  int counts[15] = { 0 }, npairs = 0, pair_high = 0;
  bool trips = false, quads = false;
  for (int i = 0; i < n; i++) counts[CK_RANK(h[i])]++;
  for (int r = 2; r <= 14; r++) {
    if (counts[r] == 2) npairs++, pair_high = r > pair_high ? r : pair_high;
    if (counts[r] == 3) trips = true;
    if (counts[r] == 4) quads = true;
  }
  ck_hand k = quads ? CK_QUADS : (trips && npairs == 1) ? CK_BOAT : trips ? CK_TRIPS : npairs == 2 ? CK_TWOPAIR
            : (npairs == 1 && pair_high >= 11) ? CK_JACKSUP : npairs == 1 ? CK_PAIR : CK_HIGH;
  out[0] = CAT_RANK[k];
  int m = 1;
  for (int size = 4; size >= 1; size--)
    for (int r = 14; r >= 2; r--)
      if (counts[r] == size)
        for (int j = 0; j < size; j++) out[m++] = r;
  return m;
}

int ck_poker_compare_n(const ck_card *a, int na, const ck_card *b, int nb) {
  int sa[6], sb[6];
  int la = strength_n(a, na, sa), lb = strength_n(b, nb, sb);
  int n = la > lb ? la : lb;
  for (int i = 0; i < n; i++) {
    int x = i < la ? sa[i] : 0, y = i < lb ? sb[i] : 0;
    if (x != y) return x > y ? 1 : -1;
  }
  return 0;
}
