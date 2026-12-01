/* cardkit: cards on the table (ck_card.h). The slab, its faces in render targets and their mipmapped copies are the
 * table-game kit's (boardkit/bk_card.c); the faces are the one shared painter (tricktable/tt_faces.c, Byron Knoll's
 * faces as the original carts drew them). cardkit adds the poker cards' sizes and back, flight poses and the
 * highlight frames. */
#include "ck_card.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "boardkit/bk_card.h"
#include "cartwheel/core.h"
#include "cartwheel/debug.h"
#include "cartwheel/render3d.h"
#include "tricktable/tt_faces.h"

#define BACK 0x7a1622u     /* the poker deck's back: deep red, a gold lattice */
#define BACK_INK 0xd9b46au

static bool ready;
static int32_t faces_made;

static void paint(int face, cw_vec2 px, void *user) {
  (void)user;
  tt_face_paint(face, px, BACK, BACK_INK);
  faces_made = bk_card_faces_made();
}

int ck_face_of(ck_card c) {
  static const int SUIT[4] = { TT_FACE_C, TT_FACE_D, TT_FACE_H, TT_FACE_S }; /* cardkit's C D H S to the faces' S H C D */
  return tt_face(CK_RANK(c), SUIT[CK_SUIT(c)]);
}

void ck_cards_init(cw_tree *tree) {
  bk_cards_init(tree, paint, NULL);
  bk_cards_mipmapped(true);
  if (!ready) cw_debug_i32("ck.faces", &faces_made);
  ready = true;
}

cw_node ck_card_new(cw_node parent, const char *name, int front, int back) {
  if (!ready) CW_FATAL("ck_card_new: call ck_cards_init first");
  return bk_card_new(parent, name, &(bk_card_desc){ .width = CK_CARD_W, .height = CK_CARD_H, .thickness = CK_CARD_T,
                                                    .corner = CK_CARD_R, .front = front, .back = back, .face_px = 640 });
}

void ck_card_set_front(cw_node card, int face) { bk_card_set_front(card, face); }

/* ── poses ── */
void ck_node_pose(cw_node n, ck_pose p) {
  cw_node3d_set_position(n, p.pos);
  cw_node3d_set_quaternion(n, p.rot);
}

static t3_quat qmul(t3_quat a, t3_quat b) {
  return (t3_quat){ a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
                    a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z };
}
static t3_quat axis_angle(float x, float y, float z, float a) {
  float s = sinf(a * 0.5f);
  return (t3_quat){ x * s, y * s, z * s, cosf(a * 0.5f) };
}

ck_pose ck_pose_flat(t3_vec3 at, float yaw, bool face_up) {
  t3_quat q = axis_angle(0, 1, 0, yaw);
  if (!face_up) q = qmul(q, axis_angle(0, 0, 1, (float)M_PI)); /* turned over about its long axis */
  return (ck_pose){ at, q };
}

t3_quat ck_quat_slerp(t3_quat a, t3_quat b, float k) {
  float d = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w;
  if (d < 0) b = (t3_quat){ -b.x, -b.y, -b.z, -b.w }, d = -d;
  if (d > 0.9995f) {
    t3_quat r = { a.x + (b.x - a.x) * k, a.y + (b.y - a.y) * k, a.z + (b.z - a.z) * k, a.w + (b.w - a.w) * k };
    float l = sqrtf(r.x * r.x + r.y * r.y + r.z * r.z + r.w * r.w);
    return (t3_quat){ r.x / l, r.y / l, r.z / l, r.w / l };
  }
  float th = acosf(d), s = sinf(th), wa = sinf((1 - k) * th) / s, wb = sinf(k * th) / s;
  return (t3_quat){ a.x * wa + b.x * wb, a.y * wa + b.y * wb, a.z * wa + b.z * wb, a.w * wa + b.w * wb };
}

ck_pose ck_pose_lerp(ck_pose a, ck_pose b, float k) {
  return (ck_pose){ { a.pos.x + (b.pos.x - a.pos.x) * k, a.pos.y + (b.pos.y - a.pos.y) * k, a.pos.z + (b.pos.z - a.pos.z) * k },
                    ck_quat_slerp(a.rot, b.rot, k) };
}

ck_pose ck_pose_turn(t3_vec3 at, float yaw, float roll) {
  return (ck_pose){ at, qmul(axis_angle(0, 1, 0, yaw), axis_angle(0, 0, 1, roll)) };
}

ck_pose ck_pose_flight(t3_vec3 a, float yaw_a, bool up_a, t3_vec3 b, float yaw_b, bool up_b, float k, float lift) {
  if (k < 0) k = 0;
  if (k > 1) k = 1;
  t3_vec3 p = { a.x + (b.x - a.x) * k, a.y + (b.y - a.y) * k + lift * 4 * k * (1 - k), a.z + (b.z - a.z) * k };
  float ra = up_a ? 0 : (float)M_PI, rb = up_b ? 0 : (float)M_PI;
  /* the turn finishes a little before the landing, so the card lands flat */
  float kt = k / 0.85f;
  if (kt > 1) kt = 1;
  kt = kt * kt * (3 - 2 * kt);
  return ck_pose_turn(p, yaw_a + (yaw_b - yaw_a) * k, ra + (rb - ra) * kt);
}

/* ── highlight frames ── */
static struct { cw_node node; t3_material *mat; } RINGS[96];
static int NRINGS;
cw_node ck_ring_new(cw_node parent, const char *name, float w, float h, float corner, float width) {
  enum { SEG = 10, RIM = 4 * (SEG + 1) };
  static const float CX[4] = { 1, -1, -1, 1 }, CZ[4] = { -1, -1, 1, 1 };
  float *pos = calloc(RIM * 2 * 3, sizeof(float)), *nor = calloc(RIM * 2 * 3, sizeof(float));
  uint32_t *idx = calloc(RIM * 6, sizeof(uint32_t));
  int v = 0;
  for (int c = 0; c < 4; c++)
    for (int s = 0; s <= SEG; s++) {
      float a = (float)M_PI * 0.5f * ((float)c + (float)s / SEG);
      float ox = cosf(a), oz = -sinf(a);
      for (int ring = 0; ring < 2; ring++) {
        float rr = corner + (ring ? width : 0);
        pos[v * 3] = CX[c] * (w * 0.5f - corner) + rr * ox;
        pos[v * 3 + 2] = CZ[c] * (h * 0.5f - corner) + rr * oz;
        nor[v * 3 + 1] = 1;
        v++;
      }
    }
  int ii = 0;
  for (int j = 0; j < RIM; j++) {
    uint32_t a0 = (uint32_t)(j * 2), a1 = a0 + 1, b0 = (uint32_t)(((j + 1) % RIM) * 2), b1 = b0 + 1;
    idx[ii++] = a0, idx[ii++] = b0, idx[ii++] = a1;
    idx[ii++] = a1, idx[ii++] = b0, idx[ii++] = b1;
  }
  t3_geometry *g = t3_geometry_new();
  t3_geometry_set_attribute(g, T3_ATTR_POSITION, t3_attribute_new(T3_FLOAT32, pos, v, 3));
  t3_geometry_set_attribute(g, T3_ATTR_NORMAL, t3_attribute_new(T3_FLOAT32, nor, v, 3));
  t3_geometry_set_index(g, t3_attribute_new(T3_UINT32, idx, ii, 1));
  free(pos), free(nor), free(idx);
  t3_material *m = t3_mesh_basic_material_new(0xffffff);
  m->transparent = true;
  m->depth_write = false;
  m->opacity = 0;
  m->side = T3_DOUBLE_SIDE; /* seen from above whichever way its triangles wind */
  t3_mesh *mesh = t3_mesh_new(g, m);
  mesh->base.cast_shadow = false;
  mesh->base.receive_shadow = false;
  t3_release(g), t3_release(m);
  cw_node n = cw_node_new("MeshInstance3D", name);
  cw_node_add_child(parent, n);
  if (!cw_mesh3d_set_procedural(n, mesh)) CW_FATAL("ck_ring_new: the engine refused the ring mesh");
  if (NRINGS == (int)(sizeof RINGS / sizeof RINGS[0])) CW_FATAL("ck_ring_new: more than %d rings", NRINGS);
  RINGS[NRINGS++] = (typeof(RINGS[0])){ n, mesh->materials[0] };
  t3_release(mesh);
  cw_node_set(n, "visible", cw_val_bool(false));
  return n;
}

void ck_ring_set(cw_node ring, cw_color c, float shown) {
  t3_material *m = NULL;
  for (int i = 0; i < NRINGS && !m; i++)
    if (RINGS[i].node.id == ring.id) m = RINGS[i].mat;
  if (!m) CW_FATAL("ck_ring_set: not a ring made by ck_ring_new");
  m->color = (t3_color){ c.r, c.g, c.b };
  m->opacity = shown < 0 ? 0 : shown > 1 ? 1 : shown;
  cw_node_set(ring, "visible", cw_val_bool(shown > 0.002f));
}

cw_node ck_mesh(cw_node parent, const char *name, const char *prim, t3_vec3 at, t3_vec3 size, cw_color c, float rough) {
  cw_node m = cw_node_new("MeshInstance3D", name);
  cw_node_add_child(parent, m);
  cw_node_set(m, "primitive", cw_val_enum(prim));
  cw_node_set(m, "size", cw_val_vec3(size.x, size.y, size.z));
  cw_node_set(m, "color", cw_val_color(c.r, c.g, c.b, 1));
  cw_node_set(m, "roughness", cw_val_float(rough));
  cw_node3d_set_position(m, at);
  return m;
}
