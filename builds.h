#ifndef JML_BUILDS_H
#define JML_BUILDS_H

// Part of macapi.h, which includes this where it used to be written out, so
// it has that file's includes and everything above it there.

// ---------------------------------------------------------------------------
// Builds and drops
//
// Two more of the Breath Gate's own voices, for getting into and out of a
// big moment rather than keeping time.  Played by how hard you blow, like the
// sweeps, rather than by moving the breath like the scrapers:
//
//   Noise Riser     noise through a band that rises from 300Hz to 12kHz and
//                   gets louder as you blow harder
//   Wobble          two detuned saws and a sub on the bass note through a
//                   resonant low-pass that swings on the beat's grid, once a
//                   beat, then 2, 3 and 4 times as you blow harder
//
// Both stop, within a few milliseconds, when the breath does, so neither can
// carry on past what you're doing.  Summed in with the scrapers, after Kick
// Duck and the sweeps.
// ---------------------------------------------------------------------------

#define RISER_LEVEL 0.08
#define WOBBLE_LEVEL 0.045
#define BUILD_RELEASE_MS 12   // how quickly each lets go when you stop

// Whether the breath has opened, with the Breath Gate's hysteresis.  The
// audio thread's own.
static bool build_open;
static bool build_opened;  // opened this block

static void build_follow_breath(double blown) {
  build_opened = false;
  if (!build_open && blown > BREATH_GATE_OPEN) {
    build_open = true;
    build_opened = true;
  } else if (build_open && blown < BREATH_GATE_SHUT) {
    build_open = false;
  }
}

// One step of a gain towards on or off: fast on, a little slower off.
static double build_gain_step(double gain, bool on, double sample_rate) {
  double up = 1000 / (sample_rate * 3);
  double down = 1000 / (sample_rate * BUILD_RELEASE_MS);
  return on ? fmin(1, gain + up) : fmax(0, gain - down);
}

// One step of a level following the breath: smoothly up, over `rise_ms`, and
// down no slower than all the way in BUILD_RELEASE_MS, so stopping stops it.
static double build_follow(double level, double target, double rise_ms,
                           double sample_rate) {
  if (target > level) {
    return level + (target - level) *
      (1 - exp(-1 / (sample_rate * rise_ms / 1000)));
  }
  return fmax(target, level - 1000 / (sample_rate * BUILD_RELEASE_MS));
}

// The noise riser.
static struct {
  double level;
  double ic1[2], ic2[2];
} riser;

static void play_riser(float* left, float* right, int len, bool on,
                       double blown, double sample_rate) {
  double target = on && build_open ? blown : 0;
  if (target == 0 && riser.level == 0) {
    memset(&riser, 0, sizeof(riser));
    return;
  }
  for (int i = 0; i < len; i++) {
    riser.level = build_follow(riser.level, target, SWEEP_SMOOTH_MS,
                               sample_rate);
    double g = tan(M_PI * fmin(sweep_hz(300, 12000, riser.level),
                               0.45 * sample_rate) / sample_rate);
    double q = 1.4;
    double a1 = 1 / (1 + g * (g + 1 / q)), a2 = g * a1;
    double gain = RISER_LEVEL * pow(riser.level, 1.5);
    // One noise, not a pair: it all ends up on one channel (see
    // play_breath_instruments), and two uncorrelated noises folded together
    // would come out 3dB quieter.
    double v1 = a1 * riser.ic1[0] + a2 * (breath_noise() - riser.ic2[0]);
    double v2 = riser.ic2[0] + g * v1;
    riser.ic1[0] = 2 * v1 - riser.ic1[0];
    riser.ic2[0] = 2 * v2 - riser.ic2[0];
    float y = (float)(gain * (v1 / q + 0.3 * v2));
    left[i] += y;
    right[i] += y;
  }
}

// The wobble bass.
static struct {
  bool live;
  double hz;
  double saw[2];   // phases, 0-1
  double sub;      // phase, 0-1
  double gain;
  double cutoff;   // smoothed, 0-1
  double ic1, ic2;
  uint64_t origin_ns;
} wobble;

// A band-limited saw's correction near its wrap (polyBLEP).
static double poly_blep(double t, double dt) {
  if (t < dt) {
    t /= dt;
    return t + t - t * t - 1;
  }
  if (t > 1 - dt) {
    t = (t - 1) / dt;
    return t * t + t + t + 1;
  }
  return 0;
}

static void play_wobble(float* left, float* right, int len, bool on,
                        double blown, double sample_rate) {
  bool held = on && build_open;
  if (!wobble.live) {
    if (!held) return;
    memset(&wobble, 0, sizeof(wobble));
    wobble.live = true;
    wobble.origin_ns = audio_block_ns;
    wobble.hz = midi_hz(
      atomic_load_explicit(&audio_bass_note, memory_order_relaxed) + 12);
  }
  if (build_opened) wobble.origin_ns = audio_block_ns;
  double to_hz = midi_hz(
    atomic_load_explicit(&audio_bass_note, memory_order_relaxed) + 12);
  double glide = 1 - exp(-1 / (sample_rate * 0.015));
  int rate = blown < 0.35 ? 1 : blown < 0.6 ? 2 : blown < 0.8 ? 3 : 4;
  double smooth = 1 - exp(-1 / (sample_rate * 0.002));
  double q = 3.5;
  for (int i = 0; i < len; i++) {
    wobble.gain = build_gain_step(wobble.gain, held, sample_rate);
    wobble.hz += (to_hz - wobble.hz) * glide;

    uint64_t t = audio_block_ns + (uint64_t)(i * 1e9 / sample_rate);
    double beats = audio_grid_beats(t, wobble.origin_ns);
    double lfo = 0.5 - 0.5 * cos(2 * M_PI * beats * rate);
    wobble.cutoff += (lfo - wobble.cutoff) * smooth;

    double y = 0;
    for (int v = 0; v < 2; v++) {
      double dt = wobble.hz * (v ? 1.004 : 0.996) / sample_rate;
      wobble.saw[v] += dt;
      if (wobble.saw[v] >= 1) wobble.saw[v] -= 1;
      y += 0.5 * (2 * wobble.saw[v] - 1 - poly_blep(wobble.saw[v], dt));
    }
    wobble.sub += wobble.hz / 2 / sample_rate;
    if (wobble.sub >= 1) wobble.sub -= 1;
    double sub = 0.6 * sin(2 * M_PI * wobble.sub);

    double g = tan(M_PI * fmin(sweep_hz(90, 3600, wobble.cutoff),
                               0.45 * sample_rate) / sample_rate);
    double a1 = 1 / (1 + g * (g + 1 / q)), a2 = g * a1, a3 = g * a2;
    double v3 = y - wobble.ic2;
    double v1 = a1 * wobble.ic1 + a2 * v3;
    double v2 = wobble.ic2 + a2 * wobble.ic1 + a3 * v3;
    wobble.ic1 = 2 * v1 - wobble.ic1;
    wobble.ic2 = 2 * v2 - wobble.ic2;

    double out = tanh(2 * (v2 + sub)) / tanh(2);
    float sample = (float)(out * wobble.gain * WOBBLE_LEVEL *
                           (0.6 + 0.4 * blown));
    left[i] += sample;
    right[i] += sample;
  }
  if (!held && wobble.gain == 0) wobble.live = false;
}

// The Breath Gate's own sounds: the Noise Riser and the Wobble into `left`
// and `right`, and its percussion -- the scrapers, the Brushes, the Tamb
// Shake -- into `perc_left` and `perc_right`, which are the drums' as much
// as any kit is.
static void render_breath_instruments(float* left, float* right,
                                      float* perc_left, float* perc_right,
                                      int len, double sample_rate) {
  unsigned fx = atomic_load_explicit(&audio_breath_fx, memory_order_relaxed);
  double blown = breath_blown(
    atomic_load_explicit(&audio_breath, memory_order_relaxed));

  play_riser(left, right, len, fx & BREATH_FX_RISER, blown, sample_rate);
  play_wobble(left, right, len, fx & BREATH_FX_WOBBLE, blown, sample_rate);

  bool on = fx & BREATH_FX_GUIRO;
  if (breath_player_run(&guiro_player, on, &guiro, sizeof(guiro),
                        sample_rate, len)) {
    play_scraper(&guiro, &guiro_player, &GUIRO_SOUND, perc_left, perc_right,
                 len, on, blown, sample_rate);
  }
  on = fx & BREATH_FX_WASHBOARD;
  if (breath_player_run(&washboard_player, on, &washboard, sizeof(washboard),
                        sample_rate, len)) {
    play_scraper(&washboard, &washboard_player, &WASHBOARD_SOUND, perc_left,
                 perc_right, len, on, blown, sample_rate);
  }
  on = fx & BREATH_FX_GUIRA;
  if (breath_player_run(&guira_player, on, &guira, sizeof(guira),
                        sample_rate, len)) {
    play_scraper(&guira, &guira_player, &GUIRA_SOUND, perc_left, perc_right,
                 len, on, blown, sample_rate);
  }
  on = fx & BREATH_FX_BRUSH;
  if (breath_player_run(&brush_player, on, &brush, sizeof(brush),
                        sample_rate, len)) {
    play_brush(perc_left, perc_right, len, on, blown, sample_rate);
  }
  on = fx & BREATH_FX_TAMB;
  if (breath_player_run(&tamb_player, on, &tamb, sizeof(tamb), sample_rate,
                        len)) {
    play_tamb(perc_left, perc_right, len, on, blown, sample_rate);
  }
  float gain = atomic_load_explicit(&audio_breath_gain, memory_order_relaxed);
  for (int i = 0; i < len; i++) {
    left[i] *= gain;
    right[i] *= gain;
    perc_left[i] *= gain;
    perc_right[i] *= gain;
  }
}

#endif
