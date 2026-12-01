/* tt_cards.h: what the two trick-taking games (spades, pinochle) share below the view: seats, suits, the
 * shuffle RNG. Pure C, no engine, so the rules and their headless tests build anywhere.
 *
 * Seats run clockwise on screen from the human: SOUTH (you), WEST, NORTH (partner), EAST. Partners face each
 * other, so seat s partners seat s+2 and the teams are the even seats (us) and the odd seats (them). The
 * originals numbered them 1..4 in the same order. */
#ifndef TT_CARDS_H
#define TT_CARDS_H

#include <stdint.h>

enum { TT_SOUTH = 0, TT_WEST = 1, TT_NORTH = 2, TT_EAST = 3, TT_SEATS = 4 };
/* Suit order is also the hand's sort order: spades, hearts, clubs, diamonds, so the colours alternate. */
enum { TT_S = 0, TT_H = 1, TT_C = 2, TT_D = 3, TT_SUITS = 4 };

static inline int tt_next(int s) { return (s + 1) & 3; }
static inline int tt_partner(int s) { return (s + 2) & 3; }
static inline int tt_team(int s) { return s & 1; } /* 0 = you and partner */

static inline const char *tt_seat_name(int s)
{
  static const char *n[4] = {"YOU", "WEST", "PARTNER", "EAST"};
  return n[s & 3];
}
static inline const char *tt_suit_name(int s)
{
  static const char *n[4] = {"SPADES", "HEARTS", "CLUBS", "DIAMONDS"};
  return n[s & 3];
}
static inline char tt_suit_char(int s) { return "SHCD"[s & 3]; }
static inline int tt_suit_red(int s) { return s == TT_H || s == TT_D; }

/* The shuffle RNG: xorshift32 stirred with human input timing (the oldest console trick; nobody presses a button on
 * the same frame twice), the same one the originals used. tt_rand returns 0..n-1. */
typedef struct { uint32_t s; } tt_rng;

static inline void tt_rng_seed(tt_rng *r, uint32_t seed) { r->s = seed ? seed : 0x9E3779B9u; }
static inline void tt_rng_stir(tt_rng *r, uint32_t n, uint32_t noise)
{
  r->s = r->s + n * 2654435761u + noise;
  if (!r->s) r->s = 0x9E3779B9u;
}
static inline uint32_t tt_rand(tt_rng *r, uint32_t n)
{
  uint32_t x = r->s;
  x ^= x << 13;
  x ^= x >> 17;
  x ^= x << 5;
  r->s = x;
  return x % n;
}

#endif
