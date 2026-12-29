#ifndef JML_BREATHPERC_H
#define JML_BREATHPERC_H

// Part of macapi.h, which includes this where it used to be written out, so
// it has that file's includes and everything above it there.

// ---------------------------------------------------------------------------
// Breath instruments
//
// The Breath Gate's percussion voices (S, D and F with it selected): played
// by moving the breath rather than by how hard it is, so holding it steady is
// silence and every sound is set off by a movement.
// Their own sound rather than fluidsynth's, like the whistle, and summed in
// after the sweeps and Kick Duck, so neither touches them.
//
//   Guiro         a stick over ridges: every 40th of the breath's range the
//                 breath moves, one click, a tick of noise ringing through
//                 three wooden resonances.  Slow is a ratchet and fast a zip.
//   Washboard     the same, over finer ridges, with a thimble on metal:
//                 longer, higher, inharmonic rings.
//   Guira         the same, a wire brush over a punched metal cylinder: each
//                 ridge a "tsch" of many tines.
//
// All follow the breath through a little slack, BREATH_BACKLASH, so the
// controller wavering by a step while it's held doesn't rattle or click.
// Switched off, what's ringing rings out.
// ---------------------------------------------------------------------------

#define BREATH_BACKLASH 0.012     // of the breath's range: about 1.3 steps
#define BREATH_PLAY_SMOOTH_MS 3   // the controller's steps, smoothed
#define BREATH_PLAY_TAIL_MS 400   // rung out for this long after it's off

#define GUIRO_LEVEL 0.2
#define WASHBOARD_LEVEL 0.25
#define GUIRA_LEVEL 0.08

#include "svf.h"   // the filters: Svf, svf_set, svf_bandpass, svf_lowpass

static uint32_t breath_noise_state = 22222;

// White noise, -1 to 1.
static double breath_noise(void) {
  uint32_t x = breath_noise_state;
  x ^= x << 13;
  x ^= x >> 17;
  x ^= x << 5;
  breath_noise_state = x;
  return (double)x / 2147483648.0 - 1;
}

// Following the breath: the audio thread's own, one per instrument.
typedef struct {
  bool live;
  int tail;             // frames left to ring out once it's off
  double level;         // the breath, smoothed
  double stick;         // where it's got to, through the slack
} BreathPlayer;

// Start or keep going, or ring out and stop.  True if it has anything to do.
// Starting afresh clears `state` too, `size` bytes of it.
static bool breath_player_run(BreathPlayer* p, bool wanted, void* state,
                              size_t size, double sample_rate, int len) {
  if (wanted) {
    if (!p->live) {
      memset(p, 0, sizeof(*p));
      memset(state, 0, size);
      p->live = true;
    }
    p->tail = (int)(sample_rate * BREATH_PLAY_TAIL_MS / 1000);
    return true;
  }
  if (!p->live) return false;
  p->tail -= len;
  if (p->tail <= 0) p->live = false;
  return p->live;
}

// How far the breath has moved this frame, through the slack.
static double breath_player_move(BreathPlayer* p, double blown, double k) {
  p->level += (blown - p->level) * k;
  double was = p->stick;
  if (p->level > p->stick + BREATH_BACKLASH) {
    p->stick = p->level - BREATH_BACKLASH;
  } else if (p->level < p->stick - BREATH_BACKLASH) {
    p->stick = p->level + BREATH_BACKLASH;
  }
  return p->stick - was;
}

// The guiro and washboard: a stick, or a thimble, over ridges.
#define SCRAPER_RINGS 4
typedef struct {
  int ridges;
  double tick_ms;               // how long a click's strike lasts
  double hz[SCRAPER_RINGS], q[SCRAPER_RINGS], mix[SCRAPER_RINGS];
  double level;
} ScraperSound;

static const ScraperSound GUIRO_SOUND = {
  40, 0.4, {1300, 2300, 3900, 0}, {6, 10, 8, 1}, {0.6, 1, 0.7, 0},
  GUIRO_LEVEL,
};
static const ScraperSound WASHBOARD_SOUND = {
  60, 0.25, {3100, 4700, 6900, 9300}, {25, 30, 30, 25}, {0.8, 1, 0.8, 0.5},
  WASHBOARD_LEVEL,
};
static const ScraperSound GUIRA_SOUND = {
  50, 1.5, {4200, 6100, 8300, 11000}, {12, 14, 12, 10}, {0.7, 1, 0.8, 0.6},
  GUIRA_LEVEL,
};

typedef struct {
  double travel;  // since the last ridge
  double strike;
  Svf rings[SCRAPER_RINGS];
} Scraper;

static BreathPlayer guiro_player, washboard_player, guira_player;
static Scraper guiro, washboard, guira;

static void play_scraper(Scraper* s, BreathPlayer* p, const ScraperSound* sound,
                         float* left, float* right, int len, bool playing,
                         double blown, double sample_rate) {
  double k = 1 - exp(-1 / (sample_rate * BREATH_PLAY_SMOOTH_MS / 1000));
  for (int r = 0; r < SCRAPER_RINGS; r++) {
    svf_set(&s->rings[r], sound->hz[r] ? sound->hz[r] : 1000,
                 sound->q[r], sample_rate);
  }
  double ridge = 1.0 / sound->ridges;
  double strike_decay = exp(-1 / (sample_rate * sound->tick_ms / 1000));
  for (int i = 0; i < len; i++) {
    double moved = breath_player_move(p, playing ? blown : 0, k);
    if (playing) s->travel += fabs(moved);
    if (s->travel >= ridge) {
      // A ridge crossed.  A fast scrape can cross a few in one frame; they'd
      // land together, so it's one click and the rest let go.
      s->travel = fmod(s->travel, ridge);
      // The down stroke, the breath falling, a little softer.
      s->strike = moved > 0 ? 1 : 0.75;
    }
    double x = breath_noise() * s->strike;
    s->strike *= strike_decay;
    double y = 0;
    for (int r = 0; r < SCRAPER_RINGS; r++) {
      if (sound->mix[r]) y += sound->mix[r] * svf_bandpass(&s->rings[r], x);
    }
    left[i] += (float)(y * sound->level);
    right[i] += (float)(y * sound->level);
  }
}

// The Brushes' stir: brushes circling on a snare head without letting up,
// the jazz drummer's stirring the soup, as fast as you're blowing.  Just past
// the gate it's a slow, soft stir; blown up to BRUSH_FULL, a quick hard
// scrub, and it holds there.  Noise through the head's swish and the
// bristles' hiss, steady for a steady breath: the faster the stir, the
// louder and brighter, and the grittier, the wires catching on the head's
// coating more often.  It drifts a little from side to side as it circles,
// BRUSH_SLOW_HZ to BRUSH_FAST_HZ times a second, and lifts off the head when
// the breath shuts the gate, over BRUSH_LIFT_MS.
#define BRUSH_FULL 0.75   // of the breath's range
#define BRUSH_SLOW_HZ 0.6
#define BRUSH_FAST_HZ 3.0
#define BRUSH_PACE_MS 40    // how quickly the stir speeds up and slows down
#define BRUSH_TOUCH_MS 15   // how quickly it's on the head
#define BRUSH_LIFT_MS 120   // and off it
#define BRUSH_GRIT_HZ 2500  // wires catching, a second, at full speed
#define BRUSH_GRIT_MS 0.12
#define BRUSH_PAN 0.2
// A moderate stir at about -52dB, by perceived loudness: under the Brush
// kit's slap, which is about -45dB.
#define BRUSH_LEVEL 0.015

typedef struct {
  bool down;        // on the head: the breath's past the gate
  double touch;     // 0-1, followed
  double pace;      // 0-1, how fast it's stirring, followed
  double phase;     // 0-1: once round
  double grit;      // a wire's catch, dying away
  Svf head, bristles, wires;
} BrushStir;

static BreathPlayer brush_player;
static BrushStir brush;

static void play_brush(float* left, float* right, int len, bool playing,
                       double blown, double sample_rate) {
  if (!playing || blown < BREATH_GATE_SHUT) {
    brush.down = false;
  } else if (blown > BREATH_GATE_OPEN) {
    brush.down = true;
  }
  double pace = (blown - BREATH_GATE_SHUT) / (BRUSH_FULL - BREATH_GATE_SHUT);
  pace = !brush.down ? brush.pace : pace < 0 ? 0 : pace > 1 ? 1 : pace;
  double touch = brush.down ? 1 : 0;
  double k_pace = 1 - exp(-1 / (sample_rate * BRUSH_PACE_MS / 1000));
  double k_touch = 1 - exp(-1 / (sample_rate *
    (touch > brush.touch ? BRUSH_TOUCH_MS : BRUSH_LIFT_MS) / 1000));
  double grit_decay = exp(-1 / (sample_rate * BRUSH_GRIT_MS / 1000));
  // Brighter as it speeds up: the head's band and the bristles' rise.
  svf_set(&brush.head, 2400 + 1200 * brush.pace, 0.7, sample_rate);
  svf_set(&brush.bristles, 5500 + 2500 * brush.pace, 1.2, sample_rate);
  svf_set(&brush.wires, 8500, 2.5, sample_rate);
  for (int i = 0; i < len; i++) {
    brush.pace += (pace - brush.pace) * k_pace;
    brush.touch += (touch - brush.touch) * k_touch;
    double hz = BRUSH_SLOW_HZ + (BRUSH_FAST_HZ - BRUSH_SLOW_HZ) * brush.pace;
    brush.phase = fmod(brush.phase + hz / sample_rate, 1);
    if ((breath_noise() + 1) / 2 < BRUSH_GRIT_HZ * brush.pace / sample_rate) {
      brush.grit = 0.5 + 0.5 * fabs(breath_noise());
    }
    double x = breath_noise();
    double y = 0.8 * svf_bandpass(&brush.head, x) +
               (0.2 + 0.5 * brush.pace) * svf_bandpass(&brush.bristles, x) +
               1.5 * svf_bandpass(&brush.wires, x * brush.grit);
    brush.grit *= grit_decay;
    // A slow stir's a whisper, not silence; faster, louder, to full.
    double level = BRUSH_LEVEL * brush.touch * (0.25 + 0.75 * brush.pace);
    double pan = BRUSH_PAN * cos(2 * M_PI * brush.phase);
    left[i] += (float)(y * level * (1 - pan));
    right[i] += (float)(y * level * (1 + pan));
  }
}

// The Tamb Shake: a tambourine jiggled in the hand, the forearm shaking it
// back and forth on the beat's grid -- 32nds, or six to a beat in jig time
// -- for as long as you blow.  Its jingles, TAMB_JINGLES little metal discs,
// each shake on their own: at each turn of the hand each is thrown against
// its pair a moment after the hand turns, its own moment, and bounces back
// a time or two, and loose as they are, they rattle between the turns too.
// Just past the gate only some of them touch, softly and loosely spread;
// blown harder, all of them, harder and closer together, bouncing more and
// rattling on, until by TAMB_FULL it's a rough, dense shake.  The stroke out
// a little harder than the stroke back.  Each jingle is noise through two
// bands of its own, around 5kHz and 11kHz, as a tambourine's is, and a
// faint ring, dying away over 50-90ms, and little under 3kHz.  On the pedals' grid while they're
// going, and from the start of the breath at 116 BPM when they aren't
// (audio_grid_beats).
#define TAMB_FULL 0.9
#define TAMB_JINGLES 12
#define TAMB_SPREAD_MS 30.0     // how long a turn's clashes take, gently
#define TAMB_TIGHT_MS 12.0      // and hard
#define TAMB_RATTLE_HZ 12.0     // each jingle, between the turns, blowing hard
#define TAMB_BACK 0.8           // the stroke back, against the stroke out
#define TAMB_LEVEL 0.11

typedef struct {
  Svf low, high;
  double ring_c1, ring_c2, ring_y1, ring_y2;
  double env, decay;    // how hard it's sounding, and how fast that goes
  double hit_at;        // seconds into the turn it strikes next, or -1
  double hit;           // how hard
} TambJingle;

typedef struct {
  bool open;
  bool made;            // the jingles' sizes picked
  uint64_t origin_ns;
  int64_t slot;         // the turn it's on
  double since_turn;    // seconds
  bool back;            // this turn's the stroke back
  double hard;          // 0-1, followed
  double below;         // what the high-pass takes off
  TambJingle jingles[TAMB_JINGLES];
} Tambourine;

static BreathPlayer tamb_player;
static Tambourine tamb;

static double tamb_random(void) {
  return (breath_noise() + 1) / 2;
}

// Each jingle its own size, and so its own colour and ring.
static void tamb_make(double sample_rate) {
  for (int j = 0; j < TAMB_JINGLES; j++) {
    TambJingle* g = &tamb.jingles[j];
    svf_set(&g->low, 4600 + 2000 * tamb_random(), 6, sample_rate);
    svf_set(&g->high, 10000 + 2500 * tamb_random(), 7, sample_rate);
    double decay_s = 0.05 + 0.04 * tamb_random();
    g->decay = exp(-1 / (sample_rate * decay_s));
    double w = 2 * M_PI * (6000 + 3000 * tamb_random()) / sample_rate;
    double r = exp(-1 / (sample_rate * decay_s * 0.7));
    g->ring_c1 = 2 * r * cos(w);
    g->ring_c2 = -r * r;
    g->hit_at = -1;
  }
  tamb.made = true;
}

// The turn of the hand: each jingle that's loose enough to be thrown this
// time, when, and how hard.
static void tamb_turn(void) {
  double spread = (TAMB_SPREAD_MS -
    (TAMB_SPREAD_MS - TAMB_TIGHT_MS) * tamb.hard) / 1000;
  for (int j = 0; j < TAMB_JINGLES; j++) {
    TambJingle* g = &tamb.jingles[j];
    if (tamb_random() > 0.35 + 0.65 * tamb.hard) {
      g->hit_at = -1;
      continue;
    }
    g->hit_at = spread * tamb_random() * tamb_random();
    g->hit = (0.03 + 0.97 * pow(tamb.hard, 1.4)) *
      (0.5 + 0.5 * tamb_random()) * (tamb.back ? TAMB_BACK : 1);
  }
}

static void tamb_strike(TambJingle* g, double strength, double sample_rate) {
  g->env += strength;
  g->ring_y1 += 0.15 * strength;
  // A bounce back off its pair, softer, more of them the harder it's
  // shaken; or, between the turns, the odd rattle.
  if (tamb_random() < 0.3 + 0.5 * tamb.hard && strength > 0.02) {
    g->hit_at = tamb.since_turn + 0.006 + 0.012 * tamb_random();
    g->hit = strength * (0.3 + 0.3 * tamb_random());
  } else {
    double rate = TAMB_RATTLE_HZ * tamb.hard * tamb.hard;
    g->hit_at = rate > 0 ? tamb.since_turn - log(tamb_random() + 1e-9) / rate
                         : -1;
    g->hit = (0.1 + 0.3 * tamb_random()) * strength;
  }
  (void)sample_rate;
}

static void play_tamb(float* left, float* right, int len, bool playing,
                      double blown, double sample_rate) {
  if (!tamb.made) tamb_make(sample_rate);
  if (!playing || blown < BREATH_GATE_SHUT) {
    if (tamb.open) {
      for (int j = 0; j < TAMB_JINGLES; j++) tamb.jingles[j].hit_at = -1;
    }
    tamb.open = false;
  } else if (!tamb.open && blown > BREATH_GATE_OPEN) {
    tamb.open = true;
    tamb.origin_ns = audio_block_ns;
    tamb.slot = -1;
  }
  double hard = (blown - BREATH_GATE_SHUT) / (TAMB_FULL - BREATH_GATE_SHUT);
  hard = hard < 0 ? 0 : hard > 1 ? 1 : hard;
  double k_hard = 1 - exp(-1 / (sample_rate * 0.02));
  double k_below = 1 - exp(-2 * M_PI * 3000 / sample_rate);
  int division =
    atomic_load_explicit(&audio_jig, memory_order_relaxed) ? 6 : 8;
  for (int i = 0; i < len; i++) {
    tamb.hard += (hard - tamb.hard) * k_hard;
    if (tamb.open) {
      uint64_t t = audio_block_ns + (uint64_t)(i * 1e9 / sample_rate);
      int64_t slot =
        (int64_t)floor(audio_grid_beats(t, tamb.origin_ns) * division);
      if (slot != tamb.slot) {
        // A turn of the hand, and the first as the breath starts.
        tamb.back = tamb.slot >= 0 && slot % 2;
        tamb.slot = slot;
        tamb.since_turn = 0;
        tamb_turn();
      }
    }
    double y = 0;
    for (int j = 0; j < TAMB_JINGLES; j++) {
      TambJingle* g = &tamb.jingles[j];
      if (g->hit_at >= 0 && tamb.since_turn >= g->hit_at) {
        g->hit_at = -1;
        tamb_strike(g, g->hit, sample_rate);
      }
      if (g->env < 1e-6 && fabs(g->ring_y1) < 1e-6) continue;
      double x = breath_noise() * g->env;
      g->env *= g->decay;
      double ring = g->ring_c1 * g->ring_y1 + g->ring_c2 * g->ring_y2;
      g->ring_y2 = g->ring_y1;
      g->ring_y1 = ring;
      y += svf_bandpass(&g->low, x) + svf_bandpass(&g->high, x) + ring;
    }
    tamb.since_turn += 1 / sample_rate;
    // Nothing much under 3kHz: the band's skirts, not the jingles.
    tamb.below += (y - tamb.below) * k_below;
    y -= tamb.below;
    left[i] += (float)(y * TAMB_LEVEL);
    right[i] += (float)(y * TAMB_LEVEL);
  }
}

#endif
