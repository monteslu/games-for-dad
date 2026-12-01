/* cardkit: grounding (ck_ground.h). */
#include "ck_ground.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "cartwheel/core.h"
#include "cartwheel/debug.h"
#include "cartwheel/scene_file.h"
#include "ck_room.h"

#define TOL 0.002f /* 0.2 mm in table units */
#define LIFT 0.5f  /* 5 cm */

static struct {
  struct { cw_node node; float min_y, max_y, support; const char *name; bool active, probe; float hx, hz; } e[CK_GROUND_MAX];
  int n, probes[CK_GROUND_PROBES], nprobes;
  bool ready, lifted, biased;
  float lamp_x, lamp_z;
  int32_t checked, bad, worst_um, worst, probe_xy[CK_GROUND_PROBES * 4];
} K = { .lamp_z = CK_LAMP_Z };

static void init(void) {
  if (K.ready) return;
  K.ready = true;
  cw_debug_i32("ground.checked", &K.checked);
  cw_debug_i32("ground.bad", &K.bad);
  cw_debug_i32("ground.worst_um", &K.worst_um);
  cw_debug_i32("ground.worst", &K.worst);
  cw_debug_field("ground.probe", K.probe_xy, CW_DBG_I32, CK_GROUND_PROBES * 4);
}

int ck_ground_add(cw_node node, float min_y, float max_y, float support_y, const char *name) {
  init();
  if (K.n == CK_GROUND_MAX) CW_FATAL("ck_ground_add: more than %d props", CK_GROUND_MAX);
  K.e[K.n] = (typeof(K.e[0])){ node, min_y, max_y, support_y, name, true, false, 0, 0 };
  return K.n++;
}
void ck_ground_active(int i, bool on) { K.e[i].active = on; }
void ck_ground_probe(int i, float hx, float hz) {
  if (K.nprobes == CK_GROUND_PROBES) CW_FATAL("ck_ground_probe: more than %d probes", CK_GROUND_PROBES);
  K.e[i].probe = true, K.e[i].hx = hx, K.e[i].hz = hz;
  K.probes[K.nprobes++] = i;
}
void ck_ground_lamp(float x, float z) { K.lamp_x = x, K.lamp_z = z; }

/* a point on the baize, a little inside its edge (the table: a rectangle with half-circle ends) */
static bool on_felt(float x, float z) {
  const float in = 0.3f, rc = CK_TABLE_HZ, sx = CK_TABLE_HX - rc;
  float ax = fabsf(x);
  if (ax <= sx) return fabsf(z) <= rc - in;
  return (ax - sx) * (ax - sx) + z * z <= (rc - in) * (rc - in);
}

/* the probe's two felt points in the world: contact just past its base away from the lamp, open bare felt at the
 * same distance from the lamp's axis, turned to the side clearest of the other props */
static void probe_points(int i, t3_vec3 *contact, t3_vec3 *open, t3_vec3 *dir_out) {
  const t3_mat4 *m = cw_node3d_global_transform(K.e[i].node);
  float px = m->e[12], pz = m->e[14];
  float dx = px - K.lamp_x, dz = pz - K.lamp_z, d = sqrtf(dx * dx + dz * dz);
  if (d < 1e-4f) dx = 0, dz = 1, d = 1;
  dx /= d, dz /= d;
  /* the footprint's reach along the way from the lamp, through the prop's own axes (a disc reaches its radius) */
  float reach = K.e[i].hx;
  if (K.e[i].hx != K.e[i].hz) {
    float ux = m->e[0], uz = m->e[2], vx = m->e[8], vz = m->e[10];
    float lu = sqrtf(ux * ux + uz * uz), lv = sqrtf(vx * vx + vz * vz);
    float du = fabsf((dx * ux + dz * uz) / lu), dv = fabsf((dx * vx + dz * vz) / lv); /* where the ray leaves the box */
    float ru = du > 1e-4f ? K.e[i].hx / du : 1e9f, rv = dv > 1e-4f ? K.e[i].hz / dv : 1e9f;
    reach = ru < rv ? ru : rv;
  }
  float r = d + reach + 0.012f;
  *contact = (t3_vec3){ K.lamp_x + dx * r, 0, K.lamp_z + dz * r };
  /* of a few small turns either way, the point on the baize farthest from every other prop standing on it (bare felt, in no
   * other prop's shadow) */
  static const float TURN[4] = { 0.35f, -0.35f, 0.25f, -0.25f };
  float best = -1e9f;
  for (int t = 0; t < 4; t++) {
    float c = cosf(TURN[t]), sn = sinf(TURN[t]);
    t3_vec3 o = { K.lamp_x + (dx * c - dz * sn) * r, 0, K.lamp_z + (dx * sn + dz * c) * r };
    float score = on_felt(o.x, o.z) ? 1e3f : 0;
    float nearest = 1e3f;
    for (int j = 0; j < K.n; j++) {
      if (j == i || !K.e[j].active || K.e[j].support != 0 || !cw_node_visible_in_tree(K.e[j].node)) continue;
      const t3_mat4 *mj = cw_node3d_global_transform(K.e[j].node);
      float ex = mj->e[12] - o.x, ez = mj->e[14] - o.z, dd = sqrtf(ex * ex + ez * ez);
      if (dd < nearest) nearest = dd;
    }
    score += nearest;
    if (score > best) best = score, *open = o;
  }
  if (dir_out) *dir_out = (t3_vec3){ dx, 0, dz };
}

bool ck_ground_view(ck_view *out) {
  const char *v = getenv("CK_GROUND_VIEW");
  if (!v || !*v || !K.nprobes) return false;
  int k = atoi(v);
  if (k < 0 || k >= K.nprobes) CW_FATAL("CK_GROUND_VIEW=%d: there are %d probes", k, K.nprobes);
  t3_vec3 c, o, dir;
  probe_points(K.probes[k], &c, &o, &dir);
  /* from beyond the probe on its shadow side, low, looking back across the shadow toward the lamp */
  *out = (ck_view){ { (c.x + o.x) * 0.5f, 0.05f, (c.z + o.z) * 0.5f }, 1.8f, 0.42f, atan2f(dir.x, dir.z), 30 };
  return true;
}

void ck_ground_update(cw_node camera) {
  init();
  const char *lift = getenv("CK_TEST_LIFT");
  if (lift && *lift && !K.lifted)
    for (int i = 0; i < K.n; i++)
      if (!strcmp(K.e[i].name, lift)) {
        t3_vec3 p = cw_node3d_position(K.e[i].node);
        p.y += LIFT;
        cw_node3d_set_position(K.e[i].node, p);
        K.lifted = true;
        break;
      }
  const char *bias = getenv("CK_TEST_SHADOW_BIAS");
  if (bias && *bias && !K.biased) {
    cw_node lamp = cw_node_get(cw_tree_root(cw_scene_app_tree()), "Main/Lamp");
    if (!cw_node_valid(lamp)) CW_FATAL("CK_TEST_SHADOW_BIAS: no Main/Lamp");
    float b = (float)atof(bias);
    cw_node_set(lamp, "shadow_bias", cw_val_float(-b));
    cw_node_set(lamp, "shadow_normal_bias", cw_val_float(b));
    K.biased = true;
  }
  K.checked = K.bad = 0;
  float worst = 0;
  K.worst = -1;
  for (int i = 0; i < K.n; i++) {
    if (!K.e[i].active || !cw_node_visible_in_tree(K.e[i].node)) continue;
    const t3_mat4 *m = cw_node3d_global_transform(K.e[i].node);
    /* the lowest of the two bounds after the node's turn and scale (a card face down turns its bounds over) */
    float a = m->e[13] + m->e[5] * K.e[i].min_y, b = m->e[13] + m->e[5] * K.e[i].max_y;
    float bottom = a < b ? a : b;
    float gap = fabsf(bottom - K.e[i].support);
    K.checked++;
    if (gap > TOL) K.bad++;
    if (gap > worst) worst = gap, K.worst = i;
  }
  K.worst_um = (int32_t)lroundf(worst * 100000.0f); /* a unit is 10 cm */
  for (int k = 0; k < K.nprobes; k++) {
    t3_vec3 c, o;
    probe_points(K.probes[k], &c, &o, NULL);
    cw_vec2 sc = ck_screen(camera, c), so = ck_screen(camera, o);
    K.probe_xy[k * 4] = (int32_t)lroundf(sc.x), K.probe_xy[k * 4 + 1] = (int32_t)lroundf(sc.y);
    K.probe_xy[k * 4 + 2] = (int32_t)lroundf(so.x), K.probe_xy[k * 4 + 3] = (int32_t)lroundf(so.y);
  }
}
