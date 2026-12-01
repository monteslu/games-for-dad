#ifndef BOWLING_PROJECT_H
#define BOWLING_PROJECT_H
#include "cartwheel/math.h"
#include "cartwheel/scene.h"
/* a world point (render units) to the 1920 x 1080 canvas through the camera */
cw_vec2 bw_project(cw_node camera, t3_vec3 world);
#endif
