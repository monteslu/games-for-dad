/* jacksorbetter rules (rules.h): the original's love.update, step for step. */
#include "rules.h"

#include <stdio.h>
#include <string.h>

void jb_init(jb_game *g, ck_host_random host, void *host_user) {
  memset(g, 0, sizeof *g);
  g->state = JB_IDLE;
  g->bankroll = JB_START_BANK;
  for (int i = 0; i < 5; i++) g->hand[i].card = CK_NO_CARD;
  ck_input_init(&g->in);
  ck_rng_init(&g->rng);
  g->host = host;
  g->host_user = host_user;
}

static void landed(int tag, void *user) {
  jb_game *g = user;
  jb_slot *s = &g->hand[tag];
  s->flying = false;
  s->serial = ++g->serials;
  g->sound_deal++;
  if (g->state == JB_DEALING && tag == 4) g->state = JB_HOLDING, g->focus = 1;
}

static void deal_hand(jb_game *g) {
  if (g->bankroll < JB_BET) { /* never bust: quietly refill the stack */
    g->bankroll = JB_START_BANK;
    g->refill_msg = true;
    g->refills++;
  }
  g->bankroll -= JB_BET;
  g->last_win = 0;
  g->have_result = false;
  g->result_mask = 0;
  g->mood = JB_MOOD_NONE;
  g->sound_shuffle++, g->sound_chips++;
  ck_deck_shuffled(&g->deck, &g->rng);
  g->have_deck = true;
  g->state = JB_DEALING;
  g->hands++;
  for (int i = 0; i < 5; i++) {
    g->hand[i] = (jb_slot){ .card = ck_deck_take(&g->deck), .flying = true, .serial = g->hand[i].serial };
    ck_tweens_add(&g->tw, i, JB_DEAL_TIME + i * JB_DEAL_STEP);
  }
}

static void draw_phase(jb_game *g) {
  g->state = JB_DRAWING;
  g->draws++;
  int pending = 0;
  for (int i = 0; i < 5; i++) {
    if (g->hand[i].held) continue;
    g->hand[i] = (jb_slot){ .card = ck_deck_take(&g->deck), .flying = true, .serial = g->hand[i].serial };
    pending++;
    ck_tweens_add(&g->tw, i, JB_DEAL_TIME + pending * JB_DEAL_STEP);
  }
}

static void settle(jb_game *g) {
  ck_card h[5];
  for (int i = 0; i < 5; i++) h[i] = g->hand[i].card;
  uint8_t mask;
  ck_hand key = ck_poker_eval(h, &mask);
  int mult = ck_jacks_multiplier(key);
  g->result_key = key;
  g->result_mask = mask;
  g->have_result = true;
  if (mult > 0) {
    g->last_win = JB_BET * mult;
    g->bankroll += g->last_win;
    g->mood = JB_MOOD_WIN;
    g->sound_win++;
    g->wins++;
  } else
    g->mood = JB_MOOD_LOSS; /* calm: no exclamation, never "lose" */
  g->state = JB_RESULT;
  g->confirm_held = true; /* a real release and a fresh press to deal again */
}

void jb_tick(jb_game *g, uint32_t down, bool pointer_down, int target, double dt) {
  ck_input *in = &g->in;
  ck_input_read(in, down, pointer_down, target, &g->rng, g->host, g->host_user);
  ck_tweens_update(&g->tw, dt, landed, g);
  if (g->state == JB_DRAWING && !ck_tweens_busy(&g->tw)) settle(g);
  int tap = in->tap;
  if (g->state == JB_RESULT || g->state == JB_IDLE) {
    /* a tap is a fresh press by construction: it skips the pad's release gate */
    if (tap == JB_T_BUTTON) {
      if (g->state == JB_RESULT) g->refill_msg = false;
      deal_hand(g);
      return;
    }
    if (g->confirm_held) {
      if (!ck_input_confirm_down(in)) g->confirm_held = false;
    } else if (ck_input_confirm(in)) {
      g->refill_msg = false;
      deal_hand(g);
    }
    return;
  }
  if (g->state == JB_HOLDING) {
    if (tap == JB_T_BUTTON) {
      draw_phase(g);
      return;
    }
    if (tap >= JB_T_CARD0 && tap < JB_T_CARD0 + 5) {
      int i = tap - JB_T_CARD0;
      g->focus = i + 1;
      g->hand[i].held = !g->hand[i].held;
      g->sound_place++, g->holds_toggled++;
    }
    /* DOWN drops to the button below the cards; UP climbs back to the middle card */
    if (in->edge[CK_BTN_DOWN]) g->focus = 0;
    if (in->edge[CK_BTN_UP] && g->focus == 0) g->focus = 3;
    if (in->edge[CK_BTN_LEFT]) {
      if (g->focus == 0) g->focus = 3;
      else if (--g->focus < 1) g->focus = 5;
    }
    if (in->edge[CK_BTN_RIGHT]) {
      if (g->focus == 0) g->focus = 3;
      else if (++g->focus > 5) g->focus = 1;
    }
    if (ck_input_confirm(in)) {
      if (g->focus == 0) draw_phase(g);
      else {
        g->hand[g->focus - 1].held = !g->hand[g->focus - 1].held;
        g->sound_place++, g->holds_toggled++;
      }
    }
  }
}

void jb_result_text(const jb_game *g, char *out, int cap) {
  if (!g->have_result) {
    out[0] = 0;
    return;
  }
  snprintf(out, (size_t)cap, "%s%s", ck_hand_name(g->result_key), g->last_win > 0 ? "!" : "");
}

float jb_flight(const jb_game *g, int i) { return g->hand[i].flying ? ck_tweens_progress(&g->tw, i) : 1; }

const char *jb_button_label(const jb_game *g) {
  if (g->state == JB_IDLE || g->state == JB_RESULT) return "DEAL";
  if (g->state == JB_HOLDING) return "DRAW";
  return NULL;
}
