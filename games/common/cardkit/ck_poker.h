/* cardkit: poker hands (the originals' poker.lua, line for line). Pure C.
 *
 *   ck_poker_eval(hand5, &mask)      the hand's kind and WHICH cards make it (a bit per card, so the view can
 *                                    ring exactly those: how the games teach the hand rankings)
 *   ck_poker_compare(a5, b5)         a full showdown with tiebreakers: 1 a wins, -1 b wins, 0 a tie
 *   ck_poker_best5(hand, n, ...)     the best five of n (seven card stud: 21 subsets), mask over the n cards */
#ifndef CK_POKER_H
#define CK_POKER_H

#include <stdint.h>

#include "ck_cards.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum ck_hand {
  CK_HIGH, CK_PAIR, CK_JACKSUP, CK_TWOPAIR, CK_TRIPS, CK_STRAIGHT, CK_FLUSH, CK_BOAT, CK_QUADS, CK_SFLUSH, CK_ROYAL,
  CK_HAND_KINDS
} ck_hand;

/* "ROYAL FLUSH" .. "HIGH CARD" (the originals' display names) */
const char *ck_hand_name(ck_hand h);
/* the originals' keys ("royal", "jacksup"..): trace files use them */
const char *ck_hand_key(ck_hand h);

ck_hand ck_poker_eval(const ck_card hand[5], uint8_t *mask);
/* {category, tiebreakers...}; returns how many values it wrote (at most 6) */
int ck_poker_strength(const ck_card hand[5], int out[6]);
int ck_poker_compare(const ck_card a[5], const ck_card b[5]);
/* best five of n (n <= 7; n <= 5 evaluates the hand as it is): the kind, the mask of the cards that make it over
 * the n positions, and the five chosen (best may be NULL) */
ck_hand ck_poker_best5(const ck_card *hand, int n, uint8_t *mask, ck_card best[5]);

/* full-pay 9/6 Jacks or Better: win = bet * multiplier (0: no pay) */
int ck_jacks_multiplier(ck_hand h);
/* the paytable's rows, best first: CK_ROYAL .. CK_JACKSUP (9 rows) */
#define CK_PAYTABLE_ROWS 9
ck_hand ck_paytable_row(int i);

#ifdef __cplusplus
}
#endif
#endif
