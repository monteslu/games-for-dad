/* spades: partnership spades in the card room. You (south) and PARTNER (north) against WEST and EAST: books, bags,
 * nil, first team to 500. No money: the score is the one currency, big and mood coloured.
 *
 * The rules, the scoring and the CPU are rules.c (pure C, checked line for line against the original Lua game); this
 * file is the original's main.lua, state for state and frame for frame (its pauses, its deal stagger, its flights),
 * drawn in 3D: the cards are real cards on a real table (games/common/tricktable).
 *
 * Controls (the family scheme): left and right move the gold cursor (only over legal cards), either confirm button
 * plays or bids. Touch and mouse are an equal path: tap a legal card to put the cursor on it, tap PLAY to play it,
 * tap DEAL, tap anywhere to dismiss a result; in bidding the left and right thirds of the panel step the bid and BID
 * sits where PLAY does.
 *
 *   spades        the game
 *   spades_auto   the self-playing cart: a CPU plays your seat through the pad, the touch screen and the mouse
 *
 * Test switches (cw_test_env): TT_FAST=1 plays at 0.28 of the time (the original's FAST), SPADES_SEED=<n> the
 * shuffle's start, TT_BOT_OFF=1 the self-playing seat presses nothing (its control), TT_TEST_ILLEGAL=1 a CPU plays a
 * forbidden card and TT_TEST_FLOAT=1 the taken books hang in the air (the controls of tests/tricks-play.mjs), BK_NO_HUD=1 the room alone
 * (launcher art). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "boardkit/bk_shell.h"
#include "cartwheel/debug.h"
#include "cartwheel/input.h"
#include "cartwheel/platform.h"
#include "cartwheel/project.h"
#include "cartwheel/prompt.h"
#include "cartwheel/render3d.h"
#include "cartwheel/scene_file.h"
#include "cartwheel/shell.h"
#include "rules.h"
#include "tt_flow.h"
#include "tt_hud.h"
#include "tt_input.h"
#include "tt_sound.h"
#include "tt_table.h"

#ifndef TT_AUTO
#define TT_AUTO 0
#endif

enum { S_IDLE = 1, S_DEALING, S_BID_WAIT, S_BID_PICK, S_CPU_THINK, S_PLAY_PICK, S_ANIM_PLAY, S_BOOK_PAUSE, S_SWEEP, S_HAND_RESULT, S_GAME_OVER };

/* the originals' button spots (canvas px at 1920 x 1080) */
static const cw_rect PLAY_BTN = {1540, 440, 220, 110};
static const cw_rect DEAL_BTN = {810, 500, 300, 96};
static const cw_rect BID_LEFT = {640, 300, 210, 300}, BID_RIGHT = {1070, 300, 210, 300};

static struct {
  sp_game g;
  tt_rng rng;
  tt_flow flow;
  tt_input in;
  int state;
  bool in_match, confirm_held;
  /* the deal: which cards have left the deck, in what order they go */
  bool dealt[52];
  int deal_order[52];
  int landed;
  /* the books taken this hand: each card's pile (seat, book, place) */
  int8_t pile_seat[52], pile_book[52], pile_sub[52];
  bool piled[52];
  int sweep_winner;
  /* the table talk */
  char announce[64];
  cw_color announce_c;
  int ring_seat;
  int bid_sel, suggested;
  int legal[SP_HAND], nlegal, focus;
  int mood; /* 1 the last hand went up for us, -1 down, 0 neither */
  bool game_over_pending;
  int over_us, over_them, over_we_win;
  sp_team_result res[2];
  /* debug */
  int32_t d_state, d_books, d_hands, d_score[2], d_bags[2], d_pad_plays, d_tap_plays, d_click_plays, d_plays, d_illegal,
      d_games, d_focus, d_bid_sel, d_presses, d_taps, d_low_contrast, d_sounds, d_bids_pad, d_bids_tap, d_deals;
  uint32_t d_rng;
  int last_input; /* what played the last card: 0 pad, 1 tap, 2 click */
} G;

static int card_id(sp_card c) { return c.suit * 13 + c.rank - 2; }
static int face_of(int card) { return card; }

static void announce(const char *s, cw_color c)
{
  snprintf(G.announce, sizeof G.announce, "%s", s);
  G.announce_c = c;
}

/* ── the table: where every card is ── */
static void sync_cards(void)
{
  /* every card is in the deck until a hand, the trick or a pile has it */
  int where[52], seat[52], slot[52], n[52], sub[52];
  for (int id = 0; id < 52; id++) where[id] = TT_AT_DECK, seat[id] = 0, slot[id] = 51 - G.deal_order[id], n[id] = 0, sub[id] = 0;
  for (int s = 0; s < 4; s++)
    for (int i = 0; i < G.g.n[s]; i++) {
      int id = card_id(G.g.hand[s][i]);
      if (G.dealt[id]) where[id] = TT_AT_HAND, seat[id] = s, slot[id] = i, n[id] = G.g.n[s];
    }
  for (int k = 0; k < G.g.ntrick; k++) {
    int id = card_id(G.g.trick[k].card);
    where[id] = TT_AT_TRICK, seat[id] = G.g.trick[k].seat, slot[id] = k, n[id] = G.g.ntrick;
  }
  for (int id = 0; id < 52; id++)
    if (G.piled[id]) where[id] = TT_AT_PILE, seat[id] = G.pile_seat[id], slot[id] = G.pile_book[id], sub[id] = G.pile_sub[id];
  for (int id = 0; id < 52; id++) tt_table_put(id, where[id], seat[id], slot[id], n[id], sub[id]);
  /* the cursor and the rings */
  int focus_id = G.state == S_PLAY_PICK && G.nlegal ? card_id(G.g.hand[TT_SOUTH][G.legal[G.focus]]) : -1;
  for (int id = 0; id < 52; id++) {
    tt_table_lift(id, id == focus_id);
    bool winner = false;
    if (G.ring_seat >= 0)
      for (int k = 0; k < G.g.ntrick; k++)
        if (G.g.trick[k].seat == G.ring_seat && card_id(G.g.trick[k].card) == id) winner = true;
    tt_table_ring(id, id == focus_id ? TT_RING_GOLD : winner ? TT_RING_BLUE : TT_RING_NONE);
  }
}

/* ── the hand, as the original plays it ── */
static void advance_turn(int arg);
static void end_book(void);

static void bid_pick_begin(int arg)
{
  (void)arg;
  G.suggested = sp_bot_bid(&G.g, TT_SOUTH);
  G.bid_sel = G.suggested;
  G.state = S_BID_PICK;
}

static void bid_step(int i)
{
  int seat = sp_bid_order(i);
  int b = sp_bot_bid(&G.g, seat);
  sp_set_bid(&G.g, seat, b);
  char line[48];
  if (b == 0) snprintf(line, sizeof line, "%s BIDS NIL", tt_seat_name(seat));
  else snprintf(line, sizeof line, "%s BIDS %d", tt_seat_name(seat), b);
  announce(line, TT_WHITE);
  tt_sound_play(TT_SND_PLACE, 0.7f);
  if (i + 1 < 3) tt_pause(&G.flow, 46, bid_step, i + 1);
  else tt_pause(&G.flow, 40, bid_pick_begin, 0);
}

static void begin_bidding(void)
{
  G.state = S_BID_WAIT;
  tt_pause(&G.flow, 46, bid_step, 0);
}

static void deal_land(int n)
{
  (void)n;
  G.landed++;
  if (G.landed % 4 == 0) tt_sound_play(TT_SND_DEAL, 0.8f);
  if (G.landed == 52) begin_bidding();
}

static int dealt_card_at(int n) /* the n-th card dealt: one at a time clockwise from west, landing in sorted order */
{
  static const int SEAT[4] = {TT_WEST, TT_NORTH, TT_EAST, TT_SOUTH};
  return card_id(G.g.hand[SEAT[n % 4]][n / 4]);
}

static void deal_fly(int n)
{
  G.dealt[dealt_card_at(n)] = true;
  tt_after(&G.flow, TT_FLY_DEAL * 60.0f, deal_land, n);
}

static void start_hand(void)
{
  sp_card deck[52], hands[4][SP_HAND];
  sp_new_deck(deck, &G.rng);
  int top = 52;
  for (int s = 0; s < 4; s++)
    for (int k = 0; k < SP_HAND; k++) hands[s][k] = deck[--top];
  sp_deal(&G.g, hands);
  memset(G.dealt, 0, sizeof G.dealt);
  memset(G.piled, 0, sizeof G.piled);
  for (int n = 0; n < 52; n++) G.deal_order[dealt_card_at(n)] = n;
  G.announce[0] = 0;
  G.ring_seat = -1;
  G.mood = 0;
  G.landed = 0;
  G.nlegal = 0;
  tt_sound_play(TT_SND_SHUFFLE, 1);
  G.state = S_DEALING;
  G.d_deals++;
  for (int n = 0; n < 52; n++) tt_after(&G.flow, (float)(3 * n + 1), deal_fly, n);
}

static void play_landed(int seat)
{
  tt_sound_play(TT_SND_PLACE, 0.8f);
  if (G.g.ntrick == 4) end_book();
  else {
    G.g.turn = tt_next(seat);
    advance_turn(0);
  }
}

static void play_card(int seat, int idx)
{
  if (G.g.ntrick == 0) G.announce[0] = 0; /* the bid and book lines go stale here */
  bool broke = sp_play_card(&G.g, idx);
  if (broke) announce("SPADES ARE BROKEN", TT_QUIET);
  if (G.g.ntrick < 4) G.g.turn = seat; /* the turn moves when the card lands */
  G.state = S_ANIM_PLAY;
  G.d_plays++;
  tt_pause(&G.flow, TT_FLY_PLAY * 60.0f, play_landed, seat);
}

static void cpu_play(int seat)
{
  int idx = sp_bot_choose(&G.g, seat);
  int legal[SP_HAND], nl = sp_legal_now(&G.g, legal);
  /* TT_TEST_ILLEGAL=1: the CPU plays a card the rules forbid when it holds one (the illegal-play check's control) */
  if (cw_test_env("TT_TEST_ILLEGAL"))
    for (int i = 0; i < G.g.n[seat]; i++) {
      bool legal_i = false;
      for (int k = 0; k < nl; k++) legal_i |= legal[k] == i;
      if (!legal_i) {
        idx = i;
        break;
      }
    }
  bool ok = false;
  for (int k = 0; k < nl; k++) ok |= legal[k] == idx;
  if (!ok) G.d_illegal++;
  play_card(seat, idx);
}

static void advance_turn(int arg)
{
  (void)arg;
  if (G.g.turn == TT_SOUTH) {
    G.nlegal = sp_legal_now(&G.g, G.legal);
    G.focus = 0;
    G.state = S_PLAY_PICK;
  } else {
    G.state = S_CPU_THINK;
    int lua = G.g.turn + 1;
    tt_pause(&G.flow, (float)(30 + (lua * 7) % 14), cpu_play, G.g.turn);
  }
}

static void sweep_done(int winner)
{
  (void)winner;
  int w = sp_take_book(&G.g);
  G.ring_seat = -1;
  G.announce[0] = 0;
  if (sp_hand_over(&G.g)) {
    G.res[0] = G.g.result[0], G.res[1] = G.g.result[1];
    G.mood = G.res[0].delta > 0 ? 1 : G.res[0].delta < 0 ? -1 : 0;
    if (G.res[0].delta > 0) {
      tt_sound_play(TT_SND_WIN, 1);
      cw_input_rumble(0, 0.25f, 0.45f, 260); /* wins are loud: the pad hums with it */
    }
    int win = sp_game_winner(&G.g);
    G.game_over_pending = win >= 0;
    if (win >= 0) G.over_us = G.g.score[0], G.over_them = G.g.score[1], G.over_we_win = win == 0;
    G.state = S_HAND_RESULT;
    G.confirm_held = true;
    G.d_hands++;
  } else {
    (void)w;
    tt_pause(&G.flow, 14, advance_turn, 0);
  }
}

static void sweep_start(int winner)
{
  G.state = S_SWEEP;
  int book = G.g.books[winner];
  for (int k = 0; k < G.g.ntrick; k++) {
    int id = card_id(G.g.trick[k].card);
    G.piled[id] = true, G.pile_seat[id] = (int8_t)winner, G.pile_book[id] = (int8_t)book, G.pile_sub[id] = (int8_t)k;
  }
  tt_pause(&G.flow, TT_FLY_SWEEP * 60.0f, sweep_done, winner);
}

static void end_book(void)
{
  int winner = G.g.trick[sp_winning_play(G.g.trick, G.g.ntrick)].seat;
  G.ring_seat = winner;
  char line[48];
  snprintf(line, sizeof line, "%s %s", tt_seat_name(winner), winner == TT_SOUTH ? "TAKE THE BOOK" : "TAKES THE BOOK");
  announce(line, tt_team(winner) == 0 ? TT_WIN : TT_QUIET);
  tt_sound_play(TT_SND_CHIPS, 0.7f);
  G.state = S_BOOK_PAUSE;
  tt_pause(&G.flow, 62, sweep_start, winner);
}

/* ── the self-playing seat (spades_auto): it decides like the CPU and plays through the pad, touch and mouse ── */
static int bot_turns;
static void bot_tap(float x, float y, int gap)
{
  if (bot_turns % 3 == 2) tt_bot_click(x, y, gap);
  else tt_bot_tap(x, y, gap);
}
static void bot_think(void)
{
  if (!TT_AUTO || cw_test_env("TT_BOT_OFF") || !tt_bot_idle() || G.flow.wait > 0) return;
  bool touch = bot_turns % 2 == 1;
  switch (G.state) {
  case S_IDLE:
  case S_HAND_RESULT:
  case S_GAME_OVER:
    if (G.confirm_held) return;
    tt_bot_push(TT_BOT_WAIT, 40, 0, 0, 0);
    if (touch) bot_tap(G.state == S_IDLE ? DEAL_BTN.x + DEAL_BTN.w * 0.5f : 960, G.state == S_IDLE ? DEAL_BTN.y + DEAL_BTN.h * 0.5f : 700, 30);
    else tt_bot_press(TT_BTN_OK, 4, 30);
    bot_turns++;
    break;
  case S_BID_PICK:
    tt_bot_push(TT_BOT_WAIT, 30, 0, 0, 0);
    if (touch) {
      bot_tap(BID_RIGHT.x + 100, BID_RIGHT.y + 150, 14);
      bot_tap(BID_LEFT.x + 100, BID_LEFT.y + 150, 14);
      bot_tap(PLAY_BTN.x + PLAY_BTN.w * 0.5f, PLAY_BTN.y + PLAY_BTN.h * 0.5f, 30);
    } else {
      tt_bot_press(G.bid_sel < 13 ? TT_BTN_RIGHT : TT_BTN_LEFT, 3, 14);
      tt_bot_press(G.bid_sel < 13 ? TT_BTN_LEFT : TT_BTN_RIGHT, 3, 14);
      tt_bot_press(TT_BTN_OK, 3, 30);
    }
    bot_turns++;
    break;
  case S_PLAY_PICK: {
    int want = sp_bot_choose(&G.g, TT_SOUTH), pos = -1;
    for (int k = 0; k < G.nlegal; k++)
      if (G.legal[k] == want) pos = k;
    if (pos < 0) pos = 0, G.d_illegal++;
    tt_bot_push(TT_BOT_WAIT, 24, 0, 0, 0);
    if (touch) {
      cw_rect r = tt_table_hand_rect(card_id(G.g.hand[TT_SOUTH][G.legal[pos]]));
      bot_tap(r.x + 30, r.y + r.h * 0.5f, 16);
      bot_tap(PLAY_BTN.x + PLAY_BTN.w * 0.5f, PLAY_BTN.y + PLAY_BTN.h * 0.5f, 30);
    } else {
      int f = G.focus;
      while (f != pos) {
        tt_bot_press(TT_BTN_RIGHT, 3, 14);
        f = (f + 1) % G.nlegal;
      }
      tt_bot_press(TT_BTN_OK, 3, 30);
    }
    bot_turns++;
    break;
  }
  default: break;
  }
}

/* ── the tick ── */
static void tick(void)
{
  tt_input_read(&G.in, &G.rng);
  bool tap = G.in.tap;
  bool held = tt_flow_tick(&G.flow);
  if (held) return;
  switch (G.state) {
  case S_IDLE:
  case S_HAND_RESULT:
  case S_GAME_OVER:
    if (G.confirm_held) {
      if (!tt_confirm_down(&G.in) && !tt_confirm(&G.in)) G.confirm_held = false;
    } else if (tt_confirm(&G.in) || (G.state == S_IDLE && tt_tapped(&G.in, DEAL_BTN.x, DEAL_BTN.y, DEAL_BTN.w, DEAL_BTN.h)) ||
               (G.state != S_IDLE && tap)) {
      G.confirm_held = true;
      if (G.state == S_GAME_OVER) {
        sp_game_new(&G.g);
        G.game_over_pending = false;
        G.mood = 0;
        G.state = S_IDLE;
        G.d_games++;
      } else if (G.state == S_HAND_RESULT && G.game_over_pending) {
        G.state = S_GAME_OVER;
      } else start_hand();
    }
    break;
  case S_BID_PICK:
    if (G.in.edge[TT_BTN_LEFT] && G.bid_sel > 0) G.bid_sel--;
    if (G.in.edge[TT_BTN_RIGHT] && G.bid_sel < 13) G.bid_sel++;
    if (tap) {
      if (tt_tapped(&G.in, BID_LEFT.x, BID_LEFT.y, BID_LEFT.w, BID_LEFT.h)) {
        if (G.bid_sel > 0) G.bid_sel--;
        tt_sound_play(TT_SND_PLACE, 0.4f);
      } else if (tt_tapped(&G.in, BID_RIGHT.x, BID_RIGHT.y, BID_RIGHT.w, BID_RIGHT.h)) {
        if (G.bid_sel < 13) G.bid_sel++;
        tt_sound_play(TT_SND_PLACE, 0.4f);
      }
    }
    if (tt_confirm(&G.in) || tt_tapped(&G.in, PLAY_BTN.x, PLAY_BTN.y, PLAY_BTN.w, PLAY_BTN.h)) {
      if (tt_confirm(&G.in)) G.d_bids_pad++;
      else G.d_bids_tap++;
      sp_set_bid(&G.g, TT_SOUTH, G.bid_sel);
      char line[32];
      if (G.bid_sel == 0) snprintf(line, sizeof line, "YOU BID NIL");
      else snprintf(line, sizeof line, "YOU BID %d", G.bid_sel);
      announce(line, TT_WHITE);
      tt_sound_play(TT_SND_PLACE, 0.8f);
      G.g.leader = G.g.turn = TT_WEST;
      tt_pause(&G.flow, 26, advance_turn, 0);
    }
    break;
  case S_PLAY_PICK:
    if (!G.nlegal) break;
    if (G.in.edge[TT_BTN_LEFT]) G.focus = (G.focus + G.nlegal - 1) % G.nlegal;
    if (G.in.edge[TT_BTN_RIGHT]) G.focus = (G.focus + 1) % G.nlegal;
    if (tap) {
      /* right to left: the topmost card first (the fan overlaps that way); only legal cards take the cursor */
      for (int i = G.g.n[TT_SOUTH] - 1; i >= 0; i--) {
        cw_rect r = tt_table_hand_rect(card_id(G.g.hand[TT_SOUTH][i]));
        if (tt_tapped(&G.in, r.x, r.y, r.w, r.h)) {
          for (int k = 0; k < G.nlegal; k++)
            if (G.legal[k] == i) G.focus = k;
          break;
        }
      }
    }
    if (tt_confirm(&G.in) || tt_tapped(&G.in, PLAY_BTN.x, PLAY_BTN.y, PLAY_BTN.w, PLAY_BTN.h)) {
      if (tt_confirm(&G.in)) G.d_pad_plays++;
      else if (G.in.tap_mouse) G.d_click_plays++;
      else G.d_tap_plays++;
      play_card(TT_SOUTH, G.legal[G.focus]);
    }
    break;
  default: break;
  }
}

/* ── the HUD ── */
static void seat_badge(int seat, float cx, float cy)
{
  char a[24], b[24];
  bool bid = G.g.bid[seat] != SP_NO_BID && G.state != S_IDLE;
  bool turn = (G.state == S_CPU_THINK || G.state == S_PLAY_PICK || G.state == S_ANIM_PLAY) && G.g.turn == seat;
  const char *name = tt_seat_name(seat);
  float w = 230, h = bid ? 128 : 56;
  cw_rect r = cw_rect_make(cx - w * 0.5f, cy - h * 0.5f, w, h);
  tt_plate(r, 0.86f);
  if (turn) cw_r2d_round_rect_lines(cw_rect_make(r.x - 4, r.y - 4, r.w + 8, r.h + 8), 24, 5, 8, TT_GOLD);
  tt_text(name, r.x, r.y + 10, r.w, TT_CENTER, TT_FONT_SMALL, turn ? TT_GOLD : TT_DIM);
  if (bid) {
    if (G.g.bid[seat] == 0) snprintf(a, sizeof a, "NIL");
    else snprintf(a, sizeof a, "BID %d", G.g.bid[seat]);
    snprintf(b, sizeof b, "BOOKS %d", G.g.books[seat]);
    tt_text(a, r.x, r.y + 48, r.w, TT_CENTER, TT_FONT_SMALL, TT_WHITE);
    tt_text(b, r.x, r.y + 84, r.w, TT_CENTER, TT_FONT_SMALL, TT_WHITE);
  }
}

static void hud(void)
{
  char line[96];
  /* the two scores, top corners: ours in the round's mood, the whole line */
  tt_plate(cw_rect_make(36, 20, 440, 164), 0.88f);
  tt_text("SPADES", 60, 32, 300, TT_LEFT, TT_FONT_SMALL, TT_DIM);
  snprintf(line, sizeof line, "US  %d", G.g.score[0]);
  tt_text(line, 60, 66, 400, TT_LEFT, TT_FONT_BIG, G.mood > 0 ? TT_WIN_RING : G.mood < 0 ? TT_LOSS : TT_WHITE);
  snprintf(line, sizeof line, "BAGS %d", G.g.bags[0]);
  tt_text(line, 60, 136, 300, TT_LEFT, TT_FONT_SMALL, TT_DIM);
  tt_plate(cw_rect_make(1920 - 476, 20, 440, 164), 0.88f);
  snprintf(line, sizeof line, "FIRST TO %d", SP_GAME_TO);
  tt_text(line, 1920 - 460, 32, 400, TT_RIGHT, TT_FONT_SMALL, TT_DIM);
  snprintf(line, sizeof line, "THEM  %d", G.g.score[1]);
  tt_text(line, 1920 - 460, 66, 400, TT_RIGHT, TT_FONT_BIG, TT_QUIET);
  snprintf(line, sizeof line, "BAGS %d", G.g.bags[1]);
  tt_text(line, 1920 - 460, 136, 400, TT_RIGHT, TT_FONT_SMALL, TT_DIM);

  if (G.state == S_IDLE) {
    tt_plate(cw_rect_make(420, 380, 1080, 300), 0.9f);
    tt_text("YOU AND PARTNER AGAINST WEST AND EAST", 420, 410, 1080, TT_CENTER, TT_FONT_MID, TT_QUIET);
    tt_button("DEAL", DEAL_BTN, true);
    tt_prompt("{ok} deal", 960, 616, TT_FONT_SMALL, TT_DIM);
    return;
  }

  for (int s = 1; s < 4; s++) {
    cw_vec2 p = tt_table_seat_screen(s);
    seat_badge(s, p.x, p.y);
  }

  if (G.announce[0]) {
    float w = tt_text_width(G.announce, TT_FONT_MID) + 80;
    tt_plate(cw_rect_make(960 - w * 0.5f, 212, w, 62), 0.86f);
    tt_text(G.announce, 0, 222, 1920, TT_CENTER, TT_FONT_MID, G.announce_c);
  }

  if (G.state == S_PLAY_PICK) tt_button("PLAY", PLAY_BTN, true);

  if (G.state == S_BID_PICK) {
    tt_plate(cw_rect_make(640, 300, 640, 300), 0.92f);
    tt_text("YOUR BID", 640, 318, 640, TT_CENTER, TT_FONT_MID, TT_QUIET);
    if (G.bid_sel == 0) snprintf(line, sizeof line, "NIL");
    else snprintf(line, sizeof line, "%d", G.bid_sel);
    tt_text(line, 640, 368, 640, TT_CENTER, TT_FONT_HUGE, TT_GOLD);
    tt_text("<", 676, 376, 80, TT_LEFT, TT_FONT_HUGE, TT_WHITE);
    tt_text(">", 640, 376, 610, TT_RIGHT, TT_FONT_HUGE, TT_WHITE);
    int pb = G.g.bid[TT_NORTH];
    if (pb == 0) snprintf(line, sizeof line, "PARTNER BID NIL - YOUR BOOKS CARRY THE TEAM");
    else if (G.bid_sel == 0) snprintf(line, sizeof line, "NIL - WIN NO BOOKS AND SCORE 100");
    else snprintf(line, sizeof line, "PARTNER BID %d - TEAM NEEDS %d", pb, pb + G.bid_sel);
    tt_text(line, 640, 490, 640, TT_CENTER, TT_FONT_SMALL - 2, TT_QUIET);
    if (cw_shell_prompts_shown()) tt_prompt("{left|right} choose    {ok} bid", 960, 540, TT_FONT_SMALL - 2, TT_DIM);
    tt_button("BID", PLAY_BTN, true);
  }

  if (G.state == S_HAND_RESULT) {
    const sp_team_result *r1 = &G.res[0], *r2 = &G.res[1];
    tt_plate(cw_rect_make(360, 250, 1200, 440), 0.94f);
    const char *banner = r1->delta > 0 ? "MADE IT!" : r1->delta < 0 ? "SET" : "EVEN HAND";
    tt_text(banner, 360, 266, 1200, TT_CENTER, TT_FONT_HUGE, r1->delta > 0 ? TT_WIN : TT_QUIET);
    for (int t = 0; t < 2; t++) {
      const sp_team_result *r = t ? r2 : r1;
      if (r->team_bid > 0) snprintf(line, sizeof line, "%s  BID %d - TOOK %d   %s%d", t ? "THEM" : "US", r->team_bid, r->toward, r->delta >= 0 ? "+" : "", r->delta);
      else snprintf(line, sizeof line, "%s   %s%d", t ? "THEM" : "US", r->delta >= 0 ? "+" : "", r->delta);
      tt_text(line, 420, t ? 444 : 392, 1080, TT_LEFT, TT_FONT_MID, t == 0 && r1->delta > 0 ? TT_WIN_RING : TT_QUIET);
    }
    float y = 500;
    for (int t = 0; t < 2; t++) {
      const sp_team_result *r = t ? r2 : r1;
      for (int k = 0; k < 2; k++)
        if (r->nil_seat[k] >= 0) {
          snprintf(line, sizeof line, "%s %s", tt_seat_name(r->nil_seat[k]), r->nil_made[k] ? "MADE NIL  +100" : "MISSED NIL  -100");
          tt_text(line, 420, y, 1080, TT_LEFT, TT_FONT_SMALL, TT_DIM);
          y += 36;
        }
      if (r->penalty) {
        snprintf(line, sizeof line, "%s TOOK THE BAG PENALTY  -100", t ? "THEM" : "US");
        tt_text(line, 420, y, 1080, TT_LEFT, TT_FONT_SMALL, TT_DIM);
        y += 36;
      }
    }
    tt_prompt("{ok} deal the next hand", 960, 636, TT_FONT_SMALL, TT_DIM);
  }

  if (G.state == S_GAME_OVER) {
    tt_plate(cw_rect_make(260, 300, 1400, 380), 0.94f);
    tt_text(G.over_we_win ? "YOU AND PARTNER WIN!" : "WEST AND EAST TAKE THIS ONE", 260, 336, 1400, TT_CENTER, TT_FONT_HUGE,
            G.over_we_win ? TT_WIN : TT_QUIET);
    snprintf(line, sizeof line, "FINAL   US %d  -  THEM %d", G.over_us, G.over_them);
    tt_text(line, 260, 476, 1400, TT_CENTER, TT_FONT_BIG, G.over_we_win ? TT_WIN_RING : TT_QUIET);
    tt_prompt("{ok} a fresh game", 960, 590, TT_FONT_SMALL, TT_DIM);
  }

  /* your own line, under the score: what you bid and took */
  if (G.g.bid[TT_SOUTH] != SP_NO_BID) {
    if (G.g.bid[TT_SOUTH] == 0) snprintf(line, sizeof line, "YOU  NIL - BOOKS %d", G.g.books[TT_SOUTH]);
    else snprintf(line, sizeof line, "YOU  BID %d - BOOKS %d", G.g.bid[TT_SOUTH], G.g.books[TT_SOUTH]);
  } else snprintf(line, sizeof line, "YOU");
  bool my_turn = G.state == S_PLAY_PICK || G.state == S_BID_PICK;
  float w = tt_text_width(line, TT_FONT_MID) + 60;
  tt_plate(cw_rect_make(36, 196, w, 62), 0.86f);
  if (my_turn) cw_r2d_round_rect_lines(cw_rect_make(32, 192, w + 8, 70), 16, 5, 8, TT_GOLD);
  tt_text(line, 66, 206, w, TT_LEFT, TT_FONT_MID, TT_WHITE);
  if (G.state == S_PLAY_PICK && cw_shell_prompts_shown()) { /* Settings > Show controls */
    tt_plate(cw_rect_make(1920 - 556, 196, 520, 62), 0.86f);
    tt_prompt("{left|right} choose    {ok} play", 1920 - 296, 210, TT_FONT_SMALL, TT_DIM);
  }
}

/* ── the shell ── */
static void start(int players, void *user)
{
  (void)players, (void)user;
  G.in_match = true;
  G.state = S_IDLE;
  /* the test switches, read as the match starts (a host sends them after the cart's first frame) */
  const char *sd = cw_test_env("SPADES_SEED");
  if (sd) tt_rng_seed(&G.rng, (uint32_t)strtoul(sd, NULL, 10));
  G.flow.speed = cw_test_env("TT_FAST") ? 0.28f : 1.0f;
  tt_table_set_speed(G.flow.speed);
  G.confirm_held = true;
  sp_game_new(&G.g);
  for (int id = 0; id < 52; id++) G.deal_order[id] = id;
  memset(G.dealt, 0, sizeof G.dealt);
  memset(G.piled, 0, sizeof G.piled);
  sync_cards();
}

static void shell_quit(void *user)
{
  (void)user;
  G.in_match = false;
}

static const char *const CREDIT_LINES[] = {
  "Spades from games-for-dad (github.com/monteslu/games-for-dad), rebuilt on cartwheel-engine. Code MIT.",
  "Card faces: Byron Knoll's vector playing cards, public domain (CC0).",
  "Sounds: Kenney's casino audio, CC0.",
  "Font: Atkinson Hyperlegible, Braille Institute of America, SIL Open Font License 1.1.",
  "The room, the table and the card backs are drawn by code in games/common/tricktable.",
  NULL,
};
static const bk_credits CREDITS = {.title = "Spades", .inspired_by = "", .lines = CREDIT_LINES};

static void how_to_play(cw_vec2 sz, void *user)
{
  (void)user;
  float w = sz.x * 0.74f, h = sz.y * 0.7f, x = (sz.x - w) * 0.5f, y = sz.y * 0.12f, s = sz.y / 1080.0f;
  cw_r2d_round_rect(cw_rect_make(x, y, w, h), 24 * s, 8, cw_rgba(0.035f, 0.045f, 0.04f, 0.96f));
  cw_r2d_round_rect_lines(cw_rect_make(x, y, w, h), 24 * s, 3 * s, 8, TT_GOLD);
  cw_text_style t = {.size = 56 * s, .color = TT_GOLD, .wrap_width = w, .align = CW_ALIGN_CENTER, .own_backdrop = true};
  cw_r2d_text(tt_font(), "How to play", cw_v2(x, y + 30 * s), &t);
  static const char *const L[] = {
    "You and your partner (across the table) against West and East.",
    "Bid the books you think you will take. Your partner's bid adds to yours.",
    "Follow the suit led if you can. Spades always win over the other suits.",
    "Make the team's bid: 10 a book bid, 1 more for each extra book (a bag).",
    "Ten bags cost 100. Nil: take no books for 100. First team to 500.",
    "{left|right} choose a card or a bid    {ok} play it",
  };
  for (int i = 0; i < 6; i++)
    cw_prompt_text(tt_font(), L[i], -1, cw_v2(sz.x * 0.5f, y + (130 + 74 * (float)i) * s), 34 * s, i == 5 ? TT_GOLD : TT_WHITE, CW_ALIGN_CENTER);
}

static void menu_update(cw_shell_screen screen, void *user)
{
  (void)user;
  if (TT_AUTO && screen == CW_SHELL_TITLE && !G.in_match && cw_frame_index() >= 2) cw_shell_start(1);
}

static const bk_title TITLE = {.credits = &CREDITS, .how_to_play = how_to_play, .menu_update = menu_update};

/* ── the app ── */
static void publish(void)
{
  G.d_state = G.state, G.d_books = G.g.books_played, G.d_score[0] = G.g.score[0], G.d_score[1] = G.g.score[1];
  G.d_bags[0] = G.g.bags[0], G.d_bags[1] = G.g.bags[1], G.d_focus = G.focus, G.d_bid_sel = G.bid_sel;
  G.d_presses = G.in.presses, G.d_taps = G.in.taps, G.d_sounds = tt_sound_played(), G.d_rng = G.rng.s;
}

static void init(void *user)
{
  (void)user;
  cw_project_load_input();
  tt_input_init();
  tt_hud_init();
  tt_rng_seed(&G.rng, 0x9E3779B9u);
  G.flow.speed = 1.0f;
  cw_shell_desc d = {.title = "SPADES", .subtitle = "you and your partner against West and East", .start = start, .quit = shell_quit,
                     .font = tt_font(), .accent = TT_GOLD, .prompts_setting = true};
  static const char *const NAMES[4] = {"You"}; /* (the kit reads four names: the rest NULL, its defaults) */
  bk_lobby_desc(&d, 1, NAMES, NULL);
  bk_title_desc(&d, &TITLE);
  cw_shell_init(&d);
  tt_sound_init();
  cw_tree *tree = cw_scene_app_tree();
  cw_node world = cw_node_get(cw_tree_root(tree), "World");
  tt_table_init(tree, world, &(tt_table_desc){.ncards = 52, .face_of = face_of, .back = 0x7a1622, .back_ink = 0xd9b46a,
                                               .room = {.felt = 0x0e4824, .leather = 0x5a2a16, .chair_leather = 0x4a1c14}});
  for (int id = 0; id < 52; id++) G.deal_order[id] = id;
  sync_cards();
  G.ring_seat = -1;
  static const char *names[] = {"sp.state", "sp.books", "sp.hands", "sp.pad_plays", "sp.tap_plays", "sp.click_plays", "sp.plays",
                                "sp.illegal", "sp.games", "sp.focus", "sp.bid_sel", "sp.presses", "sp.taps", "hud.low_contrast",
                                "sp.sounds", "sp.bids_pad", "sp.bids_tap", "sp.deals"};
  int32_t *ptrs[] = {&G.d_state, &G.d_books, &G.d_hands, &G.d_pad_plays, &G.d_tap_plays, &G.d_click_plays, &G.d_plays, &G.d_illegal,
                     &G.d_games, &G.d_focus, &G.d_bid_sel, &G.d_presses, &G.d_taps, &G.d_low_contrast, &G.d_sounds, &G.d_bids_pad,
                     &G.d_bids_tap, &G.d_deals};
  for (int i = 0; i < (int)(sizeof names / sizeof names[0]); i++) cw_debug_i32(names[i], ptrs[i]);
  cw_debug_field("sp.score", G.d_score, CW_DBG_I32, 2);
  cw_debug_field("sp.bags", G.d_bags, CW_DBG_I32, 2);
  cw_debug_u32("sp.rng", &G.d_rng);
  if (TT_AUTO) tt_bot_install();
}

static void fixed_update(void *user, double dt)
{
  (void)user, (void)dt;
  if (!cw_shell_update() || !G.in_match) {
    publish();
    return;
  }
  bot_think();
  tick();
  publish();
}

static void update(void *user, double dt)
{
  (void)user;
  if (G.in_match) sync_cards();
  tt_table_update((float)dt);
}

static void render(void *user, double alpha)
{
  (void)user, (void)alpha;
  if (G.in_match && (cw_shell_screen_now() == CW_SHELL_PLAY || cw_shell_screen_now() == CW_SHELL_PAUSE) && cw_shell_hud_shown() &&
      !bk_hud_hidden()) {
    cw_r2d_begin(&(cw_r2d_pass_desc){0});
    hud();
    cw_r2d_end();
    G.d_low_contrast = tt_hud_low_contrast();
  }
  cw_shell_draw();
}

cw_app_desc cw_main(int argc, char **argv)
{
  (void)argc, (void)argv;
  cw_scene_register_builtin_types();
  static cw_app_desc app = {.title = "Spades", .width = 1920, .height = 1080, .debug = true, .init = init, .fixed_update = fixed_update,
                            .update = update, .render = render, .touch_pointer = false};
  cw_project_apply_app(&app);
  app.save = cw_shell_save_region();
  app.save_size = cw_shell_save_region_size();
  return cw_scene_app("scenes/table.cwscene", &app);
}
