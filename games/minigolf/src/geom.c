/* geom.c: the mesh builder (geom.h). */
#include "geom.h"

#include <stdlib.h>
#include <string.h>

void mb_init(mg_mb *m) { memset(m, 0, sizeof *m); }

void mb_free(mg_mb *m) {
  free(m->p), free(m->n), free(m->uv), free(m->idx);
  memset(m, 0, sizeof *m);
}

int mb_vert(mg_mb *m, float x, float y, float z, float nx, float ny, float nz, float u, float v) {
  if (m->nv == m->cap_v) {
    m->cap_v = m->cap_v ? m->cap_v * 2 : 1024;
    m->p = realloc(m->p, sizeof(float) * 3 * (size_t)m->cap_v);
    m->n = realloc(m->n, sizeof(float) * 3 * (size_t)m->cap_v);
    m->uv = realloc(m->uv, sizeof(float) * 2 * (size_t)m->cap_v);
    if (!m->p || !m->n || !m->uv) abort();
  }
  int i = m->nv++;
  m->p[i * 3] = x, m->p[i * 3 + 1] = y, m->p[i * 3 + 2] = z;
  m->n[i * 3] = nx, m->n[i * 3 + 1] = ny, m->n[i * 3 + 2] = nz;
  m->uv[i * 2] = u, m->uv[i * 2 + 1] = v;
  return i;
}

void mb_tri(mg_mb *m, int a, int b, int c) {
  if (m->ni + 3 > m->cap_i) {
    m->cap_i = m->cap_i ? m->cap_i * 2 : 3072;
    m->idx = realloc(m->idx, sizeof(uint32_t) * (size_t)m->cap_i);
    if (!m->idx) abort();
  }
  m->idx[m->ni++] = (uint32_t)a, m->idx[m->ni++] = (uint32_t)b, m->idx[m->ni++] = (uint32_t)c;
}

void mb_quad(mg_mb *m, const float a[3], const float b[3], const float c[3], const float d[3], const float n[3],
             const float uv[8]) {
  int i0 = mb_vert(m, a[0], a[1], a[2], n[0], n[1], n[2], uv[0], uv[1]);
  int i1 = mb_vert(m, b[0], b[1], b[2], n[0], n[1], n[2], uv[2], uv[3]);
  int i2 = mb_vert(m, c[0], c[1], c[2], n[0], n[1], n[2], uv[4], uv[5]);
  int i3 = mb_vert(m, d[0], d[1], d[2], n[0], n[1], n[2], uv[6], uv[7]);
  mb_tri(m, i0, i1, i2);
  mb_tri(m, i0, i2, i3);
}

t3_geometry *mb_geometry(mg_mb *m) {
  if (!m->nv || !m->ni) {
    m->nv = m->ni = 0;
    return NULL;
  }
  t3_geometry *g = t3_geometry_new();
  t3_geometry_set_attribute(g, T3_ATTR_POSITION, t3_attribute_new(T3_FLOAT32, m->p, m->nv, 3));
  t3_geometry_set_attribute(g, T3_ATTR_NORMAL, t3_attribute_new(T3_FLOAT32, m->n, m->nv, 3));
  t3_geometry_set_attribute(g, T3_ATTR_UV, t3_attribute_new(T3_FLOAT32, m->uv, m->nv, 2));
  t3_geometry_set_index(g, t3_attribute_new(T3_UINT32, m->idx, m->ni, 1));
  t3_geometry_compute_bounding_sphere(g);
  t3_geometry_compute_bounding_box(g);
  m->nv = m->ni = 0;
  return g;
}

t3_mesh *mb_mesh(mg_mb *m, t3_material *mat, t3_object *parent, bool cast, bool receive) {
  t3_geometry *g = mb_geometry(m);
  if (!g) return NULL;
  t3_mesh *mesh = t3_mesh_new(g, mat);
  t3_release(g);
  T3_OBJ(mesh)->cast_shadow = cast;
  T3_OBJ(mesh)->receive_shadow = receive;
  t3_object_add(parent, mesh);
  t3_release(mesh);
  return mesh;
}
