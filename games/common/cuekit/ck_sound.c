/* The cue games' sounds (ck_sound.h). */
#include "ck_sound.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "cartwheel/audio.h"

#define RATE 44100
#define PI2 6.283185307f
enum { S_CLICK0, S_CLICK1, S_CLICK2, S_CUSHION, S_POCKET, S_STRIKE, S_CLEAR, S_WIN, S_MOVE, S_SELECT, S_BACK, S_COUNT };
static cw_sound snd[S_COUNT], chime[7];
static float *pcm;
static uint32_t rng = 12345;
static bool ready;
static float nz(void) {
  rng = rng * 1664525u + 1013904223u;
  return (float)(rng >> 8) / 8388608.0f - 1.0f;
}
static cw_sound make(int n) { return cw_sound_from_pcm(pcm, n, 1, RATE, NULL); }
static void clear(int n) { memset(pcm, 0, sizeof(float) * (size_t)n); }
static void normalise(int n, float peak) {
  float m = 0;
  for (int i = 0; i < n; i++) m = fmaxf(m, fabsf(pcm[i]));
  if (m > 0)
    for (int i = 0; i < n; i++) pcm[i] *= peak / m;
}
/* damped partials: hz, amplitude, decay (1/s) */
static void partial(int n, float hz, float amp, float decay, float start) {
  double ph = 0;
  int s0 = (int)(start * RATE);
  for (int i = s0; i < n; i++) {
    float t = (float)(i - s0) / RATE;
    ph += PI2 * hz / RATE;
    float att = i - s0 < 40 ? (float)(i - s0) / 40 : 1;
    pcm[i] += (float)sin(ph) * amp * expf(-t * decay) * att;
  }
}
/* a burst of filtered noise: lp 0..1 (one-pole smoothing), decay 1/s */
static void burst(int n, float amp, float decay, float lp, float start) {
  float y = 0;
  int s0 = (int)(start * RATE);
  for (int i = s0; i < n; i++) {
    float t = (float)(i - s0) / RATE;
    y += (nz() - y) * lp;
    pcm[i] += y * amp * expf(-t * decay);
  }
}

/* two phenolic balls: a hard transient and a bright ring that dies in a few milliseconds */
static cw_sound click(float base) {
  int n = (int)(0.09f * RATE);
  clear(n);
  burst(n, 0.7f, 900, 0.9f, 0);
  partial(n, base, 1.0f, 95, 0);
  partial(n, base * 1.53f, 0.6f, 140, 0);
  partial(n, base * 2.41f, 0.35f, 210, 0);
  normalise(n, 0.9f);
  return make(n);
}

void ck_sound_init(void) {
  if (ready) return;
  pcm = malloc(sizeof(float) * RATE * 4);
  snd[S_CLICK0] = click(3150), snd[S_CLICK1] = click(3420), snd[S_CLICK2] = click(2930);
  /* a cushion: the rubber gives, a low thump with a little cloth noise */
  int n = (int)(0.22f * RATE);
  clear(n), partial(n, 150, 1.0f, 28, 0), partial(n, 230, 0.5f, 40, 0), burst(n, 0.25f, 60, 0.15f, 0);
  normalise(n, 0.8f), snd[S_CUSHION] = make(n);
  /* a pocket: the ball drops onto leather, then rattles and rolls down the drop */
  n = (int)(0.75f * RATE);
  clear(n);
  partial(n, 110, 1.0f, 18, 0), burst(n, 0.4f, 35, 0.2f, 0);
  for (int k = 0; k < 5; k++) {
    float at = 0.08f + 0.07f * (float)k + 0.02f * nz();
    partial(n, 900 + 300 * nz(), 0.22f / (float)(k + 1), 120, at);
    burst(n, 0.12f / (float)(k + 1), 200, 0.5f, at);
  }
  burst(n, 0.08f, 6, 0.05f, 0.1f);
  normalise(n, 0.8f), snd[S_POCKET] = make(n);
  /* the strike: a leather tip's tock, chalk dry */
  n = (int)(0.12f * RATE);
  clear(n), partial(n, 1150, 1.0f, 70, 0), partial(n, 620, 0.6f, 50, 0), burst(n, 0.5f, 300, 0.6f, 0);
  normalise(n, 0.85f), snd[S_STRIKE] = make(n);
  /* glass chimes for the merges: a pentatonic climb, one per tier */
  static const float scale[7] = { 523.25f, 587.33f, 659.25f, 783.99f, 880.0f, 1046.5f, 1174.7f };
  for (int t = 0; t < 7; t++) {
    n = (int)((0.9f + 0.15f * (float)t) * RATE);
    clear(n);
    static const float ratio[] = { 1.0f, 2.756f, 5.404f, 2.0f }, amp[] = { 1.0f, 0.4f, 0.15f, 0.3f }, dec[] = { 3.5f, 6.0f, 10.0f, 4.5f };
    for (int p = 0; p < 4; p++) partial(n, scale[t] * ratio[p], amp[p], dec[p] * (1.0f - 0.06f * (float)t), 0);
    normalise(n, 0.7f), chime[t] = make(n);
  }
  /* the board cleared: a bell chord that blooms */
  n = (int)(2.6f * RATE);
  clear(n);
  static const float chord[] = { 261.63f, 329.63f, 392.0f, 523.25f, 659.25f, 783.99f };
  for (int k = 0; k < 6; k++) partial(n, chord[k], 1.0f / (1.0f + (float)k * 0.3f), 1.4f, 0.05f * (float)k), partial(n, chord[k] * 2.756f, 0.2f, 4, 0.05f * (float)k);
  normalise(n, 0.75f), snd[S_CLEAR] = make(n);
  /* a win: a warm rising arpeggio */
  n = (int)(1.8f * RATE);
  clear(n);
  static const float arp[] = { 392.0f, 493.88f, 587.33f, 783.99f };
  for (int k = 0; k < 4; k++) partial(n, arp[k], 1.0f, 2.2f, 0.12f * (float)k), partial(n, arp[k] * 2, 0.3f, 4, 0.12f * (float)k);
  normalise(n, 0.7f), snd[S_WIN] = make(n);
  /* the menus: a wooden tick, a ball's click, a softer click */
  n = (int)(0.06f * RATE);
  clear(n), partial(n, 1800, 1, 120, 0), burst(n, 0.3f, 400, 0.7f, 0), normalise(n, 0.5f), snd[S_MOVE] = make(n);
  snd[S_SELECT] = click(2600);
  n = (int)(0.08f * RATE);
  clear(n), partial(n, 900, 1, 90, 0), normalise(n, 0.45f), snd[S_BACK] = make(n);
  free(pcm);
  pcm = NULL;
  ready = true;
}

static void play(cw_sound s, float volume, float pan, float pitch) {
  if (!ready) return;
  if (volume <= 0.001f) return;
  cw_audio_play(s, &(cw_play_desc){ .volume = volume, .pan = pan < -1 ? -1 : pan > 1 ? 1 : pan, .pitch = pitch });
}

void ck_sound_click(float v, float pan) {
  rng = rng * 1664525u + 1013904223u;
  play(snd[S_CLICK0 + (int)((rng >> 16) % 3)], v, pan, 0.94f + 0.12f * (float)((rng >> 8) & 255) / 255.0f);
}
void ck_sound_cushion(float v, float pan) { play(snd[S_CUSHION], v, pan, 1); }
void ck_sound_pocket(float v, float pan) { play(snd[S_POCKET], v, pan, 1); }
void ck_sound_strike(float v, float pan) { play(snd[S_STRIKE], v, pan, 1); }
void ck_sound_merge(int tier, float v, float pan) {
  if (tier < 1) tier = 1;
  if (tier > 7) tier = 7;
  play(chime[tier - 1], v, pan, 1);
}
void ck_sound_clear(void) { play(snd[S_CLEAR], 0.8f, 0, 1); }
void ck_sound_win(void) { play(snd[S_WIN], 0.6f, 0, 1); }
void ck_sound_menu(int kind) { play(snd[kind == 0 ? S_MOVE : kind == 2 ? S_BACK : S_SELECT], 0.5f, 0, 1); }
