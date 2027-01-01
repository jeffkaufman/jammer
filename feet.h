#ifndef JML_FEET_H
#define JML_FEET_H

// Part of macapi.h, which includes this where it used to be written out, so
// it has that file's includes and everything above it there.

// ---------------------------------------------------------------------------
// The drum's Feet kit: French Canadian foot percussion, leather shoes on a
// well-sprung wooden floor, each step sent by jammermidilib.h's feet_tick
// through feet_hit.  Modelled on recordings of the real
// thing: a wooden floor doesn't ring at a pitch, and a step isn't one hit
// but a few, a few milliseconds apart, each a burst of noise in three broad
// bands, and the floor's low answer swelling up just after:
//
//   click   leather on wood, from 1.2kHz up, over in a few milliseconds
//   body    the boards, 400Hz-1.5kHz, a little longer
//   low     the floor giving, 35-180Hz, swelling over a few milliseconds
//           after each hit and gone within a few tens
//
// and a quiet tail after, the room.  Three kinds:
//
//   thump   the heel landing, heavy in the body and low but not the click,
//           and the ball of the foot slapping down 16ms later, and a
//           little one after that
//   tap     a toe on the upbeat, and the hihat's: one sharp, bright click
//           and the floor's answer, and a small bounce
//   soft    a toe on the predown, and blowing's fill: duller, a few small
//           hits in the first 5ms, hardly any click
//   low     the snare's: the tap, a quarter lower all through, and more of
//           the floor
//   lower   the ride's: lower still, nearly half, and more floor again
//   board   the Stompy Feet's kick, in place of the thump: the same heel
//           and ball of the foot, but on a stomp board -- a nice one, a
//           hardwood top on a hollow box -- and miked, and EQ'd towards
//           a bass drum.  The box gives it a short boom of its own, around
//           85Hz, that the floor doesn't have; then the EQ, as an engineer
//           would on a board: a low shelf up under 110Hz, the box's honk
//           taken out around 450Hz, and the rumble under 45Hz, which the
//           shelf would otherwise bring up with the rest, taken out
//           altogether.  6dB louder than the thump, by perceived
//           loudness, which STOMPY_BOARD_DB (jammermidilib.h) takes
//           back off, and as much louder again stomped.
//
// And the Bare Feet's, below (bare_start), which are their own.
//
// The harder, towards a stomp, the louder, the heavier in the low, and the
// longer the floor answers; and the hits closer together, the foot coming
// down flatter.  And no two quite alike, as a player's aren't: each a
// little harder or softer, brighter or duller, longer or shorter, its hits
// a little closer or further apart, and a step on the grid a few
// milliseconds behind it, as a player is -- but not a pedal's, which comes
// when it's hit.  Handed from
// the tick to the audio thread through a ring, and heard at the start of
// the next block, as MIDI is.
// ---------------------------------------------------------------------------

#define FEET_IMPACTS 3
#define FEET_VOICES 16  // the Grid Hat's 32nds over the Feet, and the rest
#define FEET_RING 32          // steps waiting for the audio thread
#define FEET_LEVEL 0.9
#define FEET_WAVER 0.12       // how far a step's level wanders, each way
#define FEET_JITTER_MS 1.5    // and its hits' timing
#define FEET_STOMP_LOUDER 1.8 // a stomp, against a gentle step
#define FEET_STOMP_TIGHTER 0.45  // how much closer together its hits come
#define FEET_STOMP_LOWER 0.6  // how much more of the floor, and longer
#define FEET_TAIL_S 0.07
// How much no two are alike: how far each band's level, and each decay,
// wanders, each way; the filters; how hard it lands; and how late a step on
// the grid comes, at most.
#define FEET_VARY 0.1
#define FEET_COLOUR 0.06
#define FEET_HARD_VARY 0.06
#define FEET_LATE_MS 5.0

typedef struct {
  double ms, click, body, low;  // when, and how hard in each band
} FeetImpact;

typedef struct {
  FeetImpact impact[FEET_IMPACTS];
  double click, click_ms, body, body_ms, low, low_ms, low_swell_ms, tail;
  double level;
  double tone;  // its filters, against a tap's: lower is deeper
  // A stomp board's: its box's boom, how much of it and how long (its Q),
  // and the EQ on it, the low shelf's gain and how much of the honk comes
  // out.  None of these for the floor, which is all the rest.
  double boom_hz, boom_q, boom, shelf, honk_cut;
} FeetSound;

#define FEET_SHELF_HZ 110
#define FEET_HONK_HZ 450
#define FEET_HONK_Q 1.2
#define FEET_RUMBLE_HZ 45

static const FeetSound FEET_SOUNDS[N_FEET_KINDS] = {
  [FEET_THUMP] = {{{0, 0.3, 1.6, 1.6}, {16, 1, 1, 1}, {21, 0.4, 0.4, 0.3}},
                  0.55, 3, 0.75, 6, 1.3, 12, 3, 0.06, 1.3, 1},
  [FEET_TAP] = {{{0, 1, 1, 1}, {7, 0.25, 0.25, 0.3}, {0, 0, 0, 0}},
                1.3, 3, 0.4, 4, 1.6, 12, 7, 0.05, 1.0, 1},
  [FEET_TAP_SOFT] = {{{0, 0.6, 0.6, 0.7}, {1, 0.4, 0.4, 0.4},
                      {5.5, 0.5, 0.5, 0.5}},
                     0.35, 2.5, 0.25, 4, 1.4, 11, 5, 0.04, 0.95, 1},
  [FEET_TAP_LOW] = {{{0, 1, 1, 1}, {7, 0.25, 0.25, 0.3}, {0, 0, 0, 0}},
                    1.1, 3.5, 0.45, 5, 1.8, 14, 7, 0.05, 1.05, 0.75},
  [FEET_TAP_LOWER] = {{{0, 1, 1, 1}, {8, 0.25, 0.25, 0.3}, {0, 0, 0, 0}},
                      0.9, 4, 0.5, 6, 2.0, 16, 7, 0.05, 1.3, 0.55},
  [FEET_BOARD] = {{{0, 0.3, 1.6, 1.6}, {16, 1, 1, 1}, {21, 0.4, 0.4, 0.3}},
                  0.55, 3, 0.75, 6, 1.3, 12, 3, 0.06, 1.3, 1,
                  85, 6, 3, 2.2, 0.5},
};

typedef struct {
  int frames;  // left to sound, or 0 when free
  int at;      // frames since it started
  int impact_at[FEET_IMPACTS];
  double impact_click[FEET_IMPACTS], impact_body[FEET_IMPACTS],
    impact_low[FEET_IMPACTS], impact_tail[FEET_IMPACTS];
  double click, click_decay, body, body_decay, tail, tail_decay;
  double low_drive, low_decay, low, low_swell;
  // One-pole filters: the click's highpass, twice, and lowpass; the body's
  // band, two lowpasses less two; the low's, two less one; the tail's.
  double k_click_hp, k_click_lp, k_body_hi, k_body_lo, k_low, k_sub, k_tail;
  double c1, c2, c3, b1, b2, b3, b4, l1, l2, l3, t1, t2;
  // A stomp board's box and EQ, or boom 0 on the floor.
  Svf box, shelf_split, honk, rumble;
  double boom, shelf, honk_cut;
} FeetVoice;

typedef struct {
  int kind;
  float hard, level;
  bool on_grid;
} FeetStep;

static FeetStep feet_ring[FEET_RING];
static _Atomic unsigned feet_written, feet_read;
static FeetVoice feet_voices[FEET_VOICES];

// A step, from the tick or a pedal: `hard` 0 gentle to 1 a stomp, `level`
// 0-1, and whether it's on the grid.  Called with the lock held, so only
// ever one at a time.
static void feet_hit(int kind, double hard, double level, bool on_grid) {
  unsigned w = atomic_load_explicit(&feet_written, memory_order_relaxed);
  unsigned r = atomic_load_explicit(&feet_read, memory_order_acquire);
  if (w - r >= FEET_RING) return;  // the audio's stopped: nothing to hear
  feet_ring[w % FEET_RING] =
    (FeetStep){kind, (float)hard, (float)level, on_grid};
  atomic_store_explicit(&feet_written, w + 1, memory_order_release);
}

static double feet_k(double hz, double sample_rate) {
  return 1 - exp(-2 * M_PI * hz / sample_rate);
}

static double feet_decay(double ms, double sample_rate) {
  return exp(-1 / (sample_rate * ms / 1000));
}

// 1, give or take `by`, for this step.
static double feet_vary(double by) {
  return 1 + by * breath_noise();
}

static void feet_start(const FeetStep* step, double sample_rate) {
  FeetVoice* v = &feet_voices[0];
  for (int i = 0; i < FEET_VOICES; i++) {
    if (feet_voices[i].frames < v->frames) v = &feet_voices[i];
  }
  memset(v, 0, sizeof(*v));
  const FeetSound* s = &FEET_SOUNDS[step->kind];
  double hard = fmin(1, fmax(0, step->hard + FEET_HARD_VARY * breath_noise()));
  double level = FEET_LEVEL * s->level * step->level *
    pow(FEET_STOMP_LOUDER, hard) * feet_vary(FEET_WAVER);
  double lower = 1 + FEET_STOMP_LOWER * hard;
  double click = level * s->click * feet_vary(FEET_VARY);
  double body = level * s->body * feet_vary(FEET_VARY);
  double low = level * s->low * lower * feet_vary(FEET_VARY);
  double spread = feet_vary(FEET_VARY);  // its hits closer or further apart
  double late = step->on_grid ? FEET_LATE_MS * (breath_noise() + 1) / 2 : 0;
  for (int i = 0; i < FEET_IMPACTS; i++) {
    const FeetImpact* m = &s->impact[i];
    double ms = m->ms * (1 - FEET_STOMP_TIGHTER * hard) * spread;
    if (i) ms = fmax(0, ms + FEET_JITTER_MS * breath_noise());
    v->impact_at[i] = (int)(sample_rate * (late + ms) / 1000);
    v->impact_click[i] = click * m->click;
    v->impact_body[i] = body * m->body;
    v->impact_low[i] = low * m->low;
    v->impact_tail[i] = level * s->tail * lower *
      fmax(m->click, fmax(m->body, m->low));
  }
  v->click_decay = feet_decay(s->click_ms * feet_vary(FEET_VARY),
                              sample_rate);
  v->body_decay = feet_decay(s->body_ms * feet_vary(FEET_VARY), sample_rate);
  v->low_decay = feet_decay(s->low_ms * lower * feet_vary(FEET_VARY),
                            sample_rate);
  v->low_swell = 1 - feet_decay(s->low_swell_ms, sample_rate);
  v->tail_decay = feet_decay(FEET_TAIL_S * 1000 * lower, sample_rate);
  // Brighter or duller, all of it, and the lower taps lower.
  double colour = feet_vary(FEET_COLOUR) * s->tone;
  v->k_click_hp = feet_k(1200 * colour, sample_rate);
  v->k_click_lp = feet_k(7000 * colour, sample_rate);
  v->k_body_hi = feet_k(1500 * colour, sample_rate);
  v->k_body_lo = feet_k(400 * colour, sample_rate);
  v->k_low = feet_k(180 * feet_vary(FEET_COLOUR) * sqrt(s->tone),
                   sample_rate);
  v->k_sub = feet_k(35, sample_rate);
  v->k_tail = feet_k(1500, sample_rate);
  v->boom = s->boom;
  if (s->boom) {
    // A board's box sounds the same every time, near enough: only a little
    // of the colour.
    svf_set(&v->box, s->boom_hz * sqrt(colour / s->tone), s->boom_q,
                 sample_rate);
    svf_set(&v->shelf_split, FEET_SHELF_HZ, M_SQRT1_2, sample_rate);
    svf_set(&v->honk, FEET_HONK_HZ, FEET_HONK_Q, sample_rate);
    svf_set(&v->rumble, FEET_RUMBLE_HZ, M_SQRT1_2, sample_rate);
    v->shelf = s->shelf;
    v->honk_cut = s->honk_cut;
  }
  v->frames = (int)(sample_rate * ((late + 60) / 1000 +
                                   5 * FEET_TAIL_S * lower));
}

// ---------------------------------------------------------------------------
// The drum's Bare Feet kit: barefoot on a wooden floor, fitted to recordings
// of it -- each sound played eight times, some softly and some firmly, and
// the snare harder still.  And the Hand Drums, what the Bare Feet first
// were: the same, but their floor ringing at its modes' pitches, which
// sounded like hand drums, not feet.  Every one of them is the same two
// things:
//
//   slap    skin on the boards: a burst of noise, over in a millisecond or
//           two, with a quieter tail, the room; through five bands, 500Hz
//           to 8kHz, each as loud as the recording had it.  And a softer
//           step's foot comes down in two or three contacts a few
//           milliseconds apart, where a harder one lands all at once.
//   floor   the floor's own answer to the foot's push -- a sharp one for a
//           slap, a slow, heavy one for a kick -- and the push itself, the
//           thud, under 120Hz.  On the Bare Feet, noise, as loud as the
//           push and the room after it, through broad bands from 40 to
//           250Hz: the recordings have no pitch to them, and each hit's
//           strongest peak is only what noise has, somewhere different
//           every time.  On the Hand Drums, the floor's modes, rung: at 62,
//           83, 125 and 153Hz, and 50Hz, which a heel's weight on it pulls
//           the lowest down to, ringing on for a few tens of milliseconds
//           -- the same few pitches, every hit
//
// and what differs is only how much of each, and how quickly:
//
//   kick    the heel, all floor, no slap: soft, the light kick, a little
//           slap and a quick push; firm, a slow heavy push down to 50Hz
//   snare   the flat of the foot slapped down: soft, duller, in contacts;
//           firm, a sharp, bright slap, 500Hz up, and harder still more so
//   hihat   a lighter slap, the toes', mostly the floor's upper modes
//   ride    a slap like the snare's, lower: more floor, less bright
//
// Each recording's a take (BARE_TAKES), where on how hard the foot came
// down it was played (bare_force), and a step anywhere between two takes is
// in between them, all of it -- how loud, how bright, how sharp, how many
// contacts -- and past the hardest or softest, carries on the way the
// softest to the hardest go: at half the pace, and harder no more than
// BARE_LOUDER_DB louder for each 1 harder, so the hardest aren't unbearably
// loud, and softer at least BARE_SOFTER_DB quieter.  The hihat has only
// the one take, firm; its soft one is it with what the ride's soft one
// differs by.  And no two alike, as the recordings aren't: each a little
// harder or softer than it was played, its contacts a little closer or
// further apart, the floor a little higher or lower, and a step on the
// grid a few milliseconds behind it, as the Feet's are.
// ---------------------------------------------------------------------------

#define BARE_BANDS 5
#define BARE_MODES 5
#define BARE_CONTACTS 3       // after the first
#define BARE_VOICES 16
#define BARE_BAND_Q 1.4
#define BARE_FORCE_MAX 1.25
#define BARE_BEYOND 0.5       // past the takes, how fast it carries on
#define BARE_LOUDER_DB 12.0   // and how much louder, at most, per 1 harder
#define BARE_SOFTER_DB 30.0   // or softer, at least, per 1 softer
#define BARE_FADE_DB 30.0     // a part fading out of a take, how far
#define BARE_FORCE_VARY 0.04
#define BARE_LEVEL_VARY 0.1
#define BARE_TUNE_VARY 0.02
#define BARE_JITTER_MS 1.0
#define BARE_FLOOR_NOISE 1.2  // how rough the floor's push is
#define BARE_FLOOR_NOISE_HZ 300
#define BARE_RUMBLE_HZ 35     // and nothing much below the lowest mode
#define BARE_THUD_HZ 120      // the push itself, heard, below this
#define BARE_FLOOR_Q 1.4      // the Bare Feet's floor's bands: broad
// The recordings' level to ours, and each sound's trim (BARE_TAKES) against
// the rest: a firm kick as loud as the Feet's firm thump, and a firm snare
// as loud as it, as a kit's are, and the hihat and ride as loud as each
// other, 6dB under them.  As recorded, the snare was 12dB louder than
// the kick -- but a phone's mic hears little of a heel's 50Hz, and a kit
// wants its kick and snare about even.
#define BARE_LEVEL 1.0

static const double BARE_BAND_HZ[BARE_BANDS] = {500, 1000, 2000, 4000, 8000};
static const double BARE_MODE_HZ[BARE_MODES] = {50, 62, 83, 125, 153};
static const double BARE_FLOOR_HZ[BARE_MODES] = {40, 63, 100, 160, 250};

typedef struct {
  double force;                // how hard it was played (bare_force)
  double band[BARE_BANDS];     // the slap's bands, dB
  // The slap's rise, its burst's decay and how loud its tail is against it,
  // and the tail's decay, ms.
  double s_att, s_burst, s_tail, s_tail_ms;
  double mode[BARE_MODES];     // the floor's modes, dB
  double thud;                 // and the push itself, under them, dB
  // The foot's push on the floor, how quickly it comes and goes, the modes'
  // decay, ms, and how far up or down they're pulled.
  double f_att, f_push, f_ring, f_tune;
  // The foot's later contacts: when, ms, and how hard against the first.
  double at_ms[BARE_CONTACTS], contact[BARE_CONTACTS];
  // The Bare Feet's floor's tail, the room, against the push: f_ring is how
  // long it lasts.
  double f_tail;
} BareTake;

typedef struct {
  double trim;  // dB, against the recording: see BARE_LEVEL
  int n;
  BareTake take[3];
} BareSound;

static const BareSound BARE_TAKES[] = {
  [FEET_BARE_KICK - FEET_BARE_KICK] = {4.5, 2, {
    // light kick: its fit's peak came out 7dB under the recording's, and
    // it's brought up to it
    {0.3, {-83.8, -85.6, -87.4, -89.2, -91.0},
     0.82, 3.21, 0.10, 58.4,
     {-21.5, 2.21, -22.0, -53.1, -84.6}, -101.3,
     2.37, 5.07, 85.3, 1,
     {3.00, 10.0, 0}, {0.80, 0.40, 0}, 0.10},
    // kick
    {0.7, {-33.9, -31.2, -34.6, -41.9, -52.9},
     1.31, 0.50, 0.23, 40.4,
     {-68.6, -71.5, -74.5, -77.4, -80.4}, 6.46,
     25.0, 0.50, 55.5, 1,
     {8.00, 0, 0}, {0.60, 0, 0}, 0.41}}},
  [FEET_BARE_SNARE - FEET_BARE_KICK] = {-7.7, 3, {
    // soft
    {0.3, {-20.9, -10.2, -23.4, -47.4, -72.2},
     0.92, 5.28, 0.12, 31.6,
     {-14.3, 10.5, 3.32, -20.6, -45.5}, -94.1,
     1.13, 2.02, 59.4, 1,
     {4.00, 10.0, 14.0}, {0.90, 0.50, 0.35}, 0.12},
    // firm
    {0.7, {7.05, -5.31, -0.07, -20.1, -42.6},
     0.16, 2.31, 0.20, 46.6,
     {-17.8, 7.52, 13.4, -7.05, -30.1}, -95.1,
     2.18, 1.15, 63.2, 1,
     {13.0, 0, 0}, {0.28, 0, 0}, 0.35},
    // hard
    {0.85, {22.8, 11.6, 8.20, -12.5, -34.3},
     0.62, 0.50, 0.03, 60.9,
     {-13.6, 12.0, 8.84, -7.01, -25.7}, -111.5,
     3.54, 3.38, 52.1, 1,
     {3.00, 13.0, 0}, {0.50, 0.28, 0}, 0.34}}},
  [FEET_BARE_HIHAT - FEET_BARE_KICK] = {1.9, 2, {
    // not recorded: the firm one, less what the ride's soft one lacks
    {0.3, {-65.4, -31.9, -28.1, -53.3, -78.0},
     0.67, 1.16, 0.21, 72.1,
     {-37.0, -11.9, -33.7, -63.8, -93.6}, -102.2,
     0.38, 1.72, 76.3, 1,
     {2.00, 5.00, 13.0}, {1.00, 0.55, 0.50}, 0.31},
    // firm
    {0.7, {-12.0, -2.87, -13.5, -38.5, -63.8},
     1.20, 0.98, 0.07, 43.0,
     {-24.2, 1.26, -6.94, -32.6, -59.3}, -91.9,
     0.58, 3.10, 70.5, 1,
     {4.00, 10.0, 0}, {0.45, 0.30, 0}, 0.34}}},
  [FEET_BARE_RIDE - FEET_BARE_KICK] = {-1.9, 2, {
    // soft
    {0.3, {-45.0, -32.5, -23.9, -39.5, -56.8},
     0.60, 1.97, 0.15, 51.2,
     {-29.3, -4.03, -19.8, -45.6, -72.0}, -108.6,
     3.04, 2.24, 47.9, 1,
     {3.00, 9.00, 13.0}, {1.00, 0.50, 0.50}, 0.23},
    // firm
    {0.7, {8.45, -3.47, -9.31, -24.8, -42.6},
     1.07, 1.66, 0, 30.5,
     {-16.5, 9.11, 7.01, -14.5, -37.6}, -98.3,
     4.66, 4.04, 44.3, 1,
     {5.00, 14.0, 0}, {0.40, 0.25, 0}, 0.26}}},
  // The Hand Drums: the same recordings, fitted with the floor ringing at
  // its modes (bare_start).
  [FEET_HAND_KICK - FEET_BARE_KICK] = {4.0, 2, {
    // light kick
    {0.3, {-21.6, -52.5, -65.4, -60.1, -46.4},
     0.67, 1.75, 0.05, 76.2,
     {-69.0, -34.9, -2.07, -1.26, 12.3}, -33.4,
     7.52, 10.5, 72.3, 0.95,
     {3.00, 10.0, 0}, {0.80, 0.40, 0}},
    // kick
    {0.7, {-54.4, -50.5, -48.4, -55.2, -66.3},
     0.10, 0.50, 0.77, 120.0,
     {-23.0, 8.13, 24.3, 10.5, 18.0}, -7.30,
     16.4, 7.06, 90.0, 0.80,
     {8.00, 0, 0}, {0.60, 0, 0}}}},
  [FEET_HAND_SNARE - FEET_BARE_KICK] = {-7.9, 3, {
    // soft
    {0.3, {-1.00, -4.21, -21.2, -45.1, -69.6},
     2.08, 1.89, 0.06, 45.8,
     {-25.6, -2.66, -2.23, 15.8, 11.4}, -29.2,
     1.75, 3.97, 75.0, 1.00,
     {4.00, 10.0, 14.0}, {0.90, 0.50, 0.35}},
    // firm
    {0.7, {9.89, -4.33, 0.27, -20.0, -42.6},
     0.15, 1.85, 0.19, 51.8,
     {-23.2, -0.50, 0.66, 16.4, 15.8}, -25.2,
     2.17, 7.70, 75.0, 1.00,
     {13.0, 0, 0}, {0.28, 0, 0}},
    // hard
    {0.85, {13.3, 0.18, -3.56, -24.1, -45.9},
     0.10, 1.75, 0.12, 52.8,
     {0.13, 18.5, 16.6, 30.8, 32.0}, -9.77,
     2.81, 0.50, 75.0, 1.00,
     {3.00, 13.0, 0}, {0.50, 0.28, 0}}}},
  [FEET_HAND_HIHAT - FEET_BARE_KICK] = {0.4, 2, {
    // not recorded: the firm one, less what the ride's soft one lacks
    {0.3, {-43.0, -38.2, -41.9, -67.0, -91.4},
     0.08, 5.61, 0.20, 114.1,
     {-52.3, -19.7, -16.7, 1.87, 6.06}, -44.4,
     12.1, 5.37, 75.0, 1.00,
     {2.00, 5.00, 13.0}, {1.00, 0.55, 0.50}},
    // firm
    {0.7, {-7.28, -9.20, -23.4, -47.8, -72.4},
     0.95, 1.89, 0.13, 59.0,
     {-34.5, -8.69, -2.36, 8.53, 10.2}, -32.1,
     2.26, 4.20, 75.0, 1.00,
     {4.00, 10.0, 0}, {0.45, 0.30, 0}}}},
  [FEET_HAND_RIDE - FEET_BARE_KICK] = {-5.9, 2, {
    // soft
    {0.3, {-20.5, -27.7, -25.6, -42.5, -60.4},
     0.15, 1.94, 0.12, 68.7,
     {-38.1, -10.9, -9.41, -0.05, 4.31}, -37.2,
     4.30, 5.21, 75.0, 1.00,
     {3.00, 9.00, 13.0}, {1.00, 0.50, 0.50}},
    // firm
    {0.7, {15.3, 1.37, -7.14, -23.3, -41.5},
     1.80, 0.65, 0.04, 35.5,
     {-20.4, 0.14, 4.96, 6.61, 8.48}, -24.9,
     0.80, 4.08, 75.0, 1.00,
     {5.00, 14.0, 0}, {0.40, 0.25, 0}}}},
};

typedef struct {
  int frames;  // left to sound, or 0 when free
  int at;      // frames since it started
  int contact_at[BARE_CONTACTS + 1];
  double contact[BARE_CONTACTS + 1];
  // The slap: its burst's and tail's drive, decaying, and the envelope
  // rising towards them; its bands.
  double burst, burst_decay, tail, tail_decay, tail_amount, slap, k_att;
  Svf band[BARE_BANDS];
  double band_gain[BARE_BANDS];
  // The floor: the push's drive, decaying, and the push rising towards it,
  // roughened by lowpassed noise; its modes.
  double push_drive, push_decay, push, k_push, rough, k_rough;
  double floor_tail, floor_tail_decay, floor_tail_amount;
  bool noisy;  // the Bare Feet's floor, noise, rather than ringing
  Svf rumble, mode[BARE_MODES], thud;
  double mode_gain[BARE_MODES], thud_gain;
} BareVoice;

static BareVoice bare_voices[BARE_VOICES];

static double bare_mix(double a, double b, double u, bool log_scale) {
  if (log_scale) return exp(log(a) + (log(b) - log(a)) * u);
  return a + (b - a) * u;
}

// How loud a group of bands or modes is, all together, dB.
static double bare_sum_db(const double* db, int n) {
  double power = 0;
  for (int k = 0; k < n; k++) power += pow(10, db[k] / 10);
  return 10 * log10(power);
}

// The floor all together, its modes or bands and the thud, dB.
static double bare_floor_db(const BareTake* t) {
  double db[BARE_MODES + 1];
  memcpy(db, t->mode, sizeof(t->mode));
  db[BARE_MODES] = t->thud;
  return bare_sum_db(db, BARE_MODES + 1);
}

// A level, dB, between two takes' or past them, each first no more than
// BARE_FADE_DB under the loudest of its group (`a_most`, `b_most`): a part
// one has and the other hasn't so fades across, rather than dipping out of
// both halfway.
static double bare_level(double a, double a_most, double b, double b_most,
                         double u) {
  return bare_mix(fmax(a, a_most - BARE_FADE_DB),
                  fmax(b, b_most - BARE_FADE_DB), u, false);
}

static double bare_most(const double* db, int n) {
  double most = db[0];
  for (int k = 1; k < n; k++) most = fmax(most, db[k]);
  return most;
}

// The take `force` falls on, between the two it's between, or past the
// ends carrying on the way the softest to the hardest go.
static void bare_take(int kind, double force, BareTake* t) {
  const BareSound* s = &BARE_TAKES[kind - FEET_BARE_KICK];
  const BareTake* softest = &s->take[0];
  const BareTake* hardest = &s->take[s->n - 1];
  const BareTake *a = softest, *b = hardest;
  double u;
  if (force < softest->force || force > hardest->force) {
    u = (force - a->force) / (b->force - a->force);
    u = u < 0 ? BARE_BEYOND * u : 1 + BARE_BEYOND * (u - 1);
  } else {
    int i = 0;
    while (i + 2 < s->n && force > s->take[i + 1].force) i++;
    a = &s->take[i];
    b = &s->take[i + 1];
    u = (force - a->force) / (b->force - a->force);
  }
  double a_slap = bare_most(a->band, BARE_BANDS);
  double b_slap = bare_most(b->band, BARE_BANDS);
  double a_floor = fmax(bare_most(a->mode, BARE_MODES), a->thud);
  double b_floor = fmax(bare_most(b->mode, BARE_MODES), b->thud);
  for (int k = 0; k < BARE_BANDS; k++) {
    t->band[k] = bare_level(a->band[k], a_slap, b->band[k], b_slap, u);
  }
  for (int k = 0; k < BARE_MODES; k++) {
    t->mode[k] = bare_level(a->mode[k], a_floor, b->mode[k], b_floor, u);
  }
  t->thud = bare_level(a->thud, a_floor, b->thud, b_floor, u);
  // Past the hardest, the slap and the floor each no more than so much
  // louder, and past the softest, at least as much quieter.
  const BareTake* end = force < softest->force ? softest : hardest;
  double most = force < softest->force
    ? -BARE_SOFTER_DB * (softest->force - force)
    : BARE_LOUDER_DB * (force - hardest->force);
  if (force < softest->force || force > hardest->force) {
    double over = bare_sum_db(t->band, BARE_BANDS) -
      bare_sum_db(end->band, BARE_BANDS) - most;
    for (int k = 0; over > 0 && k < BARE_BANDS; k++) t->band[k] -= over;
    over = bare_floor_db(t) - bare_floor_db(end) - most;
    for (int k = 0; over > 0 && k < BARE_MODES; k++) t->mode[k] -= over;
    if (over > 0) t->thud -= over;
  }
  // How quickly it comes and goes, though, only as far as the softest: any
  // quicker would ring the floor's upper modes harder, and be louder for
  // it.  And on the Bare Feet no further than the hardest either, where
  // their snare's slap, ever shorter, would come to nothing.
  double ut = fmax(0, u);
  if (kind < FEET_HAND_KICK) ut = fmin(1, ut);
  t->s_att = bare_mix(a->s_att, b->s_att, ut, true);
  t->s_burst = bare_mix(a->s_burst, b->s_burst, ut, true);
  t->s_tail = fmax(0, bare_mix(a->s_tail, b->s_tail, ut, false));
  t->s_tail_ms = bare_mix(a->s_tail_ms, b->s_tail_ms, ut, true);
  t->f_att = bare_mix(a->f_att, b->f_att, ut, true);
  t->f_push = bare_mix(a->f_push, b->f_push, ut, true);
  t->f_ring = fmin(90, bare_mix(a->f_ring, b->f_ring, ut, true));
  t->f_tune = fmin(1.2, fmax(0.8, bare_mix(a->f_tune, b->f_tune, ut, false)));
  t->f_tail = fmax(0, bare_mix(a->f_tail, b->f_tail, ut, false));
  for (int k = 0; k < BARE_CONTACTS; k++) {
    t->at_ms[k] = fmax(0, bare_mix(a->at_ms[k], b->at_ms[k], u, false));
    t->contact[k] = fmin(1, fmax(0, bare_mix(a->contact[k], b->contact[k],
                                             u, false)));
  }
}

static double bare_db(double db) {
  return pow(10, db / 20);
}

static void bare_start(const FeetStep* step, double sample_rate) {
  BareVoice* v = &bare_voices[0];
  for (int i = 0; i < BARE_VOICES; i++) {
    if (bare_voices[i].frames < v->frames) v = &bare_voices[i];
  }
  memset(v, 0, sizeof(*v));
  double force = fmin(BARE_FORCE_MAX, fmax(0, step->hard)) +
    BARE_FORCE_VARY * breath_noise();
  BareTake t;
  bare_take(step->kind, force, &t);
  double level = BARE_LEVEL * step->level * feet_vary(BARE_LEVEL_VARY) *
    bare_db(BARE_TAKES[step->kind - FEET_BARE_KICK].trim);
  double late = step->on_grid ? FEET_LATE_MS * (breath_noise() + 1) / 2 : 0;
  v->contact_at[0] = (int)(sample_rate * late / 1000);
  v->contact[0] = 1;
  double last_ms = 0;
  for (int k = 0; k < BARE_CONTACTS; k++) {
    double ms = t.contact[k] > 0
      ? fmax(0.5, t.at_ms[k] * feet_vary(FEET_VARY) +
             BARE_JITTER_MS * breath_noise())
      : 0;
    v->contact_at[k + 1] = (int)(sample_rate * (late + ms) / 1000);
    v->contact[k + 1] = t.contact[k];
    last_ms = fmax(last_ms, ms);
  }
  v->k_att = feet_k(1000 / (2 * M_PI * t.s_att), sample_rate);
  v->burst_decay = feet_decay(t.s_burst, sample_rate);
  v->tail_decay = feet_decay(t.s_tail_ms, sample_rate);
  v->tail_amount = t.s_tail;
  for (int k = 0; k < BARE_BANDS; k++) {
    svf_set(&v->band[k], BARE_BAND_HZ[k], BARE_BAND_Q, sample_rate);
    v->band_gain[k] = level * bare_db(t.band[k]);
  }
  v->k_push = feet_k(1000 / (2 * M_PI * t.f_att), sample_rate);
  v->push_decay = feet_decay(t.f_push, sample_rate);
  v->k_rough = feet_k(BARE_FLOOR_NOISE_HZ, sample_rate);
  svf_set(&v->rumble, BARE_RUMBLE_HZ, M_SQRT1_2, sample_rate);
  v->noisy = step->kind < FEET_HAND_KICK;
  double tune = t.f_tune * feet_vary(BARE_TUNE_VARY);
  for (int k = 0; k < BARE_MODES; k++) {
    if (v->noisy) {
      // Broad bands of noise, as loud as the push and its tail.
      svf_set(&v->mode[k], BARE_FLOOR_HZ[k], BARE_FLOOR_Q, sample_rate);
    } else {
      // Ringing for f_ring: a Q of pi f tau.
      double hz = BARE_MODE_HZ[k] * tune;
      svf_set(&v->mode[k], hz, M_PI * hz * t.f_ring / 1000, sample_rate);
    }
    v->mode_gain[k] = level * bare_db(t.mode[k]);
  }
  if (v->noisy) {
    v->floor_tail_decay = feet_decay(t.f_ring, sample_rate);
    v->floor_tail_amount = t.f_tail;
  }
  svf_set(&v->thud, BARE_THUD_HZ, M_SQRT1_2, sample_rate);
  v->thud_gain = level * bare_db(t.thud);
  v->frames = (int)(sample_rate * ((late + last_ms) / 1000 +
                                   7 * fmax(t.f_ring, t.s_tail_ms) / 1000));
}

static void play_bare(float* left, float* right, int len,
                      double sample_rate) {
  for (int n = 0; n < BARE_VOICES; n++) {
    BareVoice* v = &bare_voices[n];
    if (!v->frames) continue;
    int run = len < v->frames ? len : v->frames;
    for (int i = 0; i < run; i++, v->at++) {
      for (int m = 0; m <= BARE_CONTACTS; m++) {
        if (v->at != v->contact_at[m] || !v->contact[m]) continue;
        v->burst += v->contact[m];
        v->tail += v->contact[m];
        v->push_drive += v->contact[m];
        v->floor_tail += v->contact[m];
      }
      double x = breath_noise();
      // The slap: noise, rising quickly to the burst and its tail.
      v->slap += (v->burst + v->tail_amount * v->tail - v->slap) * v->k_att;
      double slap = x * v->slap;
      double y = 0;
      for (int k = 0; k < BARE_BANDS; k++) {
        y += v->band_gain[k] * svf_bandpass(&v->band[k], slap);
      }
      // The floor: the push, a little rough, ringing its modes -- or for
      // the Bare Feet, the push and the room after it, as loud as noise.
      v->push += (v->push_drive + v->floor_tail_amount * v->floor_tail -
                  v->push) * v->k_push;
      v->rough += (breath_noise() - v->rough) * v->k_rough;
      double push = v->push * (1 + BARE_FLOOR_NOISE * v->rough);
      push -= svf_lowpass(&v->rumble, push);  // nothing the floor can't ring
      double floor = v->noisy ? breath_noise() * v->push : push;
      for (int k = 0; k < BARE_MODES; k++) {
        y += v->mode_gain[k] * svf_bandpass(&v->mode[k], floor);
      }
      y += v->thud_gain * svf_lowpass(&v->thud, push);
      v->burst *= v->burst_decay;
      v->tail *= v->tail_decay;
      v->push_drive *= v->push_decay;
      v->floor_tail *= v->floor_tail_decay;
      left[i] += (float)y;
      right[i] += (float)y;
    }
    v->frames -= run;
  }
}

static void play_feet(float* left, float* right, int len,
                      double sample_rate) {
  unsigned w = atomic_load_explicit(&feet_written, memory_order_acquire);
  unsigned r = atomic_load_explicit(&feet_read, memory_order_relaxed);
  for (; r != w; r++) {
    const FeetStep* step = &feet_ring[r % FEET_RING];
    if (step->kind >= FEET_BARE_KICK) bare_start(step, sample_rate);
    else feet_start(step, sample_rate);
  }
  atomic_store_explicit(&feet_read, r, memory_order_release);
  play_bare(left, right, len, sample_rate);
  for (int n = 0; n < FEET_VOICES; n++) {
    FeetVoice* v = &feet_voices[n];
    if (!v->frames) continue;
    int run = len < v->frames ? len : v->frames;
    for (int i = 0; i < run; i++, v->at++) {
      for (int m = 0; m < FEET_IMPACTS; m++) {
        if (v->at != v->impact_at[m]) continue;
        v->click += v->impact_click[m];
        v->body += v->impact_body[m];
        v->low_drive += v->impact_low[m];
        v->tail += v->impact_tail[m];
      }
      double x = breath_noise();
      // The click: highpassed twice, and the very top taken off.
      double c = x * v->click;
      v->c1 += (c - v->c1) * v->k_click_hp;
      c -= v->c1;
      v->c2 += (c - v->c2) * v->k_click_hp;
      c -= v->c2;
      v->c3 += (c - v->c3) * v->k_click_lp;
      // The body: 1.5kHz and down, less 400Hz and down.
      double b = x * v->body;
      v->b1 += (b - v->b1) * v->k_body_hi;
      v->b2 += (v->b1 - v->b2) * v->k_body_hi;
      v->b3 += (b - v->b3) * v->k_body_lo;
      v->b4 += (v->b3 - v->b4) * v->k_body_lo;
      // The low: swelling after each hit, 180Hz and down, less 35Hz.
      v->low += (v->low_drive - v->low) * v->low_swell;
      double l = x * v->low;
      v->l1 += (l - v->l1) * v->k_low;
      v->l2 += (v->l1 - v->l2) * v->k_low;
      v->l3 += (v->l2 - v->l3) * v->k_sub;
      // The room, after.
      double t = x * v->tail;
      v->t1 += (t - v->t1) * v->k_tail;
      v->t2 += (v->t1 - v->t2) * v->k_tail;
      double y = v->c3 + (v->b2 - v->b4) + 2 * (v->l2 - v->l3) + v->t2;
      if (v->boom) {
        // The box's boom under it, then the EQ: what's under the shelf
        // brought up, the honk taken out, and the rumble under it all.
        y += v->boom * svf_bandpass(&v->box, y);
        y += (v->shelf - 1) * svf_lowpass(&v->shelf_split, y) -
             v->honk_cut * svf_bandpass(&v->honk, y);
        y -= svf_lowpass(&v->rumble, y);
      }
      v->click *= v->click_decay;
      v->body *= v->body_decay;
      v->low_drive *= v->low_decay;
      v->tail *= v->tail_decay;
      left[i] += (float)y;
      right[i] += (float)y;
    }
    v->frames -= run;
  }
}

#endif
