/* Pinochle rules, headless. Three modes:
 *   pinochle_test_rules [hands]         the invariant suite with its controls (CONTROL ... caught lines)
 *   pinochle_test_rules --dump N SEED   N seeded deals, one per line (S | W | N | E), for the Lua oracle
 *   pinochle_test_rules --play FILE [--mutate]
 *                                       plays the deals the way tests/oracle.lua plays the original Lua and logs
 *                                       every bid, trump, pass, meld, card and score; --mutate is the comparison's
 *                                       control (west bids a little hotter, so the logs must differ)
 */
#include "rules.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures, controls;
#define CHECK(cond, ...)                                                                                       \
  do {                                                                                                         \
    if (!(cond)) {                                                                                             \
      failures++;                                                                                              \
      printf("FAIL %s:%d: ", __FILE__, __LINE__);                                                              \
      printf(__VA_ARGS__);                                                                                     \
      printf("\n");                                                                                            \
    }                                                                                                          \
  } while (0)

static void control(const char *name, bool caught)
{
  if (caught) {
    controls++;
    printf("CONTROL %s caught\n", name);
  } else {
    failures++;
    printf("FAIL control %s was NOT caught\n", name);
  }
}

static void deal_from_deck(const pn_card deck[PN_DECK], pn_card hands[4][PN_HAND])
{
  int top = PN_DECK;
  for (int s = 0; s < 4; s++)
    for (int k = 0; k < PN_HAND; k++) hands[s][k] = deck[--top];
}

static void print_hands(pn_card hands[4][PN_HAND])
{
  for (int s = 0; s < 4; s++) {
    if (s) printf(" |");
    for (int k = 0; k < PN_HAND; k++) {
      char id[3];
      pn_card_id(hands[s][k], id);
      printf(" %s%d", id, hands[s][k].copy);
    }
  }
  printf("\n");
}

static pn_card C(const char *s)
{
  pn_card c;
  if (!pn_card_parse(s, &c)) {
    printf("FAIL bad card literal %s\n", s);
    exit(2);
  }
  return c;
}

static int meld_of(const char *const *ids, int n, int trump, pn_meld_list *l)
{
  pn_card h[PN_MAX_HAND];
  for (int i = 0; i < n; i++) h[i] = C(ids[i]);
  return pn_meld_score(h, n, trump, l);
}

typedef struct {
  bool log, mutate;
  bool illegal_probe; /* legality control: play an illegal card when one exists */
  bool drop_last;     /* 250 control: forget the last trick's ten */
  int violations;
} run_opts;

static void violation(run_opts *o, const char *what)
{
  o->violations++;
  if (!o->illegal_probe && !o->drop_last) {
    failures++;
    printf("FAIL %s\n", what);
  }
}

/* stats for the sanity bands */
static int st_hands, st_forced, st_set, st_made, st_trump[4], st_chosen, st_chosen_set;

/* An independent obligation check from the rule text: follow + head; void -> trump; trumped -> overtrump. */
static bool obeys(const pn_card *hand, int n, const pn_play *trick, int nt, int trump, pn_card c)
{
  if (!nt) return true;
  int led = trick[0].card.suit;
  pn_card best = trick[0].card;
  for (int i = 1; i < nt; i++) {
    pn_card x = trick[i].card;
    if ((x.suit == best.suit && x.rank > best.rank) || (x.suit == trump && best.suit != trump)) best = x;
  }
  bool has_led = false, can_head = false, has_trump = false, can_over = false;
  for (int i = 0; i < n; i++) {
    if (hand[i].suit == led) {
      has_led = true;
      if (!(best.suit == trump && led != trump) && hand[i].rank > best.rank) can_head = true;
    }
    if (hand[i].suit == trump) {
      has_trump = true;
      if (best.suit == trump && hand[i].rank > best.rank) can_over = true;
    }
  }
  if (has_led) {
    if (c.suit != led) return false;
    if (can_head && !(c.rank > best.rank)) return false;
    return true;
  }
  if (has_trump) {
    if (best.suit == trump) return can_over ? (c.suit == trump && c.rank > best.rank) : true;
    return c.suit == trump;
  }
  return true;
}

static void play_hand(pn_game *g, pn_card hands[4][PN_HAND], run_opts *o)
{
  pn_deal(g, hands);
  for (int i = 0; i < 4; i++) {
    int seat = pn_bid_order(i), suit;
    int b = pn_suggest_bid(g->hand[seat], g->n[seat], PN_AGGRO[seat] + (o->mutate && seat == TT_WEST ? 0.6 : 0),
                           g->high_bid, &suit);
    if (b && (b < pn_bid_floor(g) || b % 10)) violation(o, "a bid below the floor or off the tens");
    if (b) g->want_trump[seat] = suit;
    pn_bid(g, seat, b);
    if (o->log) printf("B %d %d\n", seat, b);
  }
  if (g->forced && o->log) printf("F\n");
  int trump = pn_best_trump(g->hand[g->declarer], g->n[g->declarer], NULL);
  if (g->declarer != TT_SOUTH && trump != g->want_trump[g->declarer]) violation(o, "named a suit it did not bid on");
  pn_name_trump(g, trump);
  if (o->log) printf("R %d\n", trump);
  st_trump[trump]++;

  int partner = tt_partner(g->declarer), idx[PN_PASS_N];
  for (int dir = 0; dir < 2; dir++) {
    int from = dir ? g->declarer : partner, to = dir ? partner : g->declarer;
    if (dir) pn_choose_return(g->hand[from], g->n[from], trump, idx);
    else pn_choose_pass(g->hand[from], g->n[from], trump, idx);
    if (o->log) {
      printf("X %d", from);
      for (int k = 0; k < PN_PASS_N; k++) {
        char id[3];
        pn_card_id(g->hand[from][idx[k]], id);
        printf(" %s", id);
      }
      printf("\n");
    }
    for (int k = 1; k < PN_PASS_N; k++)
      if (idx[k] == idx[k - 1]) violation(o, "the same card passed twice");
    pn_pass_cards(g, from, to, idx);
  }
  pn_lay_meld(g);
  for (int s = 0; s < 4; s++) {
    if (g->n[s] != PN_HAND) violation(o, "a hand is not twelve after the pass");
    if (o->log) {
      printf("M %d %d ", s, g->meld[s].total);
      for (int k = 0; k < g->meld[s].n; k++) {
        char nm[40];
        pn_meld_name(&g->meld[s].m[k], nm, sizeof nm);
        printf("%s%s=%d", k ? "," : "", nm, g->meld[s].m[k].pts);
      }
      printf("\n");
    }
  }
  int seen[4][7] = {{0}};
  int tricks_total = 0;
  for (int t = 0; t < PN_HAND; t++) {
    for (int k = 0; k < 4; k++) {
      int seat = g->turn, legal[PN_MAX_HAND], nl = pn_legal_now(g, legal);
      int i = pn_bot_play(g, seat);
      if (o->illegal_probe)
        for (int x = 0; x < g->n[seat]; x++) {
          bool ok = false;
          for (int j = 0; j < nl; j++) ok |= legal[j] == x;
          if (!ok) {
            i = x;
            break;
          }
        }
      pn_card c = g->hand[seat][i];
      if (!obeys(g->hand[seat], g->n[seat], g->trick, g->ntrick, trump, c)) violation(o, "broke a play obligation");
      if (++seen[c.suit][c.rank] > 2) violation(o, "a card played three times");
      if (o->log) {
        char id[3];
        pn_card_id(c, id);
        printf("P %d %s\n", seat, id);
      }
      pn_play_card(g, i);
    }
    int w = pn_take_trick(g);
    int pts = g->last_points;
    if (o->drop_last && t == PN_HAND - 1) pts -= PN_LAST_TRICK;
    tricks_total += pts;
    if (o->log) printf("T %d %d\n", w, g->last_points);
  }
  if (tricks_total != PN_HAND_POINTS) violation(o, "a hand's trick points are not 250");
  int dt = tt_team(g->declarer);
  st_hands++;
  st_forced += g->forced;
  if (!g->forced) {
    st_chosen++;
    st_chosen_set += !g->result[dt].made;
  }
  if (g->result[dt].made) st_made++;
  else st_set++;
  if (o->log) printf("S %d %d %d %d\n", g->result[0].delta, g->result[1].delta, g->score[0], g->score[1]);
}

static int run_file(const char *path, bool mutate)
{
  FILE *f = fopen(path, "r");
  if (!f) {
    fprintf(stderr, "cannot open %s\n", path);
    return 2;
  }
  char line[1024];
  pn_game g;
  pn_game_new(&g);
  run_opts o = {.log = true, .mutate = mutate};
  while (fgets(line, sizeof line, f)) {
    pn_card hands[4][PN_HAND];
    int seat = 0, k = 0;
    for (char *tok = strtok(line, " \n"); tok; tok = strtok(NULL, " \n")) {
      if (!strcmp(tok, "|")) {
        seat++;
        k = 0;
        continue;
      }
      if (seat > 3 || k >= PN_HAND || !pn_card_parse(tok, &hands[seat][k++])) {
        fprintf(stderr, "bad deal line\n");
        return 2;
      }
    }
    play_hand(&g, hands, &o);
    int w = pn_winner(g.score, tt_team(g.declarer));
    if (w >= 0) {
      printf("G %d\n", w);
      pn_game_new(&g);
    }
  }
  fclose(f);
  return failures ? 1 : 0;
}

static void unit_checks(void)
{
  pn_meld_list l;
  /* a bare trump run is 150, not 190: the run absorbs its own K-Q (both class A) */
  const char *run[] = {"AS1", "TS1", "KS1", "QS1", "JS1"};
  int m = meld_of(run, 5, TT_S, &l);
  CHECK(m == 150 && l.n == 1, "bare run = 150 (%d, %d melds)", m, l.n);
  control("meld: a bare run paid as run plus royal marriage", m != 190);
  /* run + a spare K-Q of trump = 190 */
  const char *run2[] = {"AS1", "TS1", "KS1", "QS1", "JS1", "KS2", "QS2"};
  CHECK(meld_of(run2, 7, TT_S, NULL) == 190, "run + royal marriage = 190");
  /* Q spades in a marriage AND a pinochle: different classes, both pay (20 + 40) */
  const char *qs[] = {"KS1", "QS1", "JD1"};
  m = meld_of(qs, 3, TT_H, &l);
  CHECK(m == 60, "marriage in spades + pinochle = 60 (%d)", m);
  control("meld: one queen refused for both classes", m != 20 && m != 40);
  /* the pinochle while spades is trump: royal marriage 40 + pinochle 40 */
  CHECK(meld_of(qs, 3, TT_S, NULL) == 80, "royal marriage + pinochle");
  const char *dp[] = {"QS1", "QS2", "JD1", "JD2"};
  CHECK(meld_of(dp, 4, TT_C, NULL) == 300, "double pinochle 300");
  const char *ar[] = {"AS1", "AH1", "AC1", "AD1", "KS1", "KH1", "KC1", "KD1"};
  CHECK(meld_of(ar, 8, TT_C, NULL) == 180, "aces + kings around = 180 (%d)",
        meld_of(ar, 8, TT_C, NULL));
  const char *dix[] = {"9H1", "9H2", "9S1"};
  CHECK(meld_of(dix, 3, TT_H, NULL) == 20, "two dixes");
  /* a full spade holding tops out at 1520 (double run + both dixes) */
  const char *full[] = {"AS1", "AS2", "TS1", "TS2", "KS1", "KS2", "QS1", "QS2", "JS1", "JS2", "9S1", "9S2"};
  CHECK(meld_of(full, 12, TT_S, NULL) == 1520, "full spades = 1520 (%d)", meld_of(full, 12, TT_S, NULL));
  char nm[40];
  pn_meld_score((pn_card[]){C("AS1"), C("AH1"), C("AC1"), C("AD1")}, 4, TT_S, &l);
  pn_meld_name(&l.m[0], nm, sizeof nm);
  CHECK(!strcmp(nm, "ACES AROUND"), "named %s", nm);

  /* legality: must head the trick even over a partner, must trump when void, overtrump when able */
  pn_card h[4] = {C("AH1"), C("9H1"), C("TS1"), C("JD1")};
  pn_play t1[1] = {{TT_WEST, C("KH1")}};
  int out[PN_MAX_HAND], n = pn_legal(h, 4, t1, 1, TT_S, out);
  CHECK(n == 1 && out[0] == 0, "must beat the king of hearts with the ace");
  control("legality: following low when able to head", n != 2);
  pn_play t2[1] = {{TT_WEST, C("KC1")}};
  n = pn_legal(h, 4, t2, 1, TT_S, out);
  CHECK(n == 1 && out[0] == 2, "void in clubs: must trump");
  pn_play t3[2] = {{TT_WEST, C("KC1")}, {TT_NORTH, C("AS1")}};
  n = pn_legal(h, 4, t3, 2, TT_S, out);
  CHECK(n == 4, "cannot overtrump the ace: free discard (%d)", n);
  pn_play t4[2] = {{TT_WEST, C("KH2")}, {TT_NORTH, C("9S2")}};
  n = pn_legal(h, 4, t4, 2, TT_S, out);
  CHECK(n == 2, "hearts led, trumped: follow hearts, no heading needed (%d)", n);
  /* identical cards: the first played wins */
  pn_play t5[4] = {{1, C("AH1")}, {2, C("AH2")}, {3, C("9H1")}, {0, C("TH1")}};
  CHECK(pn_winning_play(t5, 4, TT_S) == 0, "first of two identical aces wins");
  control("winner: the second identical card", pn_winning_play(t5, 4, TT_S) != 1);

  /* scoring */
  pn_team_result r = pn_score_team(120, 150, 260);
  CHECK(r.made && r.delta == 270, "made 260 with 270");
  r = pn_score_team(60, 150, 260);
  CHECK(!r.made && r.delta == -260, "set loses the bid (%d)", r.delta);
  control("scoring: set scored as the shortfall", r.delta != 210 - 260);
  int sc[2] = {1510, 1600};
  CHECK(pn_winner(sc, 0) == 0, "both cross: the declaring team wins");
}

int main(int argc, char **argv)
{
  if (argc >= 4 && !strcmp(argv[1], "--dump")) {
    int n = atoi(argv[2]);
    tt_rng rng;
    tt_rng_seed(&rng, (uint32_t)strtoul(argv[3], NULL, 10));
    for (int i = 0; i < n; i++) {
      pn_card deck[PN_DECK], hands[4][PN_HAND];
      pn_new_deck(deck, &rng);
      deal_from_deck(deck, hands);
      print_hands(hands);
    }
    return 0;
  }
  if (argc >= 3 && !strcmp(argv[1], "--play")) return run_file(argv[2], argc >= 4 && !strcmp(argv[3], "--mutate"));

  int hands_n = argc >= 2 ? atoi(argv[1]) : 3000;
  unit_checks();

  tt_rng rng;
  tt_rng_seed(&rng, 20261201);
  pn_game g;
  pn_game_new(&g);
  int games = 0;
  for (int h = 0; h < hands_n; h++) {
    pn_card deck[PN_DECK], hands[4][PN_HAND];
    pn_new_deck(deck, &rng);
    deal_from_deck(deck, hands);
    run_opts o = {0};
    play_hand(&g, hands, &o);
    if (pn_winner(g.score, tt_team(g.declarer)) >= 0) {
      games++;
      pn_game_new(&g);
    }
  }
  double set_rate = (double)st_chosen_set / (st_chosen ? st_chosen : 1);
  printf("ok   %d hands, %d games; %d forced; chosen contracts set %.0f%%; trump S %d H %d C %d D %d\n", st_hands,
         games, st_forced, set_rate * 100, st_trump[0], st_trump[1], st_trump[2], st_trump[3]);
  CHECK(set_rate > 0.10 && set_rate < 0.45, "chosen set rate %.2f outside 10..45%%", set_rate);
  int lo = st_trump[0], hi = st_trump[0];
  for (int s = 1; s < 4; s++) {
    if (st_trump[s] < lo) lo = st_trump[s];
    if (st_trump[s] > hi) hi = st_trump[s];
  }
  /* spades leads a little (the pinochle is a spade queen); the old tie bug named spades 39% vs diamonds 17% */
  CHECK(hi < st_hands * 0.36 && lo > st_hands * 0.18, "trump share out of band");

  {
    run_opts o = {.illegal_probe = true};
    for (int h = 0; h < 6; h++) {
      pn_card deck[PN_DECK], hands[4][PN_HAND];
      pn_new_deck(deck, &rng);
      deal_from_deck(deck, hands);
      play_hand(&g, hands, &o);
    }
    control("invariants: an illegal card played", o.violations > 0);
  }
  {
    run_opts o = {.drop_last = true};
    pn_card deck[PN_DECK], hands[4][PN_HAND];
    pn_new_deck(deck, &rng);
    deal_from_deck(deck, hands);
    play_hand(&g, hands, &o);
    control("invariants: a hand without the last trick's ten", o.violations > 0);
  }
  if (failures) {
    printf("%d failures\n", failures);
    return 1;
  }
  printf("ok   pinochle rules (%d controls caught)\n", controls);
  return 0;
}
