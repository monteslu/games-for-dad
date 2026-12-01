/* cardkit: chips (ck_chips.h). */
#include "ck_chips.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cartwheel/core.h"
#include "ck_ground.h"
#include "ck_tex.h"

static const uint32_t COLOR[CK_CHIP_KINDS] = { 0xa8141c, 0x147236, 0x16161a };
static const int VALUE[CK_CHIP_KINDS] = { 5, 25, 100 };
static struct {
  bool ready;
  t3_material *rim[CK_CHIP_KINDS], *face[CK_CHIP_KINDS];
  t3_geometry *geo[CK_STACK_MAX + 1];
} C;

int ck_chip_value(int kind) { return VALUE[kind]; }

static void init(void) {
  if (C.ready) return;
  C.ready = true;
  for (int k = 0; k < CK_CHIP_KINDS; k++) {
    /* clay: a soft satin, the inlay a little smoother */
    t3_material *r = t3_mesh_physical_material_new(0xffffff);
    r->roughness = 0.5f, r->clearcoat = 0.25f, r->clearcoat_roughness = 0.4f;
    t3_texture *rt = ck_tex_chip_rim(128, COLOR[k]);
    t3_material_set_texture(r, T3_MAP, rt);
    t3_release(rt);
    C.rim[k] = r;
    t3_material *f = t3_mesh_physical_material_new(0xffffff);
    f->roughness = 0.45f, f->clearcoat = 0.3f, f->clearcoat_roughness = 0.35f;
    t3_texture *ft = ck_tex_chip_face(256, COLOR[k]);
    t3_material_set_texture(f, T3_MAP, ft);
    t3_release(ft);
    C.face[k] = f;
  }
}

static t3_geometry *stack_geo(int n) {
  if (C.geo[n]) return C.geo[n];
  const int RS = 40;
  t3_geometry *g = t3_cylinder_geometry_new(CK_CHIP_R, CK_CHIP_R, CK_CHIP_T * (float)n, RS, 1, false);
  /* the rim's v runs once per chip */
  t3_attribute *uv = g->attributes[T3_ATTR_UV];
  float *f = (float *)uv->array;
  int torso = (RS + 1) * 2;
  for (int i = 0; i < torso && i < uv->count; i++) f[i * 2 + 1] *= (float)n;
  /* stand it on its origin */
  t3_attribute *pos = g->attributes[T3_ATTR_POSITION];
  float *p = (float *)pos->array;
  for (int i = 0; i < pos->count; i++) p[i * 3 + 1] += CK_CHIP_T * (float)n * 0.5f;
  t3_geometry_compute_bounding_sphere(g);
  t3_geometry_compute_bounding_box(g);
  C.geo[n] = g;
  return g;
}

static t3_mesh *stack_mesh(int kind, int n) {
  t3_material *m[3] = { C.rim[kind], C.face[kind], C.face[kind] };
  t3_mesh *mesh = t3_mesh_new_multi(stack_geo(n), m, 3);
  mesh->base.cast_shadow = mesh->base.receive_shadow = true;
  return mesh;
}

cw_node ck_stack_new(cw_node parent, const char *name, int kind, int count) {
  init();
  cw_node n = cw_node_new("MeshInstance3D", name);
  cw_node_add_child(parent, n);
  ck_stack_set(n, kind, count);
  return n;
}

void ck_stack_set(cw_node stack, int kind, int count) {
  init();
  if (kind < 0 || kind >= CK_CHIP_KINDS) CW_FATAL("ck_stack_set: no chip kind %d", kind);
  if (count > CK_STACK_MAX) count = CK_STACK_MAX;
  if (count <= 0) {
    cw_node_set(stack, "visible", cw_val_bool(false));
    return;
  }
  t3_mesh *mesh = stack_mesh(kind, count);
  if (!cw_mesh3d_set_procedural(stack, mesh)) CW_FATAL("ck_stack_set: the engine refused the stack");
  t3_release(mesh);
  cw_node_set(stack, "visible", cw_val_bool(true));
}

void ck_pile_breakdown(int amount, int out[CK_CHIP_KINDS]) {
  memset(out, 0, sizeof(int) * CK_CHIP_KINDS);
  if (amount <= 0) return;
  /* reds: the odd fives and a few more for change; greens likewise; the rest in blacks */
  int r = (amount % 25) / 5;
  if (amount - r * 5 >= 25 && amount >= 50) r += 5;
  amount -= r * 5;
  int g = (amount % 100) / 25;
  if (amount - g * 25 >= 100 && amount >= 200) g += 4;
  amount -= g * 25;
  out[CK_CHIP_5] = r, out[CK_CHIP_25] = g, out[CK_CHIP_100] = amount / 100;
}

void ck_pile_init(ck_pile *p, cw_node parent, t3_vec3 at, float yaw) {
  memset(p, 0, sizeof *p);
  p->spacing = 0.42f;
  p->root = cw_node_new("Node3D", "Pile");
  cw_node_add_child(parent, p->root);
  cw_node3d_set_position(p->root, at);
  cw_node3d_set_rotation(p->root, (t3_vec3){ 0, yaw, 0 });
  p->ground_root = ck_ground_add(p->root, 0, CK_CHIP_T * 10, 0, "ChipPile"); /* the lift control raises a whole pile */
  for (int i = 0; i < CK_PILE_STACKS; i++) {
    char nm[16];
    snprintf(nm, sizeof nm, "Stack%d", i);
    p->stack[i] = ck_stack_new(p->root, nm, 0, 0);
    p->ground[i] = ck_ground_add(p->stack[i], 0, CK_CHIP_T * 10, 0, "Chips");
  }
  p->amount = -1;
}

void ck_pile_set(ck_pile *p, int amount) {
  if (amount == p->amount) return;
  p->amount = amount;
  int b[CK_CHIP_KINDS];
  ck_pile_breakdown(amount, b);
  /* stacks of at most 10 (a pot: 8), the big chips first */
  int per = p->cluster ? 8 : 10, n = 0;
  int most = p->max_stacks > 0 && p->max_stacks < CK_PILE_STACKS ? p->max_stacks : CK_PILE_STACKS;
  /* a pile held to a few stacks: as tall as they must be (each kind's chips spread over as few stacks as fit) */
  if (p->max_stacks > 0) {
    int need = 0;
    for (int k = 0; k < CK_CHIP_KINDS; k++) need += (b[k] + per - 1) / per;
    while (need > most && per < CK_STACK_MAX) {
      per++;
      need = 0;
      for (int k = 0; k < CK_CHIP_KINDS; k++) need += (b[k] + per - 1) / per;
    }
  }
  int kinds[CK_PILE_STACKS], counts[CK_PILE_STACKS];
  for (int k = CK_CHIP_KINDS - 1; k >= 0; k--) {
    int left = b[k];
    while (left > 0 && n < most) {
      int c = left > per ? per : left;
      kinds[n] = k, counts[n] = c, n++;
      left -= c;
    }
    if (left > 0 && n == most) counts[n - 1] += left; /* never more stacks: the last grows (capped) */
  }
  for (int i = 0; i < CK_PILE_STACKS; i++) {
    if (i >= n) {
      ck_stack_set(p->stack[i], 0, 0);
      continue;
    }
    ck_stack_set(p->stack[i], kinds[i], counts[i]);
    t3_vec3 at;
    if (p->cluster) { /* a loose cluster, each stack a little off the grid, the same every time */
      static const float CX[12] = { 0, 0.43f, -0.41f, 0.2f, -0.22f, 0.62f, -0.6f, 0.0f, 0.84f, -0.82f, 0.42f, -0.4f };
      static const float CZ[12] = { 0, 0.05f, -0.04f, 0.38f, 0.40f, 0.42f, 0.36f, -0.40f, 0.1f, 0.06f, -0.38f, -0.36f };
      at = (t3_vec3){ CX[i], 0, CZ[i] };
    } else if (p->per_row > 0) {
      int cols = n < p->per_row ? n : p->per_row, rows = (n + p->per_row - 1) / p->per_row;
      at = (t3_vec3){ ((float)(i % p->per_row) - (float)(cols - 1) * 0.5f) * p->spacing, 0,
                      ((float)(i / p->per_row) - (float)(rows - 1) * 0.5f) * p->spacing };
    } else
      at = (t3_vec3){ ((float)i - (float)(n - 1) * 0.5f) * p->spacing, 0, 0 };
    cw_node3d_set_position(p->stack[i], at);
    /* each stack turned a little, so the stripes do not line up like a pattern */
    cw_node3d_set_rotation(p->stack[i], (t3_vec3){ 0, (float)((i * 37) % 11) * 0.31f, 0 });
  }
}

int ck_pile_shown(int amount) {
  const char *v = getenv("CK_TEST_BANK");
  return v && *v ? atoi(v) : amount;
}

void ck_pile_grounded(ck_pile *p, bool on) {
  for (int i = 0; i < CK_PILE_STACKS; i++) ck_ground_active(p->ground[i], on);
  ck_ground_active(p->ground_root, on);
}
