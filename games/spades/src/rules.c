/* spades rules, scoring and CPU: see rules.h. Every heuristic and number is the original Lua cart's; the comments
 * keep its reasons. tests/oracle.lua plays the original Lua on the same deals and the test compares every bid, card
 * and score. */
#include "rules.h"

#include <math.h>
#include <string.h>

const double SP_AGGRO[4] = {0.0, -0.25, 0.0, 0.25}; /* per-seat bid aggressiveness, for variety */

static const char RANK_CH[] = "23456789TJQKA";

/* ---- the deck and the hand ---- */

void sp_new_deck(sp_card deck[52], tt_rng *rng)
{
  int k = 0;
  for (int s = 0; s < 4; s++)
    for (int r = 2; r <= 14; r++) deck[k++] = (sp_card){(uint8_t)s, (uint8_t)r};
  for (int i = 51; i > 0; i--) {
    int j = (int)tt_rand(rng, (uint32_t)i + 1);
    sp_card t = deck[i];
    deck[i] = deck[j];
    deck[j] = t;
  }
}

static int sort_key(sp_card c) { return c.suit * 16 + (15 - c.rank); }

void sp_sort_hand(sp_card *hand, int n)
{
  for (int i = 1; i < n; i++) {
    sp_card c = hand[i];
    int j = i - 1;
    while (j >= 0 && sort_key(hand[j]) > sort_key(c)) {
      hand[j + 1] = hand[j];
      j--;
    }
    hand[j + 1] = c;
  }
}

int sp_card_id(sp_card c, char out[3])
{
  out[0] = RANK_CH[c.rank - 2];
  out[1] = tt_suit_char(c.suit);
  out[2] = 0;
  return 2;
}

bool sp_card_parse(const char *s, sp_card *out)
{
  const char *r = strchr(RANK_CH, s[0]);
  const char *u = s[0] ? strchr("SHCD", s[1]) : 0;
  if (!s[0] || !r || !u || !s[1]) return false;
  out->rank = (uint8_t)(r - RANK_CH + 2);
  out->suit = (uint8_t)(u - "SHCD");
  return true;
}

/* ---- legality ---- */

/* Follow the led suit if you hold it; void, anything goes. Leading: NO spade while another suit remains in hand
 * (the family rule, stricter than "spades broken"). You lead trump only when trump is all you have. */
int sp_legal(const sp_card *hand, int n, const sp_play *trick, int ntrick, int out[SP_HAND])
{
  int k = 0;
  if (ntrick > 0) {
    int led = trick[0].card.suit;
    for (int i = 0; i < n; i++)
      if (hand[i].suit == led) out[k++] = i;
    if (k) return k;
    for (int i = 0; i < n; i++) out[i] = i;
    return n;
  }
  for (int i = 0; i < n; i++)
    if (hand[i].suit != TT_S) out[k++] = i;
  if (k) return k;
  for (int i = 0; i < n; i++) out[i] = i;
  return n;
}

/* Highest spade if any spade was played, else highest card of the suit led. */
int sp_winning_play(const sp_play *trick, int ntrick)
{
  if (ntrick == 0) return -1;
  int w = 0;
  for (int i = 1; i < ntrick; i++) {
    sp_card c = trick[i].card, wc = trick[w].card;
    if (c.suit == TT_S && wc.suit != TT_S) w = i;
    else if (c.suit == wc.suit && c.rank > wc.rank) w = i;
  }
  return w;
}

/* ---- scoring ---- */

/* Standard partnership scoring: 10x the team bid made, +1 per bag, -10x set; nil is +-100 scored on the bidder
 * alone, a failed nil's books count as bags but never toward the partner's bid; ten accumulated bags cost 100. */
sp_team_result sp_score_team(int team, const int bid[4], const int books[4], int bags_before)
{
  sp_team_result r;
  memset(&r, 0, sizeof r);
  r.made = -1;
  r.nil_seat[0] = r.nil_seat[1] = -1;
  int members[2] = {team, team + 2}, nn = 0;
  for (int m = 0; m < 2; m++) {
    int seat = members[m], b = bid[seat], took = books[seat];
    if (b == 0) {
      bool ok = took == 0;
      r.nil_seat[nn] = seat;
      r.nil_made[nn++] = ok;
      r.delta += ok ? SP_NIL_VALUE : -SP_NIL_VALUE;
      if (!ok) r.bag_add += took;
    } else {
      r.team_bid += b;
      r.toward += took;
    }
  }
  if (r.team_bid > 0) {
    if (r.toward >= r.team_bid) {
      r.made = 1;
      r.delta += r.team_bid * 10 + (r.toward - r.team_bid);
      r.bag_add += r.toward - r.team_bid;
    } else {
      r.made = 0;
      r.delta -= r.team_bid * 10;
    }
  }
  r.bags = bags_before + r.bag_add;
  while (r.bags >= SP_BAG_LIMIT) {
    r.bags -= SP_BAG_LIMIT;
    r.delta -= SP_BAG_PENALTY;
    r.penalty = true;
  }
  return r;
}

/* ---- the CPU: bidding ---- */

typedef struct { int v[4][SP_HAND]; int n[4]; } by_suit;

static void split_suits(const sp_card *hand, int n, by_suit *s)
{
  memset(s, 0, sizeof *s);
  for (int i = 0; i < n; i++) s->v[hand[i].suit][s->n[hand[i].suit]++] = hand[i].rank;
  for (int u = 0; u < 4; u++) /* high first */
    for (int i = 1; i < s->n[u]; i++)
      for (int j = i; j > 0 && s->v[u][j] > s->v[u][j - 1]; j--) {
        int t = s->v[u][j];
        s->v[u][j] = s->v[u][j - 1];
        s->v[u][j - 1] = t;
      }
}

static const int SIDE[3] = {TT_H, TT_C, TT_D};

/* A hand worth bidding nil on: no ace or king anywhere, short low spades, at most one queen to get caught with. */
static bool nil_worthy(const by_suit *s)
{
  if (s->n[TT_S] > 3) return false;
  for (int i = 0; i < s->n[TT_S]; i++)
    if (s->v[TT_S][i] > 10) return false;
  int queens = 0;
  for (int k = 0; k < 3; k++) {
    int su = SIDE[k];
    for (int i = 0; i < s->n[su]; i++) {
      if (s->v[su][i] >= 13) return false;
      if (s->v[su][i] == 12) queens++;
    }
  }
  return queens <= 1;
}

/* Count likely winners: side aces and kings discounted by suit length, high spades, length in spades, and ruffing
 * shortness only with trumps to ruff with. */
int sp_suggest_bid(const sp_card *hand, int n, const int bid[4], int partner_seat, double aggro)
{
  by_suit s;
  split_suits(hand, n, &s);
  double est = 0;
  int ns = s.n[TT_S];
  for (int i = 0; i < ns; i++) {
    int v = s.v[TT_S][i];
    if (v == 14) est = est + 1;
    else if (v == 13) est = est + (ns >= 2 ? 0.9 : 0.5);
    else if (v == 12) est = est + (ns >= 3 ? 0.6 : 0.3);
  }
  if (ns > 3) est = est + (ns - 3) * 0.7; /* length books */
  for (int k = 0; k < 3; k++) {
    int su = SIDE[k], nt = s.n[su];
    for (int i = 0; i < nt; i++) {
      int v = s.v[su][i];
      if (v == 14) est = est + 1;
      else if (v == 13) est = est + (nt >= 2 ? 0.65 : 0.4);
      else if (v == 12) est = est + (nt >= 3 ? 0.25 : 0.1);
    }
    if (ns >= 3) { /* shortness ruffs only count with trumps to ruff with */
      if (nt == 0) est = est + 1;
      else if (nt == 1) est = est + 0.5;
    }
  }
  est = est + aggro;
  int b = (int)floor(est + 0.5);

  bool partner_nil = false;
  int sum = b;
  for (int seat = 0; seat < 4; seat++) {
    if (bid[seat] == SP_NO_BID) continue;
    sum += bid[seat];
    if (seat == partner_seat && bid[seat] == 0) partner_nil = true;
  }
  if (!partner_nil && nil_worthy(&s)) return 0;
  if (sum > 11 && b > 1) b--; /* somebody's wrong; assume us */
  if (partner_nil) b++;       /* covering a nil costs books */
  if (b < 1) b = 1;
  if (b > 7) b = 7;
  return b;
}

/* ---- the CPU: play ---- */

typedef struct {
  const sp_game *g;
  const sp_card *hand;
  int n, seat, partner;
  int legal[SP_HAND], nlegal;
  int w; /* winning play index in the trick, -1 */
} chooser;

/* low non-spades are the cheapest cards to spend; spades cost extra */
static int spend(sp_card c) { return c.rank + (c.suit == TT_S ? 100 : 0); }
static int value(sp_card c) { return c.rank; }

static bool beats(const chooser *ch, sp_card c)
{
  if (ch->w < 0) return true;
  sp_card wc = ch->g->trick[ch->w].card;
  if (c.suit == TT_S) {
    if (wc.suit == TT_S) return c.rank > wc.rank;
    return true;
  }
  if (wc.suit == TT_S) return false;
  if (c.suit != wc.suit) return false;
  return c.rank > wc.rank;
}

enum { F_ANY, F_BEATS, F_NOT_BEATS, F_NONSPADE_NOT_BEATS, F_NOT_OPP_VOID };

static bool opp_void(const chooser *ch, int suit)
{
  for (int s = 0; s < 4; s++)
    if (s != ch->seat && s != ch->partner && ch->g->voids[s][suit]) return true;
  return false;
}

static bool pass_filter(const chooser *ch, int f, sp_card c)
{
  switch (f) {
  case F_BEATS: return beats(ch, c);
  case F_NOT_BEATS: return !beats(ch, c);
  case F_NONSPADE_NOT_BEATS: return c.suit != TT_S && !beats(ch, c);
  case F_NOT_OPP_VOID: return !opp_void(ch, c.suit);
  default: return true;
  }
}

/* the legal card minimizing (or maximizing) a key among those passing a filter; the first wins a tie */
static int pick(const chooser *ch, int f, int (*key)(sp_card), bool high)
{
  int bi = -1, bk = 0;
  for (int k = 0; k < ch->nlegal; k++) {
    int i = ch->legal[k];
    sp_card c = ch->hand[i];
    if (!pass_filter(ch, f, c)) continue;
    int v = key(c);
    if (bi < 0 || (high && v > bk) || (!high && v < bk)) {
      bi = i;
      bk = v;
    }
  }
  return bi;
}
static int cheapest(const chooser *ch, int f) { return pick(ch, f, spend, false); }
static int dearest(const chooser *ch, int f) { return pick(ch, f, spend, true); }

/* is v the highest card of the suit still out there (not played, not mine)? */
static bool is_boss(const chooser *ch, int suit, int v)
{
  bool mine[15] = {0};
  for (int i = 0; i < ch->n; i++)
    if (ch->hand[i].suit == suit) mine[ch->hand[i].rank] = true;
  for (int hv = 14; hv > v; hv--)
    if (!ch->g->played[suit][hv] && !mine[hv]) return false;
  return true;
}

static bool nil_active(const sp_game *g, int seat) { return g->bid[seat] == 0 && g->books[seat] == 0; }

bool sp_team_needs(const sp_game *g, int team)
{
  int team_bid = 0, toward = 0;
  for (int seat = 0; seat < 4; seat++)
    if (tt_team(seat) == team && g->bid[seat] > 0) {
      team_bid += g->bid[seat];
      toward += g->books[seat];
    }
  return team_bid > 0 && toward < team_bid;
}

int sp_bot_choose(const sp_game *g, int seat)
{
  chooser ch = {.g = g, .hand = g->hand[seat], .n = g->n[seat], .seat = seat, .partner = tt_partner(seat)};
  ch.nlegal = sp_legal(ch.hand, ch.n, g->trick, g->ntrick, ch.legal);
  ch.w = sp_winning_play(g->trick, g->ntrick);
  bool need_more = sp_team_needs(g, tt_team(seat));
  int opp_nil = -1;
  for (int o = 0; o < 4; o++)
    if (tt_team(o) != tt_team(seat) && g->bid[o] != SP_NO_BID && nil_active(g, o)) opp_nil = o;
  int w_seat = ch.w >= 0 ? g->trick[ch.w].seat : -1;

  /* nil bidder protecting the nil: lose this trick at all costs */
  if (nil_active(g, seat)) {
    if (g->ntrick == 0) return cheapest(&ch, F_ANY);
    int under = pick(&ch, F_NOT_BEATS, value, true);
    if (under >= 0) return under;
    return cheapest(&ch, F_ANY); /* forced to win something; spend the least */
  }
  /* an opposing nil bidder is winning the trick: leave them in it */
  if (ch.w >= 0 && opp_nil >= 0 && w_seat == opp_nil) {
    int under = pick(&ch, F_NOT_BEATS, value, true);
    if (under >= 0) return under;
  }
  if (g->ntrick == 0) {
    if (nil_active(g, ch.partner)) return pick(&ch, F_ANY, value, true); /* cover partner: biggest card out front */
    if (!need_more) { /* bid is safe: lead junk, steer clear of suits opponents ruff */
      int i = cheapest(&ch, F_NOT_OPP_VOID);
      return i >= 0 ? i : cheapest(&ch, F_ANY);
    }
    /* cash a boss side card if the lead is safe from ruffs */
    for (int k = 0; k < ch.nlegal; k++) {
      sp_card c = ch.hand[ch.legal[k]];
      if (c.suit != TT_S && is_boss(&ch, c.suit, c.rank) && !opp_void(&ch, c.suit)) return ch.legal[k];
    }
    /* lead the boss spade: only reachable when spades are all we have */
    if (g->broken)
      for (int k = 0; k < ch.nlegal; k++) {
        sp_card c = ch.hand[ch.legal[k]];
        if (c.suit == TT_S && is_boss(&ch, TT_S, c.rank)) return ch.legal[k];
      }
    int i = cheapest(&ch, F_NOT_OPP_VOID);
    return i >= 0 ? i : cheapest(&ch, F_ANY);
  }
  /* following */
  if (w_seat == ch.partner) { /* partner has it: stay out of the way, spend the least */
    if (!need_more) {         /* shedding future winners is how a made team dodges bags */
      int i = dearest(&ch, F_NONSPADE_NOT_BEATS);
      return i >= 0 ? i : cheapest(&ch, F_ANY);
    }
    return cheapest(&ch, F_ANY);
  }
  if (need_more) {
    int i = cheapest(&ch, F_BEATS);
    if (i >= 0) return i;
  } else {
    int i = dearest(&ch, F_NONSPADE_NOT_BEATS);
    if (i >= 0) return i;
  }
  return cheapest(&ch, F_ANY);
}

/* ---- a hand, step by step ---- */

void sp_game_new(sp_game *g)
{
  memset(g, 0, sizeof *g);
  for (int s = 0; s < 4; s++) g->bid[s] = SP_NO_BID;
}

void sp_deal(sp_game *g, const sp_card hands[4][SP_HAND])
{
  for (int s = 0; s < 4; s++) {
    memcpy(g->hand[s], hands[s], sizeof g->hand[s]);
    g->n[s] = SP_HAND;
    sp_sort_hand(g->hand[s], SP_HAND);
    g->bid[s] = SP_NO_BID;
    g->books[s] = 0;
  }
  g->ntrick = 0;
  g->books_played = 0;
  g->broken = false;
  memset(g->voids, 0, sizeof g->voids);
  memset(g->played, 0, sizeof g->played);
  memset(g->result, 0, sizeof g->result);
  g->leader = g->turn = TT_WEST; /* left of the permanent dealer leads */
}

int sp_bid_order(int i)
{
  static const int o[4] = {TT_WEST, TT_NORTH, TT_EAST, TT_SOUTH};
  return o[i & 3];
}

int sp_bot_bid(const sp_game *g, int seat)
{
  return sp_suggest_bid(g->hand[seat], g->n[seat], g->bid, tt_partner(seat), SP_AGGRO[seat]);
}

void sp_set_bid(sp_game *g, int seat, int bid) { g->bid[seat] = bid; }

int sp_legal_now(const sp_game *g, int out[SP_HAND])
{
  return sp_legal(g->hand[g->turn], g->n[g->turn], g->trick, g->ntrick, out);
}

bool sp_play_card(sp_game *g, int idx)
{
  int seat = g->turn;
  sp_card c = g->hand[seat][idx];
  if (g->ntrick > 0 && c.suit != g->trick[0].card.suit) g->voids[seat][g->trick[0].card.suit] = true;
  g->played[c.suit][c.rank] = true;
  for (int i = idx; i < g->n[seat] - 1; i++) g->hand[seat][i] = g->hand[seat][i + 1];
  g->n[seat]--;
  g->trick[g->ntrick++] = (sp_play){(int8_t)seat, c};
  bool broke = false;
  if (c.suit == TT_S && !g->broken) {
    g->broken = true;
    broke = true;
  }
  if (g->ntrick < 4) g->turn = tt_next(seat);
  return broke;
}

int sp_take_book(sp_game *g)
{
  int winner = g->trick[sp_winning_play(g->trick, g->ntrick)].seat;
  g->books[winner]++;
  g->books_played++;
  g->ntrick = 0;
  g->leader = g->turn = winner;
  if (g->books_played == SP_HAND) {
    for (int t = 0; t < 2; t++) {
      g->result[t] = sp_score_team(t, g->bid, g->books, g->bags[t]);
      g->score[t] += g->result[t].delta;
      g->bags[t] = g->result[t].bags;
    }
    g->hands_played++;
  }
  return winner;
}

bool sp_hand_over(const sp_game *g) { return g->books_played == SP_HAND; }

int sp_game_winner(const sp_game *g)
{
  if ((g->score[0] >= SP_GAME_TO || g->score[1] >= SP_GAME_TO) && g->score[0] != g->score[1])
    return g->score[0] > g->score[1] ? 0 : 1;
  return -1;
}
