// The jammer app:
//
//   * fluidsynth is linked in-process (macapi.h), so send_midi() goes straight
//     to the synth.
//   * MIDI inputs (piano, breath controller, foot pedals) come in over
//     CoreMIDI.
//   * The keypad is the Mac's own keyboard, drawn on screen so you can see
//     what every key does and what's currently switched on.
//
// jammermidilib.h has all the actual musical logic.

// CoreMIDI's packet-list API is deprecated in favour of the UMP one, and the
// IOHIDSystem parameter calls in fkeys.h are deprecated with no replacement
// that does the same job.  Both still work.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"

#import <Cocoa/Cocoa.h>
#include <Carbon/Carbon.h>
#include <CoreMIDI/CoreMIDI.h>
#include <IOKit/pwr_mgt/IOPMLib.h>
#include <fcntl.h>
#include <pthread.h>
#include <sys/file.h>

#include "macapi.h"
#include "jammermidilib.h"
#include "voices.h"
#include "whistle.h"
#include "speechwords.h"
#include "whistleinput.h"
#include "talkbox.h"
#include "keylayout.h"
#include "keypad.h"
#include "fkeys.h"

// ---------------------------------------------------------------------------
// Shared state
//
// jml_tick() runs on its own thread, CoreMIDI delivers on its own thread, and
// the GUI runs on the main thread.  Everything that touches jammermidilib
// state holds this lock.
// ---------------------------------------------------------------------------

static pthread_mutex_t jammer_lock = PTHREAD_MUTEX_INITIALIZER;
#define LOCK() pthread_mutex_lock(&jammer_lock)
#define UNLOCK() pthread_mutex_unlock(&jammer_lock)

// Wants the lock, so here rather than with the other includes.
#include "speech.h"
#include "numtrain.h"
#include "numheard.h"

// Which device a CoreMIDI source is, passed through as the connection refCon.
typedef enum {
  SRC_PIANO = 1,
  SRC_BREATH,
  SRC_FEET,
} SourceKind;

// ---------------------------------------------------------------------------
// MIDI activity
//
// So you can see at a glance whether each device is actually sending -- a
// dead cable or a device that enumerated under an unexpected name looks
// exactly like "jammer is broken" otherwise.
// ---------------------------------------------------------------------------

typedef struct {
  bool connected;
  uint64_t count;
  uint64_t last_ns;
  int status, data1, data2;
} MidiActivity;

#define N_SOURCE_KINDS 4  // unused 0, then SRC_PIANO, SRC_BREATH, SRC_FEET
static MidiActivity midi_activity[N_SOURCE_KINDS];

static const char* source_kind_name(int kind) {
  switch (kind) {
  case SRC_PIANO:  return "piano";
  case SRC_BREATH: return "breath";
  case SRC_FEET:   return "pedals";
  }
  return "?";
}

// The pedals by number, left to right, rather than by the drum notes they
// happen to send: 1 snare, 2 kick, 3 crash, 4 hihat.  0 if it isn't one.
static int pedal_number(int note) {
  switch (note) {
  case MIDI_DRUM_IN_SNARE: case MIDI_DRUM_IN_SNARE_2: return 1;
  case MIDI_DRUM_IN_KICK: case MIDI_DRUM_IN_KICK_2:
  case MIDI_DRUM_IN_KICK_3: return 2;
  case MIDI_DRUM_IN_CRASH: return 3;
  case MIDI_DRUM_IN_HIHAT: return 4;
  }
  return 0;
}

// The note's degree in the key, as a roman numeral: lowercase when the chord
// on it is minor, with a ° when diminished.  The chord only counts when it's
// on this note -- a two-pedal passing note keeps the chord it passes over.
static void scale_degree(int note, char* out, size_t len) {
  static const char* NUMERALS[12] = {
    "I", "bII", "II", "bIII", "III", "IV", "bV", "V", "bVI", "VI", "bVII",
    "VII",
  };
  int interval = ((note - root_note) % 12 + 12) % 12;
  int type = CHORD_MAJOR;
  if (drum_chooses_notes || drum_chooses_some_notes) {
    if (note == active_chord()) type = chord_type;
  } else if (musical_mode == MODE_MINOR) {
    type = CHORD_MINOR;
  }
  snprintf(out, len, "%s", NUMERALS[interval]);
  if (type == CHORD_MINOR || type == CHORD_DIM) {
    for (char* c = out; *c; c++) {
      if (*c != 'b') *c = (char)(*c - 'A' + 'a');
    }
  }
  if (type == CHORD_DIM) strlcat(out, "°", len);
}

// Why the output isn't on the device asked for, when it's because of its
// rate (output_rate_ok), for the audio row; empty otherwise.  Main thread.
static char output_rate_note[200] = "";

// What the output was asked to be, as asked -- "Scarlett", say, not what it
// resolved to -- so that if the device goes away and the synth ends up on the
// default, the watchdog below knows what to go back to when it returns.
static char wanted_output[256] = "default";

// A consistent read of everything the GUI draws, so we can let go of the lock
// before doing any actual drawing.
typedef struct {
  bool lit[N_KEYS];
  bool selected[N_KEYS];
  int selected_endpoint;
  int root_note;
  int active_note;    // what the pedals (or voice) picked, else the root
  char degree[8];     // the active note's scale degree: "IV", "vi", "bVII"
  int octave_delta;
  int volume_delta;
  int air;
  int bpm;
  bool on[N_ENDPOINTS];
  bool talkbox[N_ENDPOINTS];  // to the talkbox (F2)
  MidiActivity midi[N_SOURCE_KINDS];
  uint64_t now_ns;
  char audio_device[256];
  bool audio_to_vsl;   // into VSL Mixer (vsllink.h)
  int rig_mode;        // RIG_*
  char output_rate_note[200];  // why not on the device asked for (output_rate_ok)
  int output_reopens;          // by the watchdog
  int output_stalled_s;        // not asking for audio, for this long
  char output_wanted[256];     // what was asked for, if it isn't what's playing
  double gain;
  char talkbox_device[WHISTLE_DEVICE_NAME_MAX];  // or empty, if none's open
  char talkbox_error[256];

  // The whistle bass, which is an instrument here but not an endpoint.
  bool whistle_available;
  bool whistle_on;
  bool whistle_selected;
  bool dead[N_KEYS];  // does nothing right now (key_is_dead)
  int drone_voice[N_KEYS];  // DRONE_VOICES index each key picks, or -1
  int breath_voice[N_KEYS];  // BREATH_VOICES index, or -1
  int jawharp_voice[N_KEYS];  // JAWHARP_VOICES index, or -1
  int whistle_voice;
  unsigned whistle_fx;
  bool whistle_blow_on;
  const char* whistle_fx_mic_label;
  float fx_level;  // the effects' input, peak, held like whistle_level
  bool whistle_voice_muted;
  int whistle_octave;
  int whistle_volume;
  float whistle_level;
  float whistle_freq;
  bool whistle_voiced;
  int whistle_breath;  // what the breath voices are sending, or -1
  int whistle_dropouts;
  int whistle_reopens;
  double whistle_latency_ms;
  char whistle_device[WHISTLE_DEVICE_NAME_MAX];
  char whistle_error[256];

  // The mandolin, likewise.
  bool mando_on;
  bool mando_selected;
  bool mando_talkbox;
  bool mando_has_input;
  bool mando_recording;
  double mando_rec_seconds;
  unsigned mando_voices;
  int mando_voice[N_KEYS];  // MANDO_VOICES index each key has, or -1
  // And the Wind.
  bool wind_selected;
  int wind_octave, wind_volume;
  int wind_voice[N_KEYS];   // WIND_VOICES index each key has, or -1
  float mando_level;        // the input, peak, held like fx_level
  float mando_hz;           // what the tuner last heard, or 0
  uint64_t mando_heard_ns;  // and when

  // Speech recognition (F8).
  char speech_state[160];
  char speech_heard[200];
  char speech_action[64];
  float speech_level;  // peak, held and decaying here
  double speech_gate_db;
  bool speech_gate_open;
} Snapshot;

// How many times the watchdog (see "Keeping the audio open") has had to bring
// the microphone back, shown on the whistle row so it isn't a secret.
static int whistle_reopens;
// The same for the output, on the audio row, and how long it has been since
// the output last asked for a block, in seconds: 0 while it's playing.
static int output_reopens;
static int output_stalled_s;

static void take_snapshot(Snapshot* s) {
  LOCK();
  for (int i = 0; i < N_KEYS; i++) {
    s->lit[i] = KEYS[i].label ? key_is_lit(&KEYS[i]) : false;
    s->selected[i] = key_is_selected_endpoint(&KEYS[i]);
    s->dead[i] = key_is_dead(&KEYS[i]);
    s->drone_voice[i] = drone_voice_on_key(&KEYS[i]);
    s->breath_voice[i] = breath_voice_on_key(&KEYS[i]);
    s->jawharp_voice[i] = jawharp_voice_on_key(&KEYS[i]);
    s->mando_voice[i] = mando_voice_on_key(&KEYS[i]);
    s->wind_voice[i] = wind_voice_on_key(&KEYS[i]);
  }
  s->wind_selected = wind_selected;
  s->wind_octave = wind_octave;
  s->wind_volume = wind_volume;
  int sel = c->selected_endpoint;
  s->selected_endpoint = sel;
  s->root_note = root_note;
  s->active_note = active_note();
  scale_degree(s->active_note, s->degree, sizeof(s->degree));
  s->octave_delta = c->octave_deltas[sel];
  s->volume_delta = c->volume_deltas[sel];
  s->air = (int)air;
  s->bpm = current_beat_ns > 0 ? (int)(60 * NS_PER_SEC / current_beat_ns) : 0;
  for (int i = 0; i < N_ENDPOINTS; i++) {
    s->on[i] = c->on[i];
    s->talkbox[i] = c->talkbox[i];
  }
  memcpy(s->midi, midi_activity, sizeof(s->midi));
  s->now_ns = now();
  s->gain = synth_gain;
  snprintf(s->audio_device, sizeof(s->audio_device), "%s", audio_device);
  s->audio_to_vsl =
    atomic_load_explicit(&vsl_link_active, memory_order_relaxed);
  s->rig_mode = atomic_load_explicit(&rig_mode, memory_order_relaxed);
  snprintf(s->output_rate_note, sizeof(s->output_rate_note), "%s",
           output_rate_note);
  s->output_reopens = output_reopens;
  s->output_stalled_s = output_stalled_s;
  // Asked for an interface and playing out of the system default: the
  // interface has gone, or wouldn't open.
  bool fell_back = strcmp(audio_device, "default") == 0 &&
                   strcmp(wanted_output, "default") != 0;
  snprintf(s->output_wanted, sizeof(s->output_wanted), "%s",
           fell_back ? wanted_output : "");
  snprintf(s->talkbox_device, sizeof(s->talkbox_device), "%s",
           talkbox_device_name);
  snprintf(s->talkbox_error, sizeof(s->talkbox_error), "%s", talkbox_error);

  s->whistle_available = whistle_available;
  s->whistle_on = whistle_on;
  s->whistle_selected = whistle_selected;
  s->whistle_voice = whistle_voice;
  s->whistle_fx = whistle_fx;
  s->whistle_blow_on = whistle_blow_on;
  s->whistle_fx_mic_label = whistle_fx_mic_label();
  float fx_level =
    atomic_exchange_explicit(&whistle_meter_fx_level, 0, memory_order_relaxed)
      / 10000.0f;
  static float fx_hold;
  static uint64_t fx_hold_ns;
  uint64_t fx_now = now();
  if (fx_level >= fx_hold || fx_now - fx_hold_ns > 1500000000ULL) {
    fx_hold = fx_level;
    fx_hold_ns = fx_now;
  }
  s->fx_level = fx_hold;
  s->whistle_voice_muted = whistle_voice_muted;
  s->whistle_octave = whistle_octave;
  s->whistle_volume = whistle_volume;
  // Peak-hold for a second and a half.  The audio thread reports the loudest
  // it heard since the last read, which at 60Hz is a 16ms window: read raw it
  // flickers far too fast to set the full-blow knob against, and it drops to
  // zero between notes.  Holding the highest recent value is what makes it a
  // number you can whistle at and then go and type in.
  float level =
    atomic_exchange_explicit(&whistle_meter_level, 0, memory_order_relaxed)
      / 10000.0f;
  static float peak_hold;
  static uint64_t peak_hold_ns;
  uint64_t now_ns = now();
  if (level >= peak_hold || now_ns - peak_hold_ns > 1500000000ULL) {
    peak_hold = level;
    peak_hold_ns = now_ns;
  }
  s->whistle_level = peak_hold;
  s->whistle_freq =
    atomic_load_explicit(&whistle_meter_freq, memory_order_relaxed) / 100.0f;
  s->whistle_voiced =
    atomic_load_explicit(&whistle_meter_voiced, memory_order_relaxed) != 0;
  s->whistle_dropouts =
    atomic_load_explicit(&whistle_dropouts, memory_order_relaxed);
  s->whistle_reopens = whistle_reopens;
  s->whistle_breath =
    atomic_load_explicit(&whistle_breath_cc, memory_order_relaxed);
  s->whistle_latency_ms = whistle_latency_ms;
  snprintf(s->whistle_device, sizeof(s->whistle_device), "%s",
           whistle_input_name);
  snprintf(s->whistle_error, sizeof(s->whistle_error), "%s",
           whistle_input_error);

  s->mando_on = mando_on;
  s->mando_selected = mando_selected;
  s->mando_talkbox = mando_talkbox;
  s->mando_has_input = whistle_available && mando_has_input();
  s->mando_recording = mando_rec_running();
  s->mando_rec_seconds = s->mando_recording
    ? atomic_load(&mando_rec_frames) / mando_rec.rate : 0;
  s->mando_voices = mando_voices;
  float mando_level =
    atomic_exchange_explicit(&mando_meter_level, 0, memory_order_relaxed)
      / 10000.0f;
  static float mando_hold;
  static uint64_t mando_hold_ns;
  if (mando_level >= mando_hold || now_ns - mando_hold_ns > 1500000000ULL) {
    mando_hold = mando_level;
    mando_hold_ns = now_ns;
  }
  s->mando_level = mando_hold;
  // The last note the tuner heard stays up a moment after it stops, so a
  // plucked string can be read as it rings away.
  float mando_hz =
    atomic_load_explicit(&mando_meter_hz, memory_order_relaxed) / 100.0f;
  if (mando_hz > 0) {
    s->mando_hz = mando_hz;
    s->mando_heard_ns = now_ns;
  } else if (now_ns - s->mando_heard_ns > 1500000000ULL) {
    s->mando_hz = 0;
  }

  snprintf(s->speech_state, sizeof(s->speech_state), "%s", speech_state);
  snprintf(s->speech_heard, sizeof(s->speech_heard), "%s", speech_heard_text);
  snprintf(s->speech_action, sizeof(s->speech_action), "%s",
           speech_last_action);
  // Held and let fall, since it's refilled 20 times a second and drawn 60.
  s->speech_level = fmaxf(s->speech_level * 0.93f, speech_level);
  speech_level = 0;
  s->speech_gate_db = speech_gate_db;
  s->speech_gate_open = speech_gate_open;
  UNLOCK();
}

// ---------------------------------------------------------------------------
// The keyboard view
// ---------------------------------------------------------------------------

// Sized so the whole status block stays readable from a few feet back with
// the window maximized on a laptop screen.
#define STATUS_HEIGHT 212.0
#define KEY_GAP 4.0
#define VIEW_PAD 14.0

// The endpoint the modifier keys act on.  Deliberately not one of the group
// colours, since it has to read on top of any of them.
#define SELECTED_COLOR [NSColor colorWithSRGBRed:1.00 green:0.93 blue:0.30 \
                                            alpha:1]

@interface JammerView : NSView {
  Snapshot snapshot;
  // Momentary keys have no lasting state, so flash them briefly when struck.
  NSTimeInterval flash_time[N_KEYS];
  // Where the key signature is drawn, so a click there can open the picker.
  NSRect root_note_rect;
}
- (void)strikeKeyAtIndex:(int)index selecting:(BOOL)selecting;
- (void)flashKeyAtIndex:(int)index;
- (int)indexForVirtualKeyCode:(int)vk;
@end

// ---------------------------------------------------------------------------
// Logging what's played on the laptop
//
// Key strikes, root-note picks and what speech does go out as MIDI on a
// virtual source, "Jammer Keys", so anything recording MIDI (VSL Mixer does,
// with Jammer linked) gets them alongside the pedals, breath and piano, in
// time with the audio -- and `jammer-mac --render` (render.h) can play a
// recording, edited or not, back through jammer.  Jammer itself never
// listens to it: connect_midi_sources() passes over anything named "jammer".
//
//   strike         channel 16 note on/off, note = the key's macOS virtual
//                  keycode (kVK_*), 50ms long; stable if the layout moves.
//                  Typed, clicked or spoken, all the same.
//   shift-strike   the same on channel 15 (selects instead of toggling,
//                  or adds a voice instead of replacing it)
//   root note      channel 16 CC 20, value = what change_key() got
//   mode           channel 16 CC 21, value = musical_mode, when spoken
//   chord number   channel 16 CC 22, value = the number, when spoken
//
// A recording that starts partway through a set needs what came before too,
// or a render would start from a fresh launch's state.  So everything logged
// is also kept, and when VSL Mixer says it has started recording (CC 119 on
// channel 16 from its own source, "VSL Mixer") it all goes out again at once
// between CC 118 = 127 and CC 118 = 0, for render.h to replay first.
// ---------------------------------------------------------------------------

#define KEYS_LOG_STRIKE_CH 15        // zero-based: channel 16
#define KEYS_LOG_SELECT_CH 14        // channel 15
#define KEYS_LOG_ROOT_CC 20
#define KEYS_LOG_MODE_CC 21
#define KEYS_LOG_NUMBER_CC 22
#define KEYS_LOG_HISTORY_CC 118      // 127 before the history, 0 after
#define KEYS_LOG_REQUEST_CC 119      // from VSL Mixer: recording started
static MIDIEndpointRef keys_log_source;

// Everything logged since launch, three bytes each.  Under the lock.
static Byte (*keys_history)[3];
static size_t keys_history_len, keys_history_cap;

static uint64_t keys_log_ns_to_host(uint64_t ns) {
  static mach_timebase_info_data_t tb;
  if (!tb.numer) mach_timebase_info(&tb);
  return ns * tb.denom / tb.numer;
}

// `n` three-byte messages, the i'th at times[i].  Not under the lock: it's
// only CoreMIDI.
static void keys_log_send(const Byte (*msgs)[3], const uint64_t* times, size_t n) {
  if (!keys_log_source) return;
  Byte buf[1024];
  MIDIPacketList* list = (MIDIPacketList*)buf;
  MIDIPacket* p = MIDIPacketListInit(list);
  for (size_t i = 0; i < n; i++) {
    MIDIPacket* next = MIDIPacketListAdd(list, sizeof buf, p, times[i], 3, msgs[i]);
    if (!next) {   // full: send what's there and start another
      MIDIReceived(keys_log_source, list);
      p = MIDIPacketListInit(list);
      next = MIDIPacketListAdd(list, sizeof buf, p, times[i], 3, msgs[i]);
    }
    p = next;
  }
  MIDIReceived(keys_log_source, list);
}

// Logs one message (a strike is its note on; the note off is only for
// whatever displays it).  Caller holds the lock.
static void keys_log_locked(Byte status, Byte d1, Byte d2) {
  if (keys_history_len == keys_history_cap) {
    keys_history_cap = keys_history_cap ? 2 * keys_history_cap : 256;
    keys_history = realloc(keys_history, keys_history_cap * sizeof *keys_history);
  }
  Byte* m = keys_history[keys_history_len++];
  m[0] = status; m[1] = d1; m[2] = d2;
  uint64_t t = mach_absolute_time();
  if ((status & 0xf0) == 0x90) {
    Byte msgs[2][3] = {{status, d1, d2}, {0x80 | (status & 0x0f), d1, 0}};
    uint64_t times[2] = {t, t + keys_log_ns_to_host(50000000ull)};
    keys_log_send(msgs, times, 2);
  } else {
    Byte msg[1][3] = {{status, d1, d2}};
    keys_log_send(msg, &t, 1);
  }
}

static void log_strike_locked(const Key* key, bool selecting) {
  if (key->vk < 0 || key->vk > 127) return;
  keys_log_locked(0x90 | (selecting ? KEYS_LOG_SELECT_CH : KEYS_LOG_STRIKE_CH),
                  (Byte)key->vk, 100);
}

static void log_root_note_locked(int note) {
  keys_log_locked(0xB0 | KEYS_LOG_STRIKE_CH, KEYS_LOG_ROOT_CC, (Byte)(note & 0x7f));
}

static void log_speech_locked(const SwAction* action) {
  Byte cc = action->kind == SW_KEY ? KEYS_LOG_ROOT_CC
          : action->kind == SW_MODE ? KEYS_LOG_MODE_CC
          : action->kind == SW_NUMBER ? KEYS_LOG_NUMBER_CC : 0;
  if (cc) keys_log_locked(0xB0 | KEYS_LOG_STRIKE_CH, cc, (Byte)(action->value & 0x7f));
}

// VSL Mixer has started recording: everything so far, between markers.
static void keys_log_send_history(void) {
  LOCK();
  size_t n = keys_history_len;
  Byte (*msgs)[3] = malloc((n + 2) * sizeof *msgs);
  uint64_t* times = malloc((n + 2) * sizeof *times);
  if (msgs && times) {
    msgs[0][0] = 0xB0 | KEYS_LOG_STRIKE_CH; msgs[0][1] = KEYS_LOG_HISTORY_CC; msgs[0][2] = 127;
    memcpy(msgs + 1, keys_history, n * sizeof *msgs);
    msgs[n + 1][0] = 0xB0 | KEYS_LOG_STRIKE_CH; msgs[n + 1][1] = KEYS_LOG_HISTORY_CC; msgs[n + 1][2] = 0;
  }
  UNLOCK();
  if (!msgs || !times) { free(msgs); free(times); return; }
  uint64_t t = mach_absolute_time();
  for (size_t i = 0; i < n + 2; i++) times[i] = t;
  keys_log_send((const Byte (*)[3])msgs, times, n + 2);
  printf("vsl mixer is recording: sent %zu logged actions so far\n", n);
  free(msgs);
  free(times);
}

static NSColor* group_color(KeyGroup group) {
  switch (group) {
  case GROUP_TOGGLE:   return [NSColor colorWithSRGBRed:0.24 green:0.85
                                                   blue:0.47 alpha:1];
  case GROUP_VOICE:    return [NSColor colorWithSRGBRed:1.00 green:0.63
                                                   blue:0.20 alpha:1];
  case GROUP_MODIFIER: return [NSColor colorWithSRGBRed:0.74 green:0.50
                                                   blue:1.00 alpha:1];
  case GROUP_GLOBAL:   return [NSColor colorWithSRGBRed:0.25 green:0.82
                                                   blue:0.85 alpha:1];
  // Its own colour because it is its own synthesis engine: nothing it does
  // goes through fluidsynth, so it shouldn't read as one of the endpoints.
  case GROUP_WHISTLE:  return [NSColor colorWithSRGBRed:1.00 green:0.42
                                                   blue:0.66 alpha:1];
  case GROUP_NONE:     break;
  }
  return [NSColor colorWithSRGBRed:0.35 green:0.36 blue:0.40 alpha:1];
}

// Text on the keys scales with the keys, so maximizing the window actually
// makes things easier to read rather than just more spread out.
static CGFloat clamped(CGFloat value, CGFloat lo, CGFloat hi) {
  return value < lo ? lo : (value > hi ? hi : value);
}

// "C " -> "C", since note_str() pads to two columns for fixed-width output.
static NSString* note_name(int note) {
  return [@(note_str(note)) stringByTrimmingCharactersInSet:
            NSCharacterSet.whitespaceCharacterSet];
}

// Fonts are looked up once per size and weight and kept.  macOS has, rarely,
// handed back nil for a system font mid-performance, and a nil font in an
// attributes dictionary throws, which AppKit treats as fatal inside drawRect.
// So fall back to plainer fonts, and cache whatever works so it can't
// disappear later.  May still return nil; the drawing code copes.
static NSFont* jammer_font(CGFloat size, NSFontWeight weight, bool mono) {
  static NSMutableDictionary<NSString*, NSFont*>* cache;
  if (!cache) cache = [NSMutableDictionary dictionary];
  NSString* cache_key =
    [NSString stringWithFormat:@"%d %.2f %.3f", mono, size, weight];
  NSFont* font = cache[cache_key];
  if (font) return font;

  if (mono) font = [NSFont monospacedSystemFontOfSize:size weight:weight];
  if (!font) font = [NSFont systemFontOfSize:size weight:weight];
  if (!font) font = [NSFont systemFontOfSize:size];
  if (!font) font = [NSFont userFontOfSize:size];
  if (font) cache[cache_key] = font;
  return font;
}

static NSFont* mono_font(CGFloat size, NSFontWeight weight) {
  return jammer_font(size, weight, true);
}

static NSFont* ui_font(CGFloat size, NSFontWeight weight) {
  return jammer_font(size, weight, false);
}

static CGFloat text_width(NSString* s, NSFont* font) {
  if (!s || !font) return 0;
  return [s sizeWithAttributes:@{NSFontAttributeName: font}].width;
}

@implementation JammerView

- (BOOL)isFlipped { return YES; }
- (BOOL)acceptsFirstResponder { return YES; }

- (int)indexForVirtualKeyCode:(int)vk {
  // Mac laptops label backspace "delete"; accept the full-keyboard forward
  // delete for it too.
  if (vk == kVK_ForwardDelete) vk = kVK_Delete;
  for (int i = 0; i < N_KEYS; i++) {
    if (KEYS[i].vk == vk && KEYS[i].label) return i;
  }
  return -1;
}

// Shift over an endpoint's on/off key selects that endpoint for the modifier
// keys instead of toggling it, which is what the number row used to do.
- (void)strikeKeyAtIndex:(int)index selecting:(BOOL)selecting {
  if (index < 0 || index >= N_KEYS) return;
  const Key* key = &KEYS[index];
  if (!key->label) return;

  LOCK();
  strike_key_locked(key, selecting);
  UNLOCK();
  [self flashKeyAtIndex:index];
}

- (void)flashKeyAtIndex:(int)index {
  flash_time[index] = [NSDate timeIntervalSinceReferenceDate];
  [self setNeedsDisplay:YES];
}

// Geometry: the layout is N_LAYOUT_COLS x N_LAYOUT_ROWS key units, and a key
// unit is square.  Whichever of width and height runs out first sets the
// scale, and the keyboard is centred in what's left, so going full screen
// makes the keys bigger rather than stretching them out of shape.
- (NSRect)keyboardRect {
  NSRect b = self.bounds;
  double avail_w = b.size.width - 2 * VIEW_PAD;
  double avail_h = b.size.height - STATUS_HEIGHT - VIEW_PAD;
  double unit = MIN(avail_w / N_LAYOUT_COLS, avail_h / N_LAYOUT_ROWS);
  double w = unit * N_LAYOUT_COLS;
  double h = unit * N_LAYOUT_ROWS;
  return NSMakeRect(VIEW_PAD + (avail_w - w) / 2,
                    STATUS_HEIGHT + (avail_h - h) / 2, w, h);
}

- (NSRect)rectForKey:(const Key*)key {
  NSRect kb = [self keyboardRect];
  double unit = kb.size.width / N_LAYOUT_COLS;
  double h = key->h > 0 ? key->h : 1.0;
  return NSMakeRect(kb.origin.x + key->x * unit,
                    kb.origin.y + key->row * unit,
                    key->w * unit - KEY_GAP,
                    h * unit - KEY_GAP);
}

- (void)drawString:(NSString*)s
            inRect:(NSRect)rect
              font:(NSFont*)font
             color:(NSColor*)color
           centered:(BOOL)centered {
  if (!s || !font || !color) return;  // a blank label beats a crash on stage
  NSMutableParagraphStyle* style =
    [[NSMutableParagraphStyle defaultParagraphStyle] mutableCopy];
  style.alignment = centered ? NSTextAlignmentCenter : NSTextAlignmentLeft;
  style.lineBreakMode = NSLineBreakByClipping;
  [s drawInRect:rect withAttributes:@{
    NSFontAttributeName: font,
    NSForegroundColorAttributeName: color,
    NSParagraphStyleAttributeName: style,
  }];
}

// Centres possibly-multi-line text in both directions.
- (void)drawCentered:(NSString*)s
              inRect:(NSRect)rect
                font:(NSFont*)font
               color:(NSColor*)color {
  if (!s || !font) return;
  NSInteger lines = [[s componentsSeparatedByString:@"\n"] count];
  CGFloat text_h = lines * font.pointSize * 1.22;
  [self drawString:s
            inRect:NSMakeRect(rect.origin.x,
                              rect.origin.y + (rect.size.height - text_h) / 2,
                              rect.size.width, text_h + 2)
              font:font
             color:color
          centered:YES];
}

- (void)drawKey:(const Key*)key index:(int)i {
  NSRect r = [self rectForKey:key];
  NSBezierPath* path = [NSBezierPath bezierPathWithRoundedRect:r
                                                       xRadius:6 yRadius:6];

  // Sweep Bass is whole-rig, and acts like it, but it shapes the sound
  // the way Pulse does, so it's coloured with it.
  bool shapes = key->note == BASS_SWEEP;
  NSColor* color = group_color(shapes ? GROUP_MODIFIER : key->group);
  // The Breath Gate's layers are blue: unlike the orange voice keys around
  // them, which pick one, any of these can be on at once, and over the pad.
  // So is the drum's Grid Hat, which isn't a kit like the others but a
  // layer over whichever is on, or over a drum synth the pedals play.  And
  // BREATH HARD, a voice key with no kit on it, is a modifier on the drum.
  bool drum_keys = snapshot.selected_endpoint == ENDPOINT_DRUM &&
                   !snapshot.whistle_selected && !snapshot.mando_selected &&
                   !snapshot.wind_selected &&
                   key->drum_label && key->drum_lit == LIT_EP_FLAG;
  if (snapshot.breath_voice[i] >= 0 ||
      (drum_keys && key->drum_arg == FLAG_GRID_HAT)) {
    color = [NSColor colorWithSRGBRed:0.36 green:0.56 blue:1.00 alpha:1];
  } else if (drum_keys && key->group == GROUP_VOICE) {
    color = group_color(GROUP_MODIFIER);
  } else if (snapshot.selected_endpoint == ENDPOINT_DRUM &&
             !snapshot.whistle_selected && !snapshot.mando_selected &&
             !snapshot.wind_selected && key->drum_label &&
             key->drum_lit == LIT_DRUM_VOICE) {
    color = group_color(GROUP_VOICE);  // a kit, on a modifier's key
  }
  bool lit = snapshot.lit[i];
  // A key with no label at all is filler; a voice key whose drum label is
  // empty does nothing while the drum is selected.  Both draw as dead keys.
  // Not while the whistle is selected, though: then the voice keys are its,
  // whichever endpoint was selected before it.
  bool blank_on_drum = snapshot.selected_endpoint == ENDPOINT_DRUM &&
                       !snapshot.whistle_selected &&
                       !snapshot.mando_selected &&
                       !snapshot.wind_selected &&
                       key->drum_label && key->drum_label[0] == '\0';
  bool unbound = (key->label == NULL) || blank_on_drum || snapshot.dead[i];
  bool selected = snapshot.selected[i];

  NSTimeInterval since_flash =
    [NSDate timeIntervalSinceReferenceDate] - flash_time[i];
  bool flashing = since_flash < 0.18;

  if (lit) {
    [[color colorWithAlphaComponent:0.90] setFill];
  } else if (flashing) {
    [[color colorWithAlphaComponent:0.55] setFill];
  } else if (unbound) {
    [[NSColor colorWithSRGBRed:0.11 green:0.11 blue:0.13 alpha:1] setFill];
  } else {
    [[NSColor colorWithSRGBRed:0.16 green:0.17 blue:0.20 alpha:1] setFill];
  }
  [path fill];

  // The endpoint the modifier keys currently act on gets its own outline,
  // whether or not that endpoint is switched on.
  if (selected) {
    [SELECTED_COLOR setStroke];
    path.lineWidth = 4.0;
  } else {
    [[color colorWithAlphaComponent:unbound ? 0.25 : (lit ? 1.0 : 0.5)]
      setStroke];
    path.lineWidth = 1.0;
  }
  [path stroke];

  // Key cap letter, small, top left.
  CGFloat cap_size = clamped(r.size.height * 0.145, 9, 17);
  NSColor* cap_color = lit
    ? [NSColor colorWithWhite:0.08 alpha:0.75]
    : [NSColor colorWithWhite:unbound ? 0.35 : 0.62 alpha:1];
  [self drawString:@(key->cap)
            inRect:NSMakeRect(r.origin.x + 6, r.origin.y + 3,
                              r.size.width - 10, cap_size + 5)
              font:mono_font(cap_size, NSFontWeightBold)
             color:cap_color
          centered:NO];

  if (unbound) return;

  // An endpoint that's on the talkbox carries F2's tag in the corner, since
  // otherwise the only way to tell is to select it and look at F2.  And the
  // mandolin, likewise.
  if ((key->lit == LIT_EP_ON && snapshot.talkbox[key->arg]) ||
      (key->lit == LIT_MANDO_ON && snapshot.mando_talkbox)) {
    NSFont* tag_font = mono_font(cap_size * 0.85, NSFontWeightBold);
    NSString* tag = @"TB";
    CGFloat tag_w = text_width(tag, tag_font) + 8;
    CGFloat tag_h = cap_size + 2;
    NSRect tag_rect = NSMakeRect(NSMaxX(r) - tag_w - 5, r.origin.y + 4,
                                 tag_w, tag_h);
    [group_color(GROUP_MODIFIER) setFill];
    [[NSBezierPath bezierPathWithRoundedRect:tag_rect xRadius:3 yRadius:3]
      fill];
    [self drawCentered:tag
                inRect:tag_rect
                  font:tag_font
                 color:[NSColor colorWithWhite:0.06 alpha:1]];
  }

  // What it does, under the cap letter.
  const char* label = key->label;
  const char* shortname = key->shortname;
  if (snapshot.selected_endpoint == ENDPOINT_DRUM && key->drum_label) {
    label = key->drum_label;
  }
  // So do the drones' pads, and like the whistle's they have no paper tab.
  if (snapshot.drone_voice[i] >= 0) {
    label = DRONE_VOICES[snapshot.drone_voice[i]].label;
    shortname = NULL;
  }
  // And the Breath Gate's own voices, and the jaw harp's.
  if (snapshot.breath_voice[i] >= 0) {
    label = BREATH_VOICES[snapshot.breath_voice[i]].label;
    shortname = NULL;
  }
  if (snapshot.jawharp_voice[i] >= 0) {
    label = JAWHARP_VOICES[snapshot.jawharp_voice[i]].label;
    shortname = NULL;
  }
  // The whistle's voices take over the voice keys while it is selected,
  // the same way the drum kits do.  They have no paper tab on the real
  // keyboard, so the name gets the whole key.
  int whistle_voice_index = -1;
  if (snapshot.whistle_selected && key->group == GROUP_VOICE) {
    whistle_voice_index = whistle_voice_for_note(key->note);
    if (whistle_voice_index >= 0) {
      label = whistle_voice_label(whistle_voice_index);
      shortname = NULL;
    }
  }
  // F2 says which input the vocal effects hear.
  if (snapshot.whistle_selected && key->note == F2) {
    label = snapshot.whistle_fx_mic_label;
    shortname = NULL;
  }
  // And its vocal effects take over the row keys it has no other use for.
  if (snapshot.whistle_selected && key->group != GROUP_VOICE &&
      whistle_fx_for_note(key->note)) {
    label = WHISTLE_FX[whistle_fx_for_note(key->note)].label;
    shortname = NULL;
  }
  // And the mandolin's.
  if (snapshot.mando_voice[i] >= 0) {
    label = MANDO_VOICES[snapshot.mando_voice[i]].label;
    shortname = NULL;
  }
  // And the Wind's.
  if (snapshot.wind_voice[i] >= 0) {
    label = WIND_VOICES[snapshot.wind_voice[i]].label;
    shortname = NULL;
  }
  NSString* text = @(label);  // embedded \n in the table splits lines

  // Keys that carry a running value show it instead of a static label -- the
  // whistle's own when it is what they are moving.
  int octave_delta = snapshot.whistle_selected ? snapshot.whistle_octave
    : snapshot.wind_selected ? snapshot.wind_octave : snapshot.octave_delta;
  int volume_delta = snapshot.whistle_selected
    ? snapshot.whistle_volume - WHISTLE_VOLUME_DEFAULT
    : snapshot.wind_selected ? snapshot.wind_volume : snapshot.volume_delta;
  if (key->lit == LIT_OCTAVE && octave_delta != 0) {
    text = [NSString stringWithFormat:@"OCT\n%+d", octave_delta];
  } else if (key->lit == LIT_VOLUME && volume_delta != 0) {
    text = [NSString stringWithFormat:@"VOL\n%+d", volume_delta];
  }

  NSColor* text_color = lit ? [NSColor colorWithWhite:0.06 alpha:1]
                            : [NSColor colorWithWhite:0.88 alpha:1];

  CGFloat cap_room = cap_size + 6;
  NSRect body = NSMakeRect(r.origin.x + 2, r.origin.y + cap_room,
                           r.size.width - 4, r.size.height - cap_room - 4);
  if (body.size.height < 10) return;

  if (!shortname) {
    [self drawCentered:text
                inRect:body
                  font:ui_font(clamped(r.size.height * 0.19, 9, 24),
                                NSFontWeightSemibold)
                 color:text_color];
    return;
  }

  // The abbreviation written on the paper tab stuck to the real keyboard goes
  // on top, big, so the screen and the keyboard read the same; the spelled-out
  // name fills what's left.
  CGFloat short_size = clamped(r.size.height * 0.27, 11, 32);
  CGFloat short_h = MIN(short_size * 1.25, body.size.height * 0.55);
  [self drawCentered:@(shortname)
              inRect:NSMakeRect(body.origin.x, body.origin.y,
                                body.size.width, short_h)
                font:ui_font(short_size, NSFontWeightHeavy)
               color:text_color];
  [self drawCentered:text
              inRect:NSMakeRect(body.origin.x, body.origin.y + short_h,
                                body.size.width, body.size.height - short_h)
                font:ui_font(clamped(r.size.height * 0.145, 8.5, 17),
                              NSFontWeightSemibold)
               color:[text_color colorWithAlphaComponent:0.82]];
}

// ---------------------------------------------------------------------------
// Status block
// ---------------------------------------------------------------------------

- (void)drawStatus {
  NSRect b = self.bounds;
  CGFloat width = b.size.width - 2 * VIEW_PAD;

  // Line 1: the key, which is a button -- click it to pick another -- then
  // the mode, tempo and air.
  NSFont* note_font = mono_font(30, NSFontWeightBold);
  NSString* note_text = [NSString stringWithFormat:@"%@ ▾",
                         note_name(snapshot.root_note)];
  // Sized for the widest name, so what follows doesn't move with the key.
  CGFloat note_w = text_width(@"C# ▾", note_font);

  root_note_rect = NSMakeRect(VIEW_PAD, 8, note_w + 26, 44);
  NSBezierPath* pill = [NSBezierPath bezierPathWithRoundedRect:root_note_rect
                                                      xRadius:8 yRadius:8];
  [[NSColor colorWithSRGBRed:0.17 green:0.18 blue:0.23 alpha:1] setFill];
  [pill fill];
  [[NSColor colorWithWhite:0.45 alpha:1] setStroke];
  pill.lineWidth = 1.5;
  [pill stroke];
  [self drawCentered:note_text
              inRect:root_note_rect
                font:note_font
               color:[NSColor colorWithWhite:0.97 alpha:1]];

  // Every field in the status rows keeps a fixed number of columns, blank
  // when there's nothing to show, so a value changing never shoves the rest
  // of its row sideways.
  NSMutableString* line = [NSMutableString string];
  // The note in play, and where it sits in the key.
  [line appendFormat:@"%@ %@   ",
                     [note_name(snapshot.active_note)
                       stringByPaddingToLength:2 withString:@" "
                               startingAtIndex:0],
                     [@(snapshot.degree)
                       stringByPaddingToLength:4 withString:@" "
                               startingAtIndex:0]];
  if (snapshot.bpm > 0) {
    [line appendFormat:@"%3d bpm   ", snapshot.bpm];
  } else {
    [line appendString:@"          "];
  }
  [line appendFormat:@"air %3d", snapshot.air];
  CGFloat rest_x = NSMaxX(root_note_rect) + 18;
  [self drawString:line
            inRect:NSMakeRect(rest_x, 14, b.size.width - rest_x - VIEW_PAD, 36)
              font:mono_font(25, NSFontWeightMedium)
             color:[NSColor colorWithWhite:0.95 alpha:1]
          centered:NO];

  // Line 2: which endpoints are making sound right now, each in a place of
  // its own.
  NSMutableString* playing = [NSMutableString stringWithString:@"on: "];
  bool any = snapshot.whistle_on || snapshot.mando_on;
  for (int i = 0; i < N_ENDPOINTS; i++) any = any || snapshot.on[i];
  for (int i = 0; i <= N_ENDPOINTS + 1; i++) {
    const char* name = i < N_ENDPOINTS ? ENDPOINT_NAMES[i]
                     : i == N_ENDPOINTS ? "Whistle" : "Mandolin";
    bool on = i < N_ENDPOINTS ? snapshot.on[i]
            : i == N_ENDPOINTS ? snapshot.whistle_on : snapshot.mando_on;
    if (!any && i == 0) {
      [playing appendFormat:@"%-*s", (int)strlen(name), "-"];
    } else {
      [playing appendFormat:@"%-*s", (int)strlen(name), on ? name : ""];
    }
    if (i < N_ENDPOINTS + 1) [playing appendString:@"  "];
  }

  [self drawString:playing
            inRect:NSMakeRect(VIEW_PAD, 58, width, 26)
              font:mono_font(19, NSFontWeightMedium)
             color:[NSColor colorWithSRGBRed:0.24 green:0.85
                                        blue:0.47 alpha:1]
          centered:NO];

  [self drawMidiRow];
  [self drawAudioRow];
  [self drawWhistleRow];
  [self drawSpeechRow];
}

// One entry per MIDI source, with a dot that lights when something arrives and
// the last message alongside it.
- (void)drawMidiRow {
  NSFont* font = mono_font(17, NSFontWeightRegular);
  CGFloat x = VIEW_PAD;
  CGFloat y = 90;

  int kinds[] = {SRC_FEET, SRC_BREATH, SRC_PIANO};
  for (int i = 0; i < 3; i++) {
    MidiActivity* a = &snapshot.midi[kinds[i]];

    // Fade the dot out over a third of a second after the last message.
    double age = a->last_ns
      ? (double)(snapshot.now_ns - a->last_ns) / NS_PER_SEC : 999;
    double heat = age < 0.33 ? 1.0 - (age / 0.33) : 0.0;

    NSColor* dot;
    if (!a->connected) {
      dot = [NSColor colorWithSRGBRed:0.55 green:0.20 blue:0.20 alpha:1];
    } else if (a->count == 0) {
      dot = [NSColor colorWithWhite:0.32 alpha:1];  // present but silent
    } else {
      dot = [NSColor colorWithSRGBRed:0.24 green:0.55 + 0.35 * heat
                                 blue:0.47 alpha:0.55 + 0.45 * heat];
    }
    [dot setFill];
    [[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(x, y + 6, 12, 12)] fill];
    x += 18;

    char value[32];
    if (!a->connected) {
      snprintf(value, sizeof(value), "--");
    } else if (a->count == 0) {
      snprintf(value, sizeof(value), "(silent)");
    } else if ((a->status & 0xf0) == MIDI_CC) {
      snprintf(value, sizeof(value), "cc%d=%d", a->data1, a->data2);
    } else if (kinds[i] == SRC_FEET && pedal_number(a->data1)) {
      snprintf(value, sizeof(value), "%d v%d", pedal_number(a->data1),
               a->data2);
    } else {
      snprintf(value, sizeof(value), "%s%d v%d",
               note_str(a->data1), a->data1 / 12 - 1, a->data2);
    }
    // Wide enough for "cc127=127" and "C#-1 v127".
    NSString* text = [NSString stringWithFormat:@"%-7s %-9s",
                      source_kind_name(kinds[i]), value];

    CGFloat w = text_width(text, font);
    [self drawString:text
              inRect:NSMakeRect(x, y, w + 6, 24)
                font:font
               color:[NSColor colorWithWhite:a->connected ? 0.72 : 0.5 alpha:1]
            centered:NO];
    x += w + 30;
  }
}

// Where the sound is going, and how loud, on a row of its own -- both are set
// from the Audio Output menu and both are worth checking before a gig.
- (void)drawAudioRow {
  NSFont* font = mono_font(17, NSFontWeightRegular);
  CGFloat y = 120;

  // %@, not %s, for anything that isn't plain ASCII: %s takes the system's
  // old 8-bit encoding, which turns a UTF-8 arrow into three wrong letters.
  NSMutableString* audio = [NSMutableString
    stringWithFormat:@"♪ %@%@   vol %3d%%%@",
                     @(snapshot.audio_device),
                     !snapshot.audio_to_vsl ? @""
                       : snapshot.rig_mode == RIG_NONE ? @" → VSL Mixer"
                       : [NSString stringWithFormat:@" → VSL Mixer, mode %c",
                          'A' + snapshot.rig_mode - RIG_A],
                     (int)(snapshot.gain * 100 + 0.5),
                     snapshot.output_rate_note[0]
                       ? [NSString stringWithFormat:@"   (%@)",
                          @(snapshot.output_rate_note)] : @""];
  // What's wrong with the output, if anything is: you'd hear it stop, but
  // not why, and you wouldn't hear it move to the laptop's speakers from the
  // other side of a PA.  Red while nothing is asking for audio.
  bool trouble = false;
  if (snapshot.output_stalled_s > 0) {
    [audio appendFormat:@"   NO AUDIO %ds", snapshot.output_stalled_s];
    trouble = true;
  }
  if (snapshot.output_wanted[0]) {
    [audio appendFormat:@"   no %@", @(snapshot.output_wanted)];
  }
  if (snapshot.output_reopens > 0) {
    [audio appendFormat:@"   reopened %d×", snapshot.output_reopens];
  }
  [self drawString:audio
            inRect:NSMakeRect(VIEW_PAD, y,
                              self.bounds.size.width - 2 * VIEW_PAD, 24)
              font:font
             color:trouble
               ? [NSColor colorWithSRGBRed:1.00 green:0.30 blue:0.25 alpha:1]
               : [NSColor colorWithSRGBRed:1.00 green:0.63 blue:0.20 alpha:1]
          centered:NO];

  // The mandolin, after it: on or off, and its voices.
  CGFloat x = VIEW_PAD + text_width(audio, font) + 40;
  NSMutableString* mando = [NSMutableString stringWithFormat:@"mandolin %s%@",
                            snapshot.mando_on ? "on " : "off",
                            snapshot.mando_talkbox ? @" → talkbox" : @""];
  if (!snapshot.mando_has_input) {
    [mando appendString:@"  no input"];
  } else {
    char voices[96] = "";
    for (int v = 0; v < N_MANDO_VOICES; v++) {
      if (!(snapshot.mando_voices & MANDO_BIT(v))) continue;
      if (voices[0]) strncat(voices, "+", sizeof(voices) - strlen(voices) - 1);
      strncat(voices, MANDO_VOICES[v].name,
              sizeof(voices) - strlen(voices) - 1);
    }
    [mando appendFormat:@"  %-24s", voices];
    // The input, in the units its gate is set in.
    [mando appendFormat:@"  in %3.0fdB",
          20 * log10(fmax(snapshot.mando_level, 1e-4))];
    if (snapshot.mando_recording) {
      int t = (int)snapshot.mando_rec_seconds;
      [mando appendFormat:@"  ● rec %d:%02d", t / 60, t % 60];
    }
  }
  NSColor* color = group_color(GROUP_WHISTLE);
  [self drawString:mando
            inRect:NSMakeRect(x, y, self.bounds.size.width - x - VIEW_PAD, 24)
              font:font
             color:!snapshot.mando_has_input
                     ? [NSColor colorWithSRGBRed:0.80 green:0.45
                                            blue:0.45 alpha:1]
                     : [color colorWithAlphaComponent:
                          snapshot.mando_on ? 1.0 : 0.6]
          centered:NO];
}

// The Tuner's guide, over the top of the keyboard while it's on: the note
// the mandolin's playing, how far off it is on a needle, and which string
// that is if it's one of them.
- (void)drawTuner {
  NSRect kb = [self keyboardRect];
  double unit = kb.size.width / N_LAYOUT_COLS;
  NSRect panel = NSInsetRect(NSMakeRect(kb.origin.x, kb.origin.y,
                                        kb.size.width, 3 * unit), unit, 4);
  NSBezierPath* back = [NSBezierPath bezierPathWithRoundedRect:panel
                                                       xRadius:14
                                                       yRadius:14];
  [[NSColor colorWithSRGBRed:0.07 green:0.075 blue:0.09 alpha:0.96] setFill];
  [back fill];
  NSColor* pink = group_color(GROUP_WHISTLE);
  [pink setStroke];
  back.lineWidth = 2;
  [back stroke];

  NSColor* dim = [NSColor colorWithWhite:0.45 alpha:1];
  NSColor* bright = [NSColor colorWithWhite:0.97 alpha:1];
  double hz = snapshot.mando_hz;
  double exact = hz > 0 ? 69 + 12 * log2(hz / 440) : 0;
  int note = (int)lround(exact);
  double cents = 100 * (exact - note);
  bool fresh = hz > 0 && snapshot.now_ns - snapshot.mando_heard_ns <
                           200000000ULL;
  NSColor* needle_color =
    fabs(cents) <= 3 ? [NSColor colorWithSRGBRed:0.30 green:0.90
                                            blue:0.45 alpha:1]
    : fabs(cents) <= 15 ? [NSColor colorWithSRGBRed:1.00 green:0.85
                                               blue:0.30 alpha:1]
    : [NSColor colorWithSRGBRed:1.00 green:0.40 blue:0.35 alpha:1];
  if (!fresh) needle_color = [needle_color colorWithAlphaComponent:0.45];

  // The note, big, on the left, and the Hz and cents under it.
  CGFloat h = panel.size.height;
  NSRect note_rect = NSMakeRect(panel.origin.x + 20, panel.origin.y + 8,
                                h * 1.1, h * 0.62);
  [self drawCentered:hz > 0 ? [NSString stringWithFormat:@"%@%d",
                               note_name(note), note / 12 - 1] : @"–"
              inRect:note_rect
                font:ui_font(h * 0.42, NSFontWeightHeavy)
               color:hz > 0 ? (fresh ? bright : dim) : dim];
  NSString* detail = hz > 0
    ? [NSString stringWithFormat:@"%+.0f¢  %.1fHz", cents, hz]
    : @"play a string";
  [self drawCentered:detail
              inRect:NSMakeRect(note_rect.origin.x, NSMaxY(note_rect),
                                note_rect.size.width, h * 0.2)
                font:mono_font(h * 0.1, NSFontWeightMedium)
               color:dim];

  // The needle, -50 to +50 cents.
  CGFloat left = NSMaxX(note_rect) + 30;
  CGFloat right = NSMaxX(panel) - 30;
  CGFloat mid_y = panel.origin.y + h * 0.42;
  CGFloat span = right - left;
  for (int c = -50; c <= 50; c += 10) {
    CGFloat x = left + span * (c + 50) / 100.0;
    CGFloat tall = c == 0 ? h * 0.26 : (c % 50 == 0 ? h * 0.16 : h * 0.10);
    [(c == 0 ? bright : dim) setFill];
    NSRectFill(NSMakeRect(x - (c == 0 ? 1.5 : 1), mid_y - tall / 2,
                          c == 0 ? 3 : 2, tall));
  }
  [[NSColor colorWithWhite:0.25 alpha:1] setFill];
  NSRectFill(NSMakeRect(left, mid_y - 1, span, 2));
  if (hz > 0) {
    CGFloat x = left + span * (fmax(-50, fmin(50, cents)) + 50) / 100.0;
    [needle_color setFill];
    [[NSBezierPath bezierPathWithRoundedRect:NSMakeRect(x - 5,
                                                        mid_y - h * 0.18,
                                                        10, h * 0.36)
                                     xRadius:4 yRadius:4] fill];
  }
  [self drawString:@"♭"
            inRect:NSMakeRect(left - 26, mid_y - h * 0.12, 24, h * 0.24)
              font:ui_font(h * 0.14, NSFontWeightBold)
             color:dim
          centered:YES];
  [self drawString:@"♯"
            inRect:NSMakeRect(right + 2, mid_y - h * 0.12, 24, h * 0.24)
              font:ui_font(h * 0.14, NSFontWeightBold)
             color:dim
          centered:YES];

  // The four strings, the one it's playing lit.
  CGFloat string_w = span / 4;
  for (int i = 0; i < 4; i++) {
    int open = MANDO_STRINGS[i];
    bool this_one = hz > 0 && note == open;
    NSRect r = NSMakeRect(left + i * string_w + string_w * 0.15,
                          panel.origin.y + h * 0.68,
                          string_w * 0.7, h * 0.26);
    NSBezierPath* pill = [NSBezierPath bezierPathWithRoundedRect:r
                                                         xRadius:8
                                                         yRadius:8];
    if (this_one) {
      [needle_color setFill];
      [pill fill];
    } else {
      [[NSColor colorWithWhite:0.3 alpha:1] setStroke];
      pill.lineWidth = 1.5;
      [pill stroke];
    }
    [self drawCentered:[NSString stringWithFormat:@"%@%d", note_name(open),
                        open / 12 - 1]
                inRect:r
                  font:ui_font(h * 0.13, NSFontWeightBold)
                 color:this_one ? [NSColor colorWithWhite:0.06 alpha:1]
                                : dim];
  }
}

// The whistle bass: whether it can run at all, what it's listening to, and
// what it's hearing.  A microphone that isn't working looks exactly like "the
// whistle is broken" otherwise, and a level meter is how you set the gate and
// the full-blow level from the menu without guessing.
- (void)drawWhistleRow {
  NSFont* font = mono_font(17, NSFontWeightRegular);
  CGFloat y = 150;
  NSColor* whistle_color = [NSColor colorWithSRGBRed:1.00 green:0.42
                                                blue:0.66 alpha:1];

  if (!snapshot.whistle_available) {
    NSString* text = snapshot.whistle_error[0]
      ? [NSString stringWithFormat:@"whistle: %s", snapshot.whistle_error]
      : @"whistle: no microphone";
    [self drawString:text
              inRect:NSMakeRect(VIEW_PAD, y,
                                self.bounds.size.width - 2 * VIEW_PAD, 24)
                font:font
               color:[NSColor colorWithSRGBRed:0.80 green:0.45
                                          blue:0.45 alpha:1]
            centered:NO];
    return;
  }

  CGFloat x = VIEW_PAD;

  // A dot that fills while a note is actually being detected, so you can see
  // the gate opening and closing without listening for it.
  NSColor* dot = snapshot.whistle_voiced
    ? whistle_color
    : [NSColor colorWithWhite:snapshot.whistle_on ? 0.32 : 0.22 alpha:1];
  [dot setFill];
  [[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(x, y + 6, 12, 12)] fill];
  x += 18;

  NSMutableString* text = [NSMutableString stringWithString:@"whistle "];
  [text appendFormat:@"%s", snapshot.whistle_on ? "on " : "off"];
  // Wide enough for "eight-oh-eight+voc".
  char voice[96];
  // The voice, then each effect that's on: "reese+voc+vbass".
  voice[0] = '\0';
  if (!snapshot.whistle_voice_muted) {
    snprintf(voice, sizeof(voice), "%s",
             whistle_voice_name(snapshot.whistle_voice));
  }
  for (int i = VFX_VOCODER; i < N_VFX; i++) {
    if (!(snapshot.whistle_fx & VFX_BIT(i))) continue;
    if (voice[0]) strncat(voice, "+", sizeof(voice) - strlen(voice) - 1);
    strncat(voice, WHISTLE_FX[i].name, sizeof(voice) - strlen(voice) - 1);
  }
  // A voice silenced under effects that have since gone off: nothing plays.
  if (!voice[0]) snprintf(voice, sizeof(voice), "silent");
  if (snapshot.whistle_blow_on) {
    strncat(voice, "+blow", sizeof(voice) - strlen(voice) - 1);
  }
  [text appendFormat:@"  %-18s", voice];
  char octave[16] = "";
  if (snapshot.whistle_octave != 0) {
    snprintf(octave, sizeof(octave), "%+doct", snapshot.whistle_octave);
  }
  [text appendFormat:@" %-5s", octave];
  // The level the detector heard while a note was sounding, which is the
  // number the full-blow knob is set against.
  [text appendFormat:@"   lvl %5.3f", snapshot.whistle_level];
  if (snapshot.whistle_breath >= 0) {
    [text appendFormat:@"   breath %3d", snapshot.whistle_breath];
  }
  // The effects' input, in the units their gate is set in.
  if (snapshot.whistle_fx) {
    [text appendFormat:@"   fx %3.0fdB",
          20 * log10(fmax(snapshot.fx_level, 1e-4))];
  }
  char heard[16] = "";
  if (snapshot.whistle_voiced && snapshot.whistle_freq > 0) {
    int midi = whistle_hz_to_note(snapshot.whistle_freq);
    snprintf(heard, sizeof(heard), "%s%d", note_str(midi), midi / 12 - 1);
  }
  [text appendFormat:@"   %-4s", heard];
  [text appendFormat:@"   ♪ %s", snapshot.whistle_device];
  // What the whistle adds on top of fluidsynth's own output latency.
  [text appendFormat:@"  +%5.1fms", snapshot.whistle_latency_ms];
  if (snapshot.whistle_dropouts > 0) {
    [text appendFormat:@"   %d dropouts", snapshot.whistle_dropouts];
  }
  if (snapshot.whistle_reopens > 0) {
    [text appendFormat:@"   reopened %d×", snapshot.whistle_reopens];
  }

  [self drawString:text
            inRect:NSMakeRect(x, y, self.bounds.size.width - x - VIEW_PAD, 24)
              font:font
             color:[whistle_color colorWithAlphaComponent:
                      snapshot.whistle_on ? 1.0 : 0.6]
          centered:NO];
}

// Speech recognition (F8): whether it's listening, how
// loud what it's listening to is, what words it's hearing, and what it last
// did about them.  Without this a recognizer that isn't working looks the
// same as one hearing nothing it knows.
- (void)drawSpeechRow {
  NSFont* font = mono_font(17, NSFontWeightRegular);
  CGFloat y = 180;
  NSColor* color = [NSColor colorWithSRGBRed:0.45 green:0.78
                                        blue:1.00 alpha:1];
  NSColor* warn_color = [NSColor colorWithSRGBRed:0.80 green:0.45
                                             blue:0.45 alpha:1];
  bool listening = strncmp(snapshot.speech_state, "listening", 9) == 0;
  CGFloat x = VIEW_PAD;

  // Off says nothing, and anything else that isn't listening is a problem.
  if (!listening) {
    if (!snapshot.speech_state[0]) return;
    [self drawString:[NSString stringWithFormat:@"speech: %s",
                      snapshot.speech_state]
              inRect:NSMakeRect(x, y, self.bounds.size.width - x - VIEW_PAD,
                                24)
                font:font
               color:warn_color
            centered:NO];
    return;
  }

  [self drawString:@"speech"
            inRect:NSMakeRect(x, y, 80, 24)
              font:font
             color:color
          centered:NO];
  x += text_width(@"speech ", font) + 4;

  // The meter: -60dBFS to 0, which is where speech into a vocal mic lives,
  // with the gate's threshold marked on it.  Bright while the gate is open,
  // dim when what's coming in is being kept from the recognizer.
  double db = snapshot.speech_level > 0
    ? 20 * log10(snapshot.speech_level) : -99;
  double fill = fmin(1, fmax(0, (db + 60) / 60));
  CGFloat meter_w = 120;
  [[NSColor colorWithWhite:0.22 alpha:1] setFill];
  NSRectFill(NSMakeRect(x, y + 7, meter_w, 10));
  [[color colorWithAlphaComponent:snapshot.speech_gate_open ? 1.0 : 0.35]
    setFill];
  NSRectFill(NSMakeRect(x, y + 7, meter_w * fill, 10));
  double gate = fmin(1, fmax(0, (snapshot.speech_gate_db + 60) / 60));
  [[NSColor whiteColor] setFill];
  NSRectFill(NSMakeRect(x + meter_w * gate - 1, y + 3, 2, 18));
  x += meter_w + 8;
  NSString* level = db > -99 ? [NSString stringWithFormat:@"%4.0f dB", db]
                             : @"  silent";
  [self drawString:level
            inRect:NSMakeRect(x, y, 90, 24)
              font:font
             color:color
          centered:NO];
  x += 96;

  // Room for "loading" or "no dict", while there's no dictionary to hear
  // the words it's listening for with.
  const char* warning = snapshot.speech_state[9] == ':'
    ? snapshot.speech_state + 11 : "";
  NSString* warn = [NSString stringWithFormat:@"%-7s", warning];
  [self drawString:warn
            inRect:NSMakeRect(x, y, 90, 24)
              font:font
             color:warn_color
          centered:NO];
  x += text_width(warn, font) + 16;

  // The last action in a slot of its own ahead of the words, which run on
  // to the end of the row.
  NSString* action = @(snapshot.speech_action);
  if (action.length > 24) {
    action = [[action substringToIndex:23] stringByAppendingString:@"…"];
  }
  NSString* text = [NSString stringWithFormat:@"→ %@%*s   heard: \"%@\"",
                    action, (int)(24 - action.length), "",
                    @(snapshot.speech_heard)];
  [self drawString:text
            inRect:NSMakeRect(x, y, self.bounds.size.width - x - VIEW_PAD, 24)
              font:font
             color:color
          centered:NO];
}

- (void)drawRect:(NSRect)dirty {
  take_snapshot(&snapshot);

  [[NSColor colorWithSRGBRed:0.055 green:0.06 blue:0.075 alpha:1] setFill];
  NSRectFill(self.bounds);

  [self drawStatus];
  for (int i = 0; i < N_KEYS; i++) {
    [self drawKey:&KEYS[i] index:i];
  }
  if (snapshot.mando_voices & MANDO_BIT(MANDO_TUNER)) [self drawTuner];
}

// ---------------------------------------------------------------------------
// Picking the key
// ---------------------------------------------------------------------------

- (void)chooseRootNote:(NSMenuItem*)item {
  LOCK();
  log_root_note_locked((int)item.tag);
  change_key((int)item.tag);
  UNLOCK();
  [self setNeedsDisplay:YES];
}

- (void)showRootNotePicker {
  NSMenu* menu = [[NSMenu alloc] initWithTitle:@"Key"];
  menu.font = mono_font(16, NSFontWeightMedium);
  for (int i = 0; i < 12; i++) {
    int note = to_root(i);
    NSMenuItem* item = [menu addItemWithTitle:note_name(note)
                                       action:@selector(chooseRootNote:)
                                keyEquivalent:@""];
    item.target = self;
    item.tag = note;
    item.state = (note == snapshot.root_note) ? NSControlStateValueOn
                                              : NSControlStateValueOff;
  }
  [menu popUpMenuPositioningItem:nil
                      atLocation:NSMakePoint(NSMinX(root_note_rect),
                                             NSMaxY(root_note_rect) + 4)
                          inView:self];
}

- (void)mouseDown:(NSEvent*)event {
  NSPoint p = [self convertPoint:event.locationInWindow fromView:nil];
  if (NSPointInRect(p, root_note_rect)) {
    [self showRootNotePicker];
    return;
  }
  BOOL selecting = (event.modifierFlags & NSEventModifierFlagShift) != 0;
  for (int i = 0; i < N_KEYS; i++) {
    if (KEYS[i].label && NSPointInRect(p, [self rectForKey:&KEYS[i]])) {
      [self strikeKeyAtIndex:i selecting:selecting];
      return;
    }
  }
}

@end

// ---------------------------------------------------------------------------
// CoreMIDI input
// ---------------------------------------------------------------------------

static MIDIClientRef midi_client;
static MIDIPortRef midi_in_port;
static MIDIEndpointRef connected_sources[64];
static int n_connected_sources = 0;
static int n_vsl_sources = 0;   // of those, VSL Mixer's, which isn't an instrument

static void handle_midi_message(SourceKind kind, const Byte* data, int len) {
  if (len < 2) return;

  unsigned int status = data[0] & 0xf0;
  unsigned int note_in = data[1];
  unsigned int val = len > 2 ? data[2] : 0;

  LOCK();
  if (kind > 0 && kind < N_SOURCE_KINDS) {
    MidiActivity* activity = &midi_activity[kind];
    activity->count++;
    activity->last_ns = now();
    activity->status = status;
    activity->data1 = note_in;
    activity->data2 = val;
  }
  if (status == MIDI_CC) {
    handle_cc(note_in, val);
  } else if (status == MIDI_ON || status == MIDI_OFF) {
    unsigned int action = status;
    if (action == MIDI_ON && val == 0) {
      action = MIDI_OFF;
    }
    switch (kind) {
    case SRC_PIANO:  handle_piano(action, note_in, val); break;
    case SRC_FEET:   handle_feet(action, note_in, val); break;
    case SRC_BREATH: break;  // breath controller only sends CC
    }
  }
  UNLOCK();
}

// VSL Mixer's own source, which only ever says it has started recording.
#define VSL_MIXER_SOURCE 99

static void read_midi(const MIDIPacketList* pktlist,
                      void* readProcRefCon,
                      void* srcConnRefCon) {
  SourceKind kind = (SourceKind)(intptr_t)srcConnRefCon;
  if ((intptr_t)srcConnRefCon == VSL_MIXER_SOURCE) {
    const MIDIPacket* packet = pktlist->packet;
    for (unsigned int i = 0; i < pktlist->numPackets; i++) {
      for (unsigned int at = 0; at + 3 <= packet->length; at += 3) {
        if (packet->data[at] == (0xB0 | KEYS_LOG_STRIKE_CH) &&
            packet->data[at + 1] == KEYS_LOG_REQUEST_CC) {
          keys_log_send_history();
        }
      }
      packet = MIDIPacketNext(packet);
    }
    return;
  }
  const MIDIPacket* packet = pktlist->packet;
  for (unsigned int i = 0; i < pktlist->numPackets; i++) {
    // A packet can hold several messages back to back.  Walk them by status
    // byte rather than assuming one message per packet.
    unsigned int at = 0;
    while (at < packet->length) {
      Byte status = packet->data[at];
      if (status < 0x80) break;  // running status; not worth supporting
      int len = ((status & 0xf0) == 0xc0 || (status & 0xf0) == 0xd0) ? 2 : 3;
      if (status >= 0xf8) len = 1;  // clock/sensing, ignore
      if (at + len > packet->length) break;
      if (len == 3 || len == 2) {
        handle_midi_message(kind, &packet->data[at], len);
      }
      at += len;
    }
    packet = MIDIPacketNext(packet);
  }
}

static bool name_contains(CFStringRef name, const char* needle) {
  CFStringRef n = CFStringCreateWithCString(NULL, needle, kCFStringEncodingUTF8);
  bool found = CFStringFind(name, n, kCFCompareCaseInsensitive).location
    != kCFNotFound;
  CFRelease(n);
  return found;
}

// The mio is the foot pedals, the
// TE-Control is the breath controller, and the piano is either a known name or
// whatever other MIDI device happens to be plugged in.
static void connect_midi_sources() {
  for (int i = 0; i < n_connected_sources; i++) {
    MIDIPortDisconnectSource(midi_in_port, connected_sources[i]);
  }
  n_connected_sources = 0;
  n_vsl_sources = 0;

  LOCK();
  for (int i = 0; i < N_SOURCE_KINDS; i++) {
    midi_activity[i].connected = false;
  }
  UNLOCK();

  ItemCount n_sources = MIDIGetNumberOfSources();
  MIDIEndpointRef piano_candidate = 0;
  bool found_piano = false;

  printf("MIDI sources:\n");
  for (ItemCount i = 0; i < n_sources; i++) {
    MIDIEndpointRef src = MIDIGetSource(i);
    if (!src) continue;

    CFStringRef name = NULL;
    MIDIObjectGetStringProperty(src, kMIDIPropertyDisplayName, &name);
    if (!name) continue;

    char cname[256];
    CFStringGetCString(name, cname, sizeof(cname), kCFStringEncodingUTF8);
    printf("    %s\n", cname);

    SourceKind kind = (SourceKind)0;
    if (n_connected_sources >= 64) {
      printf("        (too many MIDI sources; ignoring the rest)\n");
      CFRelease(name);
      break;
    }
    if (name_contains(name, "VSL Mixer")) {
      MIDIPortConnectSource(midi_in_port, src, (void*)(intptr_t)VSL_MIXER_SOURCE);
      connected_sources[n_connected_sources++] = src;
      n_vsl_sources++;
    } else if (name_contains(name, "mio") || name_contains(name, "DTX")) {
      kind = SRC_FEET;
    } else if (name_contains(name, "Breath Controller")) {
      kind = SRC_BREATH;
    } else if (name_contains(name, "USB MIDI Interface") ||
               name_contains(name, "Piano") ||
               name_contains(name, "Roland")) {
      kind = SRC_PIANO;
      found_piano = true;
    } else if (!name_contains(name, "IAC") &&
               !name_contains(name, "jammer")) {
      // Prefer a device we recognise, but fall back to any unknown one.
      piano_candidate = src;
    }

    if (kind) {
      MIDIPortConnectSource(midi_in_port, src, (void*)(intptr_t)kind);
      connected_sources[n_connected_sources++] = src;
      LOCK();
      midi_activity[kind].connected = true;
      UNLOCK();
      printf("        -> %s\n",
             kind == SRC_FEET ? "feet"
             : kind == SRC_BREATH ? "breath controller" : "piano");
    }
    CFRelease(name);
  }

  if (!found_piano && piano_candidate && n_connected_sources < 64) {
    MIDIPortConnectSource(midi_in_port, piano_candidate,
                          (void*)(intptr_t)SRC_PIANO);
    connected_sources[n_connected_sources++] = piano_candidate;
    LOCK();
    midi_activity[SRC_PIANO].connected = true;
    UNLOCK();
    printf("    (unrecognized device assumed to be the piano)\n");
  }
  printf("\n");
}

// While we're frontmost with an instrument plugged in, someone is playing,
// even if they haven't touched the laptop in a while: keep the display and
// the system awake, on battery too, like `caffeinate -d -i`.
static IOPMAssertionID stay_awake_assertion = kIOPMNullAssertionID;

static void update_stay_awake() {
  bool want = NSApp.isActive && n_connected_sources > n_vsl_sources;
  bool have = stay_awake_assertion != kIOPMNullAssertionID;
  if (want == have) return;
  if (want) {
    IOPMAssertionCreateWithName(kIOPMAssertionTypePreventUserIdleDisplaySleep,
                                kIOPMAssertionLevelOn,
                                CFSTR("jammer: playing with MIDI connected"),
                                &stay_awake_assertion);
  } else {
    IOPMAssertionRelease(stay_awake_assertion);
    stay_awake_assertion = kIOPMNullAssertionID;
  }
}

static void midi_notify(const MIDINotification* message, void* refCon) {
  if (message->messageID == kMIDIMsgSetupChanged) {
    // Something was plugged in or unplugged; re-scan.
    dispatch_async(dispatch_get_main_queue(), ^{
      connect_midi_sources();
      update_stay_awake();
    });
  }
}

static void setup_midi_input() {
  attempt(MIDIClientCreate(CFSTR("jammer"), midi_notify, NULL, &midi_client)
          == noErr ? 0 : -1, "creating MIDI client");
  attempt(MIDIInputPortCreate(midi_client, CFSTR("jammer input"),
                              read_midi, NULL, &midi_in_port)
          == noErr ? 0 : -1, "creating MIDI input port");
  // Not fatal: without it, playing still works but isn't logged.
  if (MIDISourceCreate(midi_client, CFSTR("Jammer Keys"), &keys_log_source)
      != noErr) {
    keys_log_source = 0;
    printf("couldn't create the Jammer Keys MIDI source; key presses won't be logged\n");
  }
  key_strike_hook = log_strike_locked;
  speech_action_hook = log_speech_locked;
  connect_midi_sources();
}

// ---------------------------------------------------------------------------
// Tick thread
// ---------------------------------------------------------------------------

static void* tick_thread(void* unused) {
  uint64_t next = now();
  while (true) {
    LOCK();
    jml_tick();
    whistle_breath_tick();
    UNLOCK();

    next += TICK_MS * 1000000LL;
    uint64_t t = now();
    if (next > t) {
      struct timespec ts = {0, (long)(next - t)};
      nanosleep(&ts, NULL);
    } else {
      next = t;  // we fell behind; don't try to catch up in a burst
    }
  }
  return NULL;
}

static void start_tick_thread() {
  pthread_t thread;
  pthread_attr_t attr;
  pthread_attr_init(&attr);

  // Timing matters more here than anywhere else in the app.
  struct sched_param param;
  param.sched_priority = sched_get_priority_max(SCHED_FIFO);
  if (pthread_attr_setschedpolicy(&attr, SCHED_FIFO) == 0) {
    pthread_attr_setschedparam(&attr, &param);
    pthread_attr_setinheritsched(&attr, PTHREAD_EXPLICIT_SCHED);
  }

  if (pthread_create(&thread, &attr, tick_thread, NULL) != 0) {
    // Realtime priority needs privileges we may not have; plain thread is fine.
    pthread_attr_destroy(&attr);
    attempt(pthread_create(&thread, NULL, tick_thread, NULL) == 0 ? 0 : -1,
            "starting tick thread");
    return;
  }
  pthread_attr_destroy(&attr);
}

// ---------------------------------------------------------------------------
// The output block size
//
// fluidsynth's CoreAudio driver never asks for a block size, so its client
// inherits the device's -- and that block is what sets the pace for the whole
// rig, the whistle's ring included.  A 512-frame default costs 10.7ms on the
// way out and forces the ring to hold another 10.7ms on the way in.
// Measured, asking for 64 takes the whistle from 13.3ms of added latency to
// 4.0ms and cuts the synth's own output latency with it.
//
// This is the way in because the other one doesn't work: setting
// audio.period-size makes the driver open happily and never pull a sample
// (see macapi.h; still true, re-measured).  $JAMMER_OUTPUT_BUFFER overrides
// it, and 0 leaves the device alone.
//
// Asked of every device the synth opens, not just the one at launch: one
// picked from the Audio Output menu would otherwise play at its own default
// for the rest of the night.
// ---------------------------------------------------------------------------

static int output_buffer_frames(void) {
  const char* env = getenv("JAMMER_OUTPUT_BUFFER");
  return env ? atoi(env) : 64;
}

// Before the synth opens `wanted`.  Resolved to a full name first, the same
// way set_audio_device does, so "Scarlett" gets its small block too.
static void prepare_output_device(const char* wanted, char* resolved,
                                  size_t resolved_len) {
  resolve_audio_device(wanted, resolved, resolved_len);
  whistle_output_device = kAudioObjectUnknown;
  whistle_prepare_output_device(resolved, output_buffer_frames());
}

// After.  The failure this is guarding against is a device that opens and
// then never asks for a sample, which is how the buffering settings misbehave
// on CoreAudio and would be silence on stage.  set_audio_device already
// checks for it and backs off fluidsynth's own settings, but it cannot undo a
// block size that belongs to the device, so that is checked here.
static void check_output_device(const char* resolved) {
  if (whistle_output_device == kAudioObjectUnknown || audio_is_flowing()) {
    return;
  }
  printf("no audio with a %d-frame output block; putting the device back\n",
         output_buffer_frames());
  whistle_restore_buffer_frames(whistle_output_device);
  set_audio_device(resolved);
}


// Whether jammer can play through `resolved` at the rate it's running at.
// Everything is set up for one rate at launch -- the synth, the microphone,
// speech recognition, the talkbox -- and taken from the devices there were
// then.  A device at another rate can't just be opened at ours: the
// microphone asks the device itself for our rate (whistle_request_rate),
// which on the AudioBox fights VSL Mixer, holding it at its own, and both
// stop -- and VSL Mixer reads jammer at the box's rate anyway.  That happens
// when the box is switched on after jammer has started on the laptop at
// 44.1kHz.  So stay where we are and say so; restarting jammer with the
// device there picks up its rate.
static bool output_rate_ok(const char* resolved) {
  output_rate_note[0] = '\0';
  if (strcmp(resolved, "default") == 0) return true;
  AudioDeviceID device = whistle_find_output_device(resolved);
  // The headphone jack in mode G has no microphone to fight over, and may
  // still be at whatever it last played music at, if VSL Mixer hasn't got to
  // it yet.  So put it where VSL Mixer will.
  if (device != kAudioObjectUnknown && strcmp(resolved, RIG_HEADPHONES) == 0 &&
      vsl_link_is_device(resolved) && synth_sample_rate == VSL_LINK_RATE) {
    whistle_set_rate(device, VSL_LINK_RATE);
  }
  double rate = device != kAudioObjectUnknown ? whistle_device_rate(device) : 0;
  if (rate <= 0 || rate == synth_sample_rate) return true;
  snprintf(output_rate_note, sizeof(output_rate_note),
           "%s is at %.0f Hz, jammer at %.0f: restart jammer to use it",
           resolved, rate, synth_sample_rate);
  printf("audio output: %s\n", output_rate_note);
  return false;
}

// Open `wanted` for the synth, and give back the block size of the device it
// leaves.  Main thread only, and not under the lock: checking that the new
// device is pulling samples sleeps, and every MIDI message would wait behind
// it.  Nothing here needs the lock -- fluidsynth is thread-safe and fl_driver
// is only ever touched from the main thread.
static void open_output(const char* wanted) {
  snprintf(wanted_output, sizeof(wanted_output), "%s", wanted);
  AudioDeviceID previous = whistle_output_device;
  char resolved[256];
  resolve_audio_device(wanted, resolved, sizeof(resolved));
  if (!output_rate_ok(resolved)) return;  // still remembered, for a restart
  prepare_output_device(wanted, resolved, sizeof(resolved));
  set_audio_device(resolved);
  check_output_device(resolved);
  // The old device is no longer ours, so its block size goes back -- unless
  // the microphone is still on it.
  if (previous != kAudioObjectUnknown && previous != whistle_output_device &&
      previous != whistle_input_device) {
    whistle_restore_buffer_frames(previous);
  }
}

// ---------------------------------------------------------------------------
// Keeping the audio open
//
// A device can stop without anyone closing it.  Waking from sleep is the
// usual way: a USB interface re-enumerates, CoreAudio's IO for it comes back
// broken ("received an out of order message" in the system log), and the
// units on it simply stop calling us -- no error, and nothing to listen for
// that reliably means it.  The output going quiet you'd hear.  The
// microphone going quiet you wouldn't: the synth keeps asking the ring for
// input that never comes, which reads as dropouts at the output's block rate,
// hundreds a second, and a whistle that has stopped listening.
//
// So once a second the main thread checks that both are still moving and
// reopens whichever isn't -- at 1, 2, 4, 8... seconds of silence, then every
// 32, so a device that won't come back isn't hammered at, and the UI isn't
// stalled by reopening it every second.  And when the list of devices
// changes, one that was asked for and has come back is taken up again,
// since a device that vanished will have left us on the default.
// ---------------------------------------------------------------------------

static bool watchdog_due(int quiet_seconds) {
  if (quiet_seconds <= 0) return false;
  if (quiet_seconds > 32) return quiet_seconds % 32 == 0;
  return (quiet_seconds & (quiet_seconds - 1)) == 0;
}

// ---------------------------------------------------------------------------
// App
// ---------------------------------------------------------------------------

@class JammerAppDelegate;
static JammerAppDelegate* app_delegate;  // NSApp.delegate is weak; this owns it

// "press ..." said with speech recognition on (speech.h) strikes the key
// itself, on the beat; this is just the flash that shows it happened.
static __weak JammerView* spoken_view;
static void flash_from_speech(int key) {
  dispatch_async(dispatch_get_main_queue(), ^{
    [spoken_view flashKeyAtIndex:key];
  });
}

@interface JammerAppDelegate : NSObject <NSApplicationDelegate, NSMenuDelegate>
@property(strong) NSWindow* window;
@property(strong) JammerView* view;
@property(strong) NSMenu* audioMenu;
@property(strong) NSMenu* rigMenu;
@property(strong) NSMenuItem* volumeItem;
@property(strong) NSSlider* volumeSlider;
@property(strong) NSMenuItem* talkboxSendLeftItem;
@property(strong) NSMenuItem* talkboxSendRightItem;
@property(strong) NSMenuItem* talkboxReturnItem;
@property(strong) NSSlider* talkboxSendRightSlider;
@property(strong) NSTimer* talkboxMatchTimer;
@property(assign) double talkboxMatchStarted;
@property(assign) BOOL talkboxMatchRestoreTB;
@property(strong) NSMenu* whistleMenu;
@property(strong) NSMenu* speechMenu;
@property(strong) NSTextField* speechGateCaption;
@property(strong) NtWindowController* numberSamples;
@property(strong) NhReviewController* numberReview;
@property(strong) NSMenu* fxMenu;
@property(strong) NSTextField* fxGateCaption;
@property(strong) NSTextField* mandoGateCaption;
@property(strong) NSMenu* mandoMenu;
- (void)rebuildAudioMenu;
- (void)rebuildWhistleMenu;
@end

@implementation JammerAppDelegate

- (void)applicationDidFinishLaunching:(NSNotification*)note {
  NSRect frame = NSMakeRect(0, 0, 1280, 660);
  self.window =
    [[NSWindow alloc] initWithContentRect:frame
                                styleMask:(NSWindowStyleMaskTitled |
                                           NSWindowStyleMaskClosable |
                                           NSWindowStyleMaskMiniaturizable |
                                           NSWindowStyleMaskResizable)
                                  backing:NSBackingStoreBuffered
                                    defer:NO];
  self.window.title = @"jammer";
  self.window.minSize = NSMakeSize(1000, 540);
  [self.window center];

  self.view = [[JammerView alloc] initWithFrame:frame];
  spoken_view = self.view;
  speech_flash = flash_from_speech;
  self.window.contentView = self.view;
  [self.window makeFirstResponder:self.view];
  [self.window makeKeyAndOrderFront:nil];
  [NSApp activateIgnoringOtherApps:YES];

  // A local monitor sees keys before the window's own handling, so tab and
  // escape reach us instead of moving focus or closing the window.
  [NSEvent addLocalMonitorForEventsMatchingMask:NSEventMaskKeyDown
                                        handler:^NSEvent*(NSEvent* event) {
    // An alert's escape and return are the alert's, and the review window
    // answers with number keys of its own.
    if (NSApp.modalWindow ||
        (event.window && event.window == self.numberReview.window)) {
      return event;
    }
    if (event.modifierFlags & (NSEventModifierFlagCommand |
                               NSEventModifierFlagControl)) {
      // Not cmd-Q: Q is the jaw harp, right beside cmd, and a slip there
      // would end the set.  Quit from the menu, or close the window.
      if ((event.modifierFlags & NSEventModifierFlagCommand) &&
          event.keyCode == kVK_ANSI_Q) {
        return nil;
      }
      return event;
    }
    // A key held down is one strike, not one and then twenty more a second.
    if (event.isARepeat) return nil;
    int index = [self.view indexForVirtualKeyCode:event.keyCode];
    // A key that does nothing does nothing: passed on, AppKit would beep.
    if (index < 0) return nil;
    BOOL selecting = (event.modifierFlags & NSEventModifierFlagShift) != 0;
    [self.view strikeKeyAtIndex:index selecting:selecting];
    return nil;
  }];

  // Left option is the mandolin.  A modifier has no key down of its own,
  // only a change in the modifier flags, so it's caught here, as it goes
  // down.  NX_DEVICELALTKEYMASK (0x20) is left option in particular, so
  // right option does nothing and letting go of either does nothing.
  [NSEvent addLocalMonitorForEventsMatchingMask:NSEventMaskFlagsChanged
                                        handler:^NSEvent*(NSEvent* event) {
    if (event.keyCode != kVK_Option || !(event.modifierFlags & 0x20)) {
      return event;
    }
    if (event.modifierFlags & (NSEventModifierFlagCommand |
                               NSEventModifierFlagControl)) {
      return event;
    }
    if (event.window && event.window == self.numberReview.window) {
      return event;
    }
    int index = [self.view indexForVirtualKeyCode:kVK_Option];
    if (index < 0) return event;
    BOOL selecting = (event.modifierFlags & NSEventModifierFlagShift) != 0;
    [self.view strikeKeyAtIndex:index selecting:selecting];
    return event;
  }];

  [self rebuildAudioMenu];
  [self rebuildWhistleMenu];
  [self buildSpeechMenu];

  [NSTimer scheduledTimerWithTimeInterval:1.0 / 60
                                  repeats:YES
                                    block:^(NSTimer* t) {
    [self.view setNeedsDisplay:YES];
  }];

  [NSTimer scheduledTimerWithTimeInterval:1.0
                                  repeats:YES
                                    block:^(NSTimer* t) {
    [self checkAudioIsMoving];
    [self followRigMode];
  }];
  [NSTimer scheduledTimerWithTimeInterval:0.25
                                  repeats:YES
                                    block:^(NSTimer* t) {
    [self followSourceTrims];
  }];
  // Plugging and unplugging arrives as a burst of changes, so wait for it to
  // settle and look once.
  AudioObjectPropertyAddress devices = {
    kAudioHardwarePropertyDevices, kAudioObjectPropertyScopeGlobal,
    kAudioObjectPropertyElementMain };
  AudioObjectAddPropertyListenerBlock(
    kAudioObjectSystemObject, &devices, dispatch_get_main_queue(),
    ^(UInt32 count, const AudioObjectPropertyAddress* addresses) {
      [NSObject cancelPreviousPerformRequestsWithTarget:self
                                               selector:@selector(devicesChanged)
                                                 object:nil];
      [self performSelector:@selector(devicesChanged) withObject:nil
                 afterDelay:0.5];
    });
}

- (void)reopenWhistle {
  whistle_reopens++;
  NSString* uid =
    [NSUserDefaults.standardUserDefaults stringForKey:@"whistleInput"] ?: @"";
  whistle_input_start(uid.UTF8String, synth_sample_rate);
  [self rebuildWhistleMenu];
}

- (void)reopenOutput {
  char wanted[256];
  snprintf(wanted, sizeof(wanted), "%s", wanted_output);
  open_output(wanted);
  [self rebuildAudioMenu];
  [self followOutputWithInput];
}

// Playing into VSL Mixer or not changes which microphone "Automatic" means
// (whistle_preferred_input), so a microphone left on Automatic follows.
- (void)followOutputWithInput {
  NSString* uid =
    [NSUserDefaults.standardUserDefaults stringForKey:@"whistleInput"] ?: @"";
  if (uid.length > 0) return;
  if (vsl_link_no_inputs()) {
    if (whistle_available) [self reopenWhistle];  // which closes it
    return;
  }
  AudioDeviceID preferred = whistle_preferred_input(NULL, 0);
  if (preferred != kAudioObjectUnknown && preferred != whistle_input_device) {
    [self reopenWhistle];
  }
}

// Once a second, from the timer above.
- (void)checkAudioIsMoving {
  static unsigned last_blocks;
  static int input_quiet;
  unsigned blocks =
    atomic_load_explicit(&whistle_input_blocks, memory_order_relaxed);
  // A microphone that failed to open isn't stalled, it's off, and the status
  // line already says why; devicesChanged is what tries it again.
  input_quiet = (whistle_available && blocks == last_blocks)
    ? input_quiet + 1 : 0;
  last_blocks = blocks;
  if (watchdog_due(input_quiet)) {
    printf("whistle: no input for %ds; reopening the microphone\n",
           input_quiet);
    [self reopenWhistle];
    last_blocks =
      atomic_load_explicit(&whistle_input_blocks, memory_order_relaxed);
  }

  static uint64_t last_frames;
  static int output_quiet;
  uint64_t frames = audio_frames_rendered;
  output_quiet = (fl_driver && frames == last_frames) ? output_quiet + 1 : 0;
  last_frames = frames;
  LOCK();  // with take_snapshot
  output_stalled_s = output_quiet;
  UNLOCK();
  if (watchdog_due(output_quiet)) {
    printf("audio output: silent for %ds; reopening %s\n", output_quiet,
           wanted_output);
    [self reopenOutput];
    last_frames = audio_frames_rendered;
    LOCK();
    output_reopens++;
    UNLOCK();
  }

  static uint64_t last_talkbox;
  static int talkbox_quiet;
  uint64_t played =
    atomic_load_explicit(&talkbox_frames_played, memory_order_relaxed);
  talkbox_quiet = (talkbox_unit && played == last_talkbox)
    ? talkbox_quiet + 1 : 0;
  last_talkbox = played;
  if (watchdog_due(talkbox_quiet)) {
    printf("talkbox: silent for %ds; reopening %s\n", talkbox_quiet,
           talkbox_wanted);
    [self reopenTalkbox];
    last_talkbox =
      atomic_load_explicit(&talkbox_frames_played, memory_order_relaxed);
  }

  // The talkbox following its device's clock (talkbox.h): any blips, as
  // they happen, and how far apart the clocks are once a minute.
  static unsigned last_underruns, last_skips;
  static int talkbox_seconds;
  unsigned underruns =
    atomic_load_explicit(&talkbox_underruns, memory_order_relaxed);
  unsigned skips = atomic_load_explicit(&talkbox_skips, memory_order_relaxed);
  float ppm = atomic_load_explicit(&talkbox_ppm, memory_order_relaxed);
  if (underruns != last_underruns || skips != last_skips) {
    printf("talkbox: ran dry %u times, jumped ahead %u times; "
           "reading %+.0fppm fast\n", underruns - last_underruns,
           skips - last_skips, ppm);
    fflush(stdout);
    last_underruns = underruns;
    last_skips = skips;
  }
  if (talkbox_unit && ++talkbox_seconds % 60 == 0) {
    printf("talkbox: following its clock, reading %+.0fppm fast\n", ppm);
    fflush(stdout);
  }
}

- (void)reopenTalkbox {
  talkbox_start(talkbox_wanted, synth_sample_rate);
  [self rebuildAudioMenu];
}

// Something was plugged in or taken out.  Only acts on what we were asked
// for coming back; one going away is the watchdog's to notice.
- (void)devicesChanged {
  NSString* uid =
    [NSUserDefaults.standardUserDefaults stringForKey:@"whistleInput"] ?: @"";
  AudioDeviceID mic = whistle_device_present(uid.UTF8String);
  if (mic != kAudioObjectUnknown &&
      (!whistle_available || mic != whistle_input_device)) {
    printf("whistle: %s is back; listening to it again\n", uid.UTF8String);
    [self reopenWhistle];
  }

  // By name isn't enough: switch an interface off and on and it comes back
  // under the same name but as a new device, while CoreAudio has quietly
  // moved the synth onto the system default and we still believe we're on
  // it.  So by the device itself too.
  char resolved[256];
  resolve_audio_device(wanted_output, resolved, sizeof(resolved));
  if (strcmp(resolved, "default") != 0 &&
      (strcmp(resolved, audio_device) != 0 ||
       whistle_find_output_device(resolved) != whistle_output_device) &&
      output_rate_ok(resolved)) {
    printf("audio output: %s is back; playing through it again\n", resolved);
    [self reopenOutput];
  }

  char talkbox_name[WHISTLE_DEVICE_NAME_MAX];
  AudioDeviceID talkbox = talkbox_find(talkbox_wanted, talkbox_name,
                                       sizeof(talkbox_name));
  if (talkbox != kAudioObjectUnknown &&
      (!talkbox_unit || talkbox != talkbox_device)) {
    printf("talkbox: %s is back; playing through it again\n", talkbox_name);
    [self reopenTalkbox];
  }
}

- (BOOL)applicationShouldTerminateAfterLastWindowClosed:(NSApplication*)app {
  return YES;
}

// Remembers the chosen output across launches, so a rig that's set up once
// stays set up.
- (void)chooseAudioDevice:(NSMenuItem*)item {
  open_output(item.representedObject
                ? [item.representedObject UTF8String] : "default");
  [NSUserDefaults.standardUserDefaults setObject:item.representedObject
                                          forKey:@"audioDevice"];
  [self rebuildAudioMenu];
  [self followOutputWithInput];
}

// ---------------------------------------------------------------------------
// The Rig menu: the setups in rigmode.h.  VSL Mixer loads the routing, over
// the link in vsllink.h, and jammer follows the mode it says it's in, so the
// two can't end up in different ones, and going back to an old scene there
// brings jammer back with it.
// ---------------------------------------------------------------------------

- (void)rebuildRigMenu {
  [self.rigMenu removeAllItems];
  int mode = vsl_mixer_mode(NULL);
  for (int i = RIG_A; i < N_RIG_MODES; i++) {
    NSMenuItem* item = [self.rigMenu addItemWithTitle:@(RIG_MODES[i].label)
                                               action:@selector(chooseRigMode:)
                                        keyEquivalent:@""];
    item.target = self;
    item.tag = i;
    item.state = atomic_load(&rig_mode) == i ? NSControlStateValueOn
                                             : NSControlStateValueOff;
  }
  // What to plug in where, in the mode it's in.
  if (atomic_load(&rig_mode) != RIG_NONE) {
    [self addRigJacks:rig()->ins title:@"Inputs" prefix:@"In"];
    [self addRigJacks:rig()->outs title:@"Outputs" prefix:@"Out"];
  }
  if (mode < 0) {
    [self.rigMenu addItem:[NSMenuItem separatorItem]];
    [self.rigMenu addItemWithTitle:@"VSL Mixer isn't running"
                            action:nil keyEquivalent:@""];
  }
}

- (void)addRigJacks:(const char* const*)jacks title:(NSString*)title
             prefix:(NSString*)prefix {
  bool any = false;
  for (int i = 0; i < 8; i++) any = any || jacks[i];
  if (!any) return;
  [self.rigMenu addItem:[NSMenuItem separatorItem]];
  [self.rigMenu addItemWithTitle:title action:nil keyEquivalent:@""];
  for (int i = 0; i < 8; i++) {
    if (!jacks[i]) continue;
    NSMenuItem* item = [self.rigMenu addItemWithTitle:@"" action:nil
                                        keyEquivalent:@""];
    // Not dimmed, as an item that does nothing would be: it's to be read.
    item.attributedTitle = [[NSAttributedString alloc]
      initWithString:[NSString stringWithFormat:@"%@ %d: %s", prefix, i + 1,
                                                jacks[i]]
          attributes:@{NSFontAttributeName: [NSFont menuFontOfSize:0],
                       NSForegroundColorAttributeName: NSColor.labelColor}];
    item.indentationLevel = 1;
  }
}

- (void)chooseRigMode:(NSMenuItem*)item {
  int wanted = (int)item.tag;
  unsigned flags = 0;
  int mode = vsl_mixer_mode(&flags);
  if (mode < 0) {
    [self talkboxMatchAlert:@"VSL Mixer isn't running"
                       text:@"It does the routing for this.  Open it, and "
                             "choose the mode again."];
    return;
  }
  // Already there, but jammer has been moved to some other output.
  if (mode == wanted &&
      !atomic_load_explicit(&vsl_link_active, memory_order_relaxed)) {
    [self adoptRigMode:wanted];
    return;
  }
  if (flags & (VSL_BOARD_TOUCHED | VSL_BOARD_RECORDING)) {
    NSAlert* alert = [[NSAlert alloc] init];
    alert.messageText = [NSString
      stringWithFormat:@"Replace what's in VSL Mixer with %s?",
                       RIG_MODES[wanted].label];
    alert.informativeText = [NSString stringWithFormat:@"%@%@",
      flags & VSL_BOARD_TOUCHED
        ? @"Its routing, levels, EQ and names will all be replaced.  They're "
           "kept as the scene \"Previous\"." : @"",
      flags & VSL_BOARD_RECORDING ? @"  It's recording, and that will stop."
                                  : @""];
    [alert addButtonWithTitle:@"Replace"];
    [alert addButtonWithTitle:@"Cancel"];
    if ([alert runModal] != NSAlertFirstButtonReturn) return;
  }
  printf("rig: asking VSL Mixer for %s\n", RIG_MODES[wanted].label);
  vsl_want_mode(wanted);
}

// The sources' trims (mixsources.h), as remembered, and as last seen while
// one is being moved: followSourceTrims.  Kept by name, and only those
// that aren't 0dB.
static float source_trim_saved[N_SOURCES], source_trim_settling[N_SOURCES];

static void save_source_trims(void) {
  NSMutableDictionary* trims = [NSMutableDictionary dictionary];
  for (int s = 0; s < N_SOURCES; s++) {
    if (source_trim_saved[s] != 0) {
      trims[@(SOURCE_NAMES[s])] = @(source_trim_saved[s]);
    }
  }
  [NSUserDefaults.standardUserDefaults setObject:trims
                                          forKey:@"sourceTrims"];
}

static void load_source_trims(void) {
  NSDictionary* trims =
    [NSUserDefaults.standardUserDefaults dictionaryForKey:@"sourceTrims"];
  for (int s = 0; s < N_SOURCES; s++) {
    NSNumber* db = trims[@(SOURCE_NAMES[s])];
    set_source_trim(s, [db isKindOfClass:NSNumber.class] ? db.doubleValue : 0);
    source_trim_saved[s] = source_trim_settling[s] =
      atomic_load_explicit(&source_trim_db[s], memory_order_relaxed);
  }
}

// Four times a second: the sources' trims (mixsources.h), which VSL Mixer's
// faders move.  One that has stopped moving is remembered, and logged with
// the voice it was set on, since that's what it will want moving into when
// it's made the level the rig starts from.  And the voice each source is
// on, for beside its fader.
- (void)followSourceTrims {
  bool changed = false;
  for (int s = 0; s < N_SOURCES; s++) {
    char detail[VSL_SOURCE_DETAIL];
    source_detail(s, detail, sizeof(detail));
    source_publish_detail(s, detail);
    float db = atomic_load_explicit(&source_trim_db[s], memory_order_relaxed);
    if (db == source_trim_saved[s] || db != source_trim_settling[s]) {
      source_trim_settling[s] = db;
      continue;
    }
    source_trim_saved[s] = db;
    changed = true;
    char level[16];
    if (db <= SOURCE_TRIM_OFF_DB) {
      snprintf(level, sizeof(level), "off");
    } else {
      snprintf(level, sizeof(level), "%+.1fdB", db);
    }
    printf("trim: %s %s%s%s\n", SOURCE_NAMES[s], level,
           detail[0] ? " on " : "", detail);
  }
  if (changed) save_source_trims();
}

// Once a second.
- (void)followRigMode {
  int mode = vsl_mixer_mode(NULL);
  if (mode > RIG_NONE && mode < N_RIG_MODES &&
      mode != atomic_load(&rig_mode)) {
    [self adoptRigMode:mode];
  }
}

- (void)adoptRigMode:(int)mode {
  atomic_store(&rig_mode, mode);
  printf("rig: %s\n", rig()->label);
  NSUserDefaults* defaults = NSUserDefaults.standardUserDefaults;
  [defaults setInteger:mode forKey:@"rigMode"];
  // The microphone goes with the interface.
  [defaults removeObjectForKey:@"whistleInput"];
  [defaults setObject:@(rig()->device) forKey:@"audioDevice"];
  char resolved[256];
  resolve_audio_device(rig()->device, resolved, sizeof(resolved));
  // Or on it already but not through VSL Mixer, as headphones are until G.
  bool unlinked = vsl_link_is_device(resolved) &&
    !atomic_load_explicit(&vsl_link_active, memory_order_relaxed);
  if (strcmp(resolved, audio_device) != 0 || unlinked) {
    open_output(rig()->device);
  }
  else snprintf(wanted_output, sizeof(wanted_output), "%s", rig()->device);
  LOCK();
  start_rig_endpoints();
  UNLOCK();
  [self rebuildAudioMenu];
  [self followOutputWithInput];
  [self rebuildWhistleMenu];
}

// One volume for the whole rig, on top of the per-voice levels -- the knob to
// reach for when the room or the PA wants more, without retuning anything.
- (void)volumeChanged:(NSSlider*)slider {
  LOCK();
  set_synth_gain(slider.doubleValue);
  UNLOCK();
  [NSUserDefaults.standardUserDefaults setDouble:synth_gain
                                          forKey:@"synthGain"];
  [self.view setNeedsDisplay:YES];
}

- (NSMenuItem*)volumeMenuItem {
  if (self.volumeItem) return self.volumeItem;

  NSView* holder = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 260, 54)];

  NSTextField* caption = [NSTextField labelWithString:@"Global volume"];
  caption.font = [NSFont menuFontOfSize:0];
  caption.textColor = NSColor.labelColor;
  caption.frame = NSMakeRect(20, 30, 200, 18);
  [holder addSubview:caption];

  self.volumeSlider = [NSSlider sliderWithValue:synth_gain
                                       minValue:0
                                       maxValue:MAX_SYNTH_GAIN
                                         target:self
                                         action:@selector(volumeChanged:)];
  self.volumeSlider.frame = NSMakeRect(20, 6, 220, 20);
  self.volumeSlider.continuous = YES;
  [holder addSubview:self.volumeSlider];

  self.volumeItem = [[NSMenuItem alloc] init];
  self.volumeItem.view = holder;
  return self.volumeItem;
}

// The talkbox's: which device it plays out of, how much of each side TB
// sends it, and how loud what comes back through the microphone is.  All
// remembered.
- (void)chooseTalkboxDevice:(NSMenuItem*)item {
  NSString* name = item.representedObject;
  [NSUserDefaults.standardUserDefaults setObject:name forKey:@"talkboxDevice"];
  talkbox_start(name.UTF8String, synth_sample_rate);
  [self rebuildAudioMenu];
}

- (void)talkboxSendLeftChanged:(NSSlider*)slider {
  set_talkbox_send(0, slider.doubleValue);
  [NSUserDefaults.standardUserDefaults setDouble:slider.doubleValue
                                          forKey:@"talkboxSendLeft"];
}

- (void)talkboxSendRightChanged:(NSSlider*)slider {
  set_talkbox_send(1, slider.doubleValue);
  [NSUserDefaults.standardUserDefaults setDouble:slider.doubleValue
                                          forKey:@"talkboxSendRight"];
}

- (void)talkboxReturnChanged:(NSSlider*)slider {
  set_talkbox_return_gain(slider.doubleValue);
  [NSUserDefaults.standardUserDefaults setDouble:slider.doubleValue
                                          forKey:@"talkboxReturn"];
}

- (NSMenuItem*)talkboxMenuItem {
  NSMenu* devices = [[NSMenu alloc] initWithTitle:@"Talkbox output"];
  char names[32][256];
  int n = list_audio_devices(names, 32);
  for (int i = 0; i < n; i++) {
    if (strcmp(names[i], "default") == 0) continue;
    NSString* name = @(names[i]);
    NSMenuItem* item = [devices addItemWithTitle:name
                                          action:@selector(chooseTalkboxDevice:)
                                   keyEquivalent:@""];
    item.target = self;
    item.representedObject = name;
    item.state = strcmp(names[i], talkbox_device_name) == 0
      ? NSControlStateValueOn : NSControlStateValueOff;
  }
  NSString* title = talkbox_device_name[0]
    ? [NSString stringWithFormat:@"Talkbox output: %@", @(talkbox_device_name)]
    : [NSString stringWithFormat:@"Talkbox output: %s", talkbox_error];
  NSMenuItem* item = [[NSMenuItem alloc] initWithTitle:title action:nil
                                         keyEquivalent:@""];
  item.submenu = devices;
  return item;
}

- (NSMenuItem*)talkboxSendLeftMenuItem {
  if (self.talkboxSendLeftItem) return self.talkboxSendLeftItem;
  NSSlider* slider = nil;
  self.talkboxSendLeftItem =
    [self sliderMenuItem:@"Talkbox send from the left"
                   value:talkbox_send_volume[0]
                     max:MAX_TALKBOX_SEND
                  action:@selector(talkboxSendLeftChanged:)
                  slider:&slider];
  return self.talkboxSendLeftItem;
}

- (NSMenuItem*)talkboxSendRightMenuItem {
  if (self.talkboxSendRightItem) return self.talkboxSendRightItem;
  NSSlider* slider = nil;
  self.talkboxSendRightItem =
    [self sliderMenuItem:@"Talkbox send from the right"
                   value:talkbox_send_volume[1]
                     max:MAX_TALKBOX_SEND
                  action:@selector(talkboxSendRightChanged:)
                  slider:&slider];
  self.talkboxSendRightSlider = slider;
  return self.talkboxSendRightItem;
}

- (NSMenuItem*)talkboxReturnMenuItem {
  if (self.talkboxReturnItem) return self.talkboxReturnItem;
  NSSlider* slider = nil;
  self.talkboxReturnItem =
    [self sliderMenuItem:@"Talkbox return volume"
                   value:talkbox_return_volume
                     max:MAX_TALKBOX_RETURN
                  action:@selector(talkboxReturnChanged:)
                  slider:&slider];
  return self.talkboxReturnItem;
}

- (void)rebuildAudioMenu {
  NSMenu* menu = self.audioMenu;
  [menu removeAllItems];

  char names[32][256];
  int n = list_audio_devices(names, 32);
  for (int i = 0; i < n; i++) {
    NSString* name = @(names[i]);
    NSMenuItem* item = [menu addItemWithTitle:name
                                       action:@selector(chooseAudioDevice:)
                                keyEquivalent:@""];
    item.target = self;
    item.representedObject = name;
    item.state = (strcmp(names[i], audio_device) == 0)
      ? NSControlStateValueOn : NSControlStateValueOff;
  }

  [menu addItem:[NSMenuItem separatorItem]];
  self.volumeSlider.doubleValue = synth_gain;  // in case it changed elsewhere
  [menu addItem:[self volumeMenuItem]];

  [menu addItem:[NSMenuItem separatorItem]];
  [menu addItem:[self talkboxMenuItem]];
  [menu addItem:[self talkboxSendLeftMenuItem]];
  [menu addItem:[self talkboxSendRightMenuItem]];
  [menu addItem:[self talkboxReturnMenuItem]];
  NSMenuItem* match =
    [menu addItemWithTitle:self.talkboxMatchTimer
                             ? @"Matching Talkbox to Mandolin..."
                             : @"Match Talkbox to Mandolin..."
                    action:@selector(matchTalkboxToMandolin:)
             keyEquivalent:@""];
  match.target = self;
}

// Match Talkbox to Mandolin: the right send set so the mandolin through the
// talkbox comes back as loud as it plays without it.  See talkboxmatch.h.
- (void)talkboxMatchAlert:(NSString*)title text:(NSString*)text {
  NSAlert* alert = [[NSAlert alloc] init];
  alert.messageText = title;
  alert.informativeText = text;
  [alert runModal];
}

- (void)matchTalkboxToMandolin:(NSMenuItem*)item {
  (void)item;
  if (self.talkboxMatchTimer) {
    [self talkboxMatchFinish:NO];
    return;
  }
  NSString* missing = nil;
  if (!atomic_load(&talkbox_running)) {
    missing = [NSString stringWithFormat:
      @"The talkbox's device isn't playing (%s).  Pick it under Talkbox "
      @"output.", talkbox_error[0] ? talkbox_error : "none chosen"];
  } else if (!mando_has_input()) {
    missing = @"There's no second input for the mandolin.  Choose an audio "
              @"interface with two inputs in the Whistle menu.";
  } else if (!mando_on) {
    missing = @"The mandolin is off.  Switch it on with left option.";
  }
  if (missing) {
    [self talkboxMatchAlert:@"Can't match the talkbox yet" text:missing];
    return;
  }
  NSAlert* alert = [[NSAlert alloc] init];
  alert.messageText = @"Match Talkbox to Mandolin";
  alert.informativeText =
    @"Put the talkbox's tube in your mouth, in front of the microphone on "
    @"input 1, and hold your mouth open on \"ah\".  Then play the mandolin "
    @"as you would, for about five seconds -- jammer turns TB on for it "
    @"while it listens, and tells you when it has enough.\n\n"
    @"It sets \"Talkbox send from the right\" so the mandolin comes back "
    @"through the talkbox as loud as it plays without it.";
  [alert addButtonWithTitle:@"Start"];
  [alert addButtonWithTitle:@"Cancel"];
  if ([alert runModal] != NSAlertFirstButtonReturn) return;

  LOCK();
  self.talkboxMatchRestoreTB = !mando_talkbox;
  if (!mando_talkbox) mando_toggle_talkbox();
  UNLOCK();
  [self.view setNeedsDisplay:YES];
  atomic_store_explicit(&talkbox_match_state, TBM_ARMED,
                        memory_order_release);
  self.talkboxMatchStarted = CFAbsoluteTimeGetCurrent();
  self.window.subtitle = @"Matching the talkbox: keep playing...";
  self.talkboxMatchTimer =
    [NSTimer scheduledTimerWithTimeInterval:0.2
                                    repeats:YES
                                      block:^(NSTimer* timer) {
      (void)timer;
      if (atomic_load_explicit(&talkbox_match_state, memory_order_acquire) ==
          TBM_DONE) {
        [self talkboxMatchFinish:YES];
      } else if (CFAbsoluteTimeGetCurrent() - self.talkboxMatchStarted >
                 TBMATCH_TIMEOUT_S) {
        [self talkboxMatchFinish:YES];
      }
    }];
  [self rebuildAudioMenu];
}

// Done, or given up on (`report` NO: cancelled, so say nothing).
- (void)talkboxMatchFinish:(BOOL)report {
  [self.talkboxMatchTimer invalidate];
  self.talkboxMatchTimer = nil;
  self.window.subtitle = @"";
  TalkboxMatchStats stats = {0};
  bool done = atomic_load_explicit(&talkbox_match_state,
                                   memory_order_acquire) == TBM_DONE;
  if (done) stats = talkbox_match_stats;
  atomic_store_explicit(&talkbox_match_state, TBM_IDLE, memory_order_release);
  if (self.talkboxMatchRestoreTB) {
    LOCK();
    if (mando_talkbox) mando_toggle_talkbox();
    UNLOCK();
    self.talkboxMatchRestoreTB = NO;
    [self.view setNeedsDisplay:YES];
  }
  [self rebuildAudioMenu];
  if (!report) return;

  double before = talkbox_send_volume[1];
  TalkboxMatchResult r = talkbox_match_decide(
    &stats, before, MAX_TALKBOX_SEND,
    atomic_load(&talkbox_return_gain), synth_sample_rate);
  printf("talkbox match: %s, outcome %d, %.1fdB off, send %.3f -> %.3f, "
         "%.1fdB short; mic peak %.3f, send peak %.3f\n",
         done ? "heard enough" : "timed out", r.outcome, r.off_db, before,
         r.send_volume, r.short_db, stats.mic_peak, stats.send_peak);
  if (r.send_volume != before) {
    set_talkbox_send(1, r.send_volume);
    self.talkboxSendRightSlider.doubleValue = r.send_volume;
    [NSUserDefaults.standardUserDefaults setDouble:r.send_volume
                                            forKey:@"talkboxSendRight"];
  }
  NSString* off = [NSString stringWithFormat:
    @"The talkbox's mandolin was %.1fdB %@ than the dry mandolin.",
    fabs(r.off_db), r.off_db > 0 ? @"louder" : @"quieter"];
  NSString* moved = [NSString stringWithFormat:
    @"\"Talkbox send from the right\" went from %.2f to %.2f.",
    before, r.send_volume];
  switch (r.outcome) {
    case TBMATCH_OK:
      [self talkboxMatchAlert:@"Talkbox matched to the mandolin"
                         text:[NSString stringWithFormat:@"%@  %@", off,
                               moved]];
      break;
    case TBMATCH_NOT_PLAYED:
      [self talkboxMatchAlert:@"Didn't hear enough mandolin"
                         text:@"It needs a few seconds of the mandolin over "
                              @"its gate (Mandolin menu) with TB on.  Nothing "
                              @"was changed; try again, playing as you "
                              @"would."];
      break;
    case TBMATCH_NOTHING_BACK:
      [self talkboxMatchAlert:@"The microphone heard nothing back"
                         text:@"Is the talkbox's amp on and turned up, and "
                              @"the tube in front of the microphone on input "
                              @"1?  Nothing was changed."];
      break;
    case TBMATCH_MIC_CLIPS:
      [self talkboxMatchAlert:@"Turn input 1's gain down"
                         text:[NSString stringWithFormat:
        @"The microphone clipped (peak %.2f), so the talkbox can't be "
        @"measured.  Turn the gain on input 1 down on the interface, or the "
        @"talkbox's amp down, and match again.  Nothing was changed.",
        stats.mic_peak]];
      break;
    case TBMATCH_BURIED:
      [self talkboxMatchAlert:@"Turn the talkbox's amp up"
                         text:@"What came back was hardly louder than the "
                              @"room between strums.  Turn the talkbox's amp "
                              @"up (or input 1's gain, if the microphone is "
                              @"quiet), keep your mouth open, and match "
                              @"again.  Nothing was changed."];
      break;
    case TBMATCH_DEVICE_CLIPS:
    case TBMATCH_SEND_MAXED:
      [self talkboxMatchAlert:@"Turn the talkbox's amp up, and match again"
                         text:[NSString stringWithFormat:
        @"%@  %@  That's as far as it goes without %@, and it's still "
        @"%.1fdB quieter than the dry mandolin.  Turn up the talkbox's amp "
        @"and match again.",
        off, moved,
        r.outcome == TBMATCH_DEVICE_CLIPS ? @"clipping the talkbox's device"
                                          : @"the slider's top",
        r.short_db]];
      break;
  }
}

// ---------------------------------------------------------------------------
// The Whistle menu
//
// Everything here describes the microphone and the room rather than the tune:
// which input to listen to, how far above the room noise a note has to stand,
// what counts as blowing full tilt, and what range to believe.  You set them
// once against a rig and then leave them alone, which is why none of them is
// on a key.
// ---------------------------------------------------------------------------

- (void)chooseWhistleDevice:(NSMenuItem*)item {
  NSString* uid = item.representedObject ?: @"";
  [NSUserDefaults.standardUserDefaults setObject:uid forKey:@"whistleInput"];
  // Deliberately not under the lock.  Opening a device waits -- for the
  // device to settle on a rate, for the audio thread to come out of the mix,
  // for the ring to prime -- and a second of that with jammer_lock held would
  // stall the tick thread and every MIDI message with it, which you would
  // hear.  Nothing here needs the lock: what makes the swap safe is
  // whistle_engine_silence, not jammer_lock.  The status strings it writes
  // are read by take_snapshot, so a device change can garble that line for
  // one frame of a 60Hz redraw; that is the whole of the cost.
  whistle_input_start(uid.UTF8String, synth_sample_rate);
  [self rebuildWhistleMenu];
}

- (void)chooseWhistleGate:(NSMenuItem*)item {
  LOCK();
  whistle_gate = (int)item.tag;
  whistle_publish();
  UNLOCK();
  [NSUserDefaults.standardUserDefaults setInteger:item.tag
                                           forKey:@"whistleGateStep"];
  [self rebuildWhistleMenu];
}

- (void)chooseWhistleLevel:(NSMenuItem*)item {
  LOCK();
  whistle_level_full = (int)item.tag;
  whistle_publish();
  UNLOCK();
  [NSUserDefaults.standardUserDefaults setInteger:item.tag
                                           forKey:@"whistleLevel"];
  [self rebuildWhistleMenu];
}

- (void)chooseWhistleBlowLevel:(NSMenuItem*)item {
  LOCK();
  whistle_blow_level_full = (int)item.tag;
  whistle_publish();
  UNLOCK();
  [NSUserDefaults.standardUserDefaults setInteger:whistle_blow_level_full
                                           forKey:@"whistleBlowLevel"];
  [self rebuildWhistleMenu];
}

- (void)chooseWhistleBreathGate:(NSMenuItem*)item {
  LOCK();
  whistle_breath_gate = (int)item.tag;
  whistle_publish();
  UNLOCK();
  [NSUserDefaults.standardUserDefaults setInteger:whistle_breath_gate
                                           forKey:@"whistleBreathGate"];
  [self rebuildWhistleMenu];
}

- (void)chooseWhistleBreathLevel:(NSMenuItem*)item {
  LOCK();
  whistle_breath_level_full = (int)item.tag;
  whistle_publish();
  UNLOCK();
  [NSUserDefaults.standardUserDefaults setInteger:whistle_breath_level_full
                                           forKey:@"whistleBreathLevel"];
  [self rebuildWhistleMenu];
}

- (void)chooseWhistleBlowGate:(NSMenuItem*)item {
  LOCK();
  whistle_blow_gate = (int)item.tag;
  whistle_publish();
  UNLOCK();
  [NSUserDefaults.standardUserDefaults setInteger:whistle_blow_gate
                                           forKey:@"whistleBlowGate"];
  [self rebuildWhistleMenu];
}

- (void)chooseWhistleLowNote:(NSMenuItem*)item {
  LOCK();
  whistle_low_note = (int)item.tag;
  if (whistle_high_note < whistle_low_note) whistle_high_note = whistle_low_note;
  whistle_publish();
  UNLOCK();
  [NSUserDefaults.standardUserDefaults setInteger:whistle_low_note
                                           forKey:@"whistleLowNote"];
  [self rebuildWhistleMenu];
}

- (void)chooseWhistleHighNote:(NSMenuItem*)item {
  LOCK();
  whistle_high_note = (int)item.tag;
  if (whistle_low_note > whistle_high_note) whistle_low_note = whistle_high_note;
  whistle_publish();
  UNLOCK();
  [NSUserDefaults.standardUserDefaults setInteger:whistle_high_note
                                           forKey:@"whistleHighNote"];
  [self rebuildWhistleMenu];
}

- (void)toggleWhistlePassthrough:(NSMenuItem*)item {
  LOCK();
  whistle_passthrough = !whistle_passthrough;
  whistle_publish();
  UNLOCK();
  [self rebuildWhistleMenu];
}

// A slider with a caption over it, as a menu item.
- (NSMenuItem*)sliderMenuItem:(NSString*)title
                        value:(double)value
                          max:(double)max
                       action:(SEL)action
                       slider:(NSSlider* __strong*)slider {
  NSView* holder = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 260, 54)];

  NSTextField* caption = [NSTextField labelWithString:title];
  caption.font = [NSFont menuFontOfSize:0];
  caption.textColor = NSColor.labelColor;
  caption.frame = NSMakeRect(20, 30, 200, 18);
  [holder addSubview:caption];

  *slider = [NSSlider sliderWithValue:value
                             minValue:0
                             maxValue:max
                               target:self
                               action:action];
  (*slider).frame = NSMakeRect(20, 6, 220, 20);
  (*slider).continuous = YES;
  [holder addSubview:*slider];

  NSMenuItem* item = [[NSMenuItem alloc] init];
  item.view = holder;
  return item;
}

- (void)speechGateChanged:(NSSlider*)slider {
  double db = round(slider.doubleValue);
  LOCK();
  speech_gate_db = db;
  UNLOCK();
  self.speechGateCaption.stringValue =
    [NSString stringWithFormat:@"Gate: %.0f dB", db];
  [NSUserDefaults.standardUserDefaults setDouble:db forKey:@"speechGate"];
  [self.view setNeedsDisplay:YES];
}

- (void)buildSpeechMenu {
  NSMenu* menu = self.speechMenu;
  [menu removeAllItems];

  NSView* holder = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 260, 54)];
  LOCK();
  double db = speech_gate_db;
  UNLOCK();
  self.speechGateCaption = [NSTextField labelWithString:
    [NSString stringWithFormat:@"Gate: %.0f dB", db]];
  self.speechGateCaption.font = [NSFont menuFontOfSize:0];
  self.speechGateCaption.textColor = NSColor.labelColor;
  self.speechGateCaption.frame = NSMakeRect(20, 30, 200, 18);
  [holder addSubview:self.speechGateCaption];
  NSSlider* slider = [NSSlider sliderWithValue:db
                                      minValue:SPEECH_GATE_MIN_DB
                                      maxValue:SPEECH_GATE_MAX_DB
                                        target:self
                                        action:@selector(speechGateChanged:)];
  slider.frame = NSMakeRect(20, 6, 220, 20);
  slider.continuous = YES;
  [holder addSubview:slider];
  NSMenuItem* item = [[NSMenuItem alloc] init];
  item.view = holder;
  [menu addItem:item];

  NSMenuItem* note = [[NSMenuItem alloc]
    initWithTitle:@"Only what's louder than the gate is heard"
           action:nil keyEquivalent:@""];
  note.enabled = NO;
  [menu addItem:note];

  [menu addItem:[NSMenuItem separatorItem]];
  NSMenuItem* record = [[NSMenuItem alloc]
    initWithTitle:@"Record Number Samples..."
           action:@selector(recordNumberSamples:) keyEquivalent:@""];
  record.target = self;
  [menu addItem:record];
  NSMenuItem* review = [[NSMenuItem alloc]
    initWithTitle:@"Review Number Clips..."
           action:@selector(reviewNumberClips:) keyEquivalent:@""];
  review.target = self;
  [menu addItem:review];
}

// Saying what was really said in the clips the two recognizers disagreed
// about; see numheard.h.
- (void)reviewNumberClips:(id)sender {
  if (!self.numberReview) self.numberReview = [NhReviewController new];
  [self.numberReview show];
}

// Samples of your voice saying the numbers, for the fast recognizer; see
// numtrain.h.
- (void)recordNumberSamples:(id)sender {
  if (!self.numberSamples) self.numberSamples = [NtWindowController new];
  [self.numberSamples show];
}

// A 0-9 knob as a submenu, with what each step actually means beside it where
// there's a number worth showing.
- (NSMenuItem*)knobMenu:(NSString*)title
                current:(int)current
                 action:(SEL)action
                 detail:(NSString* (^)(int))detail {
  NSMenuItem* item = [[NSMenuItem alloc] initWithTitle:title
                                                action:NULL
                                         keyEquivalent:@""];
  NSMenu* submenu = [[NSMenu alloc] initWithTitle:title];
  for (int step = 0; step <= 9; step++) {
    NSString* label = detail ? detail(step)
                             : [NSString stringWithFormat:@"%d", step];
    NSMenuItem* entry = [submenu addItemWithTitle:label
                                           action:action
                                    keyEquivalent:@""];
    entry.target = self;
    entry.tag = step;
    entry.state = (step == current) ? NSControlStateValueOn
                                    : NSControlStateValueOff;
  }
  item.submenu = submenu;
  return item;
}

- (NSMenuItem*)noteMenu:(NSString*)title
                current:(int)current
                 action:(SEL)action {
  NSMenuItem* item = [[NSMenuItem alloc] initWithTitle:title
                                                action:NULL
                                         keyEquivalent:@""];
  NSMenu* submenu = [[NSMenu alloc] initWithTitle:title];
  submenu.font = mono_font(13, NSFontWeightRegular);
  for (int note = whistle_lowest_note(); note <= whistle_highest_note();
       note++) {
    NSString* label = [NSString stringWithFormat:@"%@%d",
                       note_name(note), note / 12 - 1];
    NSMenuItem* entry = [submenu addItemWithTitle:label
                                           action:action
                                    keyEquivalent:@""];
    entry.target = self;
    entry.tag = note;
    entry.state = (note == current) ? NSControlStateValueOn
                                    : NSControlStateValueOff;
  }
  item.submenu = submenu;
  return item;
}

- (void)rebuildWhistleMenu {
  NSMenu* menu = self.whistleMenu;
  [menu removeAllItems];

  if (whistle_input_error[0]) {
    NSMenuItem* problem =
      [menu addItemWithTitle:@(whistle_input_error) action:NULL
               keyEquivalent:@""];
    problem.enabled = NO;
    [menu addItem:[NSMenuItem separatorItem]];
  }

  // Picking a device by hand saves its UID for good, so there has to be a way
  // back to "whatever the rig has today".
  char preferred[WHISTLE_DEVICE_NAME_MAX] = "";
  bool have_preferred =
    whistle_preferred_input(preferred, sizeof(preferred)) !=
      kAudioObjectUnknown;
  NSString* automatic = have_preferred
    ? [NSString stringWithFormat:@"Automatic (%@)", @(preferred)]
    : vsl_link_no_inputs() ? @"Automatic (off: this mode has no inputs)"
    : @"Automatic (system default)";
  NSMenuItem* auto_item =
    [menu addItemWithTitle:automatic
                    action:@selector(chooseWhistleDevice:)
             keyEquivalent:@""];
  auto_item.target = self;
  auto_item.representedObject = @"";
  NSString* saved_input =
    [NSUserDefaults.standardUserDefaults stringForKey:@"whistleInput"] ?: @"";
  auto_item.state = saved_input.length == 0 ? NSControlStateValueOn
                                            : NSControlStateValueOff;
  [menu addItem:[NSMenuItem separatorItem]];

  WhistleInputDevice devices[WHISTLE_MAX_INPUT_DEVICES];
  int n = whistle_list_input_devices(devices, WHISTLE_MAX_INPUT_DEVICES);
  for (int i = 0; i < n; i++) {
    NSString* label = devices[i].is_default
      ? [NSString stringWithFormat:@"%@ (system default)", @(devices[i].name)]
      : @(devices[i].name);
    NSMenuItem* item = [menu addItemWithTitle:label
                                       action:@selector(chooseWhistleDevice:)
                                keyEquivalent:@""];
    item.target = self;
    item.representedObject = @(devices[i].uid);
    // Matched on the name we are actually listening to rather than on the
    // saved UID, so an unplugged interface shows the fallback as the live one.
    item.state = (strcmp(devices[i].name, whistle_input_name) == 0)
      ? NSControlStateValueOn : NSControlStateValueOff;
  }

  [menu addItem:[NSMenuItem separatorItem]];

  // Higher numbers gate less; the number means "how many times the room
  // noise a note has to be", so it means the same on any microphone.
  [menu addItem:[self knobMenu:@"Gate"
                       current:whistle_gate
                        action:@selector(chooseWhistleGate:)
                        detail:^NSString*(int step) {
    return [NSString stringWithFormat:@"%d — %.1f× the room", step,
            whistle_gate_margin(step)];
  }]];

  // Set this a bit above the level the status row shows while you whistle
  // hard.  Too high and every voice sits dark and quiet; too low and it is
  // permanently maxed out with no dynamics left.
  [menu addItem:[self knobMenu:@"Full blow level"
                       current:whistle_level_full
                        action:@selector(chooseWhistleLevel:)
                        detail:^NSString*(int step) {
    return [NSString stringWithFormat:@"%d — %.3f", step,
            engine_level_full_for_step(step)];
  }]];

  // Whistle Breath's, apart from the bass's: see whistle_breath_gate.
  [menu addItem:[self knobMenu:@"Whistle Breath gate"
                       current:whistle_breath_gate
                        action:@selector(chooseWhistleBreathGate:)
                        detail:^NSString*(int step) {
    return [NSString stringWithFormat:@"%d — %.1f× the room", step,
            whistle_gate_margin(step)];
  }]];
  [menu addItem:[self knobMenu:@"Whistle Breath full level"
                       current:whistle_breath_level_full
                        action:@selector(chooseWhistleBreathLevel:)
                        detail:^NSString*(int step) {
    return [NSString stringWithFormat:@"%d — %.3f", step,
            engine_level_full_for_step(step)];
  }]];

  // The Blows', apart: see whistle_blow_level_full.  The status row's level
  // is the microphone's own while one is on, for setting this against.
  [menu addItem:[self knobMenu:@"Blow gate"
                       current:whistle_blow_gate
                        action:@selector(chooseWhistleBlowGate:)
                        detail:^NSString*(int step) {
    return [NSString stringWithFormat:@"%d — %.4f", step,
            bm_blow_gate_for_step(step)];
  }]];
  [menu addItem:[self knobMenu:@"Blow full level"
                       current:whistle_blow_level_full
                        action:@selector(chooseWhistleBlowLevel:)
                        detail:^NSString*(int step) {
    return [NSString stringWithFormat:@"%d — %.3f", step,
            engine_level_full_for_step(step)];
  }]];

  [menu addItem:[self noteMenu:@"Lowest note"
                       current:whistle_low_note
                        action:@selector(chooseWhistleLowNote:)]];
  [menu addItem:[self noteMenu:@"Highest note"
                       current:whistle_high_note
                        action:@selector(chooseWhistleHighNote:)]];

  [menu addItem:[NSMenuItem separatorItem]];

  NSMenuItem* raw =
    [menu addItemWithTitle:@"Raw input (check the microphone)"
                    action:@selector(toggleWhistlePassthrough:)
             keyEquivalent:@""];
  raw.target = self;
  raw.state = whistle_passthrough ? NSControlStateValueOn
                                  : NSControlStateValueOff;
}

// ---------------------------------------------------------------------------
// The Vocal FX menu: what the vocoder and its alternatives listen to, apart
// from the whistle they sit over.  F2 picks the input too, while the
// whistle's selected, so this is rebuilt each time it opens rather than kept
// in step.
// ---------------------------------------------------------------------------

- (void)menuNeedsUpdate:(NSMenu*)menu {
  if (menu == self.rigMenu) [self rebuildRigMenu];
  if (menu == self.fxMenu) [self rebuildFxMenu];
  if (menu == self.mandoMenu) [self rebuildMandoMenu];
}

// ---------------------------------------------------------------------------
// The Mandolin menu: recording it, for trying the effects against later, and
// its gate.  See mandolin.h.
// ---------------------------------------------------------------------------

// Where the recordings go, made if it isn't there.
static NSURL* mando_recordings_dir(void) {
  NSURL* support = [[NSFileManager.defaultManager
    URLsForDirectory:NSApplicationSupportDirectory
           inDomains:NSUserDomainMask] firstObject];
  NSURL* dir =
    [support URLByAppendingPathComponent:@"com.jefftk.jammer/mandolin"];
  [NSFileManager.defaultManager createDirectoryAtURL:dir
                         withIntermediateDirectories:YES
                                          attributes:nil
                                               error:nil];
  return dir;
}

- (void)rebuildMandoMenu {
  NSMenu* menu = self.mandoMenu;
  [menu removeAllItems];
  bool running = mando_rec_running();
  NSMenuItem* record = [[NSMenuItem alloc]
    initWithTitle:running ? @"Stop Recording Mandolin" : @"Record Mandolin"
           action:@selector(recordMandolin:) keyEquivalent:@""];
  record.target = self;
  record.state = running ? NSControlStateValueOn : NSControlStateValueOff;
  record.enabled = running || (whistle_available && mando_has_input());
  [menu addItem:record];
  if (!running && !record.enabled) {
    NSMenuItem* why = [[NSMenuItem alloc]
      initWithTitle:@"Needs an audio input with a second channel"
             action:nil keyEquivalent:@""];
    why.enabled = NO;
    [menu addItem:why];
  }
  NSMenuItem* show = [[NSMenuItem alloc]
    initWithTitle:@"Show Recordings in Finder"
           action:@selector(showMandolinRecordings:) keyEquivalent:@""];
  show.target = self;
  [menu addItem:show];

  // The mandolin's voices have their own gate, apart from the Vocal FX one,
  // since its input is its own.
  LOCK();
  int gate_db = mando_gate_db;
  UNLOCK();
  [menu addItem:[NSMenuItem separatorItem]];
  NSTextField* caption;
  [menu addItem:[self gateItem:[NSString stringWithFormat:@"Gate: %d dB",
                                gate_db]
                         value:gate_db
                        action:@selector(mandoGateChanged:)
                        holder:&caption]];
  self.mandoGateCaption = caption;
  NSMenuItem* note = [[NSMenuItem alloc]
    initWithTitle:@"Set it above the mandolin's in level the audio row "
                   "shows between tunes"
           action:nil keyEquivalent:@""];
  note.enabled = NO;
  [menu addItem:note];
  menu.autoenablesItems = NO;
}

// The second input as it comes, into mandolin-YYYYMMDD-HHMMSS.wav, until
// it's chosen again.
- (void)recordMandolin:(id)sender {
  if (mando_rec_running()) {
    double seconds = mando_rec_stop();
    printf("mandolin: recorded %.1fs to %s", seconds, mando_rec.path);
    int dropped = atomic_load(&mando_rec_dropped);
    if (dropped) printf(" (%d blocks dropped)", dropped);
    printf("\n");
    fflush(stdout);
  } else {
    NSDateFormatter* format = [NSDateFormatter new];
    format.dateFormat = @"yyyyMMdd-HHmmss";
    NSString* path = [mando_recordings_dir() URLByAppendingPathComponent:
      [NSString stringWithFormat:@"mandolin-%@.wav",
                                 [format stringFromDate:[NSDate date]]]].path;
    if (!mando_rec_start(path.UTF8String, synth_sample_rate)) {
      printf("mandolin: can't record to %s: %s\n", path.UTF8String,
             strerror(errno));
    }
  }
  [self.view setNeedsDisplay:YES];
}

- (void)showMandolinRecordings:(id)sender {
  [NSWorkspace.sharedWorkspace openURL:mando_recordings_dir()];
}

- (void)chooseFxMic:(NSMenuItem*)item {
  LOCK();
  whistle_choose_fx_mic((int)item.tag);
  UNLOCK();
  [self.view setNeedsDisplay:YES];
}

- (void)fxGateChanged:(NSSlider*)slider {
  int db = (int)lround(slider.doubleValue);
  LOCK();
  whistle_fx_gate_db = db;
  whistle_publish();
  UNLOCK();
  self.fxGateCaption.stringValue =
    [NSString stringWithFormat:@"Gate: %d dB", db];
  [NSUserDefaults.standardUserDefaults setInteger:db forKey:@"fxGate"];
  [self.view setNeedsDisplay:YES];
}

- (void)mandoGateChanged:(NSSlider*)slider {
  int db = (int)lround(slider.doubleValue);
  LOCK();
  mando_set_gate(db);
  UNLOCK();
  self.mandoGateCaption.stringValue =
    [NSString stringWithFormat:@"Gate: %d dB", db];
  [NSUserDefaults.standardUserDefaults setInteger:db forKey:@"mandoGate"];
  [self.view setNeedsDisplay:YES];
}

// A gate slider for the menu, with its caption.
- (NSMenuItem*)gateItem:(NSString*)caption
                  value:(int)db
                 action:(SEL)action
                 holder:(NSTextField* __strong*)out {
  NSView* holder = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 260, 54)];
  NSTextField* label = [NSTextField labelWithString:caption];
  label.font = [NSFont menuFontOfSize:0];
  label.textColor = NSColor.labelColor;
  label.frame = NSMakeRect(20, 30, 220, 18);
  [holder addSubview:label];
  NSSlider* slider = [NSSlider sliderWithValue:db
                                      minValue:VFX_GATE_MIN_DB
                                      maxValue:VFX_GATE_MAX_DB
                                        target:self
                                        action:action];
  slider.frame = NSMakeRect(20, 6, 220, 20);
  slider.continuous = YES;
  [holder addSubview:slider];
  NSMenuItem* item = [[NSMenuItem alloc] init];
  item.view = holder;
  *out = label;
  return item;
}

- (void)rebuildFxMenu {
  NSMenu* menu = self.fxMenu;
  [menu removeAllItems];
  LOCK();
  int mic = whistle_fx_mic;
  bool two_mics = whistle_has_second_mic();
  int gate_db = whistle_fx_gate_db;
  UNLOCK();

  // Which effects are on isn't here: the keys choose them, while the
  // whistle's selected, and the keyboard shows which.
  //
  // Which input they hear: F2, while the whistle's selected.
  for (int i = 0; i < 2; i++) {
    NSMenuItem* item =
      [menu addItemWithTitle:i ? @"Input 2" : @"Input 1 (the whistle's)"
                      action:@selector(chooseFxMic:)
               keyEquivalent:@""];
    item.target = self;
    item.tag = i;
    item.enabled = i == 0 || two_mics;
    item.state = i == mic && (i == 0 || two_mics) ? NSControlStateValueOn
                                                  : NSControlStateValueOff;
  }
  menu.autoenablesItems = NO;

  [menu addItem:[NSMenuItem separatorItem]];
  NSTextField* caption;
  [menu addItem:[self gateItem:[NSString stringWithFormat:@"Gate: %d dB",
                                gate_db]
                         value:gate_db
                        action:@selector(fxGateChanged:)
                        holder:&caption]];
  self.fxGateCaption = caption;
  NSMenuItem* note = [[NSMenuItem alloc]
    initWithTitle:@"Set it above the fx level the whistle row shows "
                   "between phrases"
           action:nil keyEquivalent:@""];
  note.enabled = NO;
  [menu addItem:note];
}

// Jammer only reads the keyboard while it's frontmost, so that's exactly how
// long it should hold onto the F-keys.  Switch away and they go back to
// controlling brightness and volume.
- (void)applicationDidBecomeActive:(NSNotification*)note {
  fkeys_grab();
  update_stay_awake();
}

- (void)applicationDidResignActive:(NSNotification*)note {
  fkeys_release();
  update_stay_awake();
}

static void backup_to_drive(void);

- (void)applicationWillTerminate:(NSNotification*)note {
  fkeys_release();
  mando_rec_stop();  // so the file's finished, not left saying it's empty
  LOCK();
  all_notes_off();
  UNLOCK();
  // The microphone first: it puts the input device's sample rate back, and it
  // has to be done while there is still an audio thread to wait for.  Not
  // under the lock, for the reason in chooseWhistleDevice.
  whistle_input_stop();
  audio_mix_hook = NULL;
  talkbox_out_hook = NULL;
  talkbox_stop();
  stop_synth();
  // The synth has let go of the output device, so its block size can go back
  // to whatever the rest of the machine was using.
  whistle_restore_buffer_frames(kAudioObjectUnknown);
  backup_to_drive();
}

@end

// What's only on this computer goes to Google Drive on the way out, into
// backups/jammer (or $JAMMER_BACKUP_DIR): the settings, as settings.plist,
// which `defaults import com.jefftk.jammer settings.plist` puts back, and
// the number recordings and the logs that go with them.  The settings are
// written here; the rest is rsync's, left running after we're gone since the
// first time is hundreds of MB.  Nothing is ever deleted there: a computer
// that has lost its recordings would otherwise take the backup's with it.
// Without Drive, or without a backups folder in it, nothing happens.
static void backup_to_drive(void) {
  NSFileManager* fm = NSFileManager.defaultManager;
  NSString* dest = nil;
  const char* env = getenv("JAMMER_BACKUP_DIR");
  if (env && *env) {
    dest = @(env);
  } else {
    NSString* cloud =
      [NSHomeDirectory() stringByAppendingPathComponent:@"Library/CloudStorage"];
    for (NSString* name in [fm contentsOfDirectoryAtPath:cloud error:nil]) {
      if (![name hasPrefix:@"GoogleDrive-"]) continue;
      NSString* backups = [[cloud stringByAppendingPathComponent:name]
        stringByAppendingPathComponent:@"My Drive/backups"];
      BOOL is_dir = NO;
      if ([fm fileExistsAtPath:backups isDirectory:&is_dir] && is_dir) {
        dest = [backups stringByAppendingPathComponent:@"jammer"];
        break;
      }
    }
  }
  if (!dest) return;
  if (![fm createDirectoryAtPath:dest withIntermediateDirectories:YES
                      attributes:nil error:nil]) {
    printf("can't back up to %s\n", dest.UTF8String);
    return;
  }

  [NSUserDefaults.standardUserDefaults synchronize];
  NSDictionary* settings = [NSUserDefaults.standardUserDefaults
    persistentDomainForName:NSBundle.mainBundle.bundleIdentifier
                            ?: @"com.jefftk.jammer"];
  NSData* plist = settings ? [NSPropertyListSerialization
    dataWithPropertyList:settings format:NSPropertyListXMLFormat_v1_0
                 options:0 error:nil] : nil;
  if (plist) {
    [plist writeToFile:[dest stringByAppendingPathComponent:@"settings.plist"]
            atomically:YES];
  }

  NSString* library =
    [NSHomeDirectory() stringByAppendingPathComponent:@"Library"];
  NSTask* task = [NSTask new];
  task.executableURL = [NSURL fileURLWithPath:@"/bin/sh"];
  // $0 is the Library, $1 the backup.  No trailing slashes: the folders go
  // in by name, as numbers/ and Jammer/.
  NSString* script =
    @"nohup /usr/bin/rsync -a "
     "\"$0/Application Support/com.jefftk.jammer/numbers\" "
     "\"$0/Logs/Jammer\" \"$1/\" >/dev/null 2>&1 &";
  task.arguments = @[@"-c", script, library, dest];
  [task launchAndReturnError:nil];
  [task waitUntilExit];  // only the shell: rsync carries on
  printf("backed up to %s\n", dest.UTF8String);
}

// SIGTERM, ctrl-C and the like (fkeys.h) quit the way the menu does, so
// applicationWillTerminate runs: a mandolin recording is finished, and the
// audio devices get their rates and block sizes back.  Main thread.
static void quit_for_signal(void) {
  [NSApp terminate:nil];
}

static void setup_menu(JammerAppDelegate* delegate) {
  NSMenu* menubar = [NSMenu new];
  NSApp.mainMenu = menubar;

  NSMenuItem* app_item = [NSMenuItem new];
  [menubar addItem:app_item];
  NSMenu* app_menu = [NSMenu new];
  [app_menu addItemWithTitle:@"Quit jammer"
                      action:@selector(terminate:)
               keyEquivalent:@""];  // no cmd-Q: see the key monitor
  app_item.submenu = app_menu;

  NSMenuItem* audio_item = [NSMenuItem new];
  [menubar addItem:audio_item];
  delegate.audioMenu = [[NSMenu alloc] initWithTitle:@"Audio Output"];
  audio_item.submenu = delegate.audioMenu;

  NSMenuItem* rig_item = [NSMenuItem new];
  [menubar addItem:rig_item];
  delegate.rigMenu = [[NSMenu alloc] initWithTitle:@"Rig"];
  delegate.rigMenu.delegate = delegate;
  rig_item.submenu = delegate.rigMenu;

  NSMenuItem* whistle_item = [NSMenuItem new];
  [menubar addItem:whistle_item];
  delegate.whistleMenu = [[NSMenu alloc] initWithTitle:@"Whistle"];
  whistle_item.submenu = delegate.whistleMenu;

  NSMenuItem* fx_item = [NSMenuItem new];
  [menubar addItem:fx_item];
  delegate.fxMenu = [[NSMenu alloc] initWithTitle:@"Vocal FX"];
  delegate.fxMenu.delegate = delegate;
  fx_item.submenu = delegate.fxMenu;

  NSMenuItem* speech_item = [NSMenuItem new];
  [menubar addItem:speech_item];
  delegate.speechMenu =
    [[NSMenu alloc] initWithTitle:@"Speech Recognition"];
  speech_item.submenu = delegate.speechMenu;

  NSMenuItem* mando_item = [NSMenuItem new];
  [menubar addItem:mando_item];
  delegate.mandoMenu = [[NSMenu alloc] initWithTitle:@"Mandolin"];
  delegate.mandoMenu.delegate = delegate;
  mando_item.submenu = delegate.mandoMenu;
}

// Which preset each voice key plays, looked up by name -- see
// whistle_resolve_voices -- and how the musical logic reaches the audio.
// After the synth.  The live rig adds talkbox_out_hook, for the talkbox's
// own device.
static void install_audio_hooks(void) {
  whistle_resolve_voices();
  audio_mix_hook = whistle_mix;
  audio_after_alt_hook = talkbox_after_alt;
  talkbox_hook = talkbox_set;
  feet_hook = feet_hit;
  feet_samples = fl_feet_sfont_id >= 0;
  keyboard_starts_on_hook = keys_own_output;
  breath_hook = breath_set;
  wind_hook = wind_set;
  breath_gain_hook = breath_gain_set;
  kit_gain_hook = kit_gain_set;
  kit_trim_hook = kit_trim_set;
  music_hook = music_set;
}

#include "render.h"

// What's remembered between launches: levels, and the whistle's and speech's
// settings.  The live rig and render.h both start from it.
static void load_settings(void) {
  load_source_trims();

  // So a rig that's set up once stays set up.  (The output device is
  // remembered too: see main.)
  NSNumber* saved_gain =
    [NSUserDefaults.standardUserDefaults objectForKey:@"synthGain"];
  if (saved_gain) synth_gain = saved_gain.doubleValue;
  NSNumber* saved_send_left =
    [NSUserDefaults.standardUserDefaults objectForKey:@"talkboxSendLeft"];
  if (saved_send_left) set_talkbox_send(0, saved_send_left.doubleValue);
  NSNumber* saved_send_right =
    [NSUserDefaults.standardUserDefaults objectForKey:@"talkboxSendRight"];
  if (saved_send_right) set_talkbox_send(1, saved_send_right.doubleValue);
  NSNumber* saved_return =
    [NSUserDefaults.standardUserDefaults objectForKey:@"talkboxReturn"];
  if (saved_return) set_talkbox_return_gain(saved_return.doubleValue);

  whistle_init_state();
  NSUserDefaults* defaults = NSUserDefaults.standardUserDefaults;
  if ([defaults objectForKey:@"speechGate"]) {
    speech_gate_db = [defaults doubleForKey:@"speechGate"];
  }
  // "whistleGate" is the knob before it moved up WHISTLE_GATE_SHIFT
  // steps: carried over to the step that gates the same, as near as the
  // top of the knob allows, and kept under a new name from then on.
  if ([defaults objectForKey:@"whistleGateStep"]) {
    whistle_gate = (int)[defaults integerForKey:@"whistleGateStep"];
  } else if ([defaults objectForKey:@"whistleGate"]) {
    whistle_gate = MIN(9, (int)[defaults integerForKey:@"whistleGate"] +
                          WHISTLE_GATE_SHIFT);
    [defaults setInteger:whistle_gate forKey:@"whistleGateStep"];
  }
  if ([defaults objectForKey:@"whistleLevel"]) {
    whistle_level_full = (int)[defaults integerForKey:@"whistleLevel"];
  }
  if ([defaults objectForKey:@"fxGate"]) {
    whistle_fx_gate_db = (int)[defaults integerForKey:@"fxGate"];
  }
  if ([defaults objectForKey:@"mandoGate"]) {
    mando_set_gate((int)[defaults integerForKey:@"mandoGate"]);
  }
  if ([defaults objectForKey:@"whistleBreathGate"]) {
    whistle_breath_gate = (int)[defaults integerForKey:@"whistleBreathGate"];
  }
  if ([defaults objectForKey:@"whistleBreathLevel"]) {
    whistle_breath_level_full =
      (int)[defaults integerForKey:@"whistleBreathLevel"];
  }
  if ([defaults objectForKey:@"whistleBlowGate"]) {
    whistle_blow_gate = (int)[defaults integerForKey:@"whistleBlowGate"];
  }
  if ([defaults objectForKey:@"whistleBlowLevel"]) {
    whistle_blow_level_full =
      (int)[defaults integerForKey:@"whistleBlowLevel"];
  }
  if ([defaults objectForKey:@"whistleLowNote"]) {
    whistle_low_note = (int)[defaults integerForKey:@"whistleLowNote"];
  }
  if ([defaults objectForKey:@"whistleHighNote"]) {
    whistle_high_note = (int)[defaults integerForKey:@"whistleHighNote"];
  }

}

// ---------------------------------------------------------------------------
// The session log
//
// Everything jammer prints also goes to ~/Library/Logs/Jammer/
// jammer-YYYYMMDD-HHMMSS.log, each line stamped with the time of day to the
// millisecond, so a set can be gone over afterwards against a VSL Mixer
// recording or numheard.h's archive -- without having had to start jammer
// with its output saved.  The terminal still gets it as it was.  Kept to
// LOG_MAX_BYTES, the oldest going first.
// ---------------------------------------------------------------------------

#define LOG_MAX_BYTES (500LL << 20)

static int log_terminal = -1;  // where stdout went before
static FILE* log_file;

static void* log_tee(void* arg) {
  int in = (int)(intptr_t)arg;
  char buf[4096];
  bool line_start = true;
  for (;;) {
    ssize_t n = read(in, buf, sizeof(buf));
    if (n <= 0) break;
    if (log_terminal >= 0) {
      for (ssize_t done = 0; done < n;) {
        ssize_t w = write(log_terminal, buf + done, (size_t)(n - done));
        if (w <= 0) break;
        done += w;
      }
    }
    if (!log_file) continue;
    for (ssize_t i = 0; i < n; i++) {
      if (line_start) {
        struct timeval tv;
        gettimeofday(&tv, NULL);
        struct tm tm;
        localtime_r(&tv.tv_sec, &tm);
        fprintf(log_file, "%02d:%02d:%02d.%03d ", tm.tm_hour, tm.tm_min,
                tm.tm_sec, (int)(tv.tv_usec / 1000));
      }
      fputc(buf[i], log_file);
      line_start = buf[i] == '\n';
    }
    fflush(log_file);
  }
  return NULL;
}

static void log_prune(NSURL* dir) {
  NSArray<NSURL*>* files = [NSFileManager.defaultManager
    contentsOfDirectoryAtURL:dir includingPropertiesForKeys:@[NSURLFileSizeKey]
                     options:NSDirectoryEnumerationSkipsHiddenFiles error:nil];
  files = [files sortedArrayUsingComparator:^(NSURL* a, NSURL* b) {
    return [b.lastPathComponent compare:a.lastPathComponent];  // newest first
  }];
  long long total = 0;
  for (NSURL* file in files) {
    if (![file.lastPathComponent hasPrefix:@"jammer-"]) continue;
    NSNumber* size = nil;
    [file getResourceValue:&size forKey:NSURLFileSizeKey error:nil];
    total += size.longLongValue;
    if (total > LOG_MAX_BYTES) {
      [NSFileManager.defaultManager removeItemAtURL:file error:nil];
    }
  }
}

static void log_start(void) {
  NSURL* dir = [[[NSFileManager.defaultManager
    URLsForDirectory:NSLibraryDirectory inDomains:NSUserDomainMask]
    firstObject] URLByAppendingPathComponent:@"Logs/Jammer"];
  [NSFileManager.defaultManager createDirectoryAtURL:dir
                         withIntermediateDirectories:YES attributes:nil
                                               error:nil];
  log_prune(dir);
  NSDateFormatter* format = [NSDateFormatter new];
  format.dateFormat = @"yyyyMMdd-HHmmss";
  NSString* path = [dir URLByAppendingPathComponent:
    [NSString stringWithFormat:@"jammer-%@.log",
      [format stringFromDate:[NSDate date]]]].path;
  log_file = fopen(path.UTF8String, "w");
  int fds[2];
  if (!log_file || pipe(fds) != 0) {
    printf("can't keep a log at %s\n", path.UTF8String);
    if (log_file) fclose(log_file);
    log_file = NULL;
    return;
  }
  fflush(stdout);
  fflush(stderr);
  log_terminal = dup(STDOUT_FILENO);
  dup2(fds[1], STDOUT_FILENO);
  dup2(fds[1], STDERR_FILENO);
  close(fds[1]);
  setvbuf(stdout, NULL, _IOLBF, 0);  // a pipe would be block-buffered
  pthread_t thread;
  pthread_create(&thread, NULL, log_tee, (void*)(intptr_t)fds[0]);
  pthread_detach(thread);
  printf("logging to %s\n", path.UTF8String);
}

// Asks for the microphone before anything opens an audio device.  Left to
// itself, macOS asks the first time the app touches an interface with inputs
// -- here, opening the 1818 for output -- and coreaudiod holds that open
// until someone answers.  That's the main thread, before there's a window,
// so all you'd see is VSL Mixer waiting for Jammer, and the question itself
// can be off on another Space, behind a full-screen app.  It comes up after
// every rebuild, since each one is a new app to macOS.  So ask here, as the
// app in front, and say in the log what's being waited on.  Turned down,
// play on: output still works, only the whistle and spoken numbers go deaf.
static void ensure_microphone_access(void) {
  AVAuthorizationStatus status =
    [AVCaptureDevice authorizationStatusForMediaType:AVMediaTypeAudio];
  if (status == AVAuthorizationStatusNotDetermined) {
    printf("microphone: asking for access -- answer the dialog to go on\n");
    [NSApplication sharedApplication];
    NSApp.activationPolicy = NSApplicationActivationPolicyRegular;
    [NSApp activateIgnoringOtherApps:YES];
    __block _Atomic int answer = -1;
    [AVCaptureDevice requestAccessForMediaType:AVMediaTypeAudio
                             completionHandler:^(BOOL granted) {
      atomic_store(&answer, granted ? 1 : 0);
    }];
    while (atomic_load(&answer) < 0) {
      CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.05, true);
    }
    status = atomic_load(&answer) ? AVAuthorizationStatusAuthorized
                                  : AVAuthorizationStatusDenied;
  }
  if (status != AVAuthorizationStatusAuthorized) {
    printf("microphone: no access, so no whistle or spoken numbers -- "
           "System Settings > Privacy & Security > Microphone\n");
  }
}

// ---------------------------------------------------------------------------
// One at a time
//
// Two jammers would both play every pedal and key, and fight over the link to
// VSL Mixer.  macOS only stops a second copy of the same .app, not
// ./jammer-mac beside Jammer.app, or two terminals.  So whichever is running
// holds a lock on a file, which the system lets go of however it exits, a
// crash included: there's nothing stale to clean up, and the file left behind
// means nothing by itself.
// ---------------------------------------------------------------------------

// How long to wait for one that's on its way out, so a restart isn't refused.
#define ONLY_JAMMER_WAIT_MS 3000

// False if another jammer is running.  If the lock itself can't be had for
// some other reason, true: better two jammers than none.
static bool only_jammer(void) {
  NSURL* dir = [[[NSFileManager.defaultManager
    URLsForDirectory:NSApplicationSupportDirectory inDomains:NSUserDomainMask]
    firstObject] URLByAppendingPathComponent:@"com.jefftk.jammer"];
  [NSFileManager.defaultManager createDirectoryAtURL:dir
                         withIntermediateDirectories:YES attributes:nil
                                               error:nil];
  const char* path =
    [dir URLByAppendingPathComponent:@"running.lock"].path.UTF8String;
  // Close-on-exec, or a helper that outlived us would hold the lock.  Never
  // closed otherwise: that would let go of it.
  int fd = open(path, O_RDWR | O_CREAT | O_CLOEXEC, 0644);
  if (fd < 0) {
    printf("can't open %s, so not checking for another jammer: %s\n",
           path, strerror(errno));
    return true;
  }
  for (int waited = 0; flock(fd, LOCK_EX | LOCK_NB) != 0; waited += 100) {
    if (errno != EWOULDBLOCK && errno != EINTR) {
      printf("can't lock %s, so not checking for another jammer: %s\n",
             path, strerror(errno));
      return true;
    }
    if (waited >= ONLY_JAMMER_WAIT_MS) {
      close(fd);
      return false;
    }
    usleep(100 * 1000);
  }
  return true;
}

// On the terminal, and as a dialog when it's the app, which has no terminal.
static void refuse_second_jammer(void) {
  fprintf(stderr, "Jammer is already running: quit that one first.\n");
  if (![NSBundle.mainBundle.bundlePath hasSuffix:@".app"]) return;
  [NSApplication sharedApplication];
  NSApp.activationPolicy = NSApplicationActivationPolicyRegular;
  [NSApp activateIgnoringOtherApps:YES];
  NSAlert* alert = [[NSAlert alloc] init];
  alert.alertStyle = NSAlertStyleCritical;
  alert.messageText = @"Jammer is already running";
  alert.informativeText = @"Only one can run at a time.  Quit the other one "
    "first; it may be one started from a terminal.";
  [alert addButtonWithTitle:@"Quit"];
  [alert runModal];
}

int main(int argc, const char** argv) {
  @autoreleasepool {
    // In an .app bundle the soundfont sits in Contents/Resources; running
    // straight out of the source directory it's alongside the binary.
    char bundle_dir[1024];
    NSString* resources = NSBundle.mainBundle.resourcePath;
    snprintf(bundle_dir, sizeof(bundle_dir), "%s",
             resources ? resources.UTF8String : ".");

    char soundfont[1024];
    if (!find_soundfont(bundle_dir, soundfont, sizeof(soundfont))) {
      printf("Couldn't find FluidR3_GM.sf2.\n"
             "Run `make soundfont`, or set $JAMMER_SOUNDFONT.\n");
      return 1;
    }
    // --render ... --defaults renders with every setting as it starts
    // rather than as it's saved on this Mac, for a render that's the same
    // anywhere (test-render.py).
    if (argc > 1 && strcmp(argv[1], "--render") == 0) {
      const char* args[argc];
      int n = 0;
      bool defaults = false;
      for (int i = 0; i < argc; i++) {
        if (strcmp(argv[i], "--defaults") == 0) defaults = true;
        else args[n++] = argv[i];
      }
      if (!defaults) load_settings();
      return render_main(n, args, soundfont);
    }
    // Before anything is opened or written.  Rendering, above, is fine beside
    // a running jammer.
    if (!only_jammer()) {
      refuse_second_jammer();
      return 1;
    }
    load_settings();
    log_start();
    ensure_microphone_access();

    // The mode it was last in, until VSL Mixer says otherwise.
    NSInteger saved_mode =
      [NSUserDefaults.standardUserDefaults integerForKey:@"rigMode"];
    if (saved_mode > RIG_NONE && saved_mode < N_RIG_MODES) {
      atomic_store(&rig_mode, (int)saved_mode);
    }

    // An explicit choice beats the system default, which on a laptop is the
    // built-in speakers -- rarely what you want on stage.
    const char* device = getenv("JAMMER_AUDIO_DEVICE");
    if (!device) {
      NSString* saved =
        [NSUserDefaults.standardUserDefaults stringForKey:@"audioDevice"];
      if (saved) device = saved.UTF8String;
    }
    // The whistle before the synth, because the two have to agree on a sample
    // rate and it is the microphone that gets to pick.  The detector works out
    // how fast the signal is wiggling in samples: hand it 48kHz audio while it
    // believes it is at 44.1kHz and every note comes out a semitone and a half
    // sharp.  Taking the rate *from* the microphone means the common case --
    // one interface doing both ends of the rig -- changes no device settings
    // at all.  See whistle_request_rate for the other case.
    NSUserDefaults* defaults = NSUserDefaults.standardUserDefaults;
    NSString* whistle_input =
      [defaults stringForKey:@"whistleInput"] ?: @"";

    // Before the synth opens the device, and checked after: see "The output
    // block size" above.
    if (device) {
      snprintf(wanted_output, sizeof(wanted_output), "%s", device);
    }
    char out_device[256];
    prepare_output_device(device, out_device, sizeof(out_device));
    // Before the microphone is picked, which follows it into VSL Mixer.
    vsl_link_choose(out_device);

    AudioDeviceID mic = whistle_device_for_uid(whistle_input.UTF8String);
    double mic_rate = mic != kAudioObjectUnknown ? whistle_device_rate(mic) : 0;
    if (mic_rate > 0) synth_sample_rate = mic_rate;
    else if (vsl_link_no_inputs()) synth_sample_rate = VSL_LINK_RATE;
    if (vsl_link_no_inputs()) output_rate_ok(out_device);

    start_synth(soundfont, out_device);
    check_output_device(out_device);

    // Which preset each voice key plays, looked up by name -- see
    // whistle_resolve_voices.  Then the microphone, then the mix: the hook is
    // safe to install before there is an engine, since it checks.
    install_audio_hooks();
    talkbox_out_hook = talkbox_push;
    whistle_input_start(whistle_input.UTF8String, synth_sample_rate);
    // After the synth and the microphone, so it knows their blocks and
    // which devices are theirs.
    NSString* talkbox_output =
      [NSUserDefaults.standardUserDefaults stringForKey:@"talkboxDevice"];
    talkbox_start(talkbox_output ? talkbox_output.UTF8String
                                 : TALKBOX_DEFAULT_DEVICE,
                  synth_sample_rate);
    speech_start(synth_sample_rate);

    setup_midi_input();

    LOCK();
    jml_setup();
    UNLOCK();

    start_tick_thread();
    fkeys_quit_hook = quit_for_signal;
    fkeys_install_restore_handlers();

    [NSApplication sharedApplication];
    NSApp.activationPolicy = NSApplicationActivationPolicyRegular;
    // NSApp.delegate is a weak reference, so the delegate needs an owner that
    // outlives this scope or ARC will free it and the callbacks stop firing.
    app_delegate = [JammerAppDelegate new];
    setup_menu(app_delegate);
    NSApp.delegate = app_delegate;
    [NSApp run];
  }
  return 0;
}
