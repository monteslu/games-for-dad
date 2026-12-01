/* spades rules: partnership spades, pure C (no engine), ported from the original Lua cart (rules.lua, scoring.lua,
 * bot.lua) rule for rule and number for number. The view drives a hand through these calls at its animation beats;
 * the headless tests drive the same calls with no view at all, and compare whole games against the original Lua.
 *
 * The game: 52 cards, ace high, spades always trump, 13 each. West, partner, east bid, you bid LAST (you are the
 * permanent dealer, so you always bid with every other bid on the table). West leads the first book with any
 * non-spade; the taker leads after that. Spades cannot be LED while the leader holds any other suit (the house rule,
 * stricter than "until broken"). Make the team bid: 10 per book bid, +1 per bag; set: -10 per book bid; nil +-100
 * on the bidder alone; ten bags cost 100. First team to 500. No blind nil. */
#ifndef SPADES_RULES_H
#define SPADES_RULES_H

#include <stdbool.h>
#include "tt_cards.h"

#define SP_HAND 13
#define SP_GAME_TO 500
#define SP_NIL_VALUE 100
#define SP_BAG_LIMIT 10
#define SP_BAG_PENALTY 100
#define SP_NO_BID (-1)

typedef struct { uint8_t suit, rank; } sp_card; /* rank 2..14, ace high */
typedef struct { int8_t seat; sp_card card; } sp_play;

/* One team's hand result: the scoring table's answer for (bids, books, bags, nil). */
typedef struct {
  int delta, team_bid, toward, bag_add, bags;
  int made;            /* 1 made, 0 set, -1 no non-nil bid on the team */
  bool penalty;        /* the ten-bag penalty landed this hand */
  int nil_seat[2];     /* seats that bid nil, -1 if none */
  bool nil_made[2];
} sp_team_result;

typedef struct {
  sp_card hand[4][SP_HAND];
  int n[4];
  int bid[4];                 /* SP_NO_BID until the seat bids; 0 = nil */
  int books[4];
  int score[2], bags[2];      /* carried across hands until the game ends */
  sp_play trick[4];
  int ntrick;
  int leader, turn, books_played;
  bool broken;                /* a spade has been played (drives the announcement and the bots, not legality) */
  bool voids[4][4];           /* seat showed out of suit */
  bool played[4][15];         /* suit, rank seen in a trick */
  sp_team_result result[2];   /* filled when the 13th book is taken */
  int hands_played;
} sp_game;

/* ---- the deck and the hand ---- */
void sp_new_deck(sp_card deck[52], tt_rng *rng);
void sp_sort_hand(sp_card *hand, int n); /* spades left, then H C D, high card left in each suit */
int sp_card_id(sp_card c, char out[3]);  /* "AS", "TD": the art's names */
bool sp_card_parse(const char *s, sp_card *out);

/* ---- legality and books ---- */
int sp_legal(const sp_card *hand, int n, const sp_play *trick, int ntrick, int out[SP_HAND]);
int sp_winning_play(const sp_play *trick, int ntrick); /* index into trick, -1 if empty */

/* ---- scoring ---- */
sp_team_result sp_score_team(int team, const int bid[4], const int books[4], int bags_before);

/* ---- the CPU brain (one for all three seats, and the human's suggested bid) ---- */
int sp_suggest_bid(const sp_card *hand, int n, const int bid[4], int partner_seat, double aggro);
int sp_bot_choose(const sp_game *g, int seat); /* index into g->hand[seat] */
extern const double SP_AGGRO[4];

/* ---- a hand, step by step ---- */
void sp_game_new(sp_game *g);                         /* scores to zero: a fresh game */
void sp_deal(sp_game *g, const sp_card hands[4][SP_HAND]); /* sorted on the way in; west leads */
int sp_bid_order(int i);                              /* 0..3 -> W, N, E, S */
int sp_bot_bid(const sp_game *g, int seat);           /* what the CPU (or the suggestion) bids now */
void sp_set_bid(sp_game *g, int seat, int bid);
int sp_legal_now(const sp_game *g, int out[SP_HAND]); /* legal indices for g->turn */
/* Play g->hand[g->turn][idx]. Returns true when the spade broke spades on this play. */
bool sp_play_card(sp_game *g, int idx);
/* After the fourth card: book to the winner, who leads next; scores the hand after the 13th. Returns the winner. */
int sp_take_book(sp_game *g);
bool sp_hand_over(const sp_game *g);
int sp_game_winner(const sp_game *g); /* -1 none yet, else the team that won */
bool sp_team_needs(const sp_game *g, int team);

#endif
