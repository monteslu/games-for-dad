/* cardkit: the card room the poker games are played in, built in code at load. An oval card table at real size
 * (180 x 110 cm: green baize inside a polished mahogany racetrack and a padded oxblood vinyl rail, on a pedestal), a
 * patterned carpet, green damask walls over mahogany wainscoting with a painting and two brass sconces, a pendant
 * lamp over the table. The lights, the camera and the post chain are in the game's scene file
 * (games/common/cardkit/assets/scenes/cardroom.cwscene).
 *
 * Units: one unit = 10 cm (the cards' scale, ck_card.h), y up, the baize's surface at y = 0, the table's middle at
 * the origin, the player toward +z, the dealer toward -z. */
#ifndef CK_ROOM_H
#define CK_ROOM_H

#include <stdbool.h>

#include "cartwheel/render3d.h"
#include "cartwheel/scene.h"

#define CK_TABLE_HX 9.0f    /* the baize's half length (x) */
#define CK_TABLE_HZ 5.0f    /* its half depth (z): the ends are half circles */
#define CK_RAIL_W 1.5f      /* the padded rail's width */
#define CK_TRACK_W 0.55f    /* the wooden racetrack inside it */
#define CK_FLOOR_Y (-7.5f)  /* a 75 cm table */
#define CK_LAMP_Z (-3.3f)   /* the pendant lamp hangs over the play, toward the dealer's rail (the scene's Lamp matches) */

typedef struct ck_room {
  cw_node root;
  cw_node deck;             /* the deck on the felt (ck_room_deck_set) */
  t3_vec3 deck_at;
} ck_room;

/* build the room under `world` (a Node3D of the scene) */
void ck_room_build(ck_room *r, cw_node world);
/* the deck lying face down at `at` (its top card's centre), `cards` left in it (0: hidden), turned yaw */
void ck_room_deck(ck_room *r, t3_vec3 at, float yaw);
void ck_room_deck_set(ck_room *r, int cards);
/* the height of the deck's top card over the felt */
float ck_room_deck_top(int cards);
/* a painted spot on the felt: a thin gold ring (a betting circle), radius r */
cw_node ck_room_spot(cw_node parent, t3_vec3 at, float r);

/* building blocks */
cw_node ck_piece(cw_node parent, const char *name, t3_geometry *g, t3_material *m, bool cast, bool receive);
t3_material *ck_std(float r, float g, float b, float rough, float metal);
/* a profile (d outward from the outline, y up) swept round a rounded rectangle (half sizes hx, hz, corner radius rc) */
t3_geometry *ck_sweep_rrect(float hx, float hz, float rc, const float (*prof)[2], int np, int corner_segs, float uv_u);
/* a flat rounded rectangle facing +y at height y, uv planar: u = x / uv, v = z / uv */
t3_geometry *ck_rrect_cap(float hx, float hz, float rc, int corner_segs, float y, float uv);

#endif
