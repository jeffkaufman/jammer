#ifndef JML_MIXSOURCES_H
#define JML_MIXSOURCES_H

// What's on the stems, a thing at a time, each with a trim.
//
// A stem (macapi.h) is what a sound person wants a fader for, but "bass" is
// the foot basses, the piano's low notes and the whistle's, and "synths" is
// a dozen things.  Each of those is a source here, with a trim of its own on
// top of everything else that sets its level: 0dB as it comes, and whatever
// it's been moved to from there.  They're for getting the balance inside a
// stem right by ear, live, and then moving what was found into the levels
// the rig starts from (voices.h and the rest), and the trims back to 0.
//
// Playing into VSL Mixer, the link (vsllink.h) says what the sources are,
// and that mixer shows a fader for each: selecting Synths there shows what
// Synths is made of.  A fader moved there is a trim here, on the next block.
// Jammer is what remembers them (jammer-mac.m), and plays them wherever its
// output goes.
//
// A trim is the source's, whatever voice it's on: turned down because one
// voice was loud, it's still down on the next.  So each change is logged
// with the voice it was made on.
//
// Included by macapi.h, after the stems and the channels' routing.

// The endpoints first, as themselves; then the rest.  The kicks' channels,
// the Synth kit's pitched one too, are the Drum Kit's, and a drone's voice
// channels are the drone's.  The Breath Gate's endpoint isn't one: nothing
// plays on its channel, and its percussion is a source below.
//
// And groups, which nothing plays as: a group is a trim over the sources in
// it (source_parent), and somewhere to keep them out of the way.  The four
// drones are one, so the synths' stem is the Drones and nine other things
// rather than thirteen.
enum {
  MIX_GRID_HAT = N_ENDPOINTS,
  MIX_WHISTLE_BASS,    // the whistle's home-row voices: the bass's stem
  MIX_WHISTLE,         // and its others: the synths'
  MIX_VOCAL_FX,
  MIX_MANDOLIN,
  MIX_MANDO_VOICES,
  MIX_TALKBOX,         // what comes back from it, for an endpoint's TB
  MIX_MANDO_TALKBOX,   // and for the mandolin's
  MIX_BREATH_PERC,     // the Breath Gate's: its scrapers, Brushes, Tamb
                       // Shake and Noise Riser
  MIX_FEET,
  MIX_WIND,            // the Wind (wind.h)
  MIX_DRONES,          // a group: the drones and the pads
  N_SOURCES
};
_Static_assert(N_SOURCES <= VSL_LINK_SOURCES, "more sources than the link holds");

// What VSL Mixer shows, and what a trim is remembered under.  The
// endpoints' are keylayout.h's ENDPOINT_NAMES.
static const char* const SOURCE_NAMES[N_SOURCES] = {
  "Jawharp", "Drone Bass", "Drone Chord", "Foot Bass", "Arpeggiator", "Flex",
  "Low", "Upper", "Overlay", "Drum Kit", "Bounce Bass", "Skip Bass",
  "Pad Bass", "Pad Chord", "Breath Gate", "Keyboard",
  "Grid Hat", "Whistle Bass", "Whistle", "Vocal FX",
  "Mandolin", "Mandolin Voices", "Talkbox", "Mandolin Talkbox",
  "Breath Percussion", "Feet", "Wind", "Drones",
};

// The stem of a source that isn't shown or trimmed, since it plays nothing.
#define SOURCE_NO_STEM 255
// The parent of one that's in no group.
#define SOURCE_NO_PARENT 255

static int source_stem(int source) {
  if (source == ENDPOINT_BREATH) return SOURCE_NO_STEM;
  if (source < N_ENDPOINTS) return endpoint_stem(source);
  switch (source) {
  case MIX_GRID_HAT:
  case MIX_BREATH_PERC:
  case MIX_FEET:
    return BUS_DRUMS;
  case MIX_WHISTLE_BASS:
    return BUS_BASS;
  case MIX_MANDOLIN:
  case MIX_MANDO_TALKBOX:
    return BUS_MANDOLIN;
  }
  return BUS_SYNTHS;
}

// The group a source is in, or SOURCE_NO_PARENT.  A group isn't in one.
static int source_parent(int source) {
  switch (source) {
  case ENDPOINT_DRONE_BASS:
  case ENDPOINT_DRONE_CHORD:
  case ENDPOINT_DRONE_BASS_2:
  case ENDPOINT_DRONE_CHORD_2:
    return MIX_DRONES;
  }
  return SOURCE_NO_PARENT;
}

// The source a synth channel is part of.
static int channel_source(int channel) {
  if (channel == CHANNEL_HAT) return MIX_GRID_HAT;
  int endpoint = channel_route_endpoint(channel);
  return endpoint >= 0 && endpoint < N_ENDPOINTS ? endpoint : ENDPOINT_JAWHARP;
}

// A trim, in dB: up to SOURCE_TRIM_MAX_DB, and at SOURCE_TRIM_OFF_DB or
// under, off -- the bottom of a fader.
#define SOURCE_TRIM_MAX_DB 12.0f
#define SOURCE_TRIM_OFF_DB -100.0f

static float source_trim_clamp(float db) {
  if (!isfinite(db)) return 0;
  if (db <= SOURCE_TRIM_OFF_DB) return SOURCE_TRIM_OFF_DB;
  return db > SOURCE_TRIM_MAX_DB ? SOURCE_TRIM_MAX_DB : db;
}

// The trims as they are: jammer's own, which the audio thread plays, and
// keeps up with VSL Mixer's faders while it's playing there.
static _Atomic float source_trim_db[N_SOURCES];

// The audio thread's: each trim as a gain, where it's headed and where it
// has got to; that times its group's, which is what's played; and the
// loudest each source has been this block.
static float source_db_seen[N_SOURCES];
static float source_gain_to[N_SOURCES] = {[0 ... N_SOURCES - 1] = 1.0f};
static float source_gain_now[N_SOURCES] = {[0 ... N_SOURCES - 1] = 1.0f};
static float source_gain_played[N_SOURCES] = {[0 ... N_SOURCES - 1] = 1.0f};
static float source_peak_now[N_SOURCES];
// How long a trim takes to get most of the way to where a fader put it, so
// that dragging one doesn't crackle.
#define SOURCE_TRIM_SMOOTH_MS 10.0

// What to multiply a source by on its way onto its stem: its trim and its
// group's.  Audio thread.
static inline float source_gain(int source) {
  return source_gain_played[source];
}

// How loud a source got, before its trim.  Audio thread.
static inline void source_meter(int source, float peak) {
  if (peak > source_peak_now[source]) source_peak_now[source] = peak;
}

// Main thread: a trim, here and on VSL Mixer's fader.
__attribute__((unused))
static void set_source_trim(int source, double db) {
  if (source < 0 || source >= N_SOURCES) return;
  float trim = source_trim_clamp((float)db);
  atomic_store_explicit(&source_trim_db[source], trim, memory_order_relaxed);
  if (vsl_link) {
    atomic_store_explicit(&vsl_link->trim_db[source], trim,
                          memory_order_relaxed);
  }
}

// What there is and how it's trimmed, for VSL Mixer.  Main thread.
static void sources_publish(VslLink* link) {
  for (int s = 0; s < N_SOURCES; s++) {
    link->source_stem[s] = (uint8_t)source_stem(s);
    link->source_parent[s] = (uint8_t)source_parent(s);
    snprintf(link->source_name[s], VSL_SOURCE_NAME, "%s", SOURCE_NAMES[s]);
    atomic_store_explicit(
      &link->trim_db[s],
      atomic_load_explicit(&source_trim_db[s], memory_order_relaxed),
      memory_order_relaxed);
  }
  atomic_store_explicit(&link->n_sources, N_SOURCES, memory_order_release);
  atomic_fetch_add_explicit(&link->sources_seq, 1, memory_order_release);
}

// Beside a source's name there: the voice it's on, say.  Main thread.
__attribute__((unused))
static void source_publish_detail(int source, const char* detail) {
  if (!vsl_link || source < 0 || source >= N_SOURCES) return;
  if (strncmp(vsl_link->source_detail[source], detail,
              VSL_SOURCE_DETAIL - 1) == 0) {
    return;
  }
  snprintf(vsl_link->source_detail[source], VSL_SOURCE_DETAIL, "%s", detail);
  atomic_fetch_add_explicit(&vsl_link->sources_seq, 1, memory_order_release);
}

// Before a block is mixed: the trims, from VSL Mixer's faders if that's
// where this is playing, and each gain a step nearer its own.
static void sources_begin_block(int len, double sample_rate) {
  VslLink* link =
    atomic_load_explicit(&vsl_link_active, memory_order_acquire)
      ? vsl_link : NULL;
  float k = (float)(1 - exp(-len * 1000.0 /
                            (sample_rate * SOURCE_TRIM_SMOOTH_MS)));
  for (int s = 0; s < N_SOURCES; s++) {
    if (link) {
      atomic_store_explicit(
        &source_trim_db[s],
        source_trim_clamp(atomic_load_explicit(&link->trim_db[s],
                                               memory_order_relaxed)),
        memory_order_relaxed);
    }
    float db = atomic_load_explicit(&source_trim_db[s], memory_order_relaxed);
    if (db != source_db_seen[s]) {
      source_db_seen[s] = db;
      source_gain_to[s] =
        db <= SOURCE_TRIM_OFF_DB ? 0 : powf(10, db / 20);
    }
    if (source_gain_now[s] != source_gain_to[s]) {
      source_gain_now[s] += (source_gain_to[s] - source_gain_now[s]) * k;
      if (fabsf(source_gain_now[s] - source_gain_to[s]) < 1e-4f) {
        source_gain_now[s] = source_gain_to[s];
      }
    }
  }
  for (int s = 0; s < N_SOURCES; s++) {
    int parent = source_parent(s);
    source_gain_played[s] = parent == SOURCE_NO_PARENT
      ? source_gain_now[s] : source_gain_now[s] * source_gain_now[parent];
  }
}

// And after: how loud each was, for VSL Mixer's meters, which take the
// loudest since they last looked and put back 0.  A group's is the loudest
// of what's in it, each after its own trim.
static void sources_end_block(void) {
  VslLink* link =
    atomic_load_explicit(&vsl_link_active, memory_order_acquire)
      ? vsl_link : NULL;
  for (int s = 0; s < N_SOURCES; s++) {
    int parent = source_parent(s);
    if (parent != SOURCE_NO_PARENT) {
      source_meter(parent, source_peak_now[s] * source_gain_now[s]);
    }
  }
  for (int s = 0; s < N_SOURCES; s++) {
    if (link && source_peak_now[s] >
                  atomic_load_explicit(&link->source_peak[s],
                                       memory_order_relaxed)) {
      atomic_store_explicit(&link->source_peak[s], source_peak_now[s],
                            memory_order_relaxed);
    }
    source_peak_now[s] = 0;
  }
}

#endif
