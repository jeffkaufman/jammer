#ifndef JML_MAC_API_H
#define JML_MAC_API_H

// The platform underneath jammermidilib.h: send_midi(), choose_voice() and
// the rest.  libfluidsynth is linked directly and called in-process, so
// there's one app to launch and no MIDI routing to get wrong.

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <time.h>
#include <math.h>
#include <fluidsynth.h>
#include <stdatomic.h>

#include "common.h"
#include "vsllink.h"
#include "rigmode.h"

// The endpoint a channel belongs to: its own, for the endpoints, or the
// drone's, for a voice channel.
static int channel_endpoint(int channel) {
  static const int DRONES[] = {
    ENDPOINT_DRONE_BASS, ENDPOINT_DRONE_CHORD, ENDPOINT_DRONE_BASS_2,
    ENDPOINT_DRONE_CHORD_2, ENDPOINT_BREATH,
  };
  for (int i = 0; i < 5; i++) {
    int base = voice_channel_base(DRONES[i]);
    if (channel >= base && channel < base + VOICE_CHANNELS_PER_DRONE) {
      return DRONES[i];
    }
  }
  return channel;
}

int attempt(int result, char* errmsg) {
  if (result < 0) {
    perror("");
    die(errmsg);
  }
  return result;
}

// Rendering a recording (render.h) runs on a clock of its own, moved along
// as it goes, so everything that keeps time keeps the recording's.
static bool clock_simulated;
static uint64_t clock_simulated_ns;

uint64_t now() {
  if (clock_simulated) return clock_simulated_ns;
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (ts.tv_sec * 1000000000LL) + ts.tv_nsec;
}

// Which CoreAudio device to play through.  "default" follows the system
// output, which is usually the wrong thing for a live rig, so this picks the
// interface explicitly.
#define AUDIO_DEVICE_SETTING "audio.coreaudio.device"
char audio_device[256] = "default";

// Don't set audio.periods: setting it at all makes the CoreAudio driver open
// happily and then never ask us for a single sample -- no error, no sound --
// and it's device-dependent, so it can look fine on one output and be silent
// on the next.  Leave the buffering to fluidsynth unless told otherwise, and
// use audio_is_flowing() to catch it if an override misbehaves.

// Bumped by the render callback, so we can tell "device open" from "device
// actually playing".
static _Atomic uint64_t audio_frames_rendered = 0;

// Anything else that wants to be heard through jammer's output device, summed
// into fluidsynth's buffers after it has filled them.  This is how the whistle
// bass gets out without a second audio device -- see whistle.h.  NULL in the
// tools that include this header for the synth alone.
//
// Called on the audio thread, so whatever is behind it must not lock or
// allocate.
//
// `out` is the stems, BUS_BASS to BUS_DRUMS below, and `nout` N_STEMS:
// what's summed in goes onto the stem it belongs to, not a side of a device.
static void (*audio_mix_hook)(float** out, int nout, int len,
                              double sample_rate) = NULL;

// And one more after it, for what uses the block of input the first has
// taken: the mandolin (mandolin.h), and what comes back from the talkbox
// (talkbox.h).  Same rules, and the stems likewise.
static void (*audio_after_alt_hook)(float** out, int nout, int len) = NULL;

// ---------------------------------------------------------------------------
// The stems, and the talkbox
//
// Everything is mixed onto one of five stems, by what a sound person would
// want a fader for: the bass, the synths, the mandolin, the drums and the
// keys (endpoint_stem).  Into VSL Mixer, each is an
// input of its own (vsllink.h); on a device with enough outputs each has
// one, in that order.  On one with two they're folded to the pair the rig
// ran on for years: the bass and the synths on the left, and the rest --
// what the other musician's monitor wants -- on the right
// (stems_to_outputs).
//
// And the talkbox, on a device of its own (talkbox.h), mono: TB (F2) sends
// an endpoint there instead.  What comes back from the talkbox, through the
// microphone, is talkbox.h's.
//
// What's for the talkbox is mixed apart by the side it would have been on
// (common.h's endpoint_home_right), a bus each, so that each side's send to
// it can be set by ear on its own: the Audio Output menu's talkbox sends.
// Then the two together are handed to talkbox_out_hook, once a block, on the
// audio thread.
// ---------------------------------------------------------------------------

#define TALKBOX_BUS_FRAMES 8192  // the longest block mixed at once
#define MAX_TALKBOX_SEND 2.0
// The sends' sliders' middle, 1: where they had been set by ear on
// 2026-10-11.  talkbox_send_volume is the sliders'; talkbox_send what's
// applied.
#define TALKBOX_SEND_LEFT_UNITY 1.477
#define TALKBOX_SEND_RIGHT_UNITY 1.480

// The endpoints with TB on, a bit each, from jammermidilib.h's talkbox_hook.
static _Atomic unsigned audio_talkbox;
// What's for the talkbox, from the left's sounds and from the right's.
static float talkbox_bus[2][TALKBOX_BUS_FRAMES];
// And the two of them together, as sent.
static float talkbox_mix[TALKBOX_BUS_FRAMES];
static double talkbox_send_volume[2] = {1.0, 1.0};
static _Atomic float talkbox_send[2] = {(float)TALKBOX_SEND_LEFT_UNITY,
                                        (float)TALKBOX_SEND_RIGHT_UNITY};

// The talkbox's device, if one's open.  NULL in the tools.
static void (*talkbox_out_hook)(const float* mono, int len) = NULL;

static void talkbox_set(unsigned endpoints) {
  atomic_store_explicit(&audio_talkbox, endpoints, memory_order_relaxed);
}

static bool endpoint_to_talkbox(int endpoint) {
  return endpoint >= 0 && endpoint < N_ENDPOINTS &&
    (atomic_load_explicit(&audio_talkbox, memory_order_relaxed) &
     (1u << endpoint));
}

void set_talkbox_send(int right, double gain) {
  if (gain < 0) gain = 0;
  if (gain > MAX_TALKBOX_SEND) gain = MAX_TALKBOX_SEND;
  talkbox_send_volume[right != 0] = gain;
  double unity = right ? TALKBOX_SEND_RIGHT_UNITY : TALKBOX_SEND_LEFT_UNITY;
  atomic_store_explicit(&talkbox_send[right != 0], (float)(gain * unity),
                        memory_order_relaxed);
}

// Where the mix goes, a block at a time: the five stems, in the order of
// the outputs they have on a device with enough, and the talkbox's two buses.
enum { BUS_BASS, BUS_SYNTHS, BUS_MANDOLIN, BUS_DRUMS, BUS_KEYS,
       BUS_TALKBOX_LEFT, BUS_TALKBOX_RIGHT, N_BUSES };
#define N_STEMS BUS_TALKBOX_LEFT
static float stem_bus[N_STEMS][TALKBOX_BUS_FRAMES];

// The stem an endpoint's sound is on: the foot basses and the piano's low
// notes, the bass; the drum, the drums; the Keyboard, the keys; and
// everything else the synths --
// the bass drones too, which are pads more than they're bass.  The
// mandolin's has only the mandolin (mandolin.h).
static int endpoint_stem(int endpoint) {
  switch (endpoint) {
  case ENDPOINT_FOOTBASS:
  case ENDPOINT_FOOTBASS_2:
  case ENDPOINT_FOOTBASS_3:
  case ENDPOINT_LOW:
    return BUS_BASS;
  case ENDPOINT_DRUM:
    return BUS_DRUMS;
  case ENDPOINT_KEYBOARD:
    return BUS_KEYS;
  }
  return BUS_SYNTHS;
}

// What the synth is running at, which is also what any mixed-in engine has to
// run at.  Set before start_synth to ask for something other than fluidsynth's
// own default.
double synth_sample_rate = 44100;

// How big a block fluidsynth's driver asks for.  Read by the whistle, which
// has to keep at least one of these buffered to hand it -- see
// whistle_input_start.  Set here because this is the only place that knows.
// The largest seen since the driver was made, and started over with each new
// one: kept from a stretch on the system default's 512 after an interface was
// switched off and on, it would leave the microphone 9ms behind for good.
static _Atomic int audio_block_frames = 0;

// ---------------------------------------------------------------------------
// The breath
//
// The breath controller and which BREATH_FX_* are on (common.h), from
// jammermidilib.h's breath_hook, under jammer's lock.  Read on the audio
// thread by the sweep and the breath instruments below.
// ---------------------------------------------------------------------------

static _Atomic int audio_breath;
static _Atomic unsigned audio_breath_fx;
// The Breath Gate's -/+, from breath_gain_hook: its layers' level.
static _Atomic float audio_breath_gain = 1.0f;

static void breath_gain_set(double gain) {
  atomic_store_explicit(&audio_breath_gain, (float)gain, memory_order_relaxed);
}

static void breath_set(int breath, unsigned fx) {
  atomic_store_explicit(&audio_breath, breath, memory_order_relaxed);
  atomic_store_explicit(&audio_breath_fx, fx, memory_order_relaxed);
}

// The Wind, from jammermidilib.h's wind_hook, under jammer's lock: whether
// it's on, its voice, its note or -1 and how hard that was struck, its
// breath, which while it's on is nobody else's, and its -/+.  play_wind,
// below, is the audio thread's.
static _Atomic bool audio_wind_on;
static _Atomic int audio_wind_voice;
static _Atomic int audio_wind_note = -1;
static _Atomic int audio_wind_velocity;
static _Atomic int audio_wind_breath;
static _Atomic float audio_wind_gain = 1.0f;

static void wind_set(bool on, int voice, int note, int velocity, int breath,
                     double gain) {
  atomic_store_explicit(&audio_wind_voice, voice, memory_order_relaxed);
  atomic_store_explicit(&audio_wind_velocity, velocity,
                        memory_order_relaxed);
  atomic_store_explicit(&audio_wind_breath, breath, memory_order_relaxed);
  atomic_store_explicit(&audio_wind_gain, (float)gain, memory_order_relaxed);
  atomic_store_explicit(&audio_wind_note, note, memory_order_relaxed);
  atomic_store_explicit(&audio_wind_on, on, memory_order_relaxed);
}

// ---------------------------------------------------------------------------
// The music
//
// The bass note, the chord and the beat, from jammermidilib.h's music_hook
// every tick, for the Mac's own sounds that follow them: the trance gate, the
// Breath Gate's Tamb Shake, and the whistle's vocoder.
// ---------------------------------------------------------------------------

static _Atomic int audio_bass_note = 26;
static _Atomic int audio_chord_root = 26;
static _Atomic int audio_chord_third;
static _Atomic int audio_chord_fifth = 7;
static _Atomic uint64_t audio_beat_start_ns;
static _Atomic uint64_t audio_beat_ns;
static _Atomic bool audio_jig;
static _Atomic unsigned char audio_trance_gate[N_ENDPOINTS];
static _Atomic unsigned char audio_gate_steps[6];
static _Atomic int audio_n_gate_steps;

static void music_set(const MusicState* m) {
  atomic_store_explicit(&audio_bass_note, m->bass_note, memory_order_relaxed);
  atomic_store_explicit(&audio_chord_root, m->chord_root,
                        memory_order_relaxed);
  atomic_store_explicit(&audio_chord_third, m->chord_third,
                        memory_order_relaxed);
  atomic_store_explicit(&audio_chord_fifth, m->chord_fifth,
                        memory_order_relaxed);
  atomic_store_explicit(&audio_beat_start_ns, m->beat_start_ns,
                        memory_order_relaxed);
  atomic_store_explicit(&audio_beat_ns, m->beat_ns, memory_order_relaxed);
  atomic_store_explicit(&audio_jig, m->jig, memory_order_relaxed);
  for (int i = 0; i < m->n_gate_steps; i++) {
    atomic_store_explicit(&audio_gate_steps[i], m->gate_steps[i],
                          memory_order_relaxed);
  }
  atomic_store_explicit(&audio_n_gate_steps, m->n_gate_steps,
                        memory_order_relaxed);
  for (int i = 0; i < N_ENDPOINTS; i++) {
    atomic_store_explicit(&audio_trance_gate[i], m->trance_gate[i],
                          memory_order_relaxed);
  }
}

static double midi_hz(double note) {
  return 440 * pow(2, (note - 69) / 12);
}

// When the block being rendered starts, on now()'s clock.  MIDI that arrives
// now is heard at the start of the next block, so this is the clock the beat
// is on as far as what's rendered goes.
static uint64_t audio_block_ns;

// How far into the beat the last pedal hit started time t is, 0-1, or -1 if
// it's outside it: no tempo, or the feet have stopped.  For what has to stop
// when they do.
static double audio_beat_phase(uint64_t t) {
  uint64_t start = atomic_load_explicit(&audio_beat_start_ns,
                                        memory_order_relaxed);
  uint64_t beat = atomic_load_explicit(&audio_beat_ns, memory_order_relaxed);
  if (beat == 0 || start == 0 || t < start) return -1;
  double phase = (double)(t - start) / beat;
  return phase < 1 ? phase : -1;
}

// For what only goes as long as a breath does, and so can carry on at the
// pedals' tempo after they stop: beats since the pedals' last beat, if they
// kept time within the last couple, and otherwise since `origin` at 116 BPM.
#define AUDIO_DEFAULT_BEAT_NS (60 * 1000000000ULL / 116)
static double audio_grid_beats(uint64_t t, uint64_t origin) {
  uint64_t start = atomic_load_explicit(&audio_beat_start_ns,
                                        memory_order_relaxed);
  uint64_t beat = atomic_load_explicit(&audio_beat_ns, memory_order_relaxed);
  if (beat > 0 && start > 0 && t >= start && t - start < 2 * beat) {
    return (double)(t - start) / beat;
  }
  if (t < origin) return 0;
  return (double)(t - origin) / AUDIO_DEFAULT_BEAT_NS;
}

// ---------------------------------------------------------------------------
// The trance gate
//
// A drone with II or Q on (TRANCE_GATE_*, common.h) is chopped on the beat's
// grid: 8ths, 16ths, or the 1 . 3 4 of the two together -- and in jig time,
// where a beat is three 8ths, those three, six 16ths, or 1 . 3 4 . 6.  The
// grid is the foot bass's, lean and all, not an even one (publish_music), so
// the gate moves with the bass rather than against it.  Only inside the beat
// the last pedal hit started -- once the feet stop, the pad just holds, as a
// held note is allowed to.  Ramped over a couple of milliseconds so it
// doesn't click.
// ---------------------------------------------------------------------------

#define TRANCE_GATE_ATTACK_MS 2
#define TRANCE_GATE_RELEASE_MS 6

// `steps` are where the 16ths start, in 72nds of a beat, `n` of them.
static bool trance_gate_open(int pattern, double phase,
                             const unsigned char* steps, int n) {
  if (pattern == TRANCE_GATE_NONE || phase < 0 || n == 0) return true;
  double at = phase * 72;
  int step = 0;
  while (step + 1 < n && at >= steps[step + 1]) step++;
  double end = step + 1 < n ? steps[step + 1] : 72;
  double into = (at - steps[step]) / (end - steps[step]);
  switch (pattern) {
  case TRANCE_GATE_8THS:  return step % 2 == 0;
  case TRANCE_GATE_16THS: return into < 0.55;
  default:
    // 1 . 3 4, and in jig time 1 . 3 4 . 6
    return step % 3 != 1 && into < 0.7;
  }
}

// ---------------------------------------------------------------------------
// The synth's channels
//
// The synth renders each MIDI channel to a stereo pair of its own
// (start_synth), and the mix happens here, a channel at a time: the drum's
// level and the breath's on its kit, the trance gate on a drone, and each
// channel onto its bus -- its stem, or with TB on, the talkbox's.
//
// (Kick Duck was here too, on 5: each kick turned everything down but the
// kick, the foot basses and the arp, and brought it back up over the beat.
// It's why the kick has a channel of its own, CHANNEL_KICK.)
// ---------------------------------------------------------------------------

#define SYNTH_CHUNK_FRAMES 1024    // rendered this many at a time

// How much louder the drum's kit is for the breath, from jammermidilib.h's
// kit_gain_hook: its channels, the kicks' included, but not the Grid Hat's,
// which follows the breath its own way.  Smoothed, since the breath comes
// in steps.
static _Atomic float kit_gain_target = 1.0f;
static double kit_gain_now = 1;
#define KIT_GAIN_SMOOTH_MS 10

static void kit_gain_set(double gain) {
  atomic_store_explicit(&kit_gain_target, (float)gain, memory_order_relaxed);
}

// Everything the drum plays -- its kit, the kicks, the Grid Hat and the
// Feet -- on top of the global volume, the drum's -/+ and the rest.  Set by
// ear, on a slider in the Audio Output menu until the sources' trims
// (mixsources.h) and VSL Mixer's faders made that one too many: it was left
// at 1.6556.  Then 7dB up from there, by ear, for every kit but the Feet, the
// Claps and the Spoons, which take it back off in their trim
// (FEET_KITS_TRIM_DB): fluidsynth's attenuation can't go the other way.
#define DRUM_LEVEL 3.7064f

static void apply_kit_gain(float** bufs, int n, double sample_rate) {
  double target = atomic_load_explicit(&kit_gain_target,
                                       memory_order_relaxed);
  float drum = DRUM_LEVEL;
  if (drum != 1.0f) {
    for (int i = 0; i < n; i++) {
      bufs[2 * CHANNEL_HAT][i] *= drum;
      bufs[2 * CHANNEL_HAT + 1][i] *= drum;
    }
  }
  if (target == 1 && kit_gain_now == 1 && drum == 1.0f) return;
  static const int CHANNELS[] = {CHANNEL_DRUM, CHANNEL_KICK,
                                 CHANNEL_PITCHED_KICK};
  double k = 1 - exp(-1000 / (sample_rate * KIT_GAIN_SMOOTH_MS));
  double g = kit_gain_now;
  for (int i = 0; i < n; i++) {
    g += (target - g) * k;
    for (int c = 0; c < 3; c++) {
      bufs[2 * CHANNELS[c]][i] *= (float)(g * drum);
      bufs[2 * CHANNELS[c] + 1][i] *= (float)(g * drum);
    }
  }
  kit_gain_now = fabs(g - target) < 1e-4 ? target : g;
}

// The audio thread's own.
static float synth_channel_bufs[2 * SYNTH_CHANNELS][SYNTH_CHUNK_FRAMES];
static double trance_gate_gain[SYNTH_CHANNELS];
static double trance_gate_phase[SYNTH_CHUNK_FRAMES];

// The Audio Output menu's global volume, for the audio thread: on what
// fluidsynth plays onto the main output only (mix_channel).  The talkbox's
// device isn't heard directly, only through the microphone it plays into,
// which has levels of its own.  The slider's middle, 1, is SYNTH_GAIN_UNITY:
// where it had been set by ear on 2026-10-11.
#define SYNTH_GAIN_UNITY 1.028
static _Atomic float main_synth_gain = (float)SYNTH_GAIN_UNITY;

// Where `endpoint`'s sound goes: its stem, or with TB on, its side's talkbox
// bus.
static int endpoint_bus(int endpoint) {
  if (endpoint_to_talkbox(endpoint)) {
    return endpoint_home_right(endpoint) ? BUS_TALKBOX_RIGHT
                                         : BUS_TALKBOX_LEFT;
  }
  return endpoint_stem(endpoint);
}

// The endpoint whose side and TB a channel follows: channel_endpoint's, and
// the drum's for the kick's, the pitched kick's and the Grid Hat's.
static int channel_route_endpoint(int channel) {
  switch (channel) {
  case CHANNEL_KICK:
  case CHANNEL_PITCHED_KICK:
  case CHANNEL_HAT:
    return ENDPOINT_DRUM;
  }
  return channel_endpoint(channel);
}

#include "mixsources.h"   // what's on each stem, and a trim for each

// A channel's own gain in the mix, on top of CC7, for a voice CC7 can't bring
// up far enough: the P-85 (choose_voice sets it).  Unity: CC7 levels both
// P-85 voices (voices.h), with room to spare.
// The bits are a float; 0 means 1.
#define P85_MIX_GAIN 1.0f
static _Atomic float channel_voice_gain[SYNTH_CHANNELS];
static float voice_gain(int ch) {
  float g = atomic_load_explicit(&channel_voice_gain[ch], memory_order_relaxed);
  return g > 0 ? g : 1.0f;
}

// Add a channel's pair, the two together, mono, times `gain` sample by
// sample unless it's NULL, to its bus: its stem, at the global volume and
// its source's trim, or the talkbox's.
static void mix_channel(float** buses, float** bufs, int ch, int n,
                        const float* gain) {
  const float* l = bufs[2 * ch];
  const float* r = bufs[2 * ch + 1];
  int bus = endpoint_bus(channel_route_endpoint(ch));
  int source = channel_source(ch);
  float level = voice_gain(ch);
  float trim = 1;
  if (bus < N_STEMS) {
    level *= atomic_load_explicit(&main_synth_gain, memory_order_relaxed);
    trim = source_gain(source);
  }
  float peak = 0;
  for (int i = 0; i < n; i++) {
    float v = (l[i] + r[i]) * level * (gain ? gain[i] : 1.0f);
    if (fabsf(v) > peak) peak = fabsf(v);
    buses[bus][i] += v * trim;
  }
  if (bus < N_STEMS) source_meter(source, peak);
}

// Chop the drones' channels, and their voice channels, with the trance gate,
// for n frames from t0.
static void apply_trance_gates(float** bufs, int n, uint64_t t0,
                               double sample_rate) {
  bool any = false;
  int pattern[SYNTH_CHANNELS];
  for (int ch = 0; ch < SYNTH_CHANNELS; ch++) {
    int ep = channel_endpoint(ch);
    pattern[ch] = ep < N_ENDPOINTS
      ? atomic_load_explicit(&audio_trance_gate[ep], memory_order_relaxed)
      : TRANCE_GATE_NONE;
    if (pattern[ch] != TRANCE_GATE_NONE || trance_gate_gain[ch] < 1) {
      any = true;
    }
  }
  if (!any) return;
  for (int i = 0; i < n; i++) {
    trance_gate_phase[i] =
      audio_beat_phase(t0 + (uint64_t)(i * 1e9 / sample_rate));
  }
  unsigned char steps[6];
  int n_steps = atomic_load_explicit(&audio_n_gate_steps,
                                     memory_order_relaxed);
  if (n_steps > 6) n_steps = 6;
  for (int i = 0; i < n_steps; i++) {
    steps[i] = atomic_load_explicit(&audio_gate_steps[i],
                                    memory_order_relaxed);
  }
  double up = 1000 / (sample_rate * TRANCE_GATE_ATTACK_MS);
  double down = 1000 / (sample_rate * TRANCE_GATE_RELEASE_MS);
  for (int ch = 0; ch < SYNTH_CHANNELS; ch++) {
    if (pattern[ch] == TRANCE_GATE_NONE && trance_gate_gain[ch] >= 1) {
      continue;
    }
    double gain = trance_gate_gain[ch];
    for (int i = 0; i < n; i++) {
      double target = trance_gate_open(pattern[ch], trance_gate_phase[i],
                                       steps, n_steps) ? 1 : 0;
      gain = target > gain ? fmin(target, gain + up)
                           : fmax(target, gain - down);
      bufs[2 * ch][i] *= (float)gain;
      bufs[2 * ch + 1][i] *= (float)gain;
    }
    trance_gate_gain[ch] = gain;
  }
}

#include "windchannel.h"  // the Wind's instruments on the jaw harp's channel

// fluid_synth_process, each channel onto its bus.  Up to SYNTH_CHUNK_FRAMES
// at a time, since that's what the channel buffers hold.
static int render_synth_channels(fluid_synth_t* synth, int len, int nfx,
                                 float** fx, float** all_buses,
                                 double sample_rate) {
  float* bufs[2 * SYNTH_CHANNELS];
  float* chunk_fx[nfx > 0 ? nfx : 1];
  int result = FLUID_OK;
  for (int done = 0; done < len; done += SYNTH_CHUNK_FRAMES) {
    int n = len - done < SYNTH_CHUNK_FRAMES ? len - done
                                            : SYNTH_CHUNK_FRAMES;
    for (int i = 0; i < 2 * SYNTH_CHANNELS; i++) {
      bufs[i] = synth_channel_bufs[i];
      memset(bufs[i], 0, (size_t)n * sizeof(float));
    }
    for (int i = 0; i < nfx; i++) chunk_fx[i] = fx[i] + done;
    result = fluid_synth_process(synth, n, nfx, chunk_fx,
                                 2 * SYNTH_CHANNELS, bufs);
    if (result != FLUID_OK) continue;
    render_wind_channels(bufs[2 * ENDPOINT_JAWHARP], n, sample_rate);
    apply_kit_gain(bufs, n, sample_rate);
    apply_trance_gates(bufs, n,
                       audio_block_ns + (uint64_t)(done * 1e9 / sample_rate),
                       sample_rate);

    float* buses[N_BUSES];
    for (int b = 0; b < N_BUSES; b++) buses[b] = all_buses[b] + done;
    for (int ch = 0; ch < SYNTH_CHANNELS; ch++) {
      mix_channel(buses, bufs, ch, n, NULL);
    }
  }
  return result;
}

// The Mac's own sounds and effects, a file each, in this order: each uses
// what the ones before it define.
#include "sweeps.h"       // the breath sweep
#include "breathperc.h"   // the Breath Gate's percussion: scrapers, brushes,
                          // the Tamb Shake -- and the filters the rest use
#include "feet.h"         // the drum's Feet, Stompy Feet, Bare Feet, Hand Drums
#include "builds.h"       // the Noise Riser, and all of the
                          // Breath Gate's sounds together

// The drums' stem's level, on top of everything on it: where the Audio
// Output menu's "Right channel volume" was left, from when the drums and the
// mandolin shared the right of a two-output device and were matched by ear
// there.  VSL Mixer's fader for the stem does that now.
#define DRUMS_STEM_LEVEL 1.024f

// The Breath Gate's own sounds, percussion all, on the drums' stem -- or on
// the talkbox with its TB on.  They're made in stereo -- the brushes circle
// from side to
// side -- so each is folded down to its middle, which is what either side of
// it carries on average.  And the Feet, which are the drum's, where it goes,
// and at its level (they come with it).  `buses` are BUS_*'s.
#define BREATH_CHUNK 512
static void play_breath_instruments(float** buses, int len,
                                    double sample_rate) {
  static float l[BREATH_CHUNK], r[BREATH_CHUNK];
  bool to_talkbox = endpoint_to_talkbox(ENDPOINT_BREATH);
  float* perc = to_talkbox ? buses[endpoint_bus(ENDPOINT_BREATH)]
                           : buses[BUS_DRUMS];
  // Its source's trim, on its stem only, as mix_channel's are.
  float perc_trim = to_talkbox ? 1 : source_gain(MIX_BREATH_PERC);
  float perc_peak = 0, feet_peak = 0;
  for (int done = 0; done < len; done += BREATH_CHUNK) {
    int n = len - done < BREATH_CHUNK ? len - done : BREATH_CHUNK;
    memset(l, 0, sizeof(l));
    memset(r, 0, sizeof(r));
    render_breath_instruments(l, r, n, sample_rate);
    for (int i = 0; i < n; i++) {
      float hit = (l[i] + r[i]) / 2;
      if (fabsf(hit) > perc_peak) perc_peak = fabsf(hit);
      perc[done + i] += hit * perc_trim;
    }
  }
  if (!to_talkbox) source_meter(MIX_BREATH_PERC, perc_peak);
  bool drum_on_stem = endpoint_bus(ENDPOINT_DRUM) < N_STEMS;
  float feet_trim = drum_on_stem ? source_gain(MIX_FEET) : 1;
  float* drum = buses[endpoint_bus(ENDPOINT_DRUM)];
  float gain = DRUM_LEVEL;
  for (int done = 0; done < len; done += BREATH_CHUNK) {
    int n = len - done < BREATH_CHUNK ? len - done : BREATH_CHUNK;
    memset(l, 0, sizeof(l));
    memset(r, 0, sizeof(r));
    play_feet(l, r, n, sample_rate);
    for (int i = 0; i < n; i++) {
      float step = gain * (l[i] + r[i]) / 2;
      if (fabsf(step) > feet_peak) feet_peak = fabsf(step);
      drum[done + i] += step * feet_trim;
    }
  }
  if (drum_on_stem) source_meter(MIX_FEET, feet_peak);
}

#include "wind.h"         // the Wind: wind instruments the breath blows

// The Wind's level on the synths' stem, over wind.h's own.  Set by ear:
// 9dB over where it started, which had it played at full breath all the
// time.  Blown hard, many of the tuba's notes are over full scale at this, by
// up to 3dB with all of the breath, and some of the trombone's and bassoon's
// by 1: the stem's limiter's.
#define WIND_MIX_LEVEL 1.41

// The Wind, onto the synths' stem.  No breath, no sound, whatever's held.
static void play_wind(float** buses, int len, double sample_rate) {
  static Wind wind;
  static float buf[BREATH_CHUNK];
  static float gain_now = 1;
  bool on = atomic_load_explicit(&audio_wind_on, memory_order_relaxed);
  int note = on
    ? atomic_load_explicit(&audio_wind_note, memory_order_relaxed) : -1;
  int velocity =
    atomic_load_explicit(&audio_wind_velocity, memory_order_relaxed);
  int voice = atomic_load_explicit(&audio_wind_voice, memory_order_relaxed);
  double blown = breath_blown(
    atomic_load_explicit(&audio_wind_breath, memory_order_relaxed));
  float gain = atomic_load_explicit(&audio_wind_gain, memory_order_relaxed);
  float trim = source_gain(MIX_WIND);
  float peak = 0;
  for (int done = 0; done < len; done += BREATH_CHUNK) {
    int n = len - done < BREATH_CHUNK ? len - done : BREATH_CHUNK;
    wind_render(&wind, buf, n, sample_rate, voice, blown, note, velocity);
    for (int i = 0; i < n; i++) {
      gain_now += 0.002f * (gain - gain_now);
      float y = WIND_MIX_LEVEL * gain_now * buf[i];
      if (fabsf(y) > peak) peak = fabsf(y);
      buses[BUS_SYNTHS][done + i] += y * trim;
    }
  }
  source_meter(MIX_WIND, peak);
}

// A limiter for each output, so nothing on it -- the mandolin's Drive or
// Boost, a volume turned up, everything hit at once -- ever clips.  Quiet
// enough and it does nothing; over OUT_LIMIT it comes down right away, on
// the sample that went over, and back up over OUT_LIMIT_RELEASE_S.  About
// -1dBFS.
#define OUT_LIMIT 0.89
#define OUT_LIMIT_RELEASE_S 0.080

typedef struct {
  double env;  // the peak it's holding down to OUT_LIMIT, falling back
} OutLimiter;

static OutLimiter out_limiter[N_STEMS];

static void out_limit(OutLimiter* l, float* buf, int len, double sample_rate) {
  double release = 1 - exp(-1 / (sample_rate * OUT_LIMIT_RELEASE_S));
  for (int i = 0; i < len; i++) {
    double a = fabs(buf[i]);
    l->env = a > l->env ? a : l->env + (a - l->env) * release;
    if (l->env > OUT_LIMIT) buf[i] = (float)(buf[i] * OUT_LIMIT / l->env);
  }
}

// The output a stem is on, of a device's `nout`.  With five or more, one
// each, in the stems' order.  With four, the keys share the mandolin's:
// both are played by hand, and never at once.  With fewer, folded: the bass
// and the synths on the left, and the mandolin, the drums and the keys on
// the right; or all of it on the only one.
static int stem_output(int stem, int nout) {
  if (nout >= N_STEMS) return stem;
  if (nout >= 4) return stem == BUS_KEYS ? BUS_MANDOLIN : stem;
  if (nout < 2) return 0;
  return stem == BUS_BASS || stem == BUS_SYNTHS ? 0 : 1;
}

// The stems onto the device's outputs, each limited, and silence on any
// past theirs.
static void stems_to_outputs(float** stems, float** out, int nout, int len,
                             double sample_rate) {
  if (nout < 1) return;
  for (int b = 0; b < N_STEMS; b++) {
    float* to = out[stem_output(b, nout)];
    for (int i = 0; i < len; i++) to[i] += stems[b][i];
  }
  for (int ch = 0; ch < nout && ch < N_STEMS; ch++) {
    out_limit(&out_limiter[ch], out[ch], len, sample_rate);
  }
}

static int jammer_audio_render(void* data, int len, int nfx, float** fx,
                               int nout, float** out) {
  // A block longer than the buses hold, a piece at a time.
  if (len > TALKBOX_BUS_FRAMES) {
    int result = FLUID_OK;
    for (int done = 0; done < len; done += TALKBOX_BUS_FRAMES) {
      int n = len - done < TALKBOX_BUS_FRAMES ? len - done
                                              : TALKBOX_BUS_FRAMES;
      float* piece_fx[nfx > 0 ? nfx : 1];
      float* piece_out[nout > 0 ? nout : 1];
      for (int i = 0; i < nfx; i++) piece_fx[i] = fx[i] + done;
      for (int i = 0; i < nout; i++) piece_out[i] = out[i] + done;
      int piece = jammer_audio_render(data, n, nfx, piece_fx, nout,
                                      piece_out);
      if (piece != FLUID_OK) result = piece;
    }
    return result;
  }
  audio_frames_rendered += len;
  if (len > audio_block_frames) audio_block_frames = len;
  // Cleared before the synth writes into them rather than trusted to arrive
  // clean: fluidsynth's docs don't promise either way, and a mix hook that
  // added into a buffer still holding its own last block would run away.
  for (int i = 0; i < nout; i++) {
    memset(out[i], 0, (size_t)len * sizeof(float));
  }
  for (int i = 0; i < nfx; i++) {
    memset(fx[i], 0, (size_t)len * sizeof(float));
  }
  audio_block_ns = now();
  sources_begin_block(len, synth_sample_rate);
  float* buses[N_BUSES];
  for (int b = 0; b < N_STEMS; b++) buses[b] = stem_bus[b];
  buses[BUS_TALKBOX_LEFT] = talkbox_bus[0];
  buses[BUS_TALKBOX_RIGHT] = talkbox_bus[1];
  for (int b = 0; b < N_BUSES; b++) {
    memset(buses[b], 0, (size_t)len * sizeof(float));
  }
  int result = render_synth_channels((fluid_synth_t*)data, len, nfx, fx,
                                     buses, synth_sample_rate);
  build_follow_breath(breath_blown(
    atomic_load_explicit(&audio_breath, memory_order_relaxed)));
  apply_sweeps(buses, N_BUSES, len, synth_sample_rate);
  play_breath_instruments(buses, len, synth_sample_rate);
  play_wind(buses, len, synth_sample_rate);
  if (audio_mix_hook) {
    audio_mix_hook(buses, N_STEMS, len, synth_sample_rate);
  }
  if (audio_after_alt_hook) audio_after_alt_hook(buses, N_STEMS, len);
  // The talkbox's, each side at its send, to its device.
  float send_left = atomic_load_explicit(&talkbox_send[0],
                                         memory_order_relaxed);
  float send_right = atomic_load_explicit(&talkbox_send[1],
                                          memory_order_relaxed);
  for (int i = 0; i < len; i++) {
    talkbox_mix[i] = send_left * talkbox_bus[0][i] +
                     send_right * talkbox_bus[1][i];
  }
  for (int i = 0; i < len; i++) {
    if (!isfinite(talkbox_mix[i])) talkbox_mix[i] = 0;
  }
  if (talkbox_out_hook) talkbox_out_hook(talkbox_mix, len);
  for (int i = 0; i < len; i++) stem_bus[BUS_DRUMS][i] *= DRUMS_STEM_LEVEL;
  // Whatever happened in here, nothing that isn't a number goes to a PA,
  // or into a limiter to stay there.
  for (int b = 0; b < N_STEMS; b++) {
    for (int i = 0; i < len; i++) {
      if (!isfinite(stem_bus[b][i])) stem_bus[b][i] = 0;
    }
  }
  sources_end_block();
  // Into VSL Mixer rather than out of the jacks, if that's where it goes.
  if (!vsl_link_push(buses, len)) {
    stems_to_outputs(buses, out, nout, len, synth_sample_rate);
  }
  return result;
}

// True if the driver has pulled audio from us recently.  Opening a device
// tells you nothing; this tells you it's running.
bool audio_is_flowing(void) {
  uint64_t before = audio_frames_rendered;
  usleep(300000);
  return audio_frames_rendered > before;
}

// Global output volume, on top of the per-voice levels in voices.h.  The
// Audio Output menu's slider moves it when a room or a PA wants more or less.
// Main L and R only: see main_synth_gain.
#define MAX_SYNTH_GAIN 2.0
double synth_gain = 1.0;

fluid_settings_t* fl_settings = NULL;
fluid_synth_t* fl_synth = NULL;
fluid_audio_driver_t* fl_driver = NULL;
int fl_sfont_id = -1;
// The P-85's E.Piano 2 and Grand Piano 2 soundfonts (P85_BANK in common.h),
// or -1 without them.
int fl_p85_sfont_id = -1;
int fl_p85_gp2_sfont_id = -1;
// And the DTX500's kits (DTX_BANK).
int fl_dtx_sfont_id = -1;
// And my recordings for the drum's Feet, Claps and Spoons (FEET_BANK).
int fl_feet_sfont_id = -1;
#define P85_EP2_SOUNDFONT "samples/p85-epiano2/p85-epiano2.sf2"
#define P85_GP2_SOUNDFONT "samples/p85-gpiano2/p85-gpiano2.sf2"
#define DTX_SOUNDFONT "samples/dtx500/dtx500.sf2"
#define FEET_SOUNDFONT "samples/feet-extras/feet-extras.sf2"

// Where to look for a P-85 or DTX500 soundfont (rel, under the source directory): $env,
// then beside the main soundfont (running from the source directory), then
// the source directory itself, for Jammer.app -- which never carries them.
// Fills buf, or returns false.
bool find_p85_soundfont(const char* main_soundfont, const char* rel,
                        const char* env, char* buf, size_t buf_len) {
  const char* from_env = getenv(env);
  if (from_env && access(from_env, R_OK) == 0) {
    snprintf(buf, buf_len, "%s", from_env);
    return true;
  }
  const char* slash = strrchr(main_soundfont, '/');
  if (slash) {
    snprintf(buf, buf_len, "%.*s/%s", (int)(slash - main_soundfont),
             main_soundfont, rel);
  } else {
    snprintf(buf, buf_len, "%s", rel);
  }
  if (access(buf, R_OK) == 0) return true;
  const char* home = getenv("HOME");
  if (home) {
    snprintf(buf, buf_len, "%s/code/jammer/%s", home, rel);
    if (access(buf, R_OK) == 0) return true;
  }
  return false;
}

// Load a P-85 or DTX500 soundfont if find_p85_soundfont finds it: its id, or -1.
int load_p85_soundfont(const char* main_soundfont, const char* rel,
                       const char* env) {
  char path[1024];
  if (!find_p85_soundfont(main_soundfont, rel, env, path, sizeof(path))) {
    return -1;
  }
  int id = fluid_synth_sfload(fl_synth, path, 0);
  printf(id == FLUID_FAILED ? "failed to load soundfont %s\n"
                            : "loaded soundfont %s\n", path);
  return id == FLUID_FAILED ? -1 : id;
}

// Where to look for FluidR3_GM.sf2, in priority order.  $JAMMER_SOUNDFONT
// wins, then anything bundled next to the binary, then the usual homebrew
// locations.
const char* SOUNDFONT_PATHS[] = {
  "FluidR3_GM.sf2",
  "soundfonts/FluidR3_GM.sf2",
  "/opt/homebrew/share/soundfonts/FluidR3_GM.sf2",
  "/usr/local/share/soundfonts/FluidR3_GM.sf2",
  NULL
};

// Fills buf with the first soundfont we can read, or returns false.  bundle_dir
// may be NULL; when set it's checked (with each relative path above) first.
bool find_soundfont(const char* bundle_dir, char* buf, size_t buf_len) {
  const char* from_env = getenv("JAMMER_SOUNDFONT");
  if (from_env && access(from_env, R_OK) == 0) {
    snprintf(buf, buf_len, "%s", from_env);
    return true;
  }

  for (int pass = 0; pass < 2; pass++) {
    if (pass == 0 && !bundle_dir) continue;
    for (int i = 0; SOUNDFONT_PATHS[i]; i++) {
      if (pass == 0) {
        snprintf(buf, buf_len, "%s/%s", bundle_dir, SOUNDFONT_PATHS[i]);
      } else if (SOUNDFONT_PATHS[i][0] != '/') {
        continue;  // relative paths only make sense against bundle_dir
      } else {
        snprintf(buf, buf_len, "%s", SOUNDFONT_PATHS[i]);
      }
      if (access(buf, R_OK) == 0) {
        return true;
      }
    }
  }
  return false;
}

// Names of the CoreAudio output devices fluidsynth can see, plus "default".
// Returns how many were written.  Always from fresh settings: fluidsynth
// lists the devices when its settings are made, so the synth's own settings
// still have the devices there were at launch, and an interface plugged in
// afterwards -- the AudioBox, switched on after jammer's started -- would
// never be found.
struct DeviceCollect { char (*names)[256]; int n; int max; };

static void collect_device_name(void* data, const char* setting,
                                const char* option) {
  struct DeviceCollect* collect = (struct DeviceCollect*)data;
  if (collect->n < collect->max) {
    snprintf(collect->names[collect->n++], 256, "%s", option);
  }
}

int list_audio_devices(char names[][256], int max_names) {
  struct DeviceCollect collect = {names, 0, max_names};

  fluid_settings_t* settings = new_fluid_settings();
  fluid_settings_setstr(settings, "audio.driver", "coreaudio");
  fluid_settings_foreach_option(settings, AUDIO_DEVICE_SETTING,
                               &collect, collect_device_name);
  delete_fluid_settings(settings);
  return collect.n;
}

// Accepts an exact device name or any substring of one, so "Scarlett" finds
// "Scarlett 2i2 USB".  If nothing matches, an AudioBox 1818VSL or an M4 stands
// in -- they're the interfaces the rig runs on through VSL Mixer (vsllink.h)
// -- and failing that, "default".
void resolve_audio_device(const char* wanted, char* out, size_t out_len) {
  snprintf(out, out_len, "default");
  if (!wanted || !*wanted) return;

  char names[32][256];
  int n = list_audio_devices(names, 32);
  for (int i = 0; i < n; i++) {
    if (strcmp(names[i], wanted) == 0) {
      snprintf(out, out_len, "%s", names[i]);
      return;
    }
  }
  for (int i = 0; i < n; i++) {
    if (strstr(names[i], wanted) != NULL) {
      snprintf(out, out_len, "%s", names[i]);
      return;
    }
  }
  for (int i = 0; i < n; i++) {
    if (vsl_link_is_device(names[i])) {
      printf("no audio device matching \"%s\"; using %s\n", wanted,
             names[i]);
      snprintf(out, out_len, "%s", names[i]);
      return;
    }
  }
  printf("no audio device matching \"%s\"; using the system default\n", wanted);
}

// Whether the keys' stem has an output to itself, for whether the Keyboard
// starts on (jammermidilib.h's keyboard_starts_on_hook): into VSL Mixer it's
// a channel of its own, unless the mode has the keyboard playing its own
// sound (rigmode.h).  Every other device is opened as a stereo pair, where it
// shares the right.
static bool keys_own_output(void) {
  return atomic_load_explicit(&vsl_link_active, memory_order_relaxed) &&
    rig()->keyboard;
}

// Swap the output device without disturbing the synth, so notes that are
// sounding keep their state.  Returns false and falls back to the system
// default if the device won't open.
bool set_audio_device(const char* wanted) {
  char resolved[256];
  resolve_audio_device(wanted, resolved, sizeof(resolved));

  if (fl_driver) {
    delete_fluid_audio_driver(fl_driver);
    fl_driver = NULL;
  }
  fluid_settings_setstr(fl_settings, AUDIO_DEVICE_SETTING, resolved);
  vsl_link_choose(resolved);
  audio_block_frames = 0;
  fl_driver = new_fluid_audio_driver2(fl_settings, jammer_audio_render,
                                      fl_synth);

  // An open device that never pulls is the failure mode we care about, so
  // check before believing it, and back off to safe buffering if need be.
  if (fl_driver && !audio_is_flowing()) {
    printf("audio device \"%s\" opened but isn't pulling samples; "
           "retrying with fluidsynth's own buffering\n", resolved);
    delete_fluid_audio_driver(fl_driver);

    // Put the buffering back to fluidsynth's defaults -- actually changing
    // them, rather than setting the same values again.
    int default_periods = 0, default_period_size = 0;
    fluid_settings_getint_default(fl_settings, "audio.periods",
                                  &default_periods);
    fluid_settings_getint_default(fl_settings, "audio.period-size",
                                  &default_period_size);
    fluid_settings_setint(fl_settings, "audio.periods", default_periods);
    fluid_settings_setint(fl_settings, "audio.period-size",
                          default_period_size);

    audio_block_frames = 0;
    fl_driver = new_fluid_audio_driver2(fl_settings, jammer_audio_render,
                                        fl_synth);
    if (fl_driver && !audio_is_flowing()) {
      printf("still no audio from \"%s\" -- try another output device\n",
             resolved);
    }
  }

  if (!fl_driver) {
    printf("couldn't open audio device \"%s\"; falling back to default\n",
           resolved);
    snprintf(resolved, sizeof(resolved), "default");
    fluid_settings_setstr(fl_settings, AUDIO_DEVICE_SETTING, resolved);
    vsl_link_choose(resolved);
    audio_block_frames = 0;
    fl_driver = new_fluid_audio_driver2(fl_settings, jammer_audio_render,
                                        fl_synth);
    if (!fl_driver) die("couldn't open any audio output");
    snprintf(audio_device, sizeof(audio_device), "%s", resolved);
    return false;
  }

  snprintf(audio_device, sizeof(audio_device), "%s", resolved);
  printf("audio output: %s (%llu frames rendered so far)\n", audio_device,
         (unsigned long long)audio_frames_rendered);
  return true;
}

void set_synth_gain(double gain) {
  if (gain < 0) gain = 0;
  if (gain > MAX_SYNTH_GAIN) gain = MAX_SYNTH_GAIN;
  synth_gain = gain;
  atomic_store_explicit(&main_synth_gain, (float)(gain * SYNTH_GAIN_UNITY),
                        memory_order_relaxed);
}

// Stereo, gain 1.0, reverb and chorus off: what the old command-line
// fluidsynth was run with.
// The synth with no audio driver: start_synth adds one, and render.h calls
// jammer_audio_render itself.
void create_synth(const char* soundfont_path) {
  fl_settings = new_fluid_settings();
  if (!fl_settings) die("couldn't create fluidsynth settings");

  fluid_settings_setstr(fl_settings, "audio.driver", "coreaudio");
  // Only override the buffering if asked; see the note above.
  const char* periods_env = getenv("JAMMER_PERIODS");
  if (periods_env) {
    fluid_settings_setint(fl_settings, "audio.periods", atoi(periods_env));
  }
  const char* period_env = getenv("JAMMER_PERIOD_SIZE");
  if (period_env) {
    fluid_settings_setint(fl_settings, "audio.period-size", atoi(period_env));
  }
  fluid_settings_setnum(fl_settings, "synth.sample-rate", synth_sample_rate);
  fluid_settings_setnum(fl_settings, "synth.gain", 1.0);
  // A stereo pair for each MIDI channel, so the mix can be done here.
  // Put back to one before the driver is made, below: the CoreAudio driver
  // reads the same setting as how many channels to open the device with.
  fluid_settings_setint(fl_settings, "synth.audio-channels", SYNTH_CHANNELS);
  fluid_settings_setint(fl_settings, "synth.audio-groups", SYNTH_CHANNELS);
  // The layers' channels too (MAX_VOICES), which share the pairs of the ones
  // they're over.  In sixteens, as fluidsynth has them.
  int channels = SYNTH_CHANNELS * MAX_VOICES;
  fluid_settings_setint(fl_settings, "synth.midi-channels",
                        (channels + 15) / 16 * 16);
  fluid_settings_setint(fl_settings, "synth.reverb.active", 0);
  fluid_settings_setint(fl_settings, "synth.chorus.active", 0);
  // Channel 9 is percussion (ENDPOINT_DRUM == CHANNEL_DRUM == 9).
  fluid_settings_setstr(fl_settings, "synth.midi-bank-select", "gm");

  fl_synth = new_fluid_synth(fl_settings);
  if (!fl_synth) die("couldn't create fluidsynth synth");
  fluid_settings_setint(fl_settings, "synth.audio-channels", 1);
  for (int layer = 0; layer < MAX_VOICES; layer++) {
    fluid_synth_set_channel_type(fl_synth, layer_channel(CHANNEL_DRUM, layer),
                                 CHANNEL_TYPE_DRUM);
    fluid_synth_set_channel_type(fl_synth, layer_channel(CHANNEL_KICK, layer),
                                 CHANNEL_TYPE_DRUM);
  }
  fluid_synth_set_channel_type(fl_synth, CHANNEL_HAT, CHANNEL_TYPE_DRUM);
  // Everything on the left until it's put on its side: fluidsynth starts
  // each channel in the middle, which would put a little of anything
  // nothing's panned yet on the right.
  for (int ch = 0; ch < channels; ch++) {
    fluid_synth_cc(fl_synth, ch, CC_PAN, 0);
    fluid_synth_cc(fl_synth, ch, CC_BALANCE, 0);
  }

  fl_sfont_id = fluid_synth_sfload(fl_synth, soundfont_path, 1);
  if (fl_sfont_id == FLUID_FAILED) {
    printf("failed to load soundfont %s\n", soundfont_path);
    die("couldn't load soundfont");
  }
  printf("loaded soundfont %s\n", soundfont_path);
  fluid_synth_program_select(fl_synth, CHANNEL_HAT, fl_sfont_id,
                             PERCUSSION_BANK, HAT_KIT);

  // The P-85, if it's here: optional, and 0 so loading them doesn't reassign
  // every channel's preset.  Their presets are in P85_BANK, out of the way of
  // FluidR3's: E.Piano 2 program 0 (~20MB), Grand Piano 2 program 1 (~100MB).
  fl_p85_sfont_id = load_p85_soundfont(soundfont_path, P85_EP2_SOUNDFONT,
                                       "JAMMER_P85_SOUNDFONT");
  fl_p85_gp2_sfont_id = load_p85_soundfont(soundfont_path, P85_GP2_SOUNDFONT,
                                           "JAMMER_P85_GP2_SOUNDFONT");
  // The DTX500's kits likewise, in DTX_BANK.
  fl_dtx_sfont_id = load_p85_soundfont(soundfont_path, DTX_SOUNDFONT,
                                       "JAMMER_DTX_SOUNDFONT");
  // And the Feet's recordings, in FEET_BANK -- or with $JAMMER_NO_FEET_SAMPLES
  // not, for test-render.py, which has to sound the same without them.
  fl_feet_sfont_id = getenv("JAMMER_NO_FEET_SAMPLES") ? -1 :
    load_p85_soundfont(soundfont_path, FEET_SOUNDFONT,
                       "JAMMER_FEET_SOUNDFONT");

  set_synth_gain(synth_gain);
}

void start_synth(const char* soundfont_path, const char* device) {
  create_synth(soundfont_path);
  set_audio_device(device);
}

void stop_synth() {
  if (fl_driver) delete_fluid_audio_driver(fl_driver);
  if (fl_synth) delete_fluid_synth(fl_synth);
  if (fl_settings) delete_fluid_settings(fl_settings);
  fl_driver = NULL;
  fl_synth = NULL;
  fl_settings = NULL;
}

// Everything sent, for test-keypad.c to watch.  NULL otherwise.
static void (*midi_tap)(int action, int note, int velocity, int channel) = NULL;

// A kit's trim (kit_trim_hook), on the drum channel it's on and the kick's and
// the Grid Hat's in its layer: fluidsynth's own attenuation, in centibels, as
// -/+ and the fades have CC7 and CC11, and layers are mixed together by the
// time they get to apply_kit_gain.
static void kit_trim_set(int channel, double db) {
  if (!fl_synth) return;
  int up = channel - channel % SYNTH_CHANNELS;  // to its layer
  const int channels[] = {CHANNEL_DRUM, CHANNEL_KICK, CHANNEL_HAT};
  for (int i = 0; i < 3; i++) {
    fluid_synth_set_gen(fl_synth, up + channels[i], GEN_ATTENUATION,
                        (float)(-10 * db));
  }
}

// A controller on a channel, and on those that follow it in its layer.
static void send_cc(int channel, int cc, int value) {
  int plain = channel % SYNTH_CHANNELS;
  int up = channel - plain;  // to its layer
  fluid_synth_cc(fl_synth, channel, cc, value);
  wind_channel_cc(channel, cc, value);
  // The kick's channel is the drum's, split off: same volume, pan, fade.
  // And so is the Grid Hat's.
  if (plain == CHANNEL_DRUM) {
    fluid_synth_cc(fl_synth, up + CHANNEL_KICK, cc, value);
    fluid_synth_cc(fl_synth, up + CHANNEL_HAT, cc, value);
  }
  // And a drone's voice channels are the drone's.
  int base = voice_channel_base(plain);
  for (int k = 0; base >= 0 && k < VOICE_CHANNELS_PER_DRONE; k++) {
    fluid_synth_cc(fl_synth, up + base + k, cc, value);
  }
}

void send_midi(int action, int note, int velocity, int endpoint) {
  if (note < 0) note = 0;
  if (note > 127) note = 127;

  if (velocity < 0) velocity = 0;
  if (velocity > 127) velocity = 127;

  if (midi_tap) midi_tap(action, note, velocity, endpoint);

  if (!fl_synth) return;  // no synth yet, or we're shutting down

  int channel = endpoint;

  if (action == MIDI_CC) {
    send_cc(channel, note, velocity);
    // The layers over a channel do as it does, whether or not anything's on
    // them, so one switched on is where the rest are.  But not its volume,
    // which is its voice's -- except the drum's, which is every kit's.
    bool shared = note != CC_07 || channel == CHANNEL_DRUM;
    for (int layer = 1;
         shared && channel < SYNTH_CHANNELS && layer < MAX_VOICES; layer++) {
      send_cc(layer_channel(channel, layer), note, velocity);
    }
  } else if ((action == MIDI_ON || action == MIDI_OFF) &&
             wind_channel_note(channel, note, velocity,
                               action == MIDI_ON)) {
    // One of the Wind's instruments has it.
  } else if (action == MIDI_ON) {
    fluid_synth_noteon(fl_synth, channel, note, velocity);
  } else if (action == MIDI_OFF) {
    // fluidsynth returns FLUID_FAILED for note-offs on notes that aren't
    // sounding, which happens constantly and normally.  Ignore it.
    fluid_synth_noteoff(fl_synth, channel, note);
  } else {
    printf("unknown action %d\n", action);
  }
}

// Bend a voice channel, and the layers over it, by this many semitones.
void voice_bend(int channel, double semitones) {
  if (!fl_synth) return;
  int value = 8192 + (int)lround(semitones / VOICE_BEND_RANGE * 8192);
  value = value < 0 ? 0 : value > 16383 ? 16383 : value;
  for (int layer = 0; layer < MAX_VOICES; layer++) {
    int ch = layer_channel(channel, layer);
    fluid_synth_pitch_wheel_sens(fl_synth, ch, VOICE_BEND_RANGE);
    fluid_synth_pitch_bend(fl_synth, ch, value);
  }
}

// The voice a source is on, for beside its name in VSL Mixer and in the log
// of its trims: an endpoint's, by its bank and number, which is what
// voices.h goes by, and the soundfont's name for it.  "" for the rest.
__attribute__((unused))
static void source_detail(int source, char* out, size_t size) {
  out[0] = 0;
  if (source < 0 || source >= N_ENDPOINTS || !fl_synth) return;
  if (wind_channel_name(source)) {
    snprintf(out, size, "wind %s", wind_channel_name(source));
    return;
  }
  fluid_preset_t* preset = fluid_synth_get_channel_preset(fl_synth, source);
  if (!preset) return;
  snprintf(out, size, "%d-%d %s", fluid_preset_get_banknum(preset),
           fluid_preset_get_num(preset), fluid_preset_get_name(preset));
}

void choose_voice(int channel, int bank, int voice) {
  if (bank < 0) bank = 0;
  // PERCUSSION_BANK, not 127: clamping to 127 turned every request for a
  // drum kit into a bank that doesn't exist, and the fallback below then put
  // a grand piano on the drum channel.
  if (bank > PERCUSSION_BANK) bank = PERCUSSION_BANK;
  if (voice < 0) voice = 0;
  if (voice > 127) voice = 127;

  if (!fl_synth) return;

  // The Wind's instruments aren't fluidsynth's.
  wind_channel_voice(channel, bank == WIND_BANK ? voice : -1);
  if (wind_channel_name(channel)) {
    printf("set endpoint #%d to the Wind's %s\n", channel,
           wind_channel_name(channel));
    return;
  }

  // The P-85 comes from its own soundfont, when it's loaded, with its own
  // gain in the mix (P85_MIX_GAIN); without it, FluidR3's E.Piano rather
  // than nothing.
  if (channel >= 0 && channel < SYNTH_CHANNELS) {
    atomic_store_explicit(&channel_voice_gain[channel], 1.0f,
                          memory_order_relaxed);
  }
  if (bank == P85_BANK) {
    bool gp2 = voice == VOICE_P85_GPIANO2 % 128;
    int sfont = gp2 ? fl_p85_gp2_sfont_id : fl_p85_sfont_id;
    int fallback = gp2 ? P85_GP2_FALLBACK_PROGRAM : P85_FALLBACK_PROGRAM;
    const char* name = gp2 ? "Grand Piano 2" : "E.Piano 2";
    if (sfont >= 0 &&
        fluid_synth_program_select(fl_synth, channel, sfont, P85_BANK,
                                   voice) == FLUID_OK) {
      if (channel >= 0 && channel < SYNTH_CHANNELS) {
        atomic_store_explicit(&channel_voice_gain[channel], P85_MIX_GAIN,
                              memory_order_relaxed);
      }
      printf("set endpoint #%d to the P-85's %s\n", channel, name);
      return;
    }
    printf("no P-85 %s soundfont; falling back to 0-%d\n", name, fallback);
    bank = 0;
    voice = fallback;
  }

  // The DTX500's kits from theirs, or the Standard set without it.
  int kit_sfont = fl_sfont_id;
  if (bank == DTX_BANK) {
    if (fl_dtx_sfont_id >= 0) {
      kit_sfont = fl_dtx_sfont_id;
    } else {
      printf("no DTX500 soundfont; falling back to the Standard set\n");
      bank = PERCUSSION_BANK;
      voice = 0;
    }
  }
  // The Feet's recordings from theirs; without it nothing plays them, and
  // the channel's left on the Standard set.
  if (bank == FEET_BANK) {
    if (fl_feet_sfont_id >= 0) {
      kit_sfont = fl_feet_sfont_id;
    } else {
      bank = PERCUSSION_BANK;
      voice = 0;
    }
  }

  if (fluid_synth_program_select(fl_synth, channel, kit_sfont,
                                 bank, voice) == FLUID_FAILED) {
    // Not every bank/preset combination exists in the soundfont.  Fall back
    // within the same family -- the first percussion set for a drum kit,
    // bank 0 for a melodic voice -- rather than leaving the channel on
    // whatever it had, or swapping a kit for a piano.
    int fallback_bank = bank == PERCUSSION_BANK ? PERCUSSION_BANK : 0;
    int fallback_voice = bank == PERCUSSION_BANK ? 0 : voice;
    printf("no voice %d-%d in the soundfont; falling back to %d-%d\n",
           bank, voice, fallback_bank, fallback_voice);
    fluid_synth_program_select(fl_synth, channel, fl_sfont_id,
                               fallback_bank, fallback_voice);
  }
  printf("set endpoint #%d to voice %d-%d\n", channel, bank, voice);
  int plain = channel % SYNTH_CHANNELS;
  int up = channel - plain;  // to its layer
  if (plain == CHANNEL_DRUM) choose_voice(up + CHANNEL_KICK, bank, voice);
  int base = voice_channel_base(plain);
  for (int k = 0; base >= 0 && k < VOICE_CHANNELS_PER_DRONE; k++) {
    int got_bank, got_voice, sfont;
    fluid_synth_get_program(fl_synth, channel, &sfont, &got_bank, &got_voice);
    fluid_synth_program_select(fl_synth, up + base + k, fl_sfont_id, got_bank,
                               got_voice);
  }
}

#endif
