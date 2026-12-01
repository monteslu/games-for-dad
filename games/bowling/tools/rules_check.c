/* bowling_rules_check: the C rules against roll sequences, for tests/bowling-rules.mjs (which scores the same rolls with
 * its own scorer and compares). Reads one game a line on stdin, rolls separated by spaces; prints, a line each:
 *   score <total> frames <f1> .. <f10> marks <m1a>|<m1b>|... ends <ball-by-ball game state>
 * where a frame total that cannot be known yet is -1 and a blank mark is "_". The game state after each ball is
 * frame.ball.standing.done, so the test checks the order of balls (fill balls in the tenth) too. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/rules.h"

int main(void) {
  char line[4096];
  while (fgets(line, sizeof line, stdin)) {
    int rolls[64], n = 0;
    for (char *t = strtok(line, " \t\r\n"); t && n < 64; t = strtok(NULL, " \t\r\n")) rolls[n++] = atoi(t);
    /* play the rolls through the game, as the pins would: each ball's pins down of the rack as it was set */
    bw_game g;
    bw_game_new(&g);
    char ends[2048] = "";
    int played = 0;
    for (int i = 0; i < n && !g.done; i++) {
      int down = (10 - g.standing_at_frame_start) + rolls[i];
      bw_ball_result r = bw_end_of_ball(&g, down);
      char b[64];
      snprintf(b, sizeof b, "%s%d.%d.%d.%d.%c", played ? "," : "", g.frame, g.ball, g.standing_at_frame_start, g.done ? 1 : 0,
               r.strike ? 'X' : r.spare ? '/' : 'o');
      strncat(ends, b, sizeof ends - strlen(ends) - 1);
      played++;
    }
    int frames[10];
    int total = bw_score(g.rolls, g.nrolls, frames);
    printf("score %d frames", total);
    for (int f = 0; f < 10; f++) printf(" %d", frames[f]);
    bw_sheet_frame sh[10];
    bw_sheet(g.rolls, g.nrolls, sh);
    printf(" marks ");
    for (int f = 0; f < 10; f++)
      for (int k = 0; k < 3; k++) printf("%s%s", (f || k) ? "|" : "", sh[f].marks[k][0] ? sh[f].marks[k] : "_");
    printf(" sheet");
    for (int f = 0; f < 10; f++) printf(" %d", sh[f].total);
    printf(" played %d done %d ends %s\n", played, g.done ? 1 : 0, ends[0] ? ends : "-");
  }
  return 0;
}
