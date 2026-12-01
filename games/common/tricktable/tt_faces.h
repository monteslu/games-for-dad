/* tt_faces: the one card face painter every card game here shares (the trick games through tt_table, the poker games
 * through cardkit): Byron Knoll's public-domain faces (assets/cards/<rank><suit>.png, the pictures the original carts
 * drew) and a lattice back in two colours. Faces are numbered suit * 13 + rank - 2 (rank 2..14, suits S H C D);
 * BK_FACE_BACK and up is the back. The painter runs inside a 2D pass into a face's pixels (boardkit/bk_card.h). */
#ifndef TT_FACES_H
#define TT_FACES_H

#include <stdint.h>

#include "cartwheel/render2d.h"

enum { TT_FACE_S, TT_FACE_H, TT_FACE_C, TT_FACE_D };
static inline int tt_face(int rank, int suit) { return suit * 13 + rank - 2; }
/* paint face `face` into (0,0)..px; back and ink are the back's colours (0xRRGGBB) */
void tt_face_paint(int face, cw_vec2 px, uint32_t back, uint32_t back_ink);

#endif
