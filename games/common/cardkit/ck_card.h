/* cardkit: playing cards on the table (docs/cardkit.md). A card is a real card's slab: 63 x 88 mm, 0.4 mm of card
 * stock, 3.5 mm rounded corners, in table units of 10 cm. The slab, its faces painted once into render targets and
 * worn through mipmapped, anisotropic copies are the table-game kit's (boardkit/bk_card.h); the faces are the one
 * painter every card game here shares (tricktable/tt_faces.h: Byron Knoll's public-domain faces, as the original
 * carts drew them), with the poker deck's deep red back.
 *
 *   ck_cards_init(tree);                                        // once, after the GPU exists
 *   cw_node c = ck_card_new(world, "Card0", CK_FACE(card), CK_FACE_BACK);
 *   ck_card_set_front(c, CK_FACE(other));
 *   ck_node_pose(c, pose);                                      // place it (a ck_pose)
 *
 * Highlights read from across a room: ck_ring_new makes a glowing rounded frame that lies on the felt round a card
 * (gold for the cursor, blue for the winning cards: the originals' one meaning per colour), eased in and out with
 * ck_ring_set (never a flash). */
#ifndef CK_CARD_H_INCLUDED
#define CK_CARD_H_INCLUDED

#include <stdbool.h>

#include "cartwheel/render2d.h"
#include "cartwheel/scene.h"
#include "ck_cards.h"

#ifdef __cplusplus
extern "C" {
#endif

#define CK_CARD_W 0.63f
#define CK_CARD_H 0.88f
#define CK_CARD_T 0.004f
#define CK_CARD_R 0.035f

int ck_face_of(ck_card c);
#define CK_FACE(card) ck_face_of((ck_card)(card)) /* a card's face id */
#define CK_FACE_BACK 0x4000                       /* the back (boardkit's BK_FACE_BACK) */

/* once, after the GPU exists: the shared face painter, mipmapped faces */
void ck_cards_init(cw_tree *tree);
/* a card lying face up in the XZ plane (front toward +Y, its top edge toward -Z), centred on its node */
cw_node ck_card_new(cw_node parent, const char *name, int front, int back);
void ck_card_set_front(cw_node card, int face);

/* ── poses ── */
typedef struct ck_pose { t3_vec3 pos; t3_quat rot; } ck_pose;
void ck_node_pose(cw_node n, ck_pose p);
/* face up, its top toward -Z, turned `yaw` radians about +Y */
ck_pose ck_pose_flat(t3_vec3 at, float yaw, bool face_up);
/* turned `yaw` about +Y, then rolled `roll` about its own long axis (PI: face down) */
ck_pose ck_pose_turn(t3_vec3 at, float yaw, float roll);
/* a card's flight from a to b: k 0..1 (eased by the caller), an arc `lift` high at its middle, rolling over its
 * long axis on the way when it changes sides (done just before it lands, so it lands flat) */
ck_pose ck_pose_flight(t3_vec3 a, float yaw_a, bool up_a, t3_vec3 b, float yaw_b, bool up_b, float k, float lift);
ck_pose ck_pose_lerp(ck_pose a, ck_pose b, float k);
t3_quat ck_quat_slerp(t3_quat a, t3_quat b, float k);

/* ── highlights: a glowing frame round a card, lying on the felt ── */
cw_node ck_ring_new(cw_node parent, const char *name, float w, float h, float corner, float width);
/* colour (linear, may exceed 1 for a soft bloom), how much is shown 0..1 (eased by the caller) */
void ck_ring_set(cw_node ring, cw_color c, float shown);

/* a plain mesh helper: a primitive (BOX, CYLINDER, PLANE, SPHERE) with a colour and a roughness */
cw_node ck_mesh(cw_node parent, const char *name, const char *prim, t3_vec3 at, t3_vec3 size, cw_color c, float rough);

#ifdef __cplusplus
}
#endif
#endif
