/* tt_room: the card room the trick games are played in, built in code at load. A square card table at real size
 * (an 86 cm baize field inside a padded leather rail on a polished wooden frame, on turned legs), three empty chairs
 * for the CPU seats, a parquet floor, green damask walls over raised-panel wainscoting, a sideboard and a picture on
 * the far wall, a brass pendant lamp over the table and two wall sconces. The lights, the camera and the post chain are in the game's
 * scene file (scenes/table.cwscene).
 *
 * World units are metres, y up, the table's centre at the origin of the floor plan, you (south) toward +z. */
#ifndef TT_ROOM_H
#define TT_ROOM_H

#include <stdint.h>

#include "cartwheel/render3d.h"
#include "cartwheel/scene.h"

#define TT_FELT_Y 0.745f      /* the baize's surface */
#define TT_FELT_HALF 0.43f    /* half the playing field */
#define TT_RAIL_W 0.075f      /* the leather rail's width */
#define TT_RAIL_H 0.032f      /* its crown over the baize */
#define TT_LAMP_Y 1.58f       /* the pendant shade's rim */
#define TT_CHAIR_D 0.80f      /* a chair's centre from the table's */

typedef struct tt_room_desc {
  uint32_t felt;          /* the baize (0xRRGGBB) */
  uint32_t leather;       /* the rail */
  uint32_t chair_leather; /* the chairs' seats (0: oxblood) */
} tt_room_desc;

void tt_room_build(cw_node world, const tt_room_desc *d);

/* Grounding: every placed prop registered with what holds it up (the floor, the table, the sideboard, the wall, the
 * ceiling). Returns how many are off their support by more than 2 mm (or sunk deeper than they may be) and names the
 * worst. The test switch TT_TEST_RAISE=1 lifts the probed props 5 cm (its control). */
int tt_room_ground_check(char *worst, int cap);
int tt_room_props(void);
/* The shadow-contact probes: a prop base on the floor (k = 0 a chair leg, 1 a table leg, 2 the sideboard foot), its
 * half width, and the horizontal way a low camera looks at it from. False past the last. */
bool tt_room_probe(int k, t3_vec3 *base, float *half_w, t3_vec3 *from);

/* building blocks the games may use for their own props */
cw_node tt_piece(cw_node parent, const char *name, t3_geometry *g, t3_material *m, bool cast, bool receive);
/* a profile (d outward, y up; listed from the inside over the top to the outside) swept round a rounded rectangle
 * (half sizes hx, hz, corner radius rc) at height y0 */
t3_geometry *tt_sweep_rrect(float hx, float hz, float rc, const float (*prof)[2], int np, int corner_segs, float y0, float uv_scale);
/* a flat rounded rectangle facing +y at height y, uv planar over its bounds times uv_scale */
t3_geometry *tt_rrect_cap(float hx, float hz, float rc, int corner_segs, float y, float uv_scale);

#endif
