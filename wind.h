#ifndef JML_WIND_H
#define JML_WIND_H

// ---------------------------------------------------------------------------
// The Wind
//
// A wind instrument, played the way one is: the piano's upper keys are its
// fingers and the breath controller is the breath.  One note at a time, the
// breath alone setting how loud it is -- and how bright, which on a wind
// instrument is most of what loud means.  A clarinet, a flute, a trumpet and
// ten more: wind-voices.h's.
//
// It isn't samples, and it isn't a model of a bore and a reed.  Samples
// can't follow a breath: a recording is one breath, and fading between three
// of them is three clarinets.  A bore and reed follow it beautifully and
// sound like a synth, since everything that makes a clarinet this clarinet --
// its toneholes, its bell, this fingering's stuffy note -- has to be got
// right by hand.  So it's the instrument measured, and the measurements
// played: wind-tables.py takes recordings of every note at pp, mf and ff and
// finds how strong each harmonic is in each (wind-voices.h), and this
// plays those harmonics, each as strong as the table says for however hard
// you're blowing right now, between the three dynamics and on down below pp
// to nothing.  A crescendo is then what it is on the instrument: the upper
// harmonics coming in one after another, 30dB of them over 12dB of level.
//
// What the tables don't have is everything that moves, and that's here:
//
//   the breath   smoothed over a few ms, since the controller sends steps;
//                under WIND_SPEAK there's no tone, only air
//   tonguing     a key struck with the breath already up starts the note as
//                a tongue does: quickly for a hard strike and slowly for a
//                soft one, dark first and then brightening, with a puff of
//                air; and a key let go stops it as a tongue does
//   accents      a hard strike is an accent besides: louder and brighter
//                than the breath alone for a twentieth of a second
//   slurs        a key struck while another is held moves the pitch over a
//                few ms without stopping the tone, with the small dip of a
//                bore finding its new note
//   air          the breath's own noise under the tone, more of it the
//                harder you blow
//   vibrato      on the voices that are played with it -- the flutes, the
//                saxophones, the oboe, a little on the trumpet -- once a
//                note has been held a while, as a player's comes in
//   life         the pitch wandering a cent or two, sharper when quiet, and
//                each harmonic's strength wandering a little by itself;
//                without them it's an organ stop
//
// Nothing here knows about jammer: wind_render is given the breath and the
// note and makes a block of sound.  macapi.h mixes it in.
// ---------------------------------------------------------------------------

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "wind-voices.h"

// Its level: what the table's numbers are multiplied by.
#define WIND_LEVEL 1.0

// The breath, 0 to 1: where the tone starts, and where it's at pp and mf.
// ff is all of it.  Most of the breath is between pp and mf, which is where
// most of the loudness is too: from mf to ff a clarinet gets brighter much
// more than it gets louder.
#define WIND_SPEAK 0.03
#define WIND_PP 0.16
#define WIND_MF 0.62
// How far under pp the fundamental has fallen where the tone starts, and how
// much faster each harmonic above it falls: just above the threshold a reed
// makes very nearly a sine.
#define WIND_BELOW_DB 28.0
#define WIND_BELOW_STEEPER 0.5

#define WIND_BREATH_MS 4.0     // the breath's smoothing, twice over
#define WIND_AMP_MS 3.0        // and each harmonic's
#define WIND_GLIDE_MS 4.0      // a slur's change of pitch
#define WIND_RELEASE_MS 10.0   // a key let go
#define WIND_ATTACK_HARD_MS 3.0   // a key struck as hard as can be,
#define WIND_ATTACK_SOFT_MS 28.0  // and as softly
// How much darker a note starts than it'll be, in dynamics (pp to mf is 1).
#define WIND_ATTACK_DARK 1.2
#define WIND_SLUR_DIP 0.45     // how far the level dips in a wide slur
#define WIND_SLUR_MS 9.0
// An accent: strikes harder than WIND_ACCENT_FROM, of 1, have one, the
// hardest this much louder and this many dynamics brighter, for this long.
// A slurred note's is WIND_ACCENT_SLURRED of a tongued one's.
#define WIND_ACCENT_FROM 0.55
#define WIND_ACCENT_GAIN 0.3
#define WIND_ACCENT_BRIGHT 0.4
#define WIND_ACCENT_MS 45.0
#define WIND_ACCENT_SLURRED 0.5
// Vibrato, for a voice with 1 of it: how far the pitch swings each way and
// how far the dynamic does, how fast, and when in a note it starts to come
// in and has all come.
#define WIND_VIBRATO_CENTS 13.0
#define WIND_VIBRATO_DYNAMIC 0.22
#define WIND_VIBRATO_HZ 5.3
#define WIND_VIBRATO_FROM_S 0.22
#define WIND_VIBRATO_FULL_S 0.7

// The air's level and pitch are the voice's (wind-voices.h).
#define WIND_CHIFF_DB 14.0     // the puff at a tongued start, over that
#define WIND_CHIFF_MS 22.0

#define WIND_JITTER_CENTS 1.6  // the pitch's wander, quick and slow
#define WIND_DRIFT_CENTS 2.0
#define WIND_QUIET_SHARP_CENTS 6.0  // how sharp pp is of mf
#define WIND_SHIMMER_DB 0.25   // each harmonic's wander: the fundamental's,
#define WIND_SHIMMER_PER 0.1   // and this much more for each one up
#define WIND_SHIMMER_MAX 2.5

#define WIND_CONTROL 16        // samples between looks at the table

typedef struct {
  bool started;
  uint32_t rng;
  double breath1, breath2;   // the breath, smoothed
  int note;                  // the note it's on, or was last
  double velocity;           // 0-1, the last strike's
  bool held;
  double gate;               // the tongue: 0 shut, 1 open
  double attack;             // its rate this note, a step
  double pitch;              // MIDI note, gliding
  double slur, slur_depth;   // a slur's dip, dying away
  double chiff;              // a tongued start's puff, dying away
  double accent;             // and a hard strike's push
  double held_s;             // how long this note's been going
  double vibrato;            // its phase, in turns
  double vibrato_now;        // -1 to 1, times how much there is
  int voice;
  double jitter, drift;
  double phase;              // the fundamental's, in turns
  double shimmer[WIND_HARMONICS];
  // Each harmonic's sine and cosine parts: where they're headed, where
  // they are, and their step a sample.
  float to_a[WIND_HARMONICS], to_b[WIND_HARMONICS];
  float a[WIND_HARMONICS], b[WIND_HARMONICS];
  float da[WIND_HARMONICS], db[WIND_HARMONICS];
  int n;                     // how many harmonics are sounding
  int countdown;
  double air, air_to;        // the air's level
  double ic1, ic2;           // and its filter
} Wind;

static inline double wind_rand(Wind* w) {  // -1 to 1
  w->rng ^= w->rng << 13;
  w->rng ^= w->rng >> 17;
  w->rng ^= w->rng << 5;
  return (double)(int32_t)w->rng / 2147483648.0;
}

// Where the breath is among the dynamics: 0 at pp, 1 at mf, 2 at ff, and
// below 0 on the way down to WIND_SPEAK at -1.
static double wind_dynamic(double blown) {
  if (blown >= WIND_MF) return 1 + (blown - WIND_MF) / (1 - WIND_MF);
  if (blown >= WIND_PP) return (blown - WIND_PP) / (WIND_MF - WIND_PP);
  if (blown <= WIND_SPEAK) return -1;
  return (blown - WIND_PP) / (WIND_PP - WIND_SPEAK);
}

// The table's row for a note: the nearest the voice has.  Past its ends
// the harmonics keep their strengths by number, which is a bigger or smaller
// instrument more than it's a higher or lower note on this one.
static int wind_row(const WindVoice* voice, int note) {
  int row = note - voice->note_lo;
  return row < 0 ? 0 : row >= voice->notes ? voice->notes - 1 : row;
}

// Every WIND_CONTROL samples: where each harmonic should be, for the
// breath, the note and the tongue as they are now.
static void wind_control(Wind* w, double sample_rate) {
  const WindVoice* voice = &WIND_VOICES[w->voice];
  double steps = sample_rate / WIND_CONTROL;
  double dynamic = wind_dynamic(w->breath2);
  // Vibrato: none at first, and less of it when there's little breath.
  double grown = (w->held_s - WIND_VIBRATO_FROM_S) /
    (WIND_VIBRATO_FULL_S - WIND_VIBRATO_FROM_S);
  grown = grown < 0 ? 0 : grown > 1 ? 1 : grown * grown * (3 - 2 * grown);
  double breathed = dynamic < -0.5 ? 0 : dynamic > 0.5 ? 1 : dynamic + 0.5;
  w->vibrato_now = voice->vibrato * grown * breathed *
    sin(2 * M_PI * w->vibrato);
  // A note starts dark and brightens as it speaks; an accent is brighter
  // than its breath.
  double p = dynamic - WIND_ATTACK_DARK * (1 - w->gate) +
    WIND_ACCENT_BRIGHT * w->accent +
    WIND_VIBRATO_DYNAMIC * w->vibrato_now;
  if (p < -1) p = -1;
  if (p > 2) p = 2;
  // The last of the way down, to nothing rather than to 28dB under pp.
  double fade = p < -0.8 ? (p + 1) / 0.2 : 1;
  fade = fade * fade * (3 - 2 * fade);
  double level = WIND_LEVEL * w->gate * fade *
    (1 - w->slur * w->slur_depth) * (1 + WIND_ACCENT_GAIN * w->accent);

  int row = wind_row(voice, w->note);
  const uint8_t (*db)[WIND_HARMONICS] = voice->db[row];
  const uint8_t* phases = voice->phase[row];
  double hz = 440 * pow(2, (w->pitch - 69) / 12);
  int top = (int)(0.45 * sample_rate / hz);
  if (top > WIND_HARMONICS) top = WIND_HARMONICS;
  int from = p >= 1 ? 1 : 0;
  double mix = p >= 1 ? p - 1 : p < 0 ? 0 : p;
  if (mix > 1) mix = 1;
  double smooth = 1 - exp(-1 / (steps * WIND_AMP_MS / 1000));
  double wander = 1 - exp(-1 / (steps * 0.08));
  int n = 0;
  for (int k = 0; k < WIND_HARMONICS; k++) {
    double amp = 0;
    // A harmonic that isn't in the table at one dynamic is 20dB under
    // where it is at the other, rather than at -127.
    int lower = db[from][k], upper = db[from + 1][k];
    if (k < top && level > 0 && (lower || upper)) {
      if (!lower) lower = upper > 20 ? upper - 20 : 1;
      if (!upper) upper = lower > 20 ? lower - 20 : 1;
      double tenths = 10 * (lower + mix * (upper - lower) - 127);
      if (p < 0) {
        tenths += 10 * p * WIND_BELOW_DB * (1 + WIND_BELOW_STEEPER * k);
      }
      double depth = WIND_SHIMMER_DB + WIND_SHIMMER_PER * k;
      if (depth > WIND_SHIMMER_MAX) depth = WIND_SHIMMER_MAX;
      // A random walk pulled back to the middle: about its depth, rms.
      w->shimmer[k] += wander * (2.2 * wind_rand(w) / sqrt(wander) -
                                 w->shimmer[k]);
      tenths += 10 * depth * w->shimmer[k];
      if (tenths > -1100) amp = level * exp(tenths * (M_LN10 / 200));
    }
    double turn = phases[k] * (2 * M_PI / 256);
    w->to_a[k] += smooth * (amp * cos(turn) - w->to_a[k]);
    w->to_b[k] += smooth * (amp * sin(turn) - w->to_b[k]);
    w->da[k] = (w->to_a[k] - w->a[k]) / WIND_CONTROL;
    w->db[k] = (w->to_b[k] - w->b[k]) / WIND_CONTROL;
    if (fabsf(w->to_a[k]) + fabsf(w->to_b[k]) + fabsf(w->a[k]) +
        fabsf(w->b[k]) > 1e-7f) {
      n = k + 1;
    }
  }
  w->n = n;

  // The air.
  const float* air = voice->air_db;
  double air_db = dynamic >= 1 ? air[1] + (dynamic - 1) * (air[2] - air[1])
    : dynamic >= 0 ? air[0] + dynamic * (air[1] - air[0])
    : air[0] + dynamic * 14;
  double blowing = w->breath2 < WIND_SPEAK ? w->breath2 / WIND_SPEAK : 1;
  w->air_to = WIND_LEVEL * blowing * w->gate *
    pow(10, (air_db + WIND_CHIFF_DB * w->chiff) / 20);

  // The pitch's wander.
  double quick = 1 - exp(-1 / (steps * 0.05));
  double slow = 1 - exp(-1 / (steps * 1.2));
  w->jitter += quick * (2.2 * wind_rand(w) / sqrt(quick) - w->jitter);
  w->drift += slow * (2.2 * wind_rand(w) / sqrt(slow) - w->drift);
}

// A block of it.  `voice` is which of WIND_VOICES; `blown` the breath, 0-1;
// `note` the note to sound, or -1; `velocity` how hard its key was struck,
// 1-127.
static void wind_render(Wind* w, float* out, int len, double sample_rate,
                        int voice, double blown, int note, int velocity) {
  if (!w->started) {
    memset(w, 0, sizeof(*w));
    w->started = true;
    w->rng = 0x2545f491;
    w->note = 60;
    w->pitch = w->note;
  }
  w->voice = voice < 0 || voice >= N_WIND_VOICES ? 0 : voice;
  double struck = (velocity / 127.0 - WIND_ACCENT_FROM) /
    (1 - WIND_ACCENT_FROM);
  struck = struck < 0 ? 0 : struck * sqrt(struck);
  bool silent = note < 0 && w->gate < 1e-5 && w->n == 0;
  if (note >= 0 && !w->held) {
    // Tongued.  From silence it starts on the note; with the last one
    // still dying away, which is how quick tonguing goes, it carries on.
    if (w->gate < 0.02) {
      w->pitch = note;
      w->phase = 0;
    }
    w->velocity = velocity / 127.0;
    double ms = WIND_ATTACK_SOFT_MS *
      pow(WIND_ATTACK_HARD_MS / WIND_ATTACK_SOFT_MS, w->velocity);
    w->attack = 1 - exp(-1000 / (sample_rate * ms));
    w->chiff = 0.3 + 0.7 * w->velocity;
    w->accent = struck;
    w->held_s = 0;
    w->note = note;
  } else if (note >= 0 && note != w->note) {
    // Slurred: the wider the leap, the more the tone gives.
    int leap = abs(note - w->note);
    w->slur = 1;
    w->slur_depth = WIND_SLUR_DIP * (leap >= 7 ? 1 : 0.3 + 0.1 * leap);
    w->accent = fmax(w->accent, WIND_ACCENT_SLURRED * struck);
    // The vibrato eases off over a change of note and comes back.
    w->held_s = fmin(w->held_s, 0.6 * WIND_VIBRATO_FROM_S +
                                0.4 * WIND_VIBRATO_FULL_S);
    w->note = note;
  }
  w->held = note >= 0;
  if (silent) {
    memset(out, 0, (size_t)len * sizeof(float));
    w->breath1 = w->breath2 = blown;
    return;
  }

  double breath_k = 1 - exp(-1000 / (sample_rate * WIND_BREATH_MS));
  double release_k = 1 - exp(-1000 / (sample_rate * WIND_RELEASE_MS));
  double glide_k = 1 - exp(-1000 / (sample_rate * WIND_GLIDE_MS));
  double slur_k = exp(-1000 / (sample_rate * WIND_SLUR_MS));
  double chiff_k = exp(-1000 / (sample_rate * WIND_CHIFF_MS));
  double accent_k = exp(-1000 / (sample_rate * WIND_ACCENT_MS));
  double g = tan(M_PI * WIND_VOICES[w->voice].air_hz / sample_rate);
  const double q = 0.6;
  double a1 = 1 / (1 + g * (g + 1 / q)), a2 = g * a1;
  for (int i = 0; i < len; i++) {
    w->breath1 += breath_k * (blown - w->breath1);
    w->breath2 += breath_k * (w->breath1 - w->breath2);
    w->gate += w->held ? w->attack * (1 - w->gate) : -release_k * w->gate;
    w->pitch += glide_k * (w->note - w->pitch);
    w->slur *= slur_k;
    w->chiff *= chiff_k;
    w->accent *= accent_k;
    w->held_s += 1 / sample_rate;
    // A little unevenly: nobody's vibrato keeps time.
    w->vibrato += WIND_VIBRATO_HZ * (1 + 0.04 * w->drift) / sample_rate;
    if (w->vibrato >= 1) w->vibrato -= 1;
    if (w->countdown-- <= 0) {
      wind_control(w, sample_rate);
      w->countdown = WIND_CONTROL - 1;
    }
    double dynamic = wind_dynamic(w->breath2);
    double quiet = dynamic > 1 ? 0 : dynamic < 0 ? 1 : 1 - dynamic;
    double cents = WIND_JITTER_CENTS * w->jitter +
      WIND_DRIFT_CENTS * w->drift + WIND_QUIET_SHARP_CENTS * quiet +
      WIND_VIBRATO_CENTS * w->vibrato_now;
    double hz = 440 * exp2((w->pitch - 69 + cents / 100) / 12);
    w->phase += hz / sample_rate;
    if (w->phase >= 1) w->phase -= 1;
    // sin and cos of each harmonic's phase from the one before's, turned
    // by the fundamental's.
    float c1 = (float)cos(2 * M_PI * w->phase);
    float s1 = (float)sin(2 * M_PI * w->phase);
    float c = c1, s = s1, y = 0;
    for (int k = 0; k < w->n; k++) {
      w->a[k] += w->da[k];
      w->b[k] += w->db[k];
      y += w->a[k] * s + w->b[k] * c;
      float next = c * c1 - s * s1;
      s = s * c1 + c * s1;
      c = next;
    }
    // The air: noise through a wide band, with some of what's above it.
    w->air += 0.002 * (w->air_to - w->air);
    double v0 = wind_rand(w) * 1.7320508;  // unit variance
    double v3 = v0 - w->ic2;
    double v1 = a1 * w->ic1 + a2 * v3;
    double v2 = w->ic2 + g * v1;
    w->ic1 = 2 * v1 - w->ic1;
    w->ic2 = 2 * v2 - w->ic2;
    double high = v0 - v1 / q - v2;
    out[i] = y + (float)(w->air * (v1 / q + 0.5 * high));
  }
}

#endif
