/* pinochle rules: four-handed partnership pinochle, pure C (no engine), ported from the original Lua cart (rules.lua,
 * meld.lua, scoring.lua, bot.lua) rule for rule and number for number. Shaped after spades on purpose: same seats,
 * same flow, same calls.
 *
 * 48 cards: two each of A, 10, K, Q, J, 9 per suit, and the TEN RANKS SECOND. Twelve each, dealt four at a time.
 * Bidding opens at 250 in tens; west first, you LAST; pass is final; all four pass and you (the dealer) take it at
 * 250. The high bidder names trump; the declarer's partner passes four across, the declarer four back. Meld (three
 * classes, a card serves once per class), then twelve tricks: A, 10, K count ten each, last trick ten, 250 a hand.
 * Make it: meld + tricks. Set: minus the bid, meld lost. Defenders always score. First to 1500; both cross in one
 * hand and the declaring team wins.
 *
 * Play obligations, strictest standard form: follow suit and beat the winner if you can (even your partner's);
 * void, trump; trumped, overtrump if you can, else anything. Two identical cards: the first played wins. */
#ifndef PINOCHLE_RULES_H
#define PINOCHLE_RULES_H

#include <stdbool.h>
#include "tt_cards.h"

#define PN_HAND 12
#define PN_DECK 48
#define PN_MAX_HAND 16 /* the declarer holds sixteen mid-pass */
#define PN_MIN_BID 250
#define PN_BID_STEP 10
#define PN_GAME_TO 1500
#define PN_LAST_TRICK 10
#define PN_HAND_POINTS 250
#define PN_PASS_N 4
#define PN_MAX_MELDS 16

/* ranks by trick-taking power */
enum { PN_9 = 1, PN_J = 2, PN_Q = 3, PN_K = 4, PN_T = 5, PN_A = 6 };

typedef struct { uint8_t suit, rank, copy; } pn_card; /* copy 1 or 2: the two identical cards */
typedef struct { int8_t seat; pn_card card; } pn_play;

enum {
  PN_M_RUN, PN_M_DOUBLE_RUN, PN_M_ROYAL_MARRIAGE, PN_M_MARRIAGE, PN_M_DIX, PN_M_PINOCHLE, PN_M_DOUBLE_PINOCHLE,
  PN_M_AROUND, PN_M_DOUBLE_AROUND
};
typedef struct { uint8_t kind, suit, rank; int16_t pts; } pn_meld; /* suit for run/marriage, rank for arounds */
typedef struct { pn_meld m[PN_MAX_MELDS]; int n, total; } pn_meld_list;

typedef struct { int meld, tricks, bid, delta; bool declaring, made; } pn_team_result;

typedef struct {
  pn_card hand[4][PN_MAX_HAND];
  int n[4];
  int score[2];
  /* the auction */
  int high_bid, declarer;     /* declarer -1 until someone bids */
  bool passed[4];
  int want_trump[4];          /* the suit a CPU had in mind when it bid */
  bool forced;                /* everyone passed: the dealer's team took it at the minimum */
  int trump;                  /* -1 until named */
  /* meld and tricks */
  pn_meld_list meld[4];
  int team_meld[2], team_tricks[2];
  pn_play trick[4];
  int ntrick, leader, turn, tricks_played;
  int last_winner, last_points;
  pn_team_result result[2];
  int hands_played;
} pn_game;

/* ---- deck and hand ---- */
void pn_new_deck(pn_card deck[PN_DECK], tt_rng *rng);
void pn_sort_hand(pn_card *hand, int n, int trump); /* trump (or -1) first, then S H C D; high left; copy 1 first */
int pn_counter(pn_card c);                          /* ten for A, 10, K */
char pn_rank_char(int rank);                        /* 'A' 'T' 'K' 'Q' 'J' '9' */
void pn_card_id(pn_card c, char out[3]);            /* the art's name: "TS" */
bool pn_card_parse(const char *s, pn_card *out);    /* "TS1" */

/* ---- legality and tricks ---- */
int pn_legal(const pn_card *hand, int n, const pn_play *trick, int ntrick, int trump, int out[PN_MAX_HAND]);
int pn_winning_play(const pn_play *trick, int ntrick, int trump);

/* ---- meld ---- */
int pn_meld_score(const pn_card *hand, int n, int trump, pn_meld_list *out); /* out may be NULL */
int pn_best_trump(const pn_card *hand, int n, int *pts);
void pn_meld_name(const pn_meld *m, char *out, int cap); /* "ROYAL MARRIAGE", "KINGS AROUND", "RUN IN SPADES" */

/* ---- scoring ---- */
pn_team_result pn_score_team(int meld, int tricks, int bid); /* bid 0 for the defenders */
int pn_winner(const int score[2], int declaring_team);       /* -1 none */

/* ---- the CPU ---- */
extern const double PN_AGGRO[4];
double pn_estimate_tricks(const pn_card *hand, int n, int trump);
int pn_suggest_bid(const pn_card *hand, int n, double aggro, int high_bid, int *suit); /* 0 = pass */
void pn_choose_pass(const pn_card *hand, int n, int trump, int out[PN_PASS_N]);   /* partner: its best four */
void pn_choose_return(const pn_card *hand, int n, int trump, int out[PN_PASS_N]); /* declarer: its worst four */
int pn_bot_play(const pn_game *g, int seat);

/* ---- a hand, step by step ---- */
void pn_game_new(pn_game *g);
void pn_deal(pn_game *g, const pn_card hands[4][PN_HAND]);
int pn_bid_order(int i);                    /* W, N, E, S */
int pn_bid_floor(const pn_game *g);         /* the least legal bid now */
void pn_bid(pn_game *g, int seat, int bid); /* 0 = pass; after the last seat, applies the forced bid */
void pn_name_trump(pn_game *g, int suit);
/* Move four cards (indices into from's hand) from one seat to another and re-sort the receiver with trump. */
void pn_pass_cards(pn_game *g, int from, int to, const int idx[PN_PASS_N]);
void pn_lay_meld(pn_game *g);              /* scores every seat's meld; sorts your hand with trump; declarer leads */
int pn_legal_now(const pn_game *g, int out[PN_MAX_HAND]);
void pn_play_card(pn_game *g, int idx);    /* g->turn plays */
int pn_take_trick(pn_game *g);             /* returns the winner; scores the hand after the twelfth */
bool pn_hand_over(const pn_game *g);

#endif
