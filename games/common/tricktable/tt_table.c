/* tt_table: see tt_table.h. */
#include "tt_table.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "boardkit/bk_card.h"
#include "tt_faces.h"
#include "cartwheel/debug.h"
#include "cartwheel/pick3d.h"
#include "tt_cards.h"
#include "tt_hud.h"

#define PI_F 3.14159265f

/* the camera: your eyes in the south chair, looking down the table */
/* (tipped up enough to show the panelled wall and the sideboard behind the table) */
static const t3_vec3 EYE = {0, 1.22f, 0.86f}, AT = {0, 0.732f, -0.07f};

/* your hand on screen (canvas px): the card's height, where its middle sits, the lift and the widest fan */
#define HAND_PX 322.0f
#define HAND_Y 812.0f
#define HAND_LIFT 46.0f
#define HAND_MAX_W 1760.0f
#define HAND_STEP 105.0f
#define TRICK_Z (-0.075f) /* the trick cross's middle */
#define DECK_Z 0.17f

typedef struct pose { t3_vec3 pos; t3_quat base; float flip; } pose; /* flip 0 face up, 1 face down */

typedef struct card_view {
  cw_node node, ring_node, ring_far, dim_node;
  t3_material *ring_mat, *ring_far_mat, *dim_mat;
  int where, seat, slot, n, sub;
  bool placed, lifted, dimmed;
  int ring;
  float ring_amt, dim_amt, lift_amt;
  pose cur, from;
  bool flying;
  float t, dur, lift;
} card_view;

static struct {
  cw_tree *tree;
  cw_node world, cam;
  tt_table_desc d;
  card_view c[TT_MAX_CARDS];
  t3_vec3 f, r, u; /* the camera's forward, right, up */
  float tan_half;  /* tan of half the vertical field of view */
  float depth;     /* how far in front of your eyes your hand is held */
  tt_table_stats st;
  float speed;
  t3_color gold, blue; /* the rings' colours: the HUD's gold and blue, in the scene's light (see ring_colours) */
  bool float_test; /* TT_TEST_FLOAT=1 (or TT_TEST_RAISE=1): the piles and the deck hang over the baize (the grounding controls) */
  int32_t props_bad, props, probe[3];
  char props_worst[48];
} T;

static float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static float ease(float t) { t = clampf(t, 0, 1); return t < 0.5f ? 4 * t * t * t : 1 - powf(-2 * t + 2, 3) / 2; }
static t3_vec3 v3(float x, float y, float z) { return (t3_vec3){x, y, z}; }
static t3_vec3 vadd(t3_vec3 a, t3_vec3 b) { return v3(a.x + b.x, a.y + b.y, a.z + b.z); }
static t3_vec3 vscale(t3_vec3 a, float k) { return v3(a.x * k, a.y * k, a.z * k); }
static float vdot(t3_vec3 a, t3_vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static t3_vec3 vcross(t3_vec3 a, t3_vec3 b) { return v3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
static t3_vec3 vnorm(t3_vec3 a) { float l = sqrtf(vdot(a, a)); return l > 0 ? vscale(a, 1 / l) : a; }
static uint32_t hash32(uint32_t x) { x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; return x ^ (x >> 16); }
static float jitter(int card, int k) { return (float)(hash32((uint32_t)card * 977u + (uint32_t)k * 131u) & 0xffff) / 65535.0f - 0.5f; }

static t3_quat yaw_q(float a) { return t3_quat_from_axis_angle(v3(0, 1, 0), a); }

/* ── the faces ── */
static void paint(int face, cw_vec2 px, void *user)
{
  (void)user;
  tt_face_paint(face, px, T.d.back, T.d.back_ink);
}

/* ── the camera and your hand ── */
static void aim_camera(void)
{
  cw_node3d_set_position(T.cam, EYE);
  cw_node3d_look_at(T.cam, AT, v3(0, 1, 0));
  cw_value fov = {0};
  if (!cw_node_get_prop(T.cam, "fov", &fov)) CW_FATAL("tricktable: the camera has no fov");
  T.tan_half = tanf(fov.f * PI_F / 360.0f);
  T.f = vnorm(v3(AT.x - EYE.x, AT.y - EYE.y, AT.z - EYE.z));
  T.r = vnorm(vcross(T.f, v3(0, 1, 0)));
  T.u = vcross(T.r, T.f);
  /* hold the hand where a card is HAND_PX tall on a 1080-line picture */
  T.depth = TT_CARD_H * 1080.0f / (HAND_PX * 2 * T.tan_half);
}

/* the world point at canvas (x, y), `depth` metres in front of the eyes along the view axis */
static t3_vec3 canvas_point(float x, float y, float depth)
{
  float nx = (x / 1920.0f) * 2 - 1, ny = 1 - (y / 1080.0f) * 2;
  float aspect = 1920.0f / 1080.0f;
  t3_vec3 d = vadd(vadd(T.f, vscale(T.r, nx * T.tan_half * aspect)), vscale(T.u, ny * T.tan_half));
  return vadd(EYE, vscale(d, depth));
}

static t3_quat facing_you(float roll)
{
  /* card axes: X right, Y toward your eyes, Z down the picture (its top is -Z) */
  t3_vec3 X = T.r, Y = vscale(T.f, -1), Z = vscale(T.u, -1);
  t3_mat4 m;
  memset(&m, 0, sizeof m);
  m.e[0] = X.x, m.e[1] = X.y, m.e[2] = X.z;
  m.e[4] = Y.x, m.e[5] = Y.y, m.e[6] = Y.z;
  m.e[8] = Z.x, m.e[9] = Z.y, m.e[10] = Z.z;
  m.e[15] = 1;
  t3_quat q = t3_quat_from_rotation_matrix(&m);
  return t3_quat_normalize(t3_quat_multiply(q, t3_quat_from_axis_angle(v3(0, 1, 0), roll)));
}

static float hand_step(int n)
{
  float cw = HAND_PX * TT_CARD_W / TT_CARD_H;
  if (n <= 1) return HAND_STEP;
  float fit = (HAND_MAX_W - cw) / (float)(n - 1);
  return fit < HAND_STEP ? fit : HAND_STEP;
}

/* the screen box (canvas px, unlifted) of slot i of n in your hand, and its fan angle */
static cw_rect hand_box(int i, int n, float *roll, float *drop)
{
  float cw = HAND_PX * TT_CARD_W / TT_CARD_H, st = hand_step(n);
  float x0 = (1920.0f - ((float)(n - 1) * st + cw)) * 0.5f;
  float c = (float)(n - 1) * 0.5f, o = (float)i - c;
  if (roll) *roll = -o * 0.012f;
  float dy = o * o * 1.1f;
  if (drop) *drop = dy;
  return cw_rect_make(x0 + (float)i * st, HAND_Y - HAND_PX * 0.5f + dy, cw, HAND_PX);
}

/* ── where each place is ── */
static t3_vec3 seat_axis(int seat) /* from the middle toward the seat */
{
  static const t3_vec3 A[4] = {{0, 0, 1}, {-1, 0, 0}, {0, 0, -1}, {1, 0, 0}};
  return A[seat & 3];
}
static t3_vec3 seat_right(int seat) /* the seat's right hand, as it faces the table */
{
  t3_vec3 a = seat_axis(seat);
  return vcross(vscale(a, -1), v3(0, 1, 0));
}
static float seat_yaw(int seat) { static const float Y[4] = {0, PI_F * 0.5f, PI_F, -PI_F * 0.5f}; return Y[seat & 3]; }

static float felt_y(int layer) { return TT_FELT_Y + TT_CARD_T * 0.5f + 0.0002f + (float)layer * TT_CARD_T * 1.15f; }

static pose target(const card_view *v, int card)
{
  pose p = {v3(0, TT_FELT_Y, 0), t3_quat_identity(), 1};
  switch (v->where) {
  case TT_AT_DECK:
    /* in front of you, the permanent dealer: the deck the hands are dealt from */
    p.pos = v3(0.004f * jitter(card, 1), felt_y(v->slot) + (T.float_test ? 0.05f : 0), DECK_Z + 0.004f * jitter(card, 2));
    p.base = yaw_q(0.03f * jitter(card, 3));
    p.flip = 1;
    break;
  case TT_AT_HAND:
    if (v->seat == TT_SOUTH) {
      float roll, drop;
      cw_rect b = hand_box(v->slot, v->n, &roll, &drop);
      float lift = HAND_LIFT * v->lift_amt;
      p.pos = canvas_point(b.x + b.w * 0.5f, b.y + b.h * 0.5f - lift, T.depth - 0.0011f * (float)v->slot);
      p.base = facing_you(roll);
      p.flip = 0;
    } else {
      float step = v->seat == TT_NORTH ? 0.021f : 0.019f, o = (float)v->slot - (float)(v->n - 1) * 0.5f;
      t3_vec3 a = seat_axis(v->seat), rt = seat_right(v->seat);
      t3_vec3 c = vscale(a, v->seat == TT_NORTH ? 0.315f : 0.322f);
      /* laid out left to right as WE see it: for north that is its right to left */
      t3_vec3 along = v->seat == TT_NORTH ? v3(1, 0, 0) : v->seat == TT_WEST ? v3(0, 0, 1) : v3(0, 0, -1);
      (void)rt;
      p.pos = vadd(c, vscale(along, o * step));
      p.pos.y = felt_y(v->slot);
      p.base = yaw_q(seat_yaw(v->seat) + 0.02f * jitter(card, 4));
      p.flip = 1;
    }
    break;
  case TT_AT_TRICK: {
    t3_vec3 a = seat_axis(v->seat);
    /* the cross sits a little north of the middle, clear of your hand */
    p.pos = vadd(vscale(a, v->seat == TT_SOUTH ? 0.085f : v->seat == TT_NORTH ? 0.085f : 0.1f), v3(0.006f * jitter(card, 5), 0, TRICK_Z + 0.006f * jitter(card, 6)));
    p.pos.y = felt_y(v->slot);
    p.base = yaw_q(0.16f * jitter(card, 7));
    p.flip = 0;
    break;
  }
  case TT_AT_PILE: {
    t3_vec3 a = seat_axis(v->seat), rt = seat_right(v->seat);
    t3_vec3 c = vadd(vscale(a, 0.29f), vscale(rt, 0.255f));
    p.pos = vadd(c, v3(0.003f * jitter(card, 8), 0, 0.003f * jitter(card, 9)));
    p.pos.y = felt_y(v->slot * 4 + v->sub) + (T.float_test ? 0.08f : 0);
    p.base = yaw_q(seat_yaw(v->seat) + (v->slot & 1 ? PI_F * 0.5f : 0) + 0.05f * jitter(v->seat * 16 + v->slot, 10));
    p.flip = 1;
    break;
  }
  default:
    p.pos = v3(0, -1, 0);
  }
  return p;
}

t3_vec3 tt_table_hand_centre(int seat)
{
  if (seat == TT_SOUTH) return canvas_point(960, HAND_Y, T.depth);
  t3_vec3 c = vscale(seat_axis(seat), 0.32f);
  c.y = felt_y(14);
  return c;
}

/* ── rings and the dim ── */
static t3_geometry *frame_geo(float hw, float hh, float m_in, float m_out, float rc)
{
  enum { CS = 6, NR = 4 * (CS + 1) };
  float *pos = malloc(sizeof(float) * 3 * 2 * NR), *nrm = malloc(sizeof(float) * 3 * 2 * NR), *uv = malloc(sizeof(float) * 2 * 2 * NR);
  unsigned *idx = malloc(sizeof(unsigned) * 6 * NR);
  static const float CX[4] = {1, -1, -1, 1}, CZ[4] = {-1, -1, 1, 1};
  int k = 0;
  for (int c = 0; c < 4; c++)
    for (int s = 0; s <= CS; s++) {
      float a = PI_F * 0.5f * ((float)c + (float)s / CS), nx = cosf(a), nz = -sinf(a);
      for (int e = 0; e < 2; e++) {
        float m = e ? m_out : m_in, r = rc + m;
        int i = k * 2 + e;
        pos[i * 3] = CX[c] * (hw - rc) + r * nx, pos[i * 3 + 1] = 0, pos[i * 3 + 2] = CZ[c] * (hh - rc) + r * nz;
        nrm[i * 3] = 0, nrm[i * 3 + 1] = 1, nrm[i * 3 + 2] = 0;
        uv[i * 2] = (float)e, uv[i * 2 + 1] = 0;
      }
      k++;
    }
  int n = 0;
  for (int j = 0; j < NR; j++) {
    unsigned a = (unsigned)(j * 2), b = a + 1, c2 = (unsigned)(((j + 1) % NR) * 2), d = c2 + 1;
    idx[n++] = a, idx[n++] = c2, idx[n++] = b;
    idx[n++] = b, idx[n++] = c2, idx[n++] = d;
  }
  t3_geometry *g = t3_geometry_new();
  t3_geometry_set_attribute(g, T3_ATTR_POSITION, t3_attribute_new(T3_FLOAT32, pos, 2 * NR, 3));
  t3_geometry_set_attribute(g, T3_ATTR_NORMAL, t3_attribute_new(T3_FLOAT32, nrm, 2 * NR, 3));
  t3_geometry_set_attribute(g, T3_ATTR_UV, t3_attribute_new(T3_FLOAT32, uv, 2 * NR, 2));
  t3_geometry_set_index(g, t3_attribute_new(T3_UINT32, idx, n, 1));
  t3_geometry_compute_bounding_sphere(g);
  t3_geometry_compute_bounding_box(g);
  free(pos), free(nrm), free(uv), free(idx);
  return g;
}

static cw_node overlay(cw_node parent, const char *name, t3_geometry *g, t3_material **out, float y)
{
  t3_material *m = t3_mesh_basic_material_new(0xffffff);
  m->transparent = true, m->depth_write = false, m->opacity = 0;
  m->side = T3_DOUBLE_SIDE;
  cw_node n = cw_node_new("Node3D", name);
  cw_node_add_child(parent, n);
  t3_object *grp = t3_group_new();
  t3_mesh *mesh = t3_mesh_new(g, m);
  mesh->base.cast_shadow = false, mesh->base.receive_shadow = false;
  t3_object_add(grp, mesh);
  cw_node3d_set_object(n, grp);
  cw_node3d_set_position(n, v3(0, y, 0));
  cw_node_set(n, "visible", cw_val_bool(false));
  t3_release(mesh), t3_release(grp), t3_release(g);
  *out = m;
  return n;
}

/* The rings are drawn in the scene, so the post chain's exposure and tone curve reach them: give each the linear value
 * that comes out as the HUD's own colour (sRGB decoded, over the exposure; the neutral tone curve leaves colours under
 * its knee as they are), so gold on a card is the gold of the cursor everywhere else. */
static float srgb_to_linear(float c) { return c <= 0.04045f ? c / 12.92f : powf((c + 0.055f) / 1.055f, 2.4f); }
static t3_color ring_colour(cw_color c, float exposure)
{
  return (t3_color){srgb_to_linear(c.r) / exposure, srgb_to_linear(c.g) / exposure, srgb_to_linear(c.b) / exposure};
}
static void ring_colours(cw_node world)
{
  cw_node post = cw_node_get(world, "Post");
  cw_value e = {0};
  if (!cw_node_valid(post) || !cw_node_get_prop(post, "exposure", &e) || !(e.f > 0)) CW_FATAL("tricktable: the scene has no Post with an exposure");
  T.gold = ring_colour(TT_GOLD, e.f), T.blue = ring_colour(TT_WIN_RING, e.f);
}

/* ── setup ── */
void tt_table_init(cw_tree *tree, cw_node world, const tt_table_desc *d)
{
  memset(&T, 0, sizeof T);
  T.tree = tree, T.world = world, T.d = *d;
  T.speed = 1;
  if (d->ncards <= 0 || d->ncards > TT_MAX_CARDS) CW_FATAL("tricktable: %d cards", d->ncards);
  T.cam = cw_node_get(world, "Camera");
  if (!cw_node_valid(T.cam)) CW_FATAL("tricktable: the scene has no Camera under its root");
  aim_camera();
  ring_colours(world);
  tt_room_build(world, &d->room);
  bk_cards_init(tree, paint, NULL);
  bk_cards_mipmapped(true);
  cw_node cards = cw_node_new("Node3D", "Cards");
  cw_node_add_child(world, cards);
  for (int i = 0; i < d->ncards; i++) {
    card_view *v = &T.c[i];
    char nm[16];
    snprintf(nm, sizeof nm, "Card%d", i);
    v->node = bk_card_new(cards, nm, &(bk_card_desc){.width = TT_CARD_W, .height = TT_CARD_H, .thickness = TT_CARD_T, .corner = 0.0035f,
                                                      .front = d->face_of(i), .back = BK_FACE_BACK, .face_px = 512});
    v->ring_node = overlay(v->node, "Ring", frame_geo(TT_CARD_W * 0.5f, TT_CARD_H * 0.5f, 0.0012f, 0.0046f, 0.0035f), &v->ring_mat, -TT_CARD_T * 0.45f);
    v->ring_far = overlay(v->node, "RingFar", frame_geo(TT_CARD_W * 0.5f, TT_CARD_H * 0.5f, 0.0015f, 0.0125f, 0.0035f), &v->ring_far_mat, -TT_CARD_T * 0.45f);
    t3_geometry *pg = t3_plane_geometry_new(TT_CARD_W - 0.0006f, TT_CARD_H - 0.0006f, 1, 1);
    t3_geometry_rotate_x(pg, -PI_F * 0.5f);
    v->dim_node = overlay(v->node, "Dim", pg, &v->dim_mat, TT_CARD_T * 0.5f + 0.00015f);
    v->dim_mat->color = (t3_color){0, 0, 0};
    v->where = TT_AT_NONE;
    cw_node_set(v->node, "visible", cw_val_bool(false));
  }
  cw_debug_i32("tt.flying", &T.st.flying);
  cw_debug_i32("tt.flights", &T.st.flights);
  cw_debug_i32("tt.landed", &T.st.landed);
  cw_debug_i32("tt.ground_bad", &T.st.ground_bad);
  cw_debug_i32("tt.props_bad", &T.props_bad);
  cw_debug_i32("tt.props", &T.props);
  cw_debug_bytes("tt.props_worst", T.props_worst, (int)sizeof T.props_worst);
  cw_debug_field("tt.probe", T.probe, CW_DBG_I32, 3);
}

/* ── the game's calls ── */
void tt_table_put(int card, int where, int seat, int slot, int n, int sub)
{
  card_view *v = &T.c[card];
  bool moved = v->placed && (where != v->where || (seat != v->seat && where != TT_AT_DECK)) && v->where != TT_AT_NONE;
  int was = v->where, was_seat = v->seat;
  v->where = where, v->seat = seat, v->slot = slot, v->n = n, v->sub = sub;
  if (where != TT_AT_HAND) v->lifted = false;
  if (!v->placed || where == TT_AT_NONE) {
    v->cur = target(v, card);
    v->flying = false;
    v->placed = where != TT_AT_NONE;
    return;
  }
  if (!moved) return;
  v->from = v->cur;
  if (was == TT_AT_HAND && where == TT_AT_TRICK) {
    /* from the centre of the owner's hand: one origin per seat, no tells */
    v->from.pos = tt_table_hand_centre(was_seat);
    if (was_seat == TT_SOUTH) v->from.base = facing_you(0), v->from.flip = 0;
  }
  v->flying = true;
  v->t = 0;
  /* (back into the deck: the cards of the last hand gathered in for the shuffle) */
  v->dur = T.speed * (where == TT_AT_DECK ? 0.36f : was == TT_AT_DECK ? TT_FLY_DEAL : where == TT_AT_TRICK ? TT_FLY_PLAY : where == TT_AT_PILE ? TT_FLY_SWEEP : TT_FLY_PASS);
  v->lift = where == TT_AT_DECK ? 0.02f : where == TT_AT_PILE ? 0.03f : was == TT_AT_DECK ? 0.06f : 0.09f;
  T.st.flights++;
}

void tt_table_snap(int card)
{
  card_view *v = &T.c[card];
  v->flying = false;
  v->cur = target(v, card);
}

void tt_table_lift(int card, bool lifted) { T.c[card].lifted = lifted; }
void tt_table_ring(int card, int ring)
{
  if (ring != TT_RING_NONE) T.c[card].ring = ring;
  else if (T.c[card].ring > 0) T.c[card].ring = -T.c[card].ring; /* fading out in its own colour */
}
void tt_table_dim(int card, bool dim) { T.c[card].dimmed = dim; }

int tt_table_deck_count(void)
{
  int n = 0;
  for (int i = 0; i < T.d.ncards; i++) n += T.c[i].where == TT_AT_DECK;
  return n;
}

static pose approach(pose a, pose b, float k)
{
  pose p;
  p.pos = v3(a.pos.x + (b.pos.x - a.pos.x) * k, a.pos.y + (b.pos.y - a.pos.y) * k, a.pos.z + (b.pos.z - a.pos.z) * k);
  p.base = t3_quat_slerp(a.base, b.base, k);
  p.flip = a.flip + (b.flip - a.flip) * k;
  return p;
}

static void apply(card_view *v)
{
  t3_quat q = t3_quat_normalize(t3_quat_multiply(v->cur.base, t3_quat_from_axis_angle(v3(0, 0, 1), PI_F * v->cur.flip)));
  cw_node3d_set_position(v->node, v->cur.pos);
  cw_node3d_set_quaternion(v->node, q);
}

/* TT_VIEW=<k>: the camera low by one prop's base (tt_room_probe; 3 = the deck on the baize), for the shadow-contact
 * check (tests/tricks-ground.mjs): tt.probe is the base's point on screen and its half width in pixels.
 *
 * The lamp (its own shadow map, bias and normal bias: what the check is about) is moved for the probe to shine on the
 * base from the side, 34 degrees up: over the table it lights every base from straight above, where each chair leg
 * and sideboard foot stands in the shadow of its own seat or case and no shadow of the base itself can be seen. From
 * the side the base's shadow runs along the floor from its edge, across the picture, and the check reads where it
 * starts; ambient occlusion is off, so nothing else darkens the floor there. */
static void probe_view(void)
{
  /* TT_TEST_BIAS=1: the lamp's shadow pushed 4 cm off what casts it (the shadow-contact check's control) */
  static bool biased;
  if (!biased && cw_test_env("TT_TEST_BIAS")) {
    cw_node lamp = cw_node_get(T.world, "Lamp");
    if (!cw_node_valid(lamp)) CW_FATAL("tricktable: the scene has no Lamp");
    cw_node_set(lamp, "shadow_bias", cw_val_float(-0.04f));
    cw_node_set(lamp, "shadow_normal_bias", cw_val_float(0.04f));
    biased = true;
  }
  const char *e = cw_test_env("TT_VIEW");
  if (!e) return;
  int k = atoi(e);
  /* ambient occlusion off: it darkens the ground beside any base whatever the shadow map does, so with it on a shadow
   * pushed off its caster still looked like contact; the probe reads the lamp's shadow alone */
  static bool no_ao;
  if (!no_ao) {
    cw_node post = cw_node_get(T.world, "Post");
    if (!cw_node_valid(post)) CW_FATAL("tricktable: the scene has no Post");
    cw_node_set(post, "ssao", cw_val_bool(false));
    no_ao = true;
  }
  t3_vec3 base, from;
  float hw;
  if (k == 3) base = v3(0, TT_FELT_Y, DECK_Z), hw = TT_CARD_H * 0.5f, from = v3(1, 0, 0);
  else if (!tt_room_probe(k, &base, &hw, &from)) CW_FATAL("tricktable: TT_VIEW=%d: no such probe", k);
  from = vnorm(from);
  t3_vec3 eye = vadd(vadd(base, vscale(from, 0.5f)), v3(0, 0.08f, 0));
  cw_node3d_set_position(T.cam, eye);
  cw_node3d_look_at(T.cam, vadd(base, v3(0, 0.025f, 0)), v3(0, 1, 0));
  t3_vec3 side = vnorm(vcross(v3(0, 1, 0), from));
  cw_node lamp = cw_node_get(T.world, "Lamp");
  if (!cw_node_valid(lamp)) CW_FATAL("tricktable: the scene has no Lamp");
  cw_node3d_set_position(lamp, vadd(vadd(base, vscale(side, 0.6f)), v3(0, 0.4f, 0)));
  cw_node3d_look_at(lamp, base, v3(0, 1, 0));
  cw_vec2 b = tt_table_to_screen(base, NULL), r = tt_table_to_screen(vadd(base, vscale(side, hw)), NULL);
  T.probe[0] = (int32_t)lroundf(b.x), T.probe[1] = (int32_t)lroundf(b.y), T.probe[2] = (int32_t)lroundf(fabsf(r.x - b.x));
}

void tt_table_update(float dt)
{
  T.st.flying = 0;
  T.float_test = cw_test_env("TT_TEST_FLOAT") || cw_test_env("TT_TEST_RAISE"); /* (read each frame: a test switch arrives after init) */
  T.props_bad = tt_room_ground_check(T.props_worst, (int)sizeof T.props_worst);
  T.props = tt_room_props();
  probe_view();
  int bad = 0;
  float glide = 1 - expf(-dt * 16.0f);
  for (int i = 0; i < T.d.ncards; i++) {
    card_view *v = &T.c[i];
    cw_node_set(v->node, "visible", cw_val_bool(v->where != TT_AT_NONE));
    if (v->where == TT_AT_NONE) continue;
    float want = v->lifted ? 1.0f : 0.0f;
    v->lift_amt += (want - v->lift_amt) * (1 - expf(-dt * 18.0f));
    pose to = target(v, i);
    if (v->flying) {
      v->t += dt;
      float raw = clampf(v->t / v->dur, 0, 1), k = ease(raw);
      pose p = approach(v->from, to, k);
      p.pos.y += v->lift * sinf(PI_F * raw);
      /* the turn happens in the flight's middle and is done before it lands */
      float kf = ease(clampf((raw - 0.12f) / 0.7f, 0, 1));
      p.flip = v->from.flip + (to.flip - v->from.flip) * kf;
      v->cur = p;
      T.st.flying++;
      if (raw >= 1) v->flying = false, v->cur = to, T.st.landed++;
    } else {
      v->cur = approach(v->cur, to, glide);
    }
    apply(v);
    /* grounding: a card at rest on the table lies on the baize or on the card under it, never in the air */
    if (!v->flying && v->where != TT_AT_HAND && v->where != TT_AT_NONE) {
      float gap = v->cur.pos.y - TT_CARD_T * 0.5f - TT_FELT_Y;
      if (gap < -0.0001f || gap > 0.06f) bad++;
    } else if (!v->flying && v->where == TT_AT_HAND && v->seat != TT_SOUTH) {
      float gap = v->cur.pos.y - TT_CARD_T * 0.5f - TT_FELT_Y;
      if (gap < -0.0001f || gap > 0.02f) bad++;
    }
    /* the rings and the dim swell and fade (never a blink) */
    float rw = v->ring > 0 ? 1.0f : 0.0f;
    /* the gold ring swells in and, once the cursor moves on, is gone in a few frames (a slow fade left a trail of old
     * rings behind a moving cursor, two cards outlined at once); a blue ring fades as it came */
    float rate = v->ring == -TT_RING_GOLD ? 45.0f : 10.0f;
    v->ring_amt += (rw - v->ring_amt) * (1 - expf(-dt * rate));
    if (v->ring_amt < 0.01f && v->ring <= 0) v->ring_amt = 0;
    /* on the table a ring is seen from three times as far as in your hand: the wider one */
    bool near = v->where == TT_AT_HAND && v->seat == TT_SOUTH;
    cw_node_set(v->ring_node, "visible", cw_val_bool(near && v->ring_amt > 0.01f));
    cw_node_set(v->ring_far, "visible", cw_val_bool(!near && v->ring_amt > 0.01f));
    if (v->ring_amt > 0.01f) {
      int r = v->ring < 0 ? -v->ring : v->ring;
      t3_material *m = near ? v->ring_mat : v->ring_far_mat;
      m->color = r == TT_RING_BLUE ? T.blue : T.gold;
      m->opacity = v->ring_amt;
    }
    float dw = v->dimmed ? 1.0f : 0.0f;
    v->dim_amt += (dw - v->dim_amt) * (1 - expf(-dt * 10.0f));
    cw_node_set(v->dim_node, "visible", cw_val_bool(v->dim_amt > 0.01f));
    if (v->dim_amt > 0.01f) v->dim_mat->opacity = 0.55f * v->dim_amt;
  }
  if (bad) T.st.ground_bad++; /* frames with a card off the baize (or floating), for the whole run */
}

bool tt_table_moving(void)
{
  for (int i = 0; i < T.d.ncards; i++)
    if (T.c[i].flying) return true;
  return false;
}

cw_vec2 tt_table_to_screen(t3_vec3 world, float *depth)
{
  return cw_camera3d_world_to_screen(T.cam, cw_rect_make(0, 0, 1920, 1080), world, depth);
}

cw_rect tt_table_hand_rect(int card)
{
  const card_view *v = &T.c[card];
  if (v->where != TT_AT_HAND || v->seat != TT_SOUTH) return cw_rect_make(-1, -1, 0, 0);
  cw_rect b = hand_box(v->slot, v->n, NULL, NULL);
  b.y -= HAND_LIFT * v->lift_amt;
  return b;
}

cw_vec2 tt_table_seat_screen(int seat)
{
  /* each seat's badge beside its cards, clear of the announcement lane, the buttons and your hand */
  static const cw_vec2 AT[4] = {{140, 1040}, {200, 370}, {960, 110}, {1720, 370}};
  return AT[seat & 3];
}

cw_vec2 tt_table_trick_screen(int seat)
{
  t3_vec3 p = vscale(seat_axis(seat), 0.1f);
  p.z += TRICK_Z;
  p.y = TT_FELT_Y;
  return tt_table_to_screen(p, NULL);
}

const tt_table_stats *tt_table_stats_get(void) { return &T.st; }
void tt_table_set_speed(float k) { T.speed = k; }
