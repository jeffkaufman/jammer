#ifndef JML_LOUDNESS_H
#define JML_LOUDNESS_H

// Perceived loudness, for levelling sounds against each other: the drum
// kits, the pads, the whistle, the vocal effects.  And, at the end, Zwicker
// loudness, which is a better answer and is what the Wind is levelled by.
//
// Peak amplitude is the wrong yardstick.  The ear is less sensitive down
// where a kick lives than up where a hihat does, so matching two sounds by
// peak leaves the kick quieter than the hat it's supposed to sit under.  The
// weighting here is the ear's own, from the ISO 226:2003 equal-loudness
// contours, at LOUDNESS_PHON -- how loud the rig actually plays.
//
// That level is the point.  This used to be A-weighting, which is the ear at
// a quiet 40 phon, and the ear's bass gets much better as things get loud:
// at 75Hz A-weighting takes off about 23dB, where at 90 phon the ear is 12dB
// down.  Levelled that way on a loud rig, anything mostly bass -- a sub, an
// 808 -- came out about 10dB louder than it measured.
//
// The weighting is applied in the frequency domain, from the contour
// itself.  A bilinear-transformed filter was tried first, for A-weighting,
// and thrown out: it drifted 3-9dB low above 12kHz at 44.1kHz, because the
// transform compresses the frequency axis near Nyquist, squarely on hihats
// and cymbals.
//
// Loudness is the loudest frame of the weighted signal, in dB, where a frame
// is about 190ms.  That length is deliberate: it is roughly the ear's
// integration time, so a short click and a long boom carrying the same total
// energy don't come out equally loud.  Plain energy over the whole hit would
// rate a long quiet decay above a short sharp one.

#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

// ---------------------------------------------------------------------------
// The curve
// ---------------------------------------------------------------------------

// Stage volume: a loud PA, at the dancers.
#define LOUDNESS_PHON 90

// ISO 226:2003, table 1: at each frequency, the exponent for loudness
// perception, the magnitude of the linear transfer function normalized at
// 1kHz, and the threshold of hearing.
#define LD_POINTS 29
static const double LD_HZ[LD_POINTS] = {
  20, 25, 31.5, 40, 50, 63, 80, 100, 125, 160, 200, 250, 315, 400, 500,
  630, 800, 1000, 1250, 1600, 2000, 2500, 3150, 4000, 5000, 6300, 8000,
  10000, 12500,
};
static const double LD_ALPHA[LD_POINTS] = {
  0.532, 0.506, 0.480, 0.455, 0.432, 0.409, 0.387, 0.367, 0.349, 0.330,
  0.315, 0.301, 0.288, 0.276, 0.267, 0.259, 0.253, 0.250, 0.246, 0.244,
  0.243, 0.243, 0.243, 0.242, 0.242, 0.245, 0.254, 0.271, 0.301,
};
static const double LD_LU[LD_POINTS] = {
  -31.6, -27.2, -23.0, -19.1, -15.9, -13.0, -10.3, -8.1, -6.2, -4.5, -3.1,
  -2.0, -1.1, -0.4, 0.0, 0.3, 0.5, 0.0, -2.7, -4.1, -1.0, 1.7, 2.5, 1.2,
  -2.1, -7.1, -11.2, -10.7, -3.1,
};
static const double LD_TF[LD_POINTS] = {
  78.5, 68.7, 59.5, 51.1, 44.0, 37.5, 31.5, 26.5, 22.1, 17.9, 14.4, 11.4,
  8.6, 6.2, 4.4, 3.0, 2.2, 2.4, 3.5, 1.7, -1.3, -4.2, -6.0, -5.4, -1.5, 6.0,
  12.6, 13.9, 12.3,
};

// The sound pressure level a tone at table point `i` needs to sound as loud
// as `phon`: ISO 226's formula (4.1).
static double ld_contour_point(int i, double phon) {
  double af = 4.47e-3 * (pow(10, 0.025 * phon) - 1.15) +
              pow(0.4 * pow(10, (LD_TF[i] + LD_LU[i]) / 10 - 9),
                  LD_ALPHA[i]);
  return 10 / LD_ALPHA[i] * log10(af) - LD_LU[i] + 94;
}

// And at any frequency: between the table's points in log frequency, and
// past its ends falling away steeply -- 24dB an octave under 20Hz and 12
// over 12.5kHz, where the standard stops and the ear is going with it.
static double loudness_contour_db(double hz, double phon) {
  if (hz <= LD_HZ[0]) {
    return ld_contour_point(0, phon) + 24 * log2(LD_HZ[0] / fmax(hz, 1));
  }
  if (hz >= LD_HZ[LD_POINTS - 1]) {
    return ld_contour_point(LD_POINTS - 1, phon) +
           12 * log2(hz / LD_HZ[LD_POINTS - 1]);
  }
  int i = 0;
  while (LD_HZ[i + 1] < hz) i++;
  double t = log(hz / LD_HZ[i]) / log(LD_HZ[i + 1] / LD_HZ[i]);
  return ld_contour_point(i, phon) +
         t * (ld_contour_point(i + 1, phon) - ld_contour_point(i, phon));
}

// The weighting, as a gain: how much louder than a 1kHz tone of the same
// level a tone at `hz` sounds, at LOUDNESS_PHON -- the contour upside down,
// and 0dB at 1kHz.
static double loudness_gain(double hz) {
  if (hz <= 0) return 0;
  double db = loudness_contour_db(1000, LOUDNESS_PHON) -
              loudness_contour_db(hz, LOUDNESS_PHON);
  return pow(10.0, db / 20.0);
}

// ---------------------------------------------------------------------------
// Measuring
// ---------------------------------------------------------------------------

// 8192 at 44.1kHz is 186ms, close enough to the ear's integration time.
#define LD_FFT_ORDER 13
#define LD_FRAME (1 << LD_FFT_ORDER)
#define LD_HOP (LD_FRAME / 4)

// In-place iterative radix-2 FFT.
static void ld_fft(double* re, double* im) {
  for (int i = 1, j = 0; i < LD_FRAME; i++) {  // bit-reversal permutation
    int bit = LD_FRAME >> 1;
    for (; j & bit; bit >>= 1) j ^= bit;
    j ^= bit;
    if (i < j) {
      double t = re[i]; re[i] = re[j]; re[j] = t;
      t = im[i]; im[i] = im[j]; im[j] = t;
    }
  }
  for (int len = 2; len <= LD_FRAME; len <<= 1) {
    double angle = -2.0 * M_PI / len;
    double wr = cos(angle), wi = sin(angle);
    for (int i = 0; i < LD_FRAME; i += len) {
      double cr = 1, ci = 0;
      for (int k = 0; k < len / 2; k++) {
        int a = i + k, b = i + k + len / 2;
        double tr = re[b] * cr - im[b] * ci;
        double ti = re[b] * ci + im[b] * cr;
        re[b] = re[a] - tr; im[b] = im[a] - ti;
        re[a] += tr;        im[a] += ti;
        double ncr = cr * wr - ci * wi;
        ci = cr * wi + ci * wr;
        cr = ncr;
      }
    }
  }
}

// The weighted mean square of one frame, already windowed.
static double ld_frame_power(const float* x, int n, double rate) {
  static double re[LD_FRAME], im[LD_FRAME];
  static double window[LD_FRAME], weight[LD_FRAME];
  static double built_for_rate = 0;

  if (built_for_rate != rate) {
    for (int i = 0; i < LD_FRAME; i++) {
      window[i] = 0.5 * (1 - cos(2 * M_PI * i / LD_FRAME));  // Hann
      int bin = i <= LD_FRAME / 2 ? i : LD_FRAME - i;        // mirror
      double g = loudness_gain(bin * rate / LD_FRAME);
      weight[i] = g * g;
    }
    built_for_rate = rate;
  }

  for (int i = 0; i < LD_FRAME; i++) {
    re[i] = (i < n ? x[i] : 0.0) * window[i];
    im[i] = 0;
  }
  ld_fft(re, im);

  // Parseval: the mean square of the windowed frame is the summed bin power
  // over N^2.  Dividing by the Hann window's own mean square (3/8) takes the
  // window back out, so the number means the same as an unwindowed RMS.
  double power = 0;
  for (int i = 0; i < LD_FRAME; i++) {
    power += (re[i] * re[i] + im[i] * im[i]) * weight[i];
  }
  return power / ((double)LD_FRAME * LD_FRAME) / 0.375;
}

// The loudest frame of the weighted signal, in dB.  -INFINITY for silence.
static double perceived_loudness(const float* samples, int n, double rate) {
  double best = 0;
  for (int start = 0; start == 0 || start + LD_FRAME <= n; start += LD_HOP) {
    double power = ld_frame_power(samples + start, n - start, rate);
    if (power > best) best = power;
  }
  return best > 0 ? 10.0 * log10(best) : -INFINITY;
}

// ---------------------------------------------------------------------------
// Self-test
// ---------------------------------------------------------------------------

// Checks the curve against the standard, then measures sines through the
// whole path -- windowing, FFT, weighting -- and checks them against the
// curve, relative to 1kHz.  A weighting that's silently wrong produces
// confident wrong numbers, which is worse than not weighting at all, so
// nothing should trust this without running it.
__attribute__((unused))
static bool loudness_self_test(double rate, bool verbose) {
  bool ok = true;

  // The formula, at 40 phon, against the standard's own table of that
  // contour (ISO 226:2003, annex): if the constants are wrong, this is off.
  static const double CONTOUR_40[LD_POINTS] = {
    99.85, 93.94, 88.17, 82.63, 77.78, 73.08, 68.48, 64.37, 60.59, 56.70,
    53.41, 50.40, 47.58, 44.98, 43.05, 41.34, 40.06, 40.01, 41.82, 42.51,
    39.23, 36.51, 35.61, 36.65, 40.01, 45.83, 51.80, 54.28, 51.49,
  };
  for (int i = 0; i < LD_POINTS; i++) {
    double got = ld_contour_point(i, 40);
    double off = fabs(got - CONTOUR_40[i]);
    if (off > 0.05) ok = false;
    if (verbose || off > 0.05) {
      printf("  %7.1f Hz  40 phon: want %6.2f dB SPL  got %6.2f  %s\n",
             LD_HZ[i], CONTOUR_40[i], got, off > 0.05 ? "OFF" : "ok");
    }
  }

  // The measurement, against the curve.
  static const double HZ[] = {31.5, 63, 125, 250, 500, 1000, 2000, 4000,
                              8000, 12500};
  int n = (int)(sizeof(HZ) / sizeof(HZ[0]));
  static float tone[LD_FRAME * 2];
  double reference = 0;
  for (int pass = 0; pass < 2; pass++) {
    for (int i = 0; i < n; i++) {
      for (int k = 0; k < LD_FRAME * 2; k++) {
        tone[k] = (float)sin(2 * M_PI * HZ[i] * k / rate);
      }
      double got = perceived_loudness(tone, LD_FRAME * 2, rate);
      if (HZ[i] == 1000 && pass == 0) reference = got;
      if (pass == 0) continue;

      double want = 20 * log10(loudness_gain(HZ[i]));
      double relative = got - reference;
      double off = fabs(relative - want);
      // 0.4dB: everything lands inside 0.1dB except the bottom octave, where
      // the curve is steep enough across one FFT bin that the window's
      // leakage biases the result.
      if (off > 0.4) ok = false;
      if (verbose || off > 0.4) {
        printf("  %7.1f Hz  want %6.1f dB  got %6.1f dB  %s\n", HZ[i], want,
               relative, off > 0.4 ? "OFF" : "ok");
      }
    }
  }
  return ok;
}

// ---------------------------------------------------------------------------
// Zwicker loudness
//
// ISO 532-1:2017's loudness of a steady sound (method 1, free field), in
// sones: twice the sones is twice as loud.  The weighting above adds up
// energy, as if the ear had one meter.  It has about 24, side by side, each
// compressing what it gets, so the same energy spread over many of them -- a
// bright trumpet -- is louder than it is in one or two -- a dark tuba -- and
// how much louder depends on how loud it is.  This has all that.
//
// So it wants a real sound pressure level, where the weighting above only
// wants a shape: every call is told what full scale is in dB SPL.
//
// It's for steady sounds, held notes and pads.  A drum is over before it's
// as loud as this would say, and wants the standard's other half, for sounds
// that change, which isn't here.  So far only the Wind goes by this
// (windlevels.c).
// ---------------------------------------------------------------------------

#define ZW_RATE 48000   // the filters are only given for this
#define ZW_BANDS 28     // third octaves, 25Hz to 12.5kHz
#define ZW_CRITICAL 21  // critical bands, and one past the end

// The third-octave filters, tables A.1 and A.2: each is three second-order
// sections, with zeros at, in turn, -1 twice, 1 and -1, and 1 twice, and the
// denominator 1, -2, 1 less these.
static const struct {
  double gain;
  double less[3][2];
} ZW_FILTER[ZW_BANDS] = {
  {4.30764e-11,
   {{-6.70260e-4, 6.59453e-4}, {-3.75071e-4, 3.61926e-4},
    {-3.06523e-4, 2.97634e-4}}},
  {8.59340e-11,
   {{-8.47258e-4, 8.30131e-4}, {-4.76448e-4, 4.55616e-4},
    {-3.88773e-4, 3.74685e-4}}},
  {1.71424e-10,
   {{-1.07210e-3, 1.04496e-3}, {-6.06567e-4, 5.73553e-4},
    {-4.94004e-4, 4.71677e-4}}},
  {3.41944e-10,
   {{-1.35836e-3, 1.31535e-3}, {-7.74327e-4, 7.22007e-4},
    {-6.29154e-4, 5.93771e-4}}},
  {6.82035e-10,
   {{-1.72380e-3, 1.65564e-3}, {-9.91780e-4, 9.08866e-4},
    {-8.03529e-4, 7.47455e-4}}},
  {1.36026e-9,
   {{-2.19188e-3, 2.08388e-3}, {-1.27545e-3, 1.14406e-3},
    {-1.02976e-3, 9.40900e-4}}},
  {2.71261e-9,
   {{-2.79386e-3, 2.62274e-3}, {-1.64828e-3, 1.44006e-3},
    {-1.32520e-3, 1.18438e-3}}},
  {5.40870e-9,
   {{-3.57182e-3, 3.30071e-3}, {-2.14252e-3, 1.81258e-3},
    {-1.71397e-3, 1.49082e-3}}},
  {1.07826e-8,
   {{-4.58305e-3, 4.15355e-3}, {-2.80413e-3, 2.28135e-3},
    {-2.23006e-3, 1.87646e-3}}},
  {2.14910e-8,
   {{-5.90655e-3, 5.22622e-3}, {-3.69947e-3, 2.87118e-3},
    {-2.92205e-3, 2.36178e-3}}},
  {4.28228e-8,
   {{-7.65243e-3, 6.57493e-3}, {-4.92540e-3, 3.61318e-3},
    {-3.86007e-3, 2.97240e-3}}},
  {8.54316e-8,
   {{-1.00023e-2, 8.29610e-3}, {-6.63788e-3, 4.55999e-3},
    {-5.15982e-3, 3.75306e-3}}},
  {1.70009e-7,
   {{-1.31230e-2, 1.04220e-2}, {-9.02274e-3, 5.73132e-3},
    {-6.94543e-3, 4.71734e-3}}},
  {3.38215e-7,
   {{-1.73693e-2, 1.30947e-2}, {-1.24176e-2, 7.20526e-3},
    {-9.46002e-3, 5.93145e-3}}},
  {6.71990e-7,
   {{-2.31934e-2, 1.64308e-2}, {-1.73009e-2, 9.04761e-3},
    {-1.30358e-2, 7.44926e-3}}},
  {1.33531e-6,
   {{-3.13292e-2, 2.06370e-2}, {-2.44342e-2, 1.13731e-2},
    {-1.82108e-2, 9.36778e-3}}},
  {2.65172e-6,
   {{-4.28261e-2, 2.59325e-2}, {-3.49619e-2, 1.43046e-2},
    {-2.57855e-2, 1.17912e-2}}},
  {5.25477e-6,
   {{-5.91733e-2, 3.25054e-2}, {-5.06072e-2, 1.79513e-2},
    {-3.69401e-2, 1.48094e-2}}},
  {1.03780e-5,
   {{-8.26348e-2, 4.05894e-2}, {-7.40348e-2, 2.24476e-2},
    {-5.34977e-2, 1.85371e-2}}},
  {2.04870e-5,
   {{-1.17018e-1, 5.08116e-2}, {-1.09516e-1, 2.81387e-2},
    {-7.85097e-2, 2.32872e-2}}},
  {4.05198e-5,
   {{-1.67714e-1, 6.37872e-2}, {-1.63378e-1, 3.53729e-2},
    {-1.16419e-1, 2.93723e-2}}},
  {7.97914e-5,
   {{-2.42528e-1, 7.98576e-2}, {-2.45161e-1, 4.43370e-2},
    {-1.73972e-1, 3.70015e-2}}},
  {1.56511e-4,
   {{-3.53142e-1, 9.96330e-2}, {-3.69163e-1, 5.53535e-2},
    {-2.61399e-1, 4.65428e-2}}},
  {3.04954e-4,
   {{-5.16316e-1, 1.24177e-1}, {-5.55473e-1, 6.89403e-2},
    {-3.93998e-1, 5.86715e-2}}},
  {5.99157e-4,
   {{-7.56635e-1, 1.55023e-1}, {-8.34281e-1, 8.58123e-2},
    {-5.94547e-1, 7.43960e-2}}},
  {1.16544e-3,
   {{-1.10165e000, 1.91713e-1}, {-1.23939e000, 1.05243e-1},
    {-8.91666e-1, 9.40354e-2}}},
  {2.27488e-3,
   {{-1.58477e000, 2.39049e-1}, {-1.80505e000, 1.28794e-1},
    {-1.32500e000, 1.21333e-1}}},
  {3.91006e-3,
   {{-2.50630e000, 1.42308e-1}, {-2.19464e000, 2.76470e-1},
    {-1.90231e000, 1.47304e-1}}},
};

// The level of each third octave, in dB SPL, from `skip` samples on, for the
// filters to settle.  `full_scale_db` is the SPL of a signal whose rms is 1.
static void zwicker_bands(const float* x, int n, int skip,
                          double full_scale_db, double db[ZW_BANDS]) {
  static const double ZEROS[3][2] = {{2, 1}, {0, -1}, {-2, 1}};
  for (int band = 0; band < ZW_BANDS; band++) {
    double s[3][2] = {{0}};
    double sum = 0;
    for (int i = 0; i < n; i++) {
      double y = x[i];
      for (int k = 0; k < 3; k++) {
        double in = y;
        y = in + s[k][0];
        s[k][0] = ZEROS[k][0] * in + s[k][1] +
          (2 + ZW_FILTER[band].less[k][0]) * y;
        s[k][1] = ZEROS[k][1] * in -
          (1 - ZW_FILTER[band].less[k][1]) * y;
      }
      if (i >= skip) sum += y * y;
    }
    double gain = ZW_FILTER[band].gain;
    db[band] = 10 * log10(sum / (n - skip) * gain * gain + 1e-30) +
      full_scale_db;
  }
}

// Sones, from third-octave levels in dB SPL: the standard's tables A.3 to
// A.9 and its program.
static double zwicker_sones(const double db[ZW_BANDS]) {
  // The ear's bass, by how loud the bass is: what comes off the eleven bands
  // up to 250Hz, for levels up to each of LOW_TO.
  static const double LOW_TO[8] = {45, 55, 65, 71, 80, 90, 100, 120};
  static const double LOW_OFF[8][11] = {
    {-32, -24, -16, -10, -5, 0, -7, -3, 0, -2, 0},
    {-29, -22, -15, -10, -4, 0, -7, -2, 0, -2, 0},
    {-27, -19, -14, -9, -4, 0, -6, -2, 0, -2, 0},
    {-25, -17, -12, -9, -3, 0, -5, -2, 0, -2, 0},
    {-23, -16, -11, -7, -3, 0, -4, -1, 0, -1, 0},
    {-20, -14, -10, -6, -3, 0, -4, -1, 0, -1, 0},
    {-18, -12, -9, -6, -2, 0, -3, -1, 0, -1, 0},
    {-15, -10, -8, -4, -2, 0, -3, -1, 0, -1, 0},
  };
  // For each critical band: its threshold in quiet, what the outer ear adds,
  // and how much narrower it is than its third octave.
  static const double QUIET[20] = {
    30, 18, 12, 8, 7, 6, 5, 4, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3};
  static const double EAR[20] = {
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, -0.5, -1.6, -3.2, -5.4, -5.6, -4, -1.5, 2,
    5, 12};
  static const double WIDTH[20] = {
    -0.25, -0.6, -0.8, -0.8, -0.5, 0, 0.5, 1.1, 1.5, 1.7, 1.8, 1.8, 1.7, 1.6,
    1.4, 1.2, 0.8, 0.5, 0, -0.5};
  // Where each critical band ends, in Bark.
  static const double ENDS[ZW_CRITICAL] = {
    0.9, 1.8, 2.8, 3.5, 4.4, 5.4, 6.6, 7.9, 9.2, 10.6, 12.3, 13.8, 15.2,
    16.7, 18.1, 19.3, 20.6, 21.8, 22.7, 23.6, 24};
  // How a band masks the ones above it: how steeply its loudness falls away,
  // from each of these loudnesses down to the next, by band.
  static const double FROM[18] = {
    21.5, 18, 15.1, 11.5, 9, 6.1, 4.4, 3.1, 2.13, 1.36, 0.82, 0.42, 0.30,
    0.22, 0.15, 0.10, 0.035, 0};
  static const double FALL[18][8] = {
    {13, 8.2, 6.3, 5.5, 5.5, 5.5, 5.5, 5.5},
    {9, 7.5, 6, 5.1, 4.5, 4.5, 4.5, 4.5},
    {7.8, 6.7, 5.6, 4.9, 4.4, 3.9, 3.9, 3.9},
    {6.2, 5.4, 4.6, 4.0, 3.5, 3.2, 3.2, 3.2},
    {4.5, 3.8, 3.6, 3.2, 2.9, 2.7, 2.7, 2.7},
    {3.7, 3.0, 2.8, 2.35, 2.2, 2.2, 2.2, 2.2},
    {2.9, 2.3, 2.1, 1.9, 1.8, 1.7, 1.7, 1.7},
    {2.4, 1.7, 1.5, 1.35, 1.3, 1.3, 1.3, 1.3},
    {1.95, 1.45, 1.3, 1.15, 1.1, 1.1, 1.1, 1.1},
    {1.5, 1.2, 0.94, 0.86, 0.82, 0.82, 0.82, 0.82},
    {0.72, 0.67, 0.64, 0.63, 0.62, 0.62, 0.62, 0.62},
    {0.59, 0.53, 0.51, 0.50, 0.42, 0.42, 0.42, 0.42},
    {0.40, 0.33, 0.26, 0.24, 0.24, 0.22, 0.22, 0.22},
    {0.27, 0.21, 0.20, 0.18, 0.17, 0.17, 0.17, 0.17},
    {0.16, 0.15, 0.14, 0.12, 0.11, 0.11, 0.11, 0.11},
    {0.12, 0.11, 0.10, 0.08, 0.08, 0.08, 0.08, 0.08},
    {0.09, 0.08, 0.07, 0.06, 0.06, 0.06, 0.06, 0.05},
    {0.06, 0.05, 0.03, 0.02, 0.02, 0.02, 0.02, 0.02},
  };

  // The eleven lowest third octaves are three critical bands.
  double power[3] = {0};
  for (int i = 0; i < 11; i++) {
    int j = 0;
    while (j < 7 && db[i] > LOW_TO[j] - LOW_OFF[j][i]) j++;
    power[i < 6 ? 0 : i < 9 ? 1 : 2] += pow(10, (db[i] + LOW_OFF[j][i]) / 10);
  }

  // Each band's own loudness.
  double core[ZW_CRITICAL] = {0};
  for (int i = 0; i < 20; i++) {
    double level = i < 3 ? 10 * log10(power[i] + 1e-30) : db[i + 8];
    level -= EAR[i];
    if (level <= QUIET[i]) continue;
    level -= WIDTH[i];
    double loud = 0.0635 * pow(10, 0.025 * QUIET[i]) *
      (pow(0.75 + 0.25 * pow(10, 0.1 * (level - QUIET[i])), 0.25) - 1);
    core[i] = loud > 0 ? loud : 0;
  }
  double lowest = 0.4 + 0.32 * pow(core[0], 0.2);
  if (lowest < 1) core[0] *= lowest;

  // And all of them added up, along with what each spills over the ones
  // above it where that's more than they have themselves.
  double sones = 0, z = 0, now = 0;
  int j = 17;
  for (int i = 0; i < ZW_CRITICAL; i++) {
    double end = ENDS[i] + 0.0001;
    int band = i < 1 ? 0 : i > 8 ? 7 : i - 1;
    while (z < end) {
      double to, next;
      if (now <= core[i]) {
        if (now < core[i]) {
          j = 0;
          while (j < 17 && FROM[j] > core[i]) j++;
        }
        to = end;
        next = core[i];
        sones += next * (to - z);
      } else {
        next = fmax(FROM[j], core[i]);
        to = z + (now - next) / FALL[j][band];
        if (to > end) {
          to = end;
          next = now - (to - z) * FALL[j][band];
        }
        sones += (to - z) * (now + next) / 2;
      }
      while (j < 17 && next <= FROM[j]) j++;
      z = to;
      now = next;
    }
  }
  return sones;
}

// Sones as phons, the level of a 1kHz tone that's as loud: 10 more is twice
// as loud.
__attribute__((unused))
static double zwicker_phons(double sones) {
  if (sones >= 1) return 40 + 10 * log2(sones);
  return fmax(3, 40 * pow(sones + 0.0005, 0.35));
}

// Against the standard's own numbers: a 1kHz tone is a sone at 40dB and
// doubles every 10, through the filters and all, and its machinery noise
// (annex B.2), given in third octaves, is 83.296 sones.
__attribute__((unused))
static bool zwicker_self_test(bool verbose) {
  bool ok = true;
  static float tone[ZW_RATE];
  for (int i = 0; i < ZW_RATE; i++) {
    tone[i] = (float)(M_SQRT2 * sin(2 * M_PI * 1000 * i / ZW_RATE));
  }
  for (int spl = 40; spl <= 90; spl += 10) {
    double db[ZW_BANDS];
    zwicker_bands(tone, ZW_RATE, ZW_RATE / 4, spl, db);
    double got = zwicker_sones(db), want = pow(2, (spl - 40) / 10.0);
    bool off = fabs(got / want - 1) > 0.05;  // the standard's tolerance
    if (off) ok = false;
    if (verbose || off) {
      printf("  1kHz at %d dB SPL  want %6.2f sones  got %6.2f  %s\n", spl,
             want, got, off ? "OFF" : "ok");
    }
  }
  static const double MACHINE[ZW_BANDS] = {
    -60, -60, 78, 79, 89, 72, 80, 89, 75, 87, 85, 79, 86, 80, 71, 70, 72, 71,
    72, 74, 69, 65, 67, 77, 68, 58, 45, 30};
  double got = zwicker_sones(MACHINE);
  bool off = fabs(got - 83.296) > 0.1;
  if (off) ok = false;
  if (verbose || off) {
    printf("  machinery noise     want  83.30 sones  got %6.2f  %s\n", got,
           off ? "OFF" : "ok");
  }
  return ok;
}

#endif
