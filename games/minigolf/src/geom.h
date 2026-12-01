/* geom.h: a small mesh builder (positions, normals, uvs, indices) that ends in a three.c geometry. */
#ifndef MINIGOLF_GEOM_H
#define MINIGOLF_GEOM_H

#include "three.h"

typedef struct {
  float *p, *n, *uv;
  uint32_t *idx;
  int nv, ni, cap_v, cap_i;
} mg_mb;

void mb_init(mg_mb *m);
void mb_free(mg_mb *m);
int mb_vert(mg_mb *m, float x, float y, float z, float nx, float ny, float nz, float u, float v);
void mb_tri(mg_mb *m, int a, int b, int c);
/* a quad a b c d (counter-clockwise seen from its front) with one normal and uvs per corner */
void mb_quad(mg_mb *m, const float a[3], const float b[3], const float c[3], const float d[3], const float n[3],
             const float uv[8]);
/* the geometry (NULL when empty); the builder is reset */
t3_geometry *mb_geometry(mg_mb *m);
/* a mesh of it under `parent` with `mat`, shadows as asked; returns the mesh (or NULL when empty) */
t3_mesh *mb_mesh(mg_mb *m, t3_material *mat, t3_object *parent, bool cast, bool receive);

#endif
