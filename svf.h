#ifndef JML_SVF_H
#define JML_SVF_H

// The one filter nearly everything here is built from: a state-variable
// filter (Andrew Simper's, after Zavalishin's topology-preserving
// transform), which stays stable and in tune with its cutoff moved every
// sample.  A bandpass normalized to 0dB at its peak, or the same filter's
// lowpass, 0dB below its corner.  Mono; one per channel.
//
// sweeps.h has its own, with the highpass and peak it needs, and builds.h's
// riser and wobble mix the outputs their own way.

#include <math.h>
#include <string.h>

typedef struct {
  double ic1, ic2;       // the two integrators
  double g, k, a1, a2;   // from svf_set
} Svf;

// Tune it, leaving what's ringing in it alone.
static void svf_set(Svf* f, double hz, double q, double sample_rate) {
  f->g = tan(M_PI * fmin(hz, 0.45 * sample_rate) / sample_rate);
  f->k = 1 / q;
  f->a1 = 1 / (1 + f->g * (f->g + f->k));
  f->a2 = f->g * f->a1;
}

static double svf_bandpass(Svf* f, double in) {
  double v1 = f->a1 * f->ic1 + f->a2 * (in - f->ic2);  // band
  double v2 = f->ic2 + f->g * v1;                      // low
  f->ic1 = 2 * v1 - f->ic1;
  f->ic2 = 2 * v2 - f->ic2;
  return f->k * v1;
}

static double svf_lowpass(Svf* f, double in) {
  double v1 = f->a1 * f->ic1 + f->a2 * (in - f->ic2);
  double v2 = f->ic2 + f->g * v1;
  f->ic1 = 2 * v1 - f->ic1;
  f->ic2 = 2 * v2 - f->ic2;
  return v2;
}

// The lowpass with its cutoff set for this sample: a filter that's swept.
static double svf_lowpass_at(Svf* f, double in, double hz, double q,
                             double sample_rate) {
  svf_set(f, hz, q, sample_rate);
  return svf_lowpass(f, in);
}

#endif
