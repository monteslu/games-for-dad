/* minigolf-sim.c: replay putts through the port's physics (games/minigolf/src/sim.c), headless.
 *
 * stdin, one putt per line:   <hole> <angle> <pull> <mode> [<pre angle> <pre pull>]
 *   mode: 0 = faithful (the original's colliders and hazard rules), 1 = the game as shipped
 *   with a pre putt, that one is played first and left to stop; the main putt goes from where it stopped
 * stdout, one line per putt:
 *   <hole> <sunk 0|1> <water count> <final x> <final y> <strike x> <strike y> <after-water x> <after-water y>
 *   <n> <x0> <y0> ... (every frame)
 *
 * Driven by tests/minigolf-sim.mjs, which builds this against the SDK's Box3D and compares with the putts recorded
 * from the original cart (tests/minigolf-reference.json). The timing copies the recording: 29 ticks between the
 * hole's build and the putt, then 601 ticks with no stop when the ball settles (the original keeps stepping a resting
 * ball, and hole 13's gate can still push it). MG_PERTURB=<k> scales the ball's linear damping: the control run. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "holes.h"
#include "sim_internal.h"

#define AIM_TICKS 29
#define MAX_FRAMES 601

static void settle(golf_sim *g) {
  for (int i = 0; i < 2000 && golf_sim_state(g) == GS_ROLLING; i++) golf_sim_tick(g);
  if (golf_sim_state(g) == GS_ROLLING) {
    fprintf(stderr, "a pre putt never stopped\n");
    exit(1);
  }
}

int main(void) {
  golf_sim *g = golf_sim_new();
  static float path[MAX_FRAMES * 2];
  if (getenv("MG_PERTURB")) golf_sim_test_perturb((float)atof(getenv("MG_PERTURB")));
  char line[256];
  while (fgets(line, sizeof line, stdin)) {
    int hole, mode;
    float angle, pull, pa = 0, pp = 0;
    int got = sscanf(line, "%d %f %f %d %f %f", &hole, &angle, &pull, &mode, &pa, &pp);
    if (got < 4) continue;
    golf_sim_set_faithful(g, mode == 0);
    golf_sim_build(g, hole);
    for (int i = 0; i < AIM_TICKS; i++) golf_sim_tick(g);
    if (got == 6) {
      if (!golf_sim_strike(g, pa, pp)) { fprintf(stderr, "pre putt refused\n"); return 1; }
      settle(g);
      if (golf_sim_state(g) != GS_AIM) { fprintf(stderr, "pre putt did not leave the ball to play\n"); return 1; }
    }
    float sx, sy;
    golf_sim_ball(g, &sx, &sy, NULL, NULL);
    if (!golf_sim_strike(g, angle, pull)) {
      fprintf(stderr, "putt refused: hole %d pull %f\n", hole, pull);
      return 1;
    }
    int n = 0, sunk = 0, water = 0;
    float wx = -1, wy = -1;
    for (int f = 0; f < MAX_FRAMES; f++) {
      golf_events ev = golf_sim_tick(g);
      float x, y;
      golf_sim_ball(g, &x, &y, NULL, NULL);
      path[n * 2] = x;
      path[n * 2 + 1] = y;
      n++;
      if (ev.water) {
        water++;
        if (wx < 0) wx = x, wy = y;
      }
      if (ev.sunk) { sunk = 1; break; }
    }
    float fx, fy;
    golf_sim_ball(g, &fx, &fy, NULL, NULL);
    printf("%d %d %d %.2f %.2f %.2f %.2f %.2f %.2f %d", hole, sunk, water, fx, fy, sx, sy, wx, wy, n);
    for (int i = 0; i < n; i++) printf(" %.1f %.1f", path[i * 2], path[i * 2 + 1]);
    printf("\n");
    fflush(stdout);
  }
  golf_sim_free(g);
  return 0;
}
