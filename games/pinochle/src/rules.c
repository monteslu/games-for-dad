/* pinochle rules, meld, scoring and CPU: see rules.h. Every heuristic and number is the original Lua cart's, and
 * the comments keep its reasons; tests/oracle.lua plays the original Lua on the same deals and the test compares
 * every bid, trump, pass, card and score. */
#include "rules.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

const double PN_AGGRO[4] = {0.0, -0.2, 0.1, 0.2};

/* ---- deck and hand ---- */

static const uint8_t DECK_RANKS[6] = {PN_A, PN_T, PN_K, PN_Q, PN_J, PN_9};

void pn_new_deck(pn_card deck[PN_DECK], tt_rng *rng)
{
  int k = 0;
  for (int s = 0; s < 4; s++)
    for (int r = 0; r < 6; r++)
      for (int copy = 1; copy <= 2; copy++) deck[k++] = (pn_card){(uint8_t)s, DECK_RANKS[r], (uint8_t)copy};
  for (int i = PN_DECK - 1; i > 0; i--) {
    int j = (int)tt_rand(rng, (uint32_t)i + 1);
    pn_card t = deck[i];
    deck[i] = deck[j];
    deck[j] = t;
  }
}

static int sort_key(pn_card c, int trump)
{
  int so = (trump >= 0 && c.suit == trump) ? 0 : c.suit + 1;
  return so * 100 + (10 - c.rank) * 10 + c.copy;
}

void pn_sort_hand(pn_card *hand, int n, int trump)
{
  for (int i = 1; i < n; i++) {
    pn_card c = hand[i];
    int j = i - 1;
    while (j >= 0 && sort_key(hand[j], trump) > sort_key(c, trump)) {
      hand[j + 1] = hand[j];
      j--;
    }
    hand[j + 1] = c;
  }
}

/* COUNTERS: ace, ten and king are worth TEN each; 24 counters = 240, plus 10 for the last trick = 250. Not the Bid
 * Euchre 4-3-2-1-0 schedule, and not the two-handed game's 11/10/4/3/2. */
int pn_counter(pn_card c) { return c.rank >= PN_K ? 10 : 0; }

char pn_rank_char(int rank) { return " 9JQKTA"[rank]; }

void pn_card_id(pn_card c, char out[3])
{
  out[0] = pn_rank_char(c.rank);
  out[1] = tt_suit_char(c.suit);
  out[2] = 0;
}

bool pn_card_parse(const char *s, pn_card *out)
{
  static const char R[] = "9JQKTA";
  if (!s[0] || !s[1] || !s[2]) return false;
  const char *r = strchr(R, s[0]), *u = strchr("SHCD", s[1]);
  if (!r || !u || (s[2] != '1' && s[2] != '2')) return false;
  out->rank = (uint8_t)(r - R + 1);
  out->suit = (uint8_t)(u - "SHCD");
  out->copy = (uint8_t)(s[2] - '0');
  return true;
}

/* ---- legality ---- */

int pn_winning_play(const pn_play *trick, int ntrick, int trump)
{
  if (ntrick == 0) return -1;
  int w = 0;
  for (int i = 1; i < ntrick; i++) {
    pn_card c = trick[i].card, wc = trick[w].card;
    if (c.suit == wc.suit) {
      if (c.rank > wc.rank) w = i; /* strict: of two identical cards, the first played wins */
    } else if (c.suit == trump && wc.suit != trump)
      w = i;
  }
  return w;
}

/* 1 follow suit; 2 and beat the winner if you can; 3 void: trump; 4 trumped: overtrump if you can; 5 else anything.
 * Cannot overtrump: the common (and kinder) reading lets you discard, so that falls through to a free choice. */
int pn_legal(const pn_card *hand, int n, const pn_play *trick, int ntrick, int trump, int out[PN_MAX_HAND])
{
  int k = 0;
  if (ntrick == 0) {
    for (int i = 0; i < n; i++) out[i] = i;
    return n;
  }
  int led = trick[0].card.suit;
  pn_card win = trick[pn_winning_play(trick, ntrick, trump)].card;
  bool win_trump = win.suit == trump;
  int in_suit[PN_MAX_HAND], ni = 0;
  for (int i = 0; i < n; i++)
    if (hand[i].suit == led) in_suit[ni++] = i;
  if (ni > 0) {
    if (!win_trump || led == trump) {
      for (int j = 0; j < ni; j++)
        if (hand[in_suit[j]].rank > win.rank) out[k++] = in_suit[j];
      if (k) return k;
    }
    memcpy(out, in_suit, sizeof(int) * (size_t)ni);
    return ni;
  }
  int trumps[PN_MAX_HAND], nt = 0;
  for (int i = 0; i < n; i++)
    if (hand[i].suit == trump) trumps[nt++] = i;
  if (nt > 0) {
    if (win_trump) {
      for (int j = 0; j < nt; j++)
        if (hand[trumps[j]].rank > win.rank) out[k++] = trumps[j];
      if (k) return k;
      for (int i = 0; i < n; i++) out[i] = i;
      return n;
    }
    memcpy(out, trumps, sizeof(int) * (size_t)nt);
    return nt;
  }
  for (int i = 0; i < n; i++) out[i] = i;
  return n;
}

/* ---- meld: three independent classes; a card serves in one meld of EACH class, never twice in one ----
 *   A  runs, marriages, the dix    B  pinochle    C  arounds
 * Run 150, double run 1500, royal marriage 40, marriage 20, dix 10 each; pinochle 40, double 300; aces 100/1000,
 * kings 80/800, queens 60/600, jacks 40/400. No tens or nines around. 190 is run plus a spare royal marriage, not a
 * named value; 230 is unreachable in one suit. */

static void add_meld(pn_meld_list *o, int kind, int suit, int rank, int pts)
{
  if (o && o->n < PN_MAX_MELDS) o->m[o->n++] = (pn_meld){(uint8_t)kind, (uint8_t)suit, (uint8_t)rank, (int16_t)pts};
}

int pn_meld_score(const pn_card *hand, int n, int trump, pn_meld_list *out)
{
  int cnt[4][7] = {{0}};
  for (int i = 0; i < n; i++) cnt[hand[i].suit][hand[i].rank]++;
  if (out) out->n = 0;
  int total = 0;
  /* CLASS A */
  int left[4][7];
  memcpy(left, cnt, sizeof left);
  static const int RUN[5] = {PN_A, PN_T, PN_K, PN_Q, PN_J};
  int min_copies = 2;
  for (int r = 0; r < 5; r++)
    if (left[trump][RUN[r]] < min_copies) min_copies = left[trump][RUN[r]];
  if (min_copies >= 2) {
    total += 1500;
    add_meld(out, PN_M_DOUBLE_RUN, trump, 0, 1500);
    for (int r = 0; r < 5; r++) left[trump][RUN[r]] -= 2;
  } else if (min_copies == 1) {
    total += 150;
    add_meld(out, PN_M_RUN, trump, 0, 150);
    for (int r = 0; r < 5; r++) left[trump][RUN[r]] -= 1;
  }
  for (int s = 0; s < 4; s++) {
    int pairs = left[s][PN_K] < left[s][PN_Q] ? left[s][PN_K] : left[s][PN_Q];
    for (int p = 0; p < pairs; p++) {
      bool royal = s == trump;
      total += royal ? 40 : 20;
      add_meld(out, royal ? PN_M_ROYAL_MARRIAGE : PN_M_MARRIAGE, s, 0, royal ? 40 : 20);
      left[s][PN_K]--;
      left[s][PN_Q]--;
    }
  }
  for (int d = 0; d < left[trump][PN_9]; d++) {
    total += 10;
    add_meld(out, PN_M_DIX, trump, PN_9, 10);
  }
  /* CLASS B: the queen of spades and the jack of diamonds */
  int p = cnt[TT_S][PN_Q] < cnt[TT_D][PN_J] ? cnt[TT_S][PN_Q] : cnt[TT_D][PN_J];
  if (p >= 2) {
    total += 300;
    add_meld(out, PN_M_DOUBLE_PINOCHLE, 0, 0, 300);
  } else if (p == 1) {
    total += 40;
    add_meld(out, PN_M_PINOCHLE, 0, 0, 40);
  }
  /* CLASS C */
  static const int AR[4] = {PN_A, PN_K, PN_Q, PN_J};
  static const int SINGLE[4] = {100, 80, 60, 40};
  for (int a = 0; a < 4; a++) {
    int m = 2;
    for (int s = 0; s < 4; s++)
      if (cnt[s][AR[a]] < m) m = cnt[s][AR[a]];
    if (m >= 2) {
      total += SINGLE[a] * 10;
      add_meld(out, PN_M_DOUBLE_AROUND, 0, AR[a], SINGLE[a] * 10);
    } else if (m == 1) {
      total += SINGLE[a];
      add_meld(out, PN_M_AROUND, 0, AR[a], SINGLE[a]);
    }
  }
  if (out) out->total = total;
  return total;
}

void pn_meld_name(const pn_meld *m, char *out, int cap)
{
  static const char *AR_NAME[7] = {"", "", "JACKS", "QUEENS", "KINGS", "", "ACES"};
  switch (m->kind) {
  case PN_M_RUN: snprintf(out, (size_t)cap, "RUN IN %s", tt_suit_name(m->suit)); break;
  case PN_M_DOUBLE_RUN: snprintf(out, (size_t)cap, "DOUBLE RUN"); break;
  case PN_M_ROYAL_MARRIAGE: snprintf(out, (size_t)cap, "ROYAL MARRIAGE"); break;
  case PN_M_MARRIAGE: snprintf(out, (size_t)cap, "MARRIAGE IN %s", tt_suit_name(m->suit)); break;
  case PN_M_DIX: snprintf(out, (size_t)cap, "DIX"); break;
  case PN_M_PINOCHLE: snprintf(out, (size_t)cap, "PINOCHLE"); break;
  case PN_M_DOUBLE_PINOCHLE: snprintf(out, (size_t)cap, "DOUBLE PINOCHLE"); break;
  case PN_M_AROUND: snprintf(out, (size_t)cap, "%s AROUND", AR_NAME[m->rank]); break;
  case PN_M_DOUBLE_AROUND: snprintf(out, (size_t)cap, "DOUBLE %s", AR_NAME[m->rank]); break;
  default: snprintf(out, (size_t)cap, "?"); break;
  }
}

/* The best trump: the suit that melds highest, and on a TIE the longest and strongest (a third of hands tie, and a
 * strict scan in S H C D order handed every tie to spades and named bare spades over a long strong heart suit). */
static int trump_strength(const pn_card *hand, int n, int suit)
{
  static const int W[7] = {0, 0, 0, 1, 2, 3, 4}; /* 9 J Q K T A */
  int cnt = 0, hi = 0;
  for (int i = 0; i < n; i++)
    if (hand[i].suit == suit) {
      cnt++;
      hi += W[hand[i].rank];
    }
  return cnt * 10 + hi;
}

int pn_best_trump(const pn_card *hand, int n, int *pts_out)
{
  int best = -1, best_pts = -1, best_str = -1;
  for (int s = 0; s < 4; s++) {
    int pts = pn_meld_score(hand, n, s, NULL), str = trump_strength(hand, n, s);
    if (pts > best_pts || (pts == best_pts && str > best_str)) {
      best = s;
      best_pts = pts;
      best_str = str;
    }
  }
  if (pts_out) *pts_out = best_pts;
  return best;
}

/* ---- scoring ---- */

/* Making it: meld and tricks both score. Set: the declaring side scores nothing and loses the whole bid. The
 * defenders always score their meld and tricks. */
pn_team_result pn_score_team(int meld, int tricks, int bid)
{
  pn_team_result r = {.meld = meld, .tricks = tricks, .bid = bid, .declaring = bid > 0};
  if (bid > 0) {
    int got = meld + tricks;
    r.made = got >= bid;
    r.delta = r.made ? got : -bid;
  } else
    r.delta = meld + tricks;
  return r;
}

int pn_winner(const int score[2], int declaring_team)
{
  bool a = score[0] >= PN_GAME_TO, b = score[1] >= PN_GAME_TO;
  if (!a && !b) return -1;
  if (a && b) return declaring_team;
  return a ? 0 : 1;
}

/* ---- the CPU: bidding ---- */

typedef struct { int v[4][PN_MAX_HAND]; int n[4]; } by_suit;

static void split_suits(const pn_card *hand, int n, by_suit *s)
{
  memset(s, 0, sizeof *s);
  for (int i = 0; i < n; i++) s->v[hand[i].suit][s->n[hand[i].suit]++] = hand[i].rank;
  for (int u = 0; u < 4; u++)
    for (int i = 1; i < s->n[u]; i++)
      for (int j = i; j > 0 && s->v[u][j] > s->v[u][j - 1]; j--) {
        int t = s->v[u][j];
        s->v[u][j] = s->v[u][j - 1];
        s->v[u][j - 1] = t;
      }
}

/* Probable winners. An ace nearly always takes a trick, a ten once the aces are gone, and long trump draws the
 * opponents out and then runs. */
double pn_estimate_tricks(const pn_card *hand, int n, int trump)
{
  by_suit s;
  split_suits(hand, n, &s);
  double est = 0;
  int nt = s.n[trump];
  for (int i = 0; i < nt; i++) {
    int v = s.v[trump][i];
    if (v == PN_A) est = est + 1;
    else if (v == PN_T) est = est + 0.8;
    else if (v == PN_K) est = est + 0.55;
    else if (v == PN_Q) est = est + 0.3;
  }
  if (nt > 5) est = est + (nt - 5) * 0.8;
  for (int su = 0; su < 4; su++) {
    if (su == trump) continue;
    int len = s.n[su];
    for (int i = 0; i < len; i++) {
      int v = s.v[su][i];
      if (v == PN_A) est = est + 0.85;
      else if (v == PN_T) est = est + (len >= 3 ? 0.35 : 0.15);
    }
    if (nt >= 4) { /* shortness is only worth something with trump to ruff with */
      if (len == 0) est = est + 0.9;
      else if (len == 1) est = est + 0.4;
    }
  }
  return est;
}

/* A BID IS A CLAIM ABOUT THE TEAM. The unseen partner holds about a median hand's meld (45) and three winners; at
 * 20 points a trick, discounted 0.86 (re-tuned when the pass went in). A bidder bids off the CEILING (x1.05), since a
 * median declaring team scores about 228 against a 250 minimum and a bot that only bids on certainties never opens. */
int pn_suggest_bid(const pn_card *hand, int n, double aggro, int high_bid, int *suit_out)
{
  int meld_pts;
  int suit = pn_best_trump(hand, n, &meld_pts);
  if (suit_out) *suit_out = suit;
  double tricks = pn_estimate_tricks(hand, n, suit);
  int team_meld = meld_pts + 45;
  double team_tricks = tricks + 3.0;
  double expect = team_meld + team_tricks * 20 * 0.86;
  expect = expect * (1 + aggro * 0.10);
  double bid = floor(expect / 10) * 10;
  double ceiling = team_meld + team_tricks * 20 * 1.05;
  if (high_bid > 0) {
    int next = high_bid + PN_BID_STEP;
    if (next > ceiling) return 0; /* climbing past what the hand pays for: the set costs the whole bid */
    if (next > bid) bid = next;
  } else if (bid < PN_MIN_BID) {
    if (ceiling < PN_MIN_BID * 0.92) return 0;
    bid = PN_MIN_BID;
  }
  if (bid > ceiling) return 0;
  return (int)bid;
}

/* ---- the CPU: the pass. The partner sends its BEST (trump first, then aces: arm the declarer); the declarer sends
 * back its WORST (losers and off-suit junk, never trump if it can help it). ---- */

static int pass_value(pn_card c, int trump)
{
  if (c.suit == trump) return 100 + c.rank * 4;
  int v = c.rank;
  if (c.rank == PN_A) v += 40;
  if (c.rank == PN_T) v += 10;
  return v;
}

static void choose_four(const pn_card *hand, int n, int trump, bool best, int out[PN_PASS_N])
{
  int order[PN_MAX_HAND];
  for (int i = 0; i < n; i++) order[i] = i;
  /* stable insertion sort by value (ties keep index order, as the original's index tiebreak does) */
  for (int i = 1; i < n; i++)
    for (int j = i; j > 0; j--) {
      int va = pass_value(hand[order[j]], trump), vb = pass_value(hand[order[j - 1]], trump);
      bool before = best ? va > vb : va < vb;
      if (!before) break;
      int t = order[j];
      order[j] = order[j - 1];
      order[j - 1] = t;
    }
  int k = n < PN_PASS_N ? n : PN_PASS_N;
  for (int i = 0; i < k; i++) out[i] = order[i];
  for (int i = 1; i < k; i++)
    for (int j = i; j > 0 && out[j] < out[j - 1]; j--) {
      int t = out[j];
      out[j] = out[j - 1];
      out[j - 1] = t;
    }
}

void pn_choose_pass(const pn_card *hand, int n, int trump, int out[PN_PASS_N])
{
  choose_four(hand, n, trump, true, out);
}
void pn_choose_return(const pn_card *hand, int n, int trump, int out[PN_PASS_N])
{
  choose_four(hand, n, trump, false, out);
}

/* ---- the CPU: play ---- */

int pn_bot_play(const pn_game *g, int seat)
{
  const pn_card *hand = g->hand[seat];
  int legal[PN_MAX_HAND];
  int nl = pn_legal(hand, g->n[seat], g->trick, g->ntrick, g->trump, legal);
  if (nl == 1) return legal[0]; /* forced, and often is */
  int trump = g->trump;
#define CNT(i) pn_counter(hand[i])
#define PWR(i) (hand[i].rank)

  if (g->ntrick == 0) {
    /* Pull trump while you still hold the top of it: the danger is losing a TEN, and drawing trump protects them. */
    int top = -1, ntr = 0;
    for (int k = 0; k < nl; k++) {
      int i = legal[k];
      if (hand[i].suit == trump) {
        ntr++;
        if (top < 0 || PWR(i) > PWR(top)) top = i;
      }
    }
    if (top >= 0 && PWR(top) >= PN_T && ntr >= 4 && (PN_HAND - g->tricks_played) > 4) return top;
    /* an off-suit ace banks its counters before anyone is void */
    for (int k = 0; k < nl; k++)
      if (hand[legal[k]].suit != trump && hand[legal[k]].rank == PN_A) return legal[k];
    int cheap = legal[0];
    for (int k = 0; k < nl; k++) {
      int i = legal[k];
      if (CNT(i) < CNT(cheap) || (CNT(i) == CNT(cheap) && PWR(i) < PWR(cheap))) cheap = i;
    }
    return cheap;
  }

  pn_play win = g->trick[pn_winning_play(g->trick, g->ntrick, trump)];
  bool partner_winning = win.seat == tt_partner(seat);
  bool is_last = g->ntrick == 3;

  /* partner has it and we are last: throw counters on, they are ours */
  if (partner_winning && is_last) {
    int best = legal[0];
    for (int k = 0; k < nl; k++)
      if (CNT(legal[k]) > CNT(best)) best = legal[k];
    return best;
  }
  int takers[PN_MAX_HAND], ntk = 0;
  for (int k = 0; k < nl; k++) {
    int i = legal[k];
    pn_card c = hand[i];
    bool b;
    if (c.suit == win.card.suit) b = c.rank > win.card.rank;
    else if (c.suit == trump) b = win.card.suit != trump;
    else b = false;
    if (b) takers[ntk++] = i;
  }
  if (ntk > 0) {
    int pot = 0;
    for (int k = 0; k < g->ntrick; k++) pot += pn_counter(g->trick[k].card);
    if (is_last || pot >= 20 || !partner_winning) { /* take it with the CHEAPEST card that wins */
      int c = takers[0];
      for (int k = 0; k < ntk; k++)
        if (PWR(takers[k]) < PWR(c)) c = takers[k];
      return c;
    }
  }
  /* cannot or should not win: throw the least valuable card, counters first */
  int worst = legal[0];
  for (int k = 0; k < nl; k++) {
    int i = legal[k];
    if (CNT(i) < CNT(worst) || (CNT(i) == CNT(worst) && PWR(i) < PWR(worst))) worst = i;
  }
  return worst;
#undef CNT
#undef PWR
}

/* ---- a hand, step by step ---- */

void pn_game_new(pn_game *g)
{
  memset(g, 0, sizeof *g);
  g->declarer = -1;
  g->trump = -1;
}

void pn_deal(pn_game *g, const pn_card hands[4][PN_HAND])
{
  for (int s = 0; s < 4; s++) {
    memcpy(g->hand[s], hands[s], sizeof(pn_card) * PN_HAND);
    g->n[s] = PN_HAND;
    pn_sort_hand(g->hand[s], PN_HAND, -1);
    g->passed[s] = false;
    g->want_trump[s] = -1;
    g->meld[s].n = g->meld[s].total = 0;
  }
  g->high_bid = 0;
  g->declarer = -1;
  g->forced = false;
  g->trump = -1;
  g->team_meld[0] = g->team_meld[1] = g->team_tricks[0] = g->team_tricks[1] = 0;
  g->ntrick = g->tricks_played = 0;
  g->last_winner = -1;
  g->last_points = 0;
  memset(g->result, 0, sizeof g->result);
}

int pn_bid_order(int i)
{
  static const int o[4] = {TT_WEST, TT_NORTH, TT_EAST, TT_SOUTH};
  return o[i & 3];
}

int pn_bid_floor(const pn_game *g) { return g->high_bid ? g->high_bid + PN_BID_STEP : PN_MIN_BID; }

void pn_bid(pn_game *g, int seat, int bid)
{
  if (bid > 0) {
    g->high_bid = bid;
    g->declarer = seat;
  } else
    g->passed[seat] = true;
  /* all four passed: the dealer's team takes it at the minimum, so no hand is dead */
  if (seat == TT_SOUTH && g->declarer < 0) {
    g->declarer = TT_SOUTH;
    g->high_bid = PN_MIN_BID;
    g->forced = true;
  }
}

void pn_name_trump(pn_game *g, int suit) { g->trump = suit; }

void pn_pass_cards(pn_game *g, int from, int to, const int idx_in[PN_PASS_N])
{
  int idx[PN_PASS_N];
  memcpy(idx, idx_in, sizeof idx);
  for (int i = 1; i < PN_PASS_N; i++) /* remove high index first */
    for (int j = i; j > 0 && idx[j] > idx[j - 1]; j--) {
      int t = idx[j];
      idx[j] = idx[j - 1];
      idx[j - 1] = t;
    }
  for (int k = 0; k < PN_PASS_N; k++) {
    pn_card c = g->hand[from][idx[k]];
    for (int i = idx[k]; i < g->n[from] - 1; i++) g->hand[from][i] = g->hand[from][i + 1];
    g->n[from]--;
    g->hand[to][g->n[to]++] = c;
  }
  pn_sort_hand(g->hand[to], g->n[to], g->trump);
  if (from == TT_SOUTH) pn_sort_hand(g->hand[from], g->n[from], g->trump);
}

void pn_lay_meld(pn_game *g)
{
  g->team_meld[0] = g->team_meld[1] = 0;
  for (int s = 0; s < 4; s++) g->team_meld[tt_team(s)] += pn_meld_score(g->hand[s], g->n[s], g->trump, &g->meld[s]);
  pn_sort_hand(g->hand[TT_SOUTH], g->n[TT_SOUTH], g->trump);
  g->leader = g->turn = g->declarer;
}

int pn_legal_now(const pn_game *g, int out[PN_MAX_HAND])
{
  return pn_legal(g->hand[g->turn], g->n[g->turn], g->trick, g->ntrick, g->trump, out);
}

void pn_play_card(pn_game *g, int idx)
{
  int seat = g->turn;
  pn_card c = g->hand[seat][idx];
  for (int i = idx; i < g->n[seat] - 1; i++) g->hand[seat][i] = g->hand[seat][i + 1];
  g->n[seat]--;
  g->trick[g->ntrick++] = (pn_play){(int8_t)seat, c};
  if (g->ntrick < 4) g->turn = tt_next(seat);
}

int pn_take_trick(pn_game *g)
{
  int winner = g->trick[pn_winning_play(g->trick, g->ntrick, g->trump)].seat;
  int pts = 0;
  for (int k = 0; k < g->ntrick; k++) pts += pn_counter(g->trick[k].card);
  if (g->tricks_played == PN_HAND - 1) pts += PN_LAST_TRICK;
  g->team_tricks[tt_team(winner)] += pts;
  g->last_winner = winner;
  g->last_points = pts;
  g->ntrick = 0;
  g->tricks_played++;
  g->leader = g->turn = winner;
  if (g->tricks_played == PN_HAND) {
    int dt = tt_team(g->declarer);
    for (int t = 0; t < 2; t++) {
      g->result[t] = pn_score_team(g->team_meld[t], g->team_tricks[t], t == dt ? g->high_bid : 0);
      g->score[t] += g->result[t].delta;
    }
    g->hands_played++;
  }
  return winner;
}

bool pn_hand_over(const pn_game *g) { return g->tricks_played == PN_HAND; }
