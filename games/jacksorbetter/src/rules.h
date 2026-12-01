/* jacksorbetter rules: video poker, the original's main.lua state machine in pure C (no engine calls).
 *
 * $1000 bankroll, $5 a hand, full-pay 9/6 Jacks or Better. The stack refills ("FRESH STACK - ON THE HOUSE") if it
 * ever runs short: no pressure, play forever. Controls: LEFT/RIGHT move along the cards, DOWN drops to the button
 * (it sits below the cards), UP climbs back to the middle card, either confirm holds a card or presses the button.
 * A tap on a card holds it, a tap on the button deals or draws.
 *
 * One jb_tick per 60 Hz frame, with that frame's raw buttons and pointer (what the pointer is on: JB_T_*).
 * tests/poker-rules.mjs replays traces of the original Lua game through it and compares every frame. */
#ifndef JB_RULES_H
#define JB_RULES_H

#include <stdbool.h>
#include <stdint.h>

#include "cardkit/ck_cards.h"
#include "cardkit/ck_input.h"
#include "cardkit/ck_poker.h"

#define JB_BET 5
#define JB_START_BANK 1000
#define JB_DEAL_TIME 0.38 /* one card's flight, seconds */
#define JB_DEAL_STEP 0.15 /* the stagger between cards */

typedef enum jb_state { JB_IDLE, JB_DEALING, JB_HOLDING, JB_DRAWING, JB_RESULT } jb_state;
typedef enum jb_mood { JB_MOOD_NONE, JB_MOOD_WIN, JB_MOOD_LOSS } jb_mood;
/* pointer targets: the button, the five cards; CK_TAP_MISS for the felt */
enum { JB_T_BUTTON = 0, JB_T_CARD0 = 1 };

typedef struct jb_slot {
  ck_card card;  /* CK_NO_CARD: the slot is empty (before the first deal) */
  bool held;
  bool flying;   /* in flight from the deck (the tween tagged with the slot's index) */
  uint32_t serial; /* a new number each time a card lands in the slot (the view knows a fresh card) */
} jb_slot;

typedef struct jb_game {
  jb_state state;
  int bankroll;
  jb_slot hand[5];
  ck_deck deck;
  bool have_deck;
  int focus;                /* 0: the button, 1..5: a card */
  int last_win;
  bool have_result;
  ck_hand result_key;
  uint8_t result_mask;      /* the cards that made the hand (rings in the result colour) */
  jb_mood mood;
  bool refill_msg;
  bool confirm_held;        /* the release gate: a held confirm never machine-guns deals */
  ck_input in;
  ck_tweens tw;
  ck_rng rng;
  ck_host_random host;
  void *host_user;
  uint32_t serials;
  /* counters for the view and the tests */
  int hands, draws, holds_toggled, wins, refills;
  int sound_deal, sound_place, sound_shuffle, sound_chips, sound_win; /* how many of each sound so far */
} jb_game;

void jb_init(jb_game *g, ck_host_random host, void *host_user);
void jb_tick(jb_game *g, uint32_t down, bool pointer_down, int target, double dt);
/* the result line: "FULL HOUSE!" for a paying hand, the bare name for a quiet loss (empty before any result) */
void jb_result_text(const jb_game *g, char *out, int cap);
/* the flight progress 0..1 (eased) of the card in slot i, 1 when it is not flying */
float jb_flight(const jb_game *g, int i);
/* the hint line for the state (the original's words), NULL when none */
const char *jb_button_label(const jb_game *g); /* "DEAL", "DRAW" or NULL */

#endif
