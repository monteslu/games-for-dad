/* stud: heads-up stud poker against the dealer, five card and seven card, in pure C. The originals'
 * fivecardstud/app/main.lua and sevencardstud/app/main.lua state machines step for step (they differ in the deal,
 * the hidden cards and best-five-of-seven; st_init picks the variant).
 *
 * $5 ante, $5 flat bets, a raise at most once a street each way. The best SHOWING hand opens each street (the home
 * rule, no casino bring-in). The dealer always matches, so the pot is twice what the player staked: a win pays
 * staked * 2 back, a push staked, a loss or fold nothing. $1000 that never busts ("FRESH STACK - ON THE HOUSE").
 *
 * Controls: LEFT/UP and RIGHT/DOWN cycle the action menu (CHECK / BET / FOLD, or CALL / RAISE / FOLD facing a bet),
 * either confirm acts. A tap on an item acts at once. Between hands confirm or a tap on DEAL deals. */
#ifndef ST_STUD_H
#define ST_STUD_H

#include <stdbool.h>
#include <stdint.h>

#include "cardkit/ck_cards.h"
#include "cardkit/ck_input.h"
#include "cardkit/ck_poker.h"

#define ST_BET 5
#define ST_START_BANK 1000
#define ST_DEAL_TIME 0.38
#define ST_DEAL_STEP 0.15
#define ST_MAX 7

typedef enum st_state {
  ST_IDLE, ST_DEALING, ST_DECIDE, ST_DEALER_ACT, ST_STREET_DEAL, ST_SHOWDOWN, ST_SHOWDOWN_RUN, ST_RESULT
} st_state;
typedef enum st_act { ST_ACT_CHECK, ST_ACT_BET, ST_ACT_CALL, ST_ACT_RAISE, ST_ACT_FOLD } st_act;
typedef enum st_face { ST_FACE_NORMAL, ST_FACE_SMIRK, ST_FACE_ANGRY } st_face; /* the dealer's mood */
typedef enum st_mood { ST_MOOD_NONE, ST_MOOD_WIN, ST_MOOD_LOSS } st_mood;
typedef enum st_outcome { ST_OUT_NONE, ST_OUT_DEALER_FOLDS, ST_OUT_WIN, ST_OUT_LOSS, ST_OUT_PUSH, ST_OUT_FOLDED } st_outcome;
/* pointer targets: the three spots of the button column (the first is DEAL between hands); CK_TAP_MISS elsewhere */
enum { ST_T_SLOT0 = 0 };
/* tween tags: the player's cards 0..6, the dealer's 16..22 */
#define ST_TAG_P(i) (i)
#define ST_TAG_D(i) (16 + (i))

typedef struct st_card {
  ck_card card;   /* CK_NO_CARD: not dealt */
  bool face_up;   /* landed face up (set when it lands) */
  bool flying;    /* dealt from the deck, or (at the showdown) turning over in place */
  bool flipping;  /* the showdown's turn-over */
  bool to_face_up;/* where its flight ends */
  uint32_t serial;
} st_card;

typedef struct st_item { st_act act; int amount; } st_item;

typedef struct st_game {
  int n;                    /* 5 or 7 */
  st_state state;
  int bankroll, staked, street, focus, pending_bet;
  st_card p[ST_MAX], d[ST_MAX];
  int np, nd;
  ck_deck deck;
  bool have_deck;
  st_item menu[3];
  int nmenu;
  bool raised_this_street;
  int wait;                 /* the dealer's thinking pause, frames */
  int after_wait;           /* what runs when it ends (stud.c) */
  st_face face;
  st_mood mood;
  st_outcome outcome;
  bool refill_msg, confirm_held;
  /* lines: the dealer's showing cards, his action, the result (stud.c builds them as the originals did) */
  char dealer_line[64], action_line[48], result_text[64];
  bool have_win;             /* result rings */
  uint8_t win_p, win_d;      /* the masks */
  bool ring_p, ring_d;
  ck_input in;
  ck_tweens tw;
  ck_rng rng;
  ck_host_random host;
  void *host_user;
  uint32_t serials;
  uint8_t land_cb[32];       /* by tween tag: what a landing runs (the originals' onDone) */
  /* counters */
  int hands, folds, wins, losses, pushes, dealer_folds, dealer_raises, refills, actions;
  int sound_deal, sound_place, sound_shuffle, sound_chips, sound_win;
} st_game;

void st_init(st_game *g, int n, ck_host_random host, void *host_user);
void st_tick(st_game *g, uint32_t down, bool pointer_down, int target, double dt);
/* "CHECK", "BET  $5", "CALL  $5", "RAISE  $5", "FOLD" (the originals' labels) */
void st_item_label(const st_item *it, char *out, int cap);
/* progress 0..1 of a card's flight or turn-over (1 when still) */
float st_flight(const st_game *g, bool dealer, int i);
/* the cards hidden from the player: the dealer's hole (and, in seven card, his second and his seventh) */
bool st_dealer_hidden_slot(const st_game *g, int i);
/* the player's own down cards (seen by him; drawn tucked toward him) */
bool st_player_hole_slot(const st_game *g, int i);
/* the pot: the dealer always matches */
static inline int st_pot(const st_game *g) { return g->staked * 2; }

/* the original seven card showdown (stud.c): the rules traces set it */
extern int st_compat_contributing_only;

#ifdef ST_STUD_BREAK
extern int st_stud_break; /* the traces' control: 1 the dealer never raises, 2 a raise is charged twice */
#endif

#endif
