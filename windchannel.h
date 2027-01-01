#ifndef JML_WINDCHANNEL_H
#define JML_WINDCHANNEL_H

// ---------------------------------------------------------------------------
// The Wind's instruments as voices for the jaw harp
//
// The Wind itself (play_wind in macapi.h) is the piano's upper keys and the
// breath.  This is the same instruments (wind.h) played the way fluidsynth's
// are, by what's sent to a channel: a voice in WIND_BANK is WIND_VOICES'
// entry of that number (and WIND_BLOWN more, below), notes on and off are its keys, CC7 is its volume, and
// CC11, which on the jaw harp is the breath or PULSE's swell, and the fade
// with it, is how hard it's blown.  So it's brighter as well as louder the
// harder you blow, and everything that works on the jaw harp's other voices
// -- PULSE, CHORD, its octave, shift for another voice along with it, TB --
// works on these without knowing about them.
//
// Each strike is tongued, as the other voices' are struck again: the note
// before is stopped for WIND_CHANNEL_GAP_MS first.  How hard isn't the
// velocity, which on the jaw harp is always all of it and would be an accent
// every time.
//
// WIND_BLOWN more is the same instrument, but played by the Wind's rules
// (jammermidilib.h's jawharp_blown): a note is as hard as its velocity, and
// slurred from the one before unless CC_TONGUED says otherwise.
//
// Included by macapi.h.  The sound goes in the channel's own buffer, before
// anything's done to it, so it's mixed as the channel is.
// ---------------------------------------------------------------------------

#include "wind.h"

#define WIND_CHANNEL_NOTES 3      // a chord's
#define WIND_CHANNEL_VELOCITY 80
#define WIND_CHANNEL_GAP_MS 8.0
// Its level with CC7 all the way up, over wind.h's own.
#define WIND_CHANNEL_LEVEL 3.0

// What's been sent, for each of the jaw harp's layers.  A note is packed as
// the note plus 1, or 0 once it's let go; its velocity; whether it's tongued;
// and its strike's number, so that the same note again is seen to be another.
typedef struct {
  _Atomic int voice;              // the program plus 1, or 0 for none
  _Atomic int volume, expression; // CC7 and CC11
  _Atomic unsigned notes[WIND_CHANNEL_NOTES];
  bool tongued;                   // CC_TONGUED; not the audio thread's
} WindChannel;
#define WIND_NOTE_TONGUED (1u << 15)
#define WIND_NOTE_STRIKE_SHIFT 16
static WindChannel wind_channels[MAX_VOICES] = {
  [0 ... MAX_VOICES - 1] = {.volume = 100, .expression = 127},
};

// The jaw harp's channel's, or its layers', or NULL for any other channel.
static WindChannel* wind_channel(int channel) {
  if (channel < 0 || channel % SYNTH_CHANNELS != ENDPOINT_JAWHARP ||
      channel / SYNTH_CHANNELS >= MAX_VOICES) {
    return NULL;
  }
  return &wind_channels[channel / SYNTH_CHANNELS];
}

static void wind_channel_note_off(WindChannel* wc, int note) {  // -1: all
  for (int i = 0; i < WIND_CHANNEL_NOTES; i++) {
    unsigned was = atomic_load(&wc->notes[i]);
    if (note < 0 || (int)(was & 0xff) == note + 1) {
      atomic_store(&wc->notes[i], was & ~0xffu);
    }
  }
}

// Put a channel on one of the Wind's voices, by its program, or with -1 back on fluidsynth's.
static void wind_channel_voice(int channel, int voice) {
  WindChannel* wc = wind_channel(channel);
  if (!wc) return;
  wind_channel_note_off(wc, -1);
  bool ok = voice >= 0 && voice % WIND_BLOWN < N_WIND_VOICES;
  atomic_store(&wc->voice, ok ? voice + 1 : 0);
}

// The name of the voice a channel's on, or NULL if it isn't one of these.
static const char* wind_channel_name(int channel) {
  WindChannel* wc = wind_channel(channel);
  int voice = wc ? atomic_load(&wc->voice) : 0;
  return voice ? WIND_VOICES[(voice - 1) % WIND_BLOWN].name : NULL;
}

// A note on or off: true if it was for one of these, and not fluidsynth.
static bool wind_channel_note(int channel, int note, int velocity, bool on) {
  WindChannel* wc = wind_channel(channel);
  if (!wc || !atomic_load(&wc->voice)) return false;
  wind_channel_note_off(wc, note);
  if (!on) return true;
  int slot = 0;  // with them all going, the first's taken
  for (int i = WIND_CHANNEL_NOTES - 1; i >= 0; i--) {
    if (!(atomic_load(&wc->notes[i]) & 0xff)) slot = i;
  }
  bool blown = atomic_load(&wc->voice) - 1 >= WIND_BLOWN;
  if (!blown) velocity = WIND_CHANNEL_VELOCITY;
  unsigned strike =
    (atomic_load(&wc->notes[slot]) >> WIND_NOTE_STRIKE_SHIFT) + 1;
  atomic_store(&wc->notes[slot], strike << WIND_NOTE_STRIKE_SHIFT |
               (!blown || wc->tongued ? WIND_NOTE_TONGUED : 0) |
               (unsigned)velocity << 8 | (unsigned)(note + 1));
  return true;
}

// A controller.  These are kept whatever voice it's on, for when it's one of
// these.
static void wind_channel_cc(int channel, int cc, int value) {
  WindChannel* wc = wind_channel(channel);
  if (!wc) return;
  if (cc == CC_07) atomic_store(&wc->volume, value);
  if (cc == CC_11) atomic_store(&wc->expression, value);
  if (cc == CC_TONGUED) wc->tongued = value >= 64;
  if (cc == 123) wind_channel_note_off(wc, -1);
}

// Audio thread: n frames of them all, added to the jaw harp's buffer.
static void render_wind_channels(float* out, int n, double sample_rate) {
  static struct {
    Wind wind[WIND_CHANNEL_NOTES];
    unsigned strike[WIND_CHANNEL_NOTES];
    int gap[WIND_CHANNEL_NOTES];  // samples of it left
    bool letting_go[WIND_CHANNEL_NOTES];
    int voice;                    // the program, kept to end its notes on
    float gain;
  } playing[MAX_VOICES];
  static float buf[SYNTH_CHUNK_FRAMES];
  static float sum[SYNTH_CHUNK_FRAMES];
  for (int layer = 0; layer < MAX_VOICES; layer++) {
    WindChannel* wc = &wind_channels[layer];
    int voice = atomic_load_explicit(&wc->voice, memory_order_relaxed);
    if (voice) playing[layer].voice = voice - 1;
    int program = playing[layer].voice;
    voice = program % WIND_BLOWN;
    double breath = breath_blown(
      atomic_load_explicit(&wc->expression, memory_order_relaxed));
    memset(sum, 0, (size_t)n * sizeof(float));
    for (int k = 0; k < WIND_CHANNEL_NOTES; k++) {
      Wind* w = &playing[layer].wind[k];
      if (!w->started) {
        wind_render(w, buf, 0, sample_rate, 0, 0, -1, 0);
        // So that they don't all waver together.
        w->rng += 0x9e3779b9u * (unsigned)(layer * WIND_CHANNEL_NOTES + k + 1);
      }
      unsigned packed = atomic_load(&wc->notes[k]);
      int note = (int)(packed & 0xff) - 1;
      int velocity = packed >> 8 & 0x7f;
      unsigned strike = packed >> WIND_NOTE_STRIKE_SHIFT;
      if (strike != playing[layer].strike[k]) {
        playing[layer].strike[k] = strike;
        playing[layer].gap[k] = w->held && (packed & WIND_NOTE_TONGUED)
          ? (int)(sample_rate * WIND_CHANNEL_GAP_MS / 1000) : 0;
      }
      // A change of note is the old one let go and then the new one struck,
      // and a block can start between the two.  So that it's still a slur, one
      // that's let go is held for one block more.
      bool let_go = note < 0 && w->held && program >= WIND_BLOWN;
      if (let_go && !playing[layer].letting_go[k]) note = w->note;
      else let_go = false;
      playing[layer].letting_go[k] = let_go;
      int gap = playing[layer].gap[k] < n ? playing[layer].gap[k] : n;
      playing[layer].gap[k] -= gap;
      if (gap) {
        wind_render(w, buf, gap, sample_rate, voice, breath, -1, velocity);
      }
      if (gap < n) {
        wind_render(w, buf + gap, n - gap, sample_rate, voice, breath, note,
                    velocity);
      }
      for (int i = 0; i < n; i++) sum[i] += buf[i];
    }
    // CC7 as fluidsynth has it: 40dB a decade.
    double volume = atomic_load_explicit(&wc->volume, memory_order_relaxed) /
      127.0;
    float gain = (float)(WIND_CHANNEL_LEVEL * volume * volume);
    for (int i = 0; i < n; i++) {
      playing[layer].gain += 0.002f * (gain - playing[layer].gain);
      out[i] += playing[layer].gain * sum[i];
    }
  }
}

#endif
