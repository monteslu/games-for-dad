/* bowling's one use of pick3d.h, on its own: a world point to the 1920 x 1080 canvas through the scene's camera.
 * (pick3d.h and physics3d.h both define cw_ray3d in cartwheel-engine 0.93.1 and still in 0.126.5, so no file can include both.) */
#include "cartwheel/pick3d.h"
#include "project.h"

cw_vec2 bw_project(cw_node camera, t3_vec3 world) {
  float d;
  return cw_camera3d_world_to_screen(camera, cw_rect_make(0, 0, 1920, 1080), world, &d);
}
