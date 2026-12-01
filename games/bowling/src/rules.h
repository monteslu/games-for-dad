/* bowling's rules: ten-pin scoring, the score sheet's marks and the order of balls and frames. Pure: no engine, no
 * physics, so the native rules check (tools/rules_check.c, tests/bowling-rules.mjs) runs it on its own. */
#ifndef BOWLING_RULES_H
#define BOWLING_RULES_H

#include <stdbool.h>

#define BW_MAX_ROLLS 21

/* the running total and each frame's total once it can be known (-1 while it cannot: a strike waits for two more
 * balls, a spare for one) */
int bw_score(const int *rolls, int n, int frames[10]);

/* what each frame's boxes say, as a real alley's monitor shows it: "X" a strike, "/" a spare, "-" a ball that took
 * nothing, a digit, or "" not bowled yet (blank and a dash are different things). Frames 1-9 have two boxes, the
 * tenth three. total is -1 until the frame can be scored. */
typedef struct bw_sheet_frame { char marks[3][3]; int total; } bw_sheet_frame;
void bw_sheet(const int *rolls, int n, bw_sheet_frame out[10]);

/* the game's place: which frame and ball, how many pins stood when this frame's rack was set, every ball's count */
typedef struct bw_game {
  int frame, ball;            /* 1..10, 1..3 */
  int standing_at_frame_start;
  int rolls[BW_MAX_ROLLS], nrolls;
  bool done;
} bw_game;

void bw_game_new(bw_game *g);

/* What the pinsetter does after a ball. */
typedef enum bw_rack { BW_RACK_CLEAR_DEADWOOD, BW_RACK_NEW, BW_RACK_DONE } bw_rack;
typedef struct bw_ball_result {
  int knocked;                /* this ball's count */
  bool strike, spare;         /* for the celebration */
  bw_rack rack;
} bw_ball_result;

/* A ball has settled with `down` pins down of the rack as it was set (10 - standing_at_frame_start of them were
 * already down before it). Records the roll and moves to the next ball, as the original's endOfBall did. */
bw_ball_result bw_end_of_ball(bw_game *g, int down);

#endif
