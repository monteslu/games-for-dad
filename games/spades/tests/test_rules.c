/* Spades rules, headless. Three modes:
 *   spades_test_rules [games]          the invariant suite with its controls (CONTROL ... caught lines)
 *   spades_test_rules --dump N SEED    N seeded deals, one per line (S | W | N | E hands), for the Lua oracle
 *   spades_test_rules --play FILE [--mutate]
 *                                      plays the deals the way tests/oracle.lua plays the original Lua, printing
 *                                      every bid, card, book and score; --mutate is the comparison's control (it
 *                                      nudges one seat's bidding, so the logs must differ)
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

static void deal_from_deck(const sp_card deck[52], sp_card hands[4][SP_HAND])
{
  /* the original: hands[seat] takes 13 from the END of the deck, seat by seat */
  int top = 52;
  for (int s = 0; s < 4; s++)
    for (int k = 0; k < SP_HAND; k++) hands[s][k] = deck[--top];
}

static void print_hands(sp_card hands[4][SP_HAND])
{
  for (int s = 0; s < 4; s++) {
    if (s) printf(" |");
    for (int k = 0; k < SP_HAND; k++) {
      char id[3];
      sp_card_id(hands[s][k], id);
      printf(" %s", id);
    }
  }
  printf("\n");
}

/* ---- an independent scorer: the table re-derived from the rule text, not from sp_score_team ---- */
static int indep_delta(int team, const int bid[4], const int books[4], int bags_before, int *bags_after)
{
  int a = team, b = team + 2, delta = 0, bags = bags_before;
  int need = 0, took = 0;
  if (bid[a] == 0) {
    delta += books[a] ? -100 : 100;
    bags += books[a];
  } else {
    need += bid[a];
    took += books[a];
  }
  if (bid[b] == 0) {
    delta += books[b] ? -100 : 100;
    bags += books[b];
  } else {
    need += bid[b];
    took += books[b];
  }
  if (need) {
    if (took >= need) {
      delta += 10 * need + (took - need);
      bags += took - need;
    } else
      delta -= 10 * need;
  }
  int pens = bags / 10;
  delta -= 100 * pens;
  *bags_after = bags - 10 * pens;
  return delta;
}

/* ---- play one hand with the CPU on every seat, checking every invariant on the way ---- */
typedef struct {
  bool log;
  bool mutate;        /* the comparison's control */
  bool illegal_probe; /* the legality check's control: play the first ILLEGAL card when one exists */
  bool bad_scorer;    /* the score check's control: forget the bag penalty */
  int violations;     /* invariant failures seen (counted, so a control can read them) */
} run_opts;

static void violation(run_opts *o, const char *what)
{
  o->violations++;
  if (!o->illegal_probe && !o->bad_scorer) {
    failures++;
    printf("FAIL %s\n", what);
  }
}

static void play_hand(sp_game *g, sp_card hands[4][SP_HAND], run_opts *o)
{
  sp_deal(g, hands);
  for (int i = 0; i < 4; i++) {
    int seat = sp_bid_order(i);
    int b = sp_bot_bid(g, seat);
    if (o->mutate && seat == TT_EAST) b = b < 7 ? b + 1 : 1;
    if (b < 0 || b > 13) violation(o, "bid out of range");
    sp_set_bid(g, seat, b);
    if (o->log) printf("B %d %d\n", seat, b);
  }
  bool seen[4][15] = {{0}};
  int bags_before[2] = {g->bags[0], g->bags[1]};
  for (int book = 0; book < SP_HAND; book++) {
    if (g->turn != g->leader) violation(o, "turn is not the leader at a book's start");
    for (int k = 0; k < 4; k++) {
      int legal[SP_HAND], nl = sp_legal_now(g, legal);
      int seat = g->turn, idx = sp_bot_choose(g, seat);
      if (o->illegal_probe) { /* pick a card the rule forbids, if there is one */
        for (int i = 0; i < g->n[seat]; i++) {
          bool ok = false;
          for (int j = 0; j < nl; j++) ok |= legal[j] == i;
          if (!ok) {
            idx = i;
            break;
          }
        }
      }
      sp_card c = g->hand[seat][idx];
      /* legality re-derived from the rule text */
      bool has_led = false, has_other = false;
      for (int i = 0; i < g->n[seat]; i++) {
        if (g->ntrick && g->hand[seat][i].suit == g->trick[0].card.suit) has_led = true;
        if (g->hand[seat][i].suit != TT_S) has_other = true;
      }
      if (g->ntrick && has_led && c.suit != g->trick[0].card.suit) violation(o, "did not follow suit");
      if (!g->ntrick && c.suit == TT_S && has_other) violation(o, "led a spade holding another suit");
      if (seen[c.suit][c.rank]) violation(o, "a card was played twice");
      seen[c.suit][c.rank] = true;
      if (o->log) {
        char id[3];
        sp_card_id(c, id);
        printf("P %d %s\n", seat, id);
      }
      sp_play_card(g, idx);
    }
    /* the book's winner re-derived: highest spade, else highest of the suit led */
    int best = 0, led = g->trick[0].card.suit;
    for (int i = 1; i < 4; i++) {
      sp_card c = g->trick[i].card, b = g->trick[best].card;
      bool better = (c.suit == TT_S) ? (b.suit != TT_S || c.rank > b.rank)
                                     : (b.suit == led && c.suit == led && c.rank > b.rank);
      if (better) best = i;
    }
    int expect = g->trick[best].seat;
    int winner = sp_take_book(g);
    if (winner != expect) violation(o, "book went to the wrong seat");
    if (o->log) printf("T %d\n", winner);
  }
  int total = 0;
  for (int s = 0; s < 4; s++) {
    total += g->books[s];
    if (g->n[s]) violation(o, "a hand was not empty at the end");
  }
  if (total != SP_HAND) violation(o, "books do not total 13");
  for (int t = 0; t < 2; t++) {
    int bags_after, d = indep_delta(t, g->bid, g->books, bags_before[t], &bags_after);
    int got = g->result[t].delta, got_bags = g->result[t].bags;
    if (o->bad_scorer && g->result[t].penalty) got += SP_BAG_PENALTY; /* forget the bag penalty */
    if (d != got || bags_after != got_bags) violation(o, "hand score differs from the scoring table");
  }
  if (o->log)
    printf("S %d %d %d %d %d %d\n", g->result[0].delta, g->result[1].delta, g->result[0].bags, g->result[1].bags,
           g->score[0], g->score[1]);
}

static int run_file(const char *path, bool mutate)
{
  FILE *f = fopen(path, "r");
  if (!f) {
    fprintf(stderr, "cannot open %s\n", path);
    return 2;
  }
  char line[1024];
  sp_game g;
  sp_game_new(&g);
  run_opts o = {.log = true, .mutate = mutate};
  while (fgets(line, sizeof line, f)) {
    sp_card hands[4][SP_HAND];
    int seat = 0, k = 0;
    for (char *tok = strtok(line, " \n"); tok; tok = strtok(NULL, " \n")) {
      if (!strcmp(tok, "|")) {
        seat++;
        k = 0;
        continue;
      }
      if (seat > 3 || k >= SP_HAND || !sp_card_parse(tok, &hands[seat][k++])) {
        fprintf(stderr, "bad deal line\n");
        return 2;
      }
    }
    play_hand(&g, hands, &o);
    int w = sp_game_winner(&g);
    if (w >= 0) {
      printf("G %d\n", w);
      sp_game_new(&g);
    }
  }
  fclose(f);
  return failures ? 1 : 0;
}

/* ---- unit checks ---- */
static void unit_checks(void)
{
  int bid[4], books[4];
  /* made: 4+3 bid, took 9: 70 + 2 bags */
  int b1[4] = {4, 2, 3, 2}, k1[4] = {5, 2, 4, 2};
  memcpy(bid, b1, sizeof bid);
  memcpy(books, k1, sizeof books);
  sp_team_result r = sp_score_team(0, bid, books, 0);
  CHECK(r.delta == 72 && r.bags == 2 && r.made == 1, "made 7 with 9: %d bags %d", r.delta, r.bags);
  control("scoring: a made bid scored as set", !(r.delta == -70));
  /* set */
  int k2[4] = {3, 2, 3, 5};
  r = sp_score_team(0, bid, k2, 0);
  CHECK(r.delta == -70 && r.made == 0, "set 7 with 6: %d", r.delta);
  /* bag penalty: 9 bags carried + 2 = 11 -> -100, 1 left */
  r = sp_score_team(0, bid, k1, 9);
  CHECK(r.delta == 72 - 100 && r.bags == 1 && r.penalty, "bag penalty: %d bags %d", r.delta, r.bags);
  /* nil made, partner bid 4 took 4 */
  int b3[4] = {0, 3, 4, 3}, k3[4] = {0, 4, 4, 5};
  r = sp_score_team(0, b3, k3, 0);
  CHECK(r.delta == 140 && r.bags == 0 && r.nil_made[0], "nil made: %d", r.delta);
  /* nil failed with 2 books: those books are bags, and do not help the partner's 4 (who took 3: set) */
  int k4[4] = {2, 4, 3, 4};
  r = sp_score_team(0, b3, k4, 0);
  CHECK(r.delta == -100 - 40 && r.bags == 2, "nil failed: %d bags %d", r.delta, r.bags);
  control("scoring: a failed nil's books counted toward the partner", r.toward == 3);

  /* legality: leading with spades and one heart must lead the heart */
  sp_card h[3] = {{TT_S, 14}, {TT_S, 3}, {TT_H, 2}};
  int out[SP_HAND];
  int n = sp_legal(h, 3, NULL, 0, out);
  CHECK(n == 1 && out[0] == 2, "lead: only the heart is legal (%d)", n);
  control("legality: a spade lead allowed while holding a heart", !(n == 3));
  sp_card s2[2] = {{TT_S, 14}, {TT_S, 3}};
  n = sp_legal(s2, 2, NULL, 0, out);
  CHECK(n == 2, "lead: all spades may lead a spade");
  sp_play t1[1] = {{TT_WEST, {TT_D, 10}}};
  n = sp_legal(h, 3, t1, 1, out);
  CHECK(n == 3, "void in diamonds: anything goes (%d)", n);
  sp_play t2[1] = {{TT_WEST, {TT_H, 10}}};
  n = sp_legal(h, 3, t2, 1, out);
  CHECK(n == 1 && out[0] == 2, "follow hearts");
  /* winner: a low spade ruffs the ace */
  sp_play t3[4] = {{1, {TT_H, 14}}, {2, {TT_H, 3}}, {3, {TT_S, 2}}, {0, {TT_D, 14}}};
  CHECK(sp_winning_play(t3, 4) == 2, "the deuce of spades takes the ace of hearts");
  sp_play t4[4] = {{1, {TT_H, 9}}, {2, {TT_D, 14}}, {3, {TT_H, 12}}, {0, {TT_H, 10}}};
  CHECK(sp_winning_play(t4, 4) == 2, "an off-suit ace does not win");
  control("winner: off-suit ace", sp_winning_play(t4, 4) != 1);

  /* nil bid: a junk hand bids nil, a strong one never does */
  sp_card junk[13];
  sp_card_parse("4S", &junk[0]);
  const char *j[13] = {"4S", "2S", "9H", "7H", "5H", "3H", "8C", "6C", "4C", "2C", "9D", "7D", "QD"};
  for (int i = 0; i < 13; i++) sp_card_parse(j[i], &junk[i]);
  int nob[4] = {SP_NO_BID, SP_NO_BID, SP_NO_BID, SP_NO_BID};
  CHECK(sp_suggest_bid(junk, 13, nob, TT_NORTH, 0) == 0, "junk hand bids nil");
  int pnil[4] = {SP_NO_BID, SP_NO_BID, 0, SP_NO_BID};
  int cov = sp_suggest_bid(junk, 13, pnil, TT_NORTH, 0);
  CHECK(cov >= 1, "never nil over a partner's nil (%d)", cov);
  control("bid: two nils on one team", cov != 0);
}

int main(int argc, char **argv)
{
  if (argc >= 4 && !strcmp(argv[1], "--dump")) {
    int n = atoi(argv[2]);
    tt_rng rng;
    tt_rng_seed(&rng, (uint32_t)strtoul(argv[3], NULL, 10));
    for (int i = 0; i < n; i++) {
      sp_card deck[52], hands[4][SP_HAND];
      sp_new_deck(deck, &rng);
      deal_from_deck(deck, hands);
      print_hands(hands);
    }
    return 0;
  }
  if (argc >= 3 && !strcmp(argv[1], "--play")) return run_file(argv[2], argc >= 4 && !strcmp(argv[3], "--mutate"));

  int games = argc >= 2 ? atoi(argv[1]) : 200;
  unit_checks();

  tt_rng rng;
  tt_rng_seed(&rng, 20261201);
  sp_game g;
  int hands_total = 0, nils = 0, made = 0, set = 0, wins[2] = {0, 0}, longest = 0;
  for (int gi = 0; gi < games; gi++) {
    sp_game_new(&g);
    int hands_this = 0;
    while (sp_game_winner(&g) < 0) {
      sp_card deck[52], hands[4][SP_HAND];
      sp_new_deck(deck, &rng);
      deal_from_deck(deck, hands);
      run_opts o = {0};
      play_hand(&g, hands, &o);
      hands_total++;
      hands_this++;
      for (int s = 0; s < 4; s++) nils += g.bid[s] == 0;
      for (int t = 0; t < 2; t++) {
        made += g.result[t].made == 1;
        set += g.result[t].made == 0;
      }
      if (hands_this > 80) {
        failures++;
        printf("FAIL a game ran past 80 hands\n");
        break;
      }
    }
    if (hands_this > longest) longest = hands_this;
    if (sp_game_winner(&g) >= 0) wins[sp_game_winner(&g)]++;
  }
  printf("ok   %d games, %d hands (longest %d), %d nil bids, team bids made %d set %d, wins us %d them %d\n", games,
         hands_total, longest, nils, made, set, wins[0], wins[1]);
  CHECK(nils > 0, "nobody ever bid nil");
  CHECK(set > 0 && made > set, "made/set balance looks wrong: made %d set %d", made, set);

  /* the invariant checks' controls: each must see violations */
  {
    sp_game_new(&g);
    run_opts o = {.illegal_probe = true};
    for (int h = 0; h < 4; h++) {
      sp_card deck[52], hands[4][SP_HAND];
      sp_new_deck(deck, &rng);
      deal_from_deck(deck, hands);
      play_hand(&g, hands, &o);
    }
    control("invariants: an illegal card played", o.violations > 0);
  }
  {
    run_opts o = {.bad_scorer = true};
    int pens = 0;
    for (int gi = 0; gi < 6; gi++) {
      sp_game_new(&g);
      while (sp_game_winner(&g) < 0 && g.hands_played < 60) {
        sp_card deck[52], hands[4][SP_HAND];
        sp_new_deck(deck, &rng);
        deal_from_deck(deck, hands);
        play_hand(&g, hands, &o);
        pens += g.result[0].penalty + g.result[1].penalty;
      }
    }
    control("invariants: the bag penalty forgotten", pens > 0 && o.violations > 0);
  }

  if (failures) {
    printf("%d failures\n", failures);
    return 1;
  }
  printf("ok   spades rules (%d controls caught)\n", controls);
  return 0;
}
