#ifndef JML_SWEEPS_H
#define JML_SWEEPS_H

// Part of macapi.h, which includes this where it used to be written out, so
// it has that file's includes and everything above it there.

// ---------------------------------------------------------------------------
// Breath sweeps
//
// Filters on everything fluidsynth plays, moved by the breath controller, each
// leaving the mix as it was when you aren't blowing:
//
//   Sweep Bass (4)    a high-pass rising from 10Hz, below anything played, to
//                     1.2kHz: the bass drains out as you blow and comes back
//                     as you stop
//   Sweep Treble (6)  a low-pass closing from 18kHz to 300Hz
//   Sweep Peak (7)    a resonant peak rising from 250Hz to 5kHz and growing
//                     to +12dB, the rest brought down by half that so the
//                     peak doesn't overload the output
//
// In that order, after Kick Duck and before the whistle is summed in, which
// isn't fluidsynth's.  The breath is smoothed over SWEEP_SMOOTH_MS so the
// controller's steps aren't heard.  Switching one on or off crossfades
// between the filtered sound and the dry one over SWEEP_FADE_MS rather than
// cutting between them: even at rest a filter shifts the phase of what it
// passes -- the low notes through the high-pass, the highs through the
// low-pass -- so the two don't meet, and a cut from one to the other clicks.
// ---------------------------------------------------------------------------

#define SWEEP_SMOOTH_MS 30
#define SWEEP_FADE_MS 20

enum { SWEEP_BASS, SWEEP_TREBLE, SWEEP_PEAK, N_SWEEPS };


// The audio thread's own.  Each sweep is a state-variable filter (Andrew
// Simper's, after Zavalishin's topology-preserving transform), with its
// cutoff worked out afresh every sample.  A biquad's coefficients can't be
// moved that fast without it ringing: pulsing the breath had one stepping
// every 16 samples, and it squealed.
typedef struct {
  double ic1[N_BUSES], ic2[N_BUSES];  // the two integrators, per bus
  double level;  // the smoothed breath, 0-1, or 0 at rest
  double wet;    // how much of the filtered sound is heard, 0-1
  bool live;     // being applied: on, or fading out
} Sweep;
static Sweep sweeps[N_SWEEPS];

// `from` at 0, `to` at 1, evenly in pitch.
static double sweep_hz(double from, double to, double x) {
  return from * pow(to / from, x);
}

// Where a sweep's filter is for one sample, from the breath it's at.
typedef struct {
  double k, a, a1, a2, a3;
} SweepCoeffs;

static SweepCoeffs sweep_coefficients(int which, double x,
                                      double sample_rate) {
  double hz, q = M_SQRT1_2, a = 1;
  switch (which) {
  case SWEEP_BASS:   hz = sweep_hz(10, 1200, x); break;
  case SWEEP_TREBLE: hz = sweep_hz(18000, 300, x); break;
  default:
    hz = sweep_hz(250, 5000, x);
    q = 4;
    // Up to +12dB in the first quarter; `a` is the square root of the gain.
    a = pow(10, 12 * fmin(1, 4 * x) / 40);
    break;
  }
  hz = fmin(hz, 0.45 * sample_rate);
  double g = tan(M_PI * hz / sample_rate);
  SweepCoeffs c;
  c.k = which == SWEEP_PEAK ? 1 / (q * a) : 1 / q;
  c.a = a;
  c.a1 = 1 / (1 + g * (g + c.k));
  c.a2 = g * c.a1;
  c.a3 = g * c.a2;
  return c;
}

static float sweep_run(int which, Sweep* s, const SweepCoeffs* c, int ch,
                       float in) {
  double v3 = in - s->ic2[ch];
  double v1 = c->a1 * s->ic1[ch] + c->a2 * v3;  // band
  double v2 = s->ic2[ch] + c->a2 * s->ic1[ch] + c->a3 * v3;  // low
  s->ic1[ch] = 2 * v1 - s->ic1[ch];
  s->ic2[ch] = 2 * v2 - s->ic2[ch];
  switch (which) {
  case SWEEP_BASS:   return (float)(in - c->k * v1 - v2);
  case SWEEP_TREBLE: return (float)v2;
  default:
    // The peak, and the rest brought down by half of it so it doesn't
    // overload the output.
    return (float)((in + c->k * (c->a * c->a - 1) * v1) / c->a);
  }
}

// Over the first `n_buses` of `buses`: the main output's sides, and the
// talkbox's, since what's sent there is fluidsynth's too.
static void apply_sweeps(float** buses, int n_buses, int len,
                         double sample_rate) {
  double blown = breath_blown(
    atomic_load_explicit(&audio_breath, memory_order_relaxed));
  // BREATH_FX_SWEEP_* are the first bits, in the sweeps' order.
  unsigned on = atomic_load_explicit(&audio_breath_fx, memory_order_relaxed);
  double k = 1 - exp(-1 / (sample_rate * SWEEP_SMOOTH_MS / 1000));
  double fade_step = 1000 / (sample_rate * SWEEP_FADE_MS);

  for (int which = 0; which < N_SWEEPS; which++) {
    Sweep* s = &sweeps[which];
    bool wanted = on & (1 << which);
    if (!wanted && !s->live) continue;
    if (wanted && !s->live) {
      memset(s, 0, sizeof(*s));
      s->live = true;
    }
    double target = wanted ? blown : 0;
    double wet_target = wanted ? 1 : 0;
    for (int i = 0; i < len; i++) {
      s->level += (target - s->level) * k;
      if (s->wet != wet_target) {
        s->wet = wanted ? fmin(1, s->wet + fade_step)
                        : fmax(0, s->wet - fade_step);
      }
      SweepCoeffs c = sweep_coefficients(which, s->level, sample_rate);
      float wet = (float)s->wet;
      for (int b = 0; b < n_buses; b++) {
        float y = sweep_run(which, s, &c, b, buses[b][i]);
        buses[b][i] += (y - buses[b][i]) * wet;
      }
    }
    // Faded all the way out after being switched off: out of the way.
    if (!wanted && s->wet == 0) s->live = false;
  }
}

#endif
