#ifndef JML_BUILDS_H
#define JML_BUILDS_H

// Part of macapi.h, which includes this where it used to be written out, so
// it has that file's includes and everything above it there.

// ---------------------------------------------------------------------------
// Builds and drops
//
// One more of the Breath Gate's own voices, for getting into and out of a
// big moment rather than keeping time.  Played by how hard you blow, like the
// sweeps, rather than by moving the breath like the scrapers:
//
//   Noise Riser     noise through a band that rises from 300Hz to 12kHz and
//                   gets louder as you blow harder
//
// It stops, within a few milliseconds, when the breath does, so it can't
// carry on past what you're doing.  Summed in with the scrapers, as
// percussion like them, after Kick Duck and the sweeps.  (There was a
// Wobble too, a saw bass with its filter swinging on the beat, until the
// Breath Gate became percussion only.)
// ---------------------------------------------------------------------------

#define RISER_LEVEL 0.08
#define BUILD_RELEASE_MS 12   // how quickly it lets go when you stop

// Whether the breath has opened, with the Breath Gate's hysteresis.  The
// audio thread's own.
static bool build_open;

static void build_follow_breath(double blown) {
  if (!build_open && blown > BREATH_GATE_OPEN) {
    build_open = true;
  } else if (build_open && blown < BREATH_GATE_SHUT) {
    build_open = false;
  }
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

// The Breath Gate's own sounds, all of them percussion -- the Noise Riser,
// the scrapers, the Brushes, the Tamb Shake -- into `perc_left` and
// `perc_right`, which are the drums' as much as any kit is.
static void render_breath_instruments(float* perc_left, float* perc_right,
                                      int len, double sample_rate) {
  unsigned fx = atomic_load_explicit(&audio_breath_fx, memory_order_relaxed);
  double blown = breath_blown(
    atomic_load_explicit(&audio_breath, memory_order_relaxed));

  play_riser(perc_left, perc_right, len, fx & BREATH_FX_RISER, blown,
             sample_rate);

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
    perc_left[i] *= gain;
    perc_right[i] *= gain;
  }
}

#endif
