/* cardkit: deck and shuffle (ck_cards.h). */
#include "ck_cards.h"

void ck_rng_init(ck_rng *r) { r->state = 0x9E3779B9u; }

void ck_rng_stir(ck_rng *r, int64_t n, uint32_t host) {
  uint64_t s = (uint64_t)r->state + (uint64_t)n * 2654435761u + host;
  r->state = (uint32_t)s;
  if (r->state == 0) r->state = 0x9E3779B9u;
}

int ck_rng_below(ck_rng *r, int n) {
  uint32_t x = r->state;
  x ^= x << 13;
  x ^= x >> 17;
  x ^= x << 5;
  r->state = x;
  return (int)(x % (uint32_t)n) + 1;
}

void ck_deck_shuffled(ck_deck *d, ck_rng *r) {
  d->n = 0;
  for (int s = 0; s < 4; s++)
    for (int rank = 2; rank <= 14; rank++) d->c[d->n++] = CK_CARD(rank, s);
  for (int i = 52; i >= 2; i--) {
    int j = ck_rng_below(r, i);
    ck_card t = d->c[i - 1];
    d->c[i - 1] = d->c[j - 1];
    d->c[j - 1] = t;
  }
}

ck_card ck_deck_take(ck_deck *d) { return d->n > 0 ? d->c[--d->n] : CK_NO_CARD; }

static const char *const LABEL[15] = { "", "", "2", "3", "4", "5", "6", "7", "8", "9", "10", "J", "Q", "K", "A" };
static const char *const WORD[15] = { "", "", "2", "3", "4", "5", "6", "7", "8", "9", "10", "JACK", "QUEEN", "KING", "ACE" };
static const char *const SUIT[4] = { "CLUBS", "DIAMONDS", "HEARTS", "SPADES" };

const char *ck_rank_label(int rank) { return rank >= 2 && rank <= 14 ? LABEL[rank] : "?"; }
const char *ck_rank_word(int rank) { return rank >= 2 && rank <= 14 ? WORD[rank] : "?"; }
const char *ck_suit_word(int suit) { return suit >= 0 && suit < 4 ? SUIT[suit] : "?"; }

void ck_card_id(ck_card c, char out[3]) {
  out[0] = "??23456789TJQKA"[CK_RANK(c)];
  out[1] = "CDHS"[CK_SUIT(c)];
  out[2] = 0;
}
