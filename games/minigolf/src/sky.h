/* sky.h: the sky the camera sees, its clouds and the far tree line, in the ProceduralSky's light (sky.c). */
#ifndef MINIGOLF_SKY_H
#define MINIGOLF_SKY_H

#include "cartwheel/environment.h"
#include "cartwheel/scene.h"

#include "three.h"

/* the domes, under parent (made once at load) */
void mg_sky_init(t3_object *parent);
/* each frame: centred on the camera, in the light of the tree's ProceduralSky (sky_node) */
void mg_sky_update(cw_tree *tree, cw_node sky_node, t3_vec3 camera);

#endif
