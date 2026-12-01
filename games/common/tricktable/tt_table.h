/* tt_table: the cards in the card room. One node per physical card (52 for spades, 48 for pinochle: two of each),
 * real cards (63 x 88 mm, Byron Knoll's public-domain faces painted into each card's face texture), and where each
 * one is: the deck in the middle, a seat's hand, the trick, or a seat's pile of taken books.
 *
 * The game says where every card is (tt_table_put) whenever the rules move it; the table works out each card's pose
 * and moves it there. A card changing place FLIES: from the deck when dealt, from the CENTRE of its owner's hand to
 * the trick when played (one origin per seat, so a face-down hand tells nothing), from the trick to the taker's
 * pile when the book is swept, across the table when passed. A card turning over turns about its long side on the
 * way and lands flat. Inside a place it glides (a hand closing up, the lifted card).
 *
 * Your hand (south) is held in front of you: thirteen cards in a gentle fan across the bottom of the picture, faces
 * toward you at the size the originals drew them, every corner index showing. The other three hands lie face down
 * on the baize in front of their chairs, the trick in a cross in the middle (each card toward its owner), each
 * seat's books squared and crossed by the rail at its right. */
#ifndef TT_TABLE_H
#define TT_TABLE_H

#include <stdbool.h>
#include <stdint.h>

#include "cartwheel/render2d.h"
#include "cartwheel/scene.h"
#include "tt_room.h"

#define TT_MAX_CARDS 52
#define TT_CARD_W 0.063f
#define TT_CARD_H 0.088f
#define TT_CARD_T 0.0005f

/* flight times, seconds (the originals' tweens) */
#define TT_FLY_DEAL 0.32f
#define TT_FLY_PLAY 0.34f
#define TT_FLY_SWEEP 0.30f
#define TT_FLY_PASS 0.42f

enum { TT_AT_NONE, TT_AT_DECK, TT_AT_HAND, TT_AT_TRICK, TT_AT_PILE };

typedef struct tt_table_desc {
  int ncards;
  int (*face_of)(int card);   /* the card's picture: suit * 13 + rank - 2 (rank 2..14), suit S H C D */
  uint32_t back, back_ink;    /* the backs' colour and their lattice and border (0xRRGGBB) */
  tt_room_desc room;
} tt_table_desc;

/* in init, after the scene tree exists: builds the room and the cards, aims the camera ("Camera" under `world`) */
void tt_table_init(cw_tree *tree, cw_node world, const tt_table_desc *d);

/* Where a card is. `slot` is its place in a hand (0 = left), the trick (play order) or the deck (0 = bottom); for a
 * pile, `slot` is the book and `sub` the card within it. `n` is how many share it (the hand's size). */
void tt_table_put(int card, int where, int seat, int slot, int n, int sub);
/* the card leaves at once from where it is (no flight): a fresh deal's cards gathered back into the deck */
void tt_table_snap(int card);
/* the human's hand: which card is lifted (the cursor, or picked to pass; -1 none) */
void tt_table_lift(int card, bool lifted);
/* the rings: gold the cursor, blue the winners (the originals' one meaning per colour), eased in and out */
enum { TT_RING_NONE, TT_RING_GOLD, TT_RING_BLUE };
void tt_table_ring(int card, int ring);
/* an unplayable card in your hand, dimmed (never hidden) */
void tt_table_dim(int card, bool dim);
/* how far the deck's own top card sits (deal source), for the deal's flights */
int tt_table_deck_count(void);

/* per frame (render update): flights and glides */
void tt_table_update(float dt);
bool tt_table_moving(void);

/* screen space (canvas 1920 x 1080) */
cw_vec2 tt_table_to_screen(t3_vec3 world, float *depth);
/* a hand card's on-screen box (the human's hand; topmost first is the right-most card) */
cw_rect tt_table_hand_rect(int card);
/* a seat's spot on screen: where its badge goes (near its chair) */
cw_vec2 tt_table_seat_screen(int seat);
/* where on screen the trick card of a seat rests (for "TAKES IT" marks) */
cw_vec2 tt_table_trick_screen(int seat);
/* the world point at the middle of a seat's hand (the play flights' origin) */
t3_vec3 tt_table_hand_centre(int seat);

/* debug: cards in flight now, flights started, flights landed, frames with a card resting off the baize (the grounding check) */
typedef struct tt_table_stats { int32_t flying, flights, landed, ground_bad; } tt_table_stats;
const tt_table_stats *tt_table_stats_get(void);
/* the flights at this share of their time (the test switch TT_FAST plays at 0.28, as the originals' FAST did) */
void tt_table_set_speed(float k);

#endif
