/* sky.c: the sky the camera sees. The scene's ProceduralSky stays the light: it drives the sun and prefilters its
 * scattered sky into the environment (the sky light on every surface). Its own background is off: the engine draws a
 * background after the opaque scene wherever nothing was drawn, which would paint over clouds that write no depth.
 * Instead a dome round the camera draws that same sky (the ProceduralSky's single-scattering model, cw_sky_radiance,
 * with its sun, air, haze and energy, per vertex) and a second dome just inside it draws fair-weather clouds and a far
 * line of trees round the garden (textures.c, mg_sky_texture), their brightness relative to the sky's horizon radiance, so
 * they sit in the sky's own light whatever the exposure. Both lie inside the camera's far plane, past the garden. */
#include "sky.h"

#include <math.h>
#include <stdlib.h>

#include "textures.h"

#define SKY_R 30.0f      /* metres: past the lawn's far edge, inside the camera's far plane (40) */
#define SKY_EL_MIN -6.0f /* the domes reach this far below the horizon (the tree line's foot) */

static struct {
  t3_mesh *sky, *clouds;
  t3_material *cloud_mat;
  t3_vec3 sun; /* the sun the sky dome's colours were made for */
  bool made;
} S;

static t3_geometry *dome(float r) {
  const float D = 3.14159265f / 180.0f;
  /* theta from the zenith down to SKY_EL_MIN below the horizon: the texture's rows (v 1 at the zenith) */
  return t3_sphere_geometry_new_ex(r, 96, 48, 0, 2 * 3.14159265f, 0, (90.0f - SKY_EL_MIN) * D);
}

void mg_sky_init(t3_object *parent) {
  t3_geometry *g = dome(SKY_R);
  int n = g->attributes[T3_ATTR_POSITION]->count;
  float *c = calloc((size_t)n * 3, sizeof(float));
  if (!c) abort();
  t3_geometry_set_attribute(g, T3_ATTR_COLOR, t3_attribute_new(T3_FLOAT32, c, n, 3));
  free(c);
  t3_material *m = t3_mesh_basic_material_new(0xffffff);
  m->vertex_colors = true, m->fog = false, m->side = T3_BACK_SIDE;
  S.sky = t3_mesh_new(g, m);
  t3_release(g), t3_release(m);

  g = dome(SKY_R * 0.97f);
  m = t3_mesh_basic_material_new(0xffffff);
  t3_texture *t = mg_sky_texture(2048, 1024, SKY_EL_MIN);
  t3_material_set_map(m, t);
  t3_release(t);
  m->transparent = true, m->fog = false, m->side = T3_BACK_SIDE;
  S.clouds = t3_mesh_new(g, m);
  t3_release(g);
  S.cloud_mat = m;
  t3_mesh *ms[2] = { S.sky, S.clouds };
  for (int i = 0; i < 2; i++) {
    T3_OBJ(ms[i])->cast_shadow = false, T3_OBJ(ms[i])->receive_shadow = false, T3_OBJ(ms[i])->frustum_culled = false;
    t3_object_add(parent, ms[i]);
  }
}

static float prop_f(cw_node n, const char *name, float dflt) {
  cw_value v;
  return cw_node_get_prop(n, name, &v) ? (float)v.f : dflt;
}

void mg_sky_update(cw_tree *tree, cw_node sky_node, t3_vec3 camera) {
  if (!S.sky) return;
  t3_object_set_position(S.sky, camera.x, camera.y, camera.z);
  t3_object_set_position(S.clouds, camera.x, camera.y, camera.z);
  cw_sky_state s;
  cw_sky_get_state(tree, &s);
  if (!s.active) return;
  t3_color h = s.horizon;
  /* the horizon toward the sun is gold; the clouds take its brightness and keep their own colour (textures.c) */
  float y = 0.2126f * h.r + 0.7152f * h.g + 0.0722f * h.b;
  S.cloud_mat->color = (t3_color){ y * 1.6f, y * 1.6f, y * 1.6f };
  t3_vec3 sun = s.sun_direction;
  if (S.made && fabsf(sun.x - S.sun.x) + fabsf(sun.y - S.sun.y) + fabsf(sun.z - S.sun.z) < 1e-3f) return;
  /* the dome's colours: the ProceduralSky's radiance toward each vertex (level at and below the horizon, where the
   * tree line and the lawn hide it) */
  S.made = true, S.sun = sun;
  float ray = prop_f(sky_node, "rayleigh", 1), mie = prop_f(sky_node, "mie", 1), g = prop_f(sky_node, "mie_g", 0.76f);
  float e0 = prop_f(sky_node, "sun_energy", 4) * prop_f(sky_node, "sky_energy", 1);
  t3_geometry *geo = S.sky->geometry;
  t3_attribute *pa = geo->attributes[T3_ATTR_POSITION], *ca = geo->attributes[T3_ATTR_COLOR];
  float *p = t3_attribute_f32(pa), *c = t3_attribute_f32(ca);
  for (int i = 0; i < pa->count; i++) {
    t3_vec3 d = { p[i * 3], fmaxf(p[i * 3 + 1], 0.0f) + 0.02f * SKY_R, p[i * 3 + 2] };
    t3_color r = cw_sky_radiance(t3_vec3_normalize(d), sun, ray, mie, g);
    c[i * 3] = r.r * e0, c[i * 3 + 1] = r.g * e0, c[i * 3 + 2] = r.b * e0;
  }
  ca->version++;
}
