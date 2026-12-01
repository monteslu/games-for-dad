/* cardkit: the 52-card deck and the shuffle every card game here shares (docs/cardkit.md). Pure C: no engine
 * calls, so headless tests and the rules traces link it alone.
 *
 * A card is one byte: (rank - 2) * 4 + suit, rank 2..14 (ace high), suit CK_CLUBS..CK_SPADES. The deck is built
 * suit by suit (clubs, diamonds, hearts, spades) and rank by rank (2 up to the ace), as the originals built it,
 * shuffled with their xorshift, and dealt from the END (the originals' table.remove). A deck of another make
 * (pinochle's 48) shuffles with ck_rng_below directly. */
#ifndef CK_CARDS_H
#define CK_CARDS_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef uint8_t ck_card;
enum { CK_CLUBS, CK_DIAMONDS, CK_HEARTS, CK_SPADES };
#define CK_NO_CARD 0xff
#define CK_CARD(rank, suit) ((ck_card)(((rank) - 2) * 4 + (suit)))
#define CK_RANK(c) ((int)((c) >> 2) + 2) /* 2..14 */
#define CK_SUIT(c) ((int)((c) & 3))
#define CK_IS_RED(c) (CK_SUIT(c) == CK_DIAMONDS || CK_SUIT(c) == CK_HEARTS)

/* The shuffle generator: a 32-bit xorshift that people's timing is stirred into (the oldest console trick: the
 * host seeds its own random the same every boot, but nobody presses a button on the same frame twice). `host` is
 * the host's random in 1..2^30 (the originals' love.math.random(2^30)); a game passes its own seeded generator. */
typedef struct ck_rng { uint32_t state; } ck_rng;
void ck_rng_init(ck_rng *r);                      /* the originals' start: 0x9E3779B9 */
void ck_rng_stir(ck_rng *r, int64_t n, uint32_t host);
int ck_rng_below(ck_rng *r, int n);               /* 1..n, the originals' rnd(n) */

typedef struct ck_deck { ck_card c[52]; int n; } ck_deck;
void ck_deck_shuffled(ck_deck *d, ck_rng *r);     /* a fresh shuffled deck of 52 */
ck_card ck_deck_take(ck_deck *d);                 /* from the end; CK_NO_CARD when empty */

/* "A", "K", "Q", "J", "10", "9".. */
const char *ck_rank_label(int rank);
/* "ACE", "KING", "QUEEN", "JACK", "10", "9".. (the originals' spoken names) */
const char *ck_rank_word(int rank);
const char *ck_suit_word(int suit);               /* "CLUBS".. */
/* "AS", "TD": the originals' card ids (rank char + suit char) */
void ck_card_id(ck_card c, char out[3]);

#ifdef __cplusplus
}
#endif
#endif
