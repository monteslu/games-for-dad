/* cardkit: the font everything in the poker games reads in, Atkinson Hyperlegible Bold (designed for low-vision
 * readers; games/common/cardkit/assets/fonts). The card faces themselves are the shared painter's
 * (tricktable/tt_faces.h). */
#ifndef CK_FACES_H
#define CK_FACES_H

#include "cartwheel/render2d.h"

void ck_faces_init(void);
cw_font ck_font(void);

#endif
