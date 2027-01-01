// windlevels.c -- are the Wind's voices as loud as each other, and what
// would make them so?
//
// wind-tables.py gives every instrument the same rms at its loudest, which
// isn't the same loudness: a trumpet has its energy spread over dozens of
// harmonics where the ear is keenest, and a tuba two octaves down doesn't.
// This plays each voice as jammer does, the same keys blown as hard, and
// finds the gain that makes it as loud as the clarinet, by Zwicker loudness
// (ISO 532-1, in loudness.h).  They're WIND_VOICE_LEVEL, in wind.h.
//
// One gain a voice, so it's as loud as the clarinet on average, over the
// keys they both have and from between pp and mf up to ff.  Any one note at
// any one breath can be louder or quieter: that's the instrument.
//
// But the tuba and the bass trombone swell so much more than a clarinet from
// mf to ff that no one gain does.  They have a lower top (WIND_VOICE_LEVEL),
// so that all of the breath is well short of ff.  The right top is the one
// that has the mf and ff columns here the same.
//
// Loudness depends on how loud it's really played, so that's fixed: the
// clarinet at mf is LOUDNESS_PHON, stage volume.
//
// Build: make windlevels
// Run:   ./windlevels [--verbose]
//        ./windlevels --check    fails if a voice is off level
//        ./windlevels --wav VOICE KEY BREATH    writes what it measures of
//                                one note to stdout, as floats at 48kHz

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "wind.h"
#include "loudness.h"

#define SETTLE ZW_RATE             // for the vibrato to have come in
#define HEARD (ZW_RATE * 3 / 2)
#define SKIP (ZW_RATE / 4)         // of that, for the filters
#define VELOCITY 64                // not an accent

#define KEY_LO 50                  // the Wind's lowest, WIND_KEY_LO
#define KEY_STEP 3
#define MAX_KEYS 20
#define TOLERANCE_DB 0.5
#define SWELL_TOLERANCE 1.0        // phons

// pp is shown but isn't levelled by: it's the quietest, and how far under mf
// an instrument's is varies the most.
static const double BREATH[] = {WIND_PP, 0.4, WIND_MF, 0.81, 1};
static const char* BREATH_NAMES[] = {"pp", "0.4", "mf", "0.81", "ff"};
#define N_BREATHS 5
#define MF 2

static double bands[N_WIND_VOICES][MAX_KEYS][N_BREATHS][ZW_BANDS];
static float peaks[N_WIND_VOICES];

static void play(int voice, int key, double breath, float* out) {
  static float settle[SETTLE];
  Wind w = {0};
  int note = key + 12 * WIND_VOICES[voice].octave;
  wind_render(&w, settle, SETTLE, ZW_RATE, voice, breath, note, VELOCITY);
  wind_render(&w, out, HEARD, ZW_RATE, voice, breath, note, VELOCITY);
}

static bool has_key(int voice, int key) {
  const WindVoice* v = &WIND_VOICES[voice];
  int row = key + 12 * v->octave - v->note_lo;
  return row >= 0 && row < v->notes;
}

static double phons(const double* db, double up) {
  double moved[ZW_BANDS];
  for (int i = 0; i < ZW_BANDS; i++) moved[i] = db[i] + up;
  return zwicker_phons(zwicker_sones(moved));
}

// How much louder than the clarinet a voice is at one breath, in phons, on
// average over the keys they both have, turned up by `gain`.
static double louder_at(int voice, int b, double gain, double spl) {
  double sum = 0;
  int n = 0;
  for (int k = 0; k < MAX_KEYS; k++) {
    int key = KEY_LO + k * KEY_STEP;
    if (!has_key(voice, key) || !has_key(0, key)) continue;
    sum += phons(bands[voice][k][b], spl + gain) - phons(bands[0][k][b], spl);
    n++;
  }
  return sum / n;
}

// Over all the breaths a voice is levelled by.
static double louder(int voice, double gain, double spl) {
  double sum = 0;
  for (int b = 1; b < N_BREATHS; b++) sum += louder_at(voice, b, gain, spl);
  return sum / (N_BREATHS - 1);
}

int main(int argc, char** argv) {
  static float buf[HEARD];
  bool verbose = false, check = false;
  for (int i = 1; i < argc; i++) {
    if (strcmp(argv[i], "--verbose") == 0) verbose = true;
    if (strcmp(argv[i], "--check") == 0) check = true;
    if (strcmp(argv[i], "--wav") == 0 && i + 3 < argc) {
      play(atoi(argv[i + 1]), atoi(argv[i + 2]), atof(argv[i + 3]), buf);
      fwrite(buf, sizeof(float), HEARD, stdout);
      return 0;
    }
  }
  if (!zwicker_self_test(verbose)) {
    printf("the loudness is wrong; nothing below can be trusted\n");
    return 1;
  }

  for (int v = 0; v < N_WIND_VOICES; v++) {
    for (int k = 0; k < MAX_KEYS; k++) {
      int key = KEY_LO + k * KEY_STEP;
      if (!has_key(v, key) || !has_key(0, key)) continue;
      for (int b = 0; b < N_BREATHS; b++) {
        play(v, key, BREATH[b], buf);
        zwicker_bands(buf, HEARD, SKIP, 0, bands[v][k][b]);
        for (int i = 0; i < HEARD; i++) {
          if (fabsf(buf[i]) > peaks[v]) peaks[v] = fabsf(buf[i]);
        }
      }
    }
  }

  // What full scale has to be for the clarinet to be at stage volume at mf.
  double lo = 40, hi = 160;
  while (hi - lo > 0.001) {
    double spl = (lo + hi) / 2, sum = 0;
    int n = 0;
    for (int k = 0; k < MAX_KEYS; k++) {
      if (!has_key(0, KEY_LO + k * KEY_STEP)) continue;
      sum += phons(bands[0][k][MF], spl);
      n++;
    }
    if (sum / n < LOUDNESS_PHON) lo = spl; else hi = spl;
  }
  double spl = lo;

  int failures = 0;
  if (!check) {
    printf("the clarinet at mf is %d phons with full scale at %.1f dB SPL\n\n"
           "%-14s %4s %5s %5s   phons louder than the clarinet at:\n"
           "%-14s %4s %5s %5s  ", LOUDNESS_PHON, spl, "", "", "", "",
           "voice", "top", "now", "want");
    for (int b = 0; b < N_BREATHS; b++) printf(" %5s", BREATH_NAMES[b]);
    printf("   all   peak\n");
  }
  for (int v = 0; v < N_WIND_VOICES; v++) {
    double from = -40, to = 40;
    while (to - from > 0.001) {
      double gain = (from + to) / 2;
      if (louder(v, gain, spl) < 0) from = gain; else to = gain;
    }
    // And for one that's cut off, whether it's cut off in the right place.
    double top = WIND_VOICE_LEVEL[v].top;
    double swell = louder_at(v, N_BREATHS - 1, 0, spl) -
      louder_at(v, MF, 0, spl);
    bool off = fabs(from) > TOLERANCE_DB ||
      (top < 2 && fabs(swell) > SWELL_TOLERANCE);
    if (off) failures++;
    if (check) {
      if (off) {
        printf("FAIL: the Wind's %s is %+.1f dB from the clarinet, and gets "
               "%+.1f phons louder than it from mf up\n",
               WIND_VOICES[v].name, -from, swell);
      }
      continue;
    }
    printf("%-14s %4.2f %+5.1f %+5.1f  ", WIND_VOICES[v].name, top,
           WIND_VOICE_LEVEL[v].db, WIND_VOICE_LEVEL[v].db + from);
    for (int b = 0; b < N_BREATHS; b++) {
      printf(" %+5.1f", louder_at(v, b, 0, spl));
    }
    printf(" %+5.1f  %5.2f\n", louder(v, 0, spl), peaks[v]);
    if (verbose) {
      for (int b = 1; b < N_BREATHS; b++) {
        printf("  %4s by key:", BREATH_NAMES[b]);
        for (int k = 0; k < MAX_KEYS; k++) {
          int key = KEY_LO + k * KEY_STEP;
          if (!has_key(v, key) || !has_key(0, key)) continue;
          printf(" %d:%+.0f", key, phons(bands[v][k][b], spl) -
                 phons(bands[0][k][b], spl));
        }
        printf("\n");
      }
    }
  }
  if (check) {
    if (failures) {
      printf("%d of the Wind's voices are off level; run ./windlevels for "
             "the gains to use\n", failures);
      return 1;
    }
    printf("wind level check passed: %d voices within %.1f dB\n",
           N_WIND_VOICES, TOLERANCE_DB);
    return 0;
  }
  printf("\n\"top\" and \"now\" are WIND_VOICE_LEVEL, in wind.h, and "
         "\"want\" what would\nmake it as loud as the clarinet.  10 phons is twice as loud.  "
         "\"all\" leaves out pp.\n\"peak\" is at wind.h's level, before "
         "WIND_MIX_LEVEL.\n");
  return 0;
}
