#ifndef JML_TALKBOX_H
#define JML_TALKBOX_H

// The talkbox: its own output device, and what comes back from it.
//
//   jammer_audio_render -> talkbox_out_hook -> ring -> talkbox_play -> device
//
// macapi.h mixes what has TB on into the talkbox's buses, apart from the
// main output, and hands the two together to talkbox_push once a block.
// This plays them out of a device of their own -- by default the USB Audio
// Device, a C-Media card -- the same on both its sides, since a talkbox's
// driver is one speaker.  The device runs on its own clock, so between the
// two is a ring, kept near TALKBOX_RING_TARGET by dropping or waiting, the
// way the whistle's is (whistle.h).
//
// The talkbox's tube goes into the mouth, in front of the microphone the
// whistle listens to, and what the microphone hears comes back onto the
// main output: the right, if the mandolin is on the talkbox, since that's
// the mandolin's side, and otherwise the left.  Only while something has TB
// on, so the microphone isn't on the main output otherwise; faded in and
// out over TALKBOX_RETURN_FADE_MS.  After the right's level, like the
// mandolin: it's what that level is matched against.
//
// Include after whistleinput.h and mandolin.h.

#include "talkboxmatch.h"

#define TALKBOX_DEFAULT_DEVICE "USB Audio Device"
#define TALKBOX_RING_FRAMES 16384u  // power of two, for the mask
#define TALKBOX_BLOCK 64            // asked of the device: latency, again
#define TALKBOX_RETURN_FADE_MS 10
#define MAX_TALKBOX_RETURN 2.0
// The return's slider's middle, 1: where it had been set by ear on
// 2026-10-11.
#define TALKBOX_RETURN_UNITY 0.430

// What the menu asked for, a name or part of one, and what that opened.
static char talkbox_wanted[256] = TALKBOX_DEFAULT_DEVICE;
static char talkbox_device_name[WHISTLE_DEVICE_NAME_MAX];
static char talkbox_error[256];
static AudioDeviceID talkbox_device;
static AudioComponentInstance talkbox_unit;
static int talkbox_channels;

// Bumped by the device's thread, for the watchdog to tell playing from
// stalled.
static _Atomic uint64_t talkbox_frames_played;

static float talkbox_ring[TALKBOX_RING_FRAMES];
static _Atomic unsigned talkbox_ring_write;
static _Atomic unsigned talkbox_ring_read;
static _Atomic unsigned talkbox_ring_target;
static _Atomic bool talkbox_running;
static bool talkbox_priming;  // the device's thread's own: waiting to refill

// The return's level, the slider's and as applied, and where its fade has
// got to.
static double talkbox_return_volume = 1.0;
static _Atomic float talkbox_return_gain = (float)TALKBOX_RETURN_UNITY;
static float talkbox_return_now;  // the audio thread's own

void set_talkbox_return_gain(double gain) {
  if (gain < 0) gain = 0;
  if (gain > MAX_TALKBOX_RETURN) gain = MAX_TALKBOX_RETURN;
  talkbox_return_volume = gain;
  atomic_store_explicit(&talkbox_return_gain,
                        (float)(gain * TALKBOX_RETURN_UNITY),
                        memory_order_relaxed);
}

static void talkbox_match_sent(const float* mono, int len);

// From the main render, through talkbox_out_hook.  Dropped if the device's
// thread has fallen that far behind.
static void talkbox_push(const float* mono, int len) {
  talkbox_match_sent(mono, len);
  if (!atomic_load_explicit(&talkbox_running, memory_order_acquire)) return;
  unsigned write = atomic_load_explicit(&talkbox_ring_write,
                                        memory_order_relaxed);
  unsigned read = atomic_load_explicit(&talkbox_ring_read,
                                       memory_order_acquire);
  if ((unsigned)len > TALKBOX_RING_FRAMES - (write - read) - 1) return;
  for (int i = 0; i < len; i++) {
    talkbox_ring[(write + (unsigned)i) & (TALKBOX_RING_FRAMES - 1)] = mono[i];
  }
  atomic_store_explicit(&talkbox_ring_write, write + (unsigned)len,
                        memory_order_release);
}

// Following the device's clock.  The 1818 and the C-Media each run on their
// own crystal, a hundred or so parts per million apart, so a ring read at
// exactly the rate it's written runs dry (or over) every minute or two: a
// blip.  Instead the device's thread reads it a touch faster or slower --
// talkbox_ratio ring frames per device frame, interpolating between them --
// steered to keep the ring at its target.  The fill is smoothed first,
// since it saw-tooths by a block at a time as the two sides take turns.
// Proportional, so a ring a whole target off is read 1000ppm fast; plus an
// integral over TALKBOX_FOLLOW_TI_S that takes up the steady difference
// between the clocks, so the fill settles on target.  That's critically
// damped or near it: ~13s to pull back, inaudible as pitch.
#define TALKBOX_FOLLOW_KP 1e-3
#define TALKBOX_FOLLOW_TI_S 30.0
#define TALKBOX_FOLLOW_SMOOTH_S 0.5
#define TALKBOX_FOLLOW_MAX 0.005     // 5000ppm: further than any real drift

// The device's thread's own, reset by talkbox_start before the unit runs.
static double talkbox_frac;          // how far past ring_read, 0 to 1
static double talkbox_fill;          // smoothed frames available
static double talkbox_integral;
static double talkbox_device_rate;   // the device's thread's frames per second

// For the log, once a second on the main thread.
static _Atomic unsigned talkbox_underruns;  // ran dry: a blip of silence
static _Atomic unsigned talkbox_skips;      // ran over: jumped ahead
static _Atomic float talkbox_ppm;           // how much faster it's read

// The device's thread: the ring, onto each of its channels, at
// talkbox_ratio.  If the following can't keep up -- the rig stalled, or the
// device was just opened -- a ring that's grown past three times its target
// is brought back to it, and one that's run dry waits until it's back at it,
// rather than stuttering a block at a time.
static OSStatus talkbox_play(void* context, AudioUnitRenderActionFlags* flags,
                             const AudioTimeStamp* timestamp, UInt32 bus,
                             UInt32 frames, AudioBufferList* io) {
  (void)context;
  (void)flags;
  (void)timestamp;
  (void)bus;
  unsigned read = atomic_load_explicit(&talkbox_ring_read,
                                       memory_order_relaxed);
  unsigned write = atomic_load_explicit(&talkbox_ring_write,
                                        memory_order_acquire);
  unsigned available = write - read;
  unsigned target = atomic_load_explicit(&talkbox_ring_target,
                                         memory_order_relaxed);
  if (available > target * 3) {
    read += available - target;
    available = target;
    talkbox_fill = target;
    talkbox_frac = 0;
    atomic_fetch_add_explicit(&talkbox_skips, 1, memory_order_relaxed);
  }
  if (talkbox_priming && available >= target) {
    talkbox_priming = false;
    talkbox_fill = available;
  }

  double ratio = 1.0;
  if (!talkbox_priming) {
    double dt = frames / talkbox_device_rate;
    talkbox_fill += (available - talkbox_fill) *
      fmin(1.0, dt / TALKBOX_FOLLOW_SMOOTH_S);
    double error = (talkbox_fill - target) / target;
    talkbox_integral += TALKBOX_FOLLOW_KP * error * dt / TALKBOX_FOLLOW_TI_S;
    if (talkbox_integral > TALKBOX_FOLLOW_MAX) {
      talkbox_integral = TALKBOX_FOLLOW_MAX;
    }
    if (talkbox_integral < -TALKBOX_FOLLOW_MAX) {
      talkbox_integral = -TALKBOX_FOLLOW_MAX;
    }
    double adjust = TALKBOX_FOLLOW_KP * error + talkbox_integral;
    if (adjust > TALKBOX_FOLLOW_MAX) adjust = TALKBOX_FOLLOW_MAX;
    if (adjust < -TALKBOX_FOLLOW_MAX) adjust = -TALKBOX_FOLLOW_MAX;
    ratio = 1.0 + adjust;
    atomic_store_explicit(&talkbox_ppm, (float)(adjust * 1e6),
                          memory_order_relaxed);
  }

  // Frames read: up to where the last sample lands, and one past it to
  // interpolate toward.
  double end = talkbox_frac + frames * ratio;
  unsigned need = (unsigned)end + 1;
  if (!talkbox_priming && available < need) {
    talkbox_priming = true;
    atomic_fetch_add_explicit(&talkbox_underruns, 1, memory_order_relaxed);
  }
  float* first = (float*)io->mBuffers[0].mData;
  unsigned take = 0;
  if (talkbox_priming) {
    memset(first, 0, frames * sizeof(float));
  } else {
    for (UInt32 i = 0; i < frames; i++) {
      double pos = talkbox_frac + i * ratio;
      unsigned at = (unsigned)pos;
      float f = (float)(pos - at);
      float a = talkbox_ring[(read + at) & (TALKBOX_RING_FRAMES - 1)];
      float b = talkbox_ring[(read + at + 1) & (TALKBOX_RING_FRAMES - 1)];
      first[i] = a + f * (b - a);
    }
    take = (unsigned)end;
    talkbox_frac = end - take;
  }
  for (UInt32 b = 1; b < io->mNumberBuffers; b++) {
    memcpy(io->mBuffers[b].mData, first, frames * sizeof(float));
  }
  atomic_store_explicit(&talkbox_ring_read, read + take,
                        memory_order_release);
  atomic_fetch_add_explicit(&talkbox_frames_played, frames,
                            memory_order_relaxed);
  return noErr;
}

static void talkbox_fail(const char* what, OSStatus status) {
  if (status == noErr) {
    snprintf(talkbox_error, sizeof(talkbox_error), "%s", what);
  } else {
    snprintf(talkbox_error, sizeof(talkbox_error),
             "%s (CoreAudio error %d)", what, (int)status);
  }
  printf("talkbox: %s\n", talkbox_error);
}

// The output device named `wanted`, exactly or failing that in part,
// ignoring case, or kAudioObjectUnknown.
static AudioDeviceID talkbox_find(const char* wanted, char* name_out,
                                  size_t name_size) {
  AudioObjectPropertyAddress address = {
    kAudioHardwarePropertyDevices, kAudioObjectPropertyScopeGlobal,
    kAudioObjectPropertyElementMain };
  UInt32 size = 0;
  if (!wanted || !*wanted ||
      AudioObjectGetPropertyDataSize(kAudioObjectSystemObject, &address, 0,
                                     NULL, &size) != noErr) {
    return kAudioObjectUnknown;
  }
  int count = (int)(size / sizeof(AudioDeviceID));
  AudioDeviceID* ids = (AudioDeviceID*)malloc(size);
  if (!ids) return kAudioObjectUnknown;
  AudioDeviceID found = kAudioObjectUnknown;
  if (AudioObjectGetPropertyData(kAudioObjectSystemObject, &address, 0, NULL,
                                 &size, ids) == noErr) {
    for (int pass = 0; pass < 2 && found == kAudioObjectUnknown; pass++) {
      for (int i = 0; i < count; i++) {
        char name[WHISTLE_DEVICE_NAME_MAX];
        whistle_copy_cfstring(ids[i], kAudioObjectPropertyName, name,
                              sizeof(name));
        if (whistle_output_channels(ids[i]) <= 0) continue;
        if (pass == 0 ? strcasecmp(name, wanted) == 0
                      : strcasestr(name, wanted) != NULL) {
          found = ids[i];
          snprintf(name_out, name_size, "%s", name);
          break;
        }
      }
    }
  }
  free(ids);
  return found;
}

static void talkbox_stop(void) {
  atomic_store_explicit(&talkbox_running, false, memory_order_release);
  if (talkbox_unit) {
    AudioOutputUnitStop(talkbox_unit);
    AudioUnitUninitialize(talkbox_unit);
    AudioComponentInstanceDispose(talkbox_unit);
    talkbox_unit = NULL;
  }
  // Its block size back, unless the rig's other audio is on it too.
  if (talkbox_device != kAudioObjectUnknown &&
      talkbox_device != whistle_output_device &&
      talkbox_device != whistle_input_device) {
    whistle_restore_buffer_frames(talkbox_device);
  }
  talkbox_device = kAudioObjectUnknown;
  talkbox_device_name[0] = '\0';
}

// Open `wanted` for the talkbox, at the rig's `rate`, which the device's
// unit converts from if it runs at another.  Main thread only.  False, with
// talkbox_error set, if it isn't there or won't open, in which case what's
// sent to the talkbox goes nowhere.
static bool talkbox_start(const char* wanted, double rate) {
  talkbox_stop();
  talkbox_error[0] = '\0';
  if (wanted != talkbox_wanted) {
    snprintf(talkbox_wanted, sizeof(talkbox_wanted), "%s", wanted);
  }

  char name[WHISTLE_DEVICE_NAME_MAX];
  AudioDeviceID device = talkbox_find(talkbox_wanted, name, sizeof(name));
  if (device == kAudioObjectUnknown) {
    char message[256];
    snprintf(message, sizeof(message), "no %s", talkbox_wanted);
    talkbox_fail(message, noErr);
    return false;
  }
  int channels = whistle_output_channels(device);
  if (channels > 2) channels = 2;

  if (device != whistle_output_device && device != whistle_input_device) {
    whistle_request_buffer_frames(device, TALKBOX_BLOCK);
  }
  talkbox_device = device;
  int block = whistle_device_buffer_frames(device);
  if (block <= 0) block = 512;
  // The device's block and the rig's, one of each, as for the whistle.
  int output_block = audio_block_frames > 0 ? audio_block_frames : 512;
  atomic_store_explicit(&talkbox_ring_target, (unsigned)(block + output_block),
                        memory_order_relaxed);
  atomic_store_explicit(&talkbox_ring_read,
                        atomic_load_explicit(&talkbox_ring_write,
                                             memory_order_relaxed),
                        memory_order_relaxed);
  talkbox_priming = true;
  talkbox_frac = 0;
  talkbox_fill = 0;
  talkbox_integral = 0;
  talkbox_device_rate = rate;

  AudioComponentDescription description = {
    .componentType = kAudioUnitType_Output,
    .componentSubType = kAudioUnitSubType_HALOutput,
    .componentManufacturer = kAudioUnitManufacturer_Apple,
  };
  AudioComponent component = AudioComponentFindNext(NULL, &description);
  if (!component) {
    talkbox_fail("no CoreAudio output unit available", noErr);
    talkbox_stop();
    return false;
  }
  OSStatus status = AudioComponentInstanceNew(component, &talkbox_unit);
  if (status != noErr) {
    talkbox_unit = NULL;
    talkbox_fail("could not create the audio unit", status);
    talkbox_stop();
    return false;
  }
  status = AudioUnitSetProperty(talkbox_unit,
                                kAudioOutputUnitProperty_CurrentDevice,
                                kAudioUnitScope_Global, 0, &device,
                                sizeof(device));
  if (status != noErr) {
    talkbox_fail("could not select that device", status);
    talkbox_stop();
    return false;
  }
  AudioStreamBasicDescription format = {
    .mSampleRate = rate,
    .mFormatID = kAudioFormatLinearPCM,
    .mFormatFlags = kAudioFormatFlagIsFloat | kAudioFormatFlagIsPacked |
                    kAudioFormatFlagIsNonInterleaved,
    .mBitsPerChannel = 32,
    .mChannelsPerFrame = (UInt32)channels,
    .mFramesPerPacket = 1,
    .mBytesPerFrame = sizeof(float),
    .mBytesPerPacket = sizeof(float),
  };
  status = AudioUnitSetProperty(talkbox_unit, kAudioUnitProperty_StreamFormat,
                                kAudioUnitScope_Input, 0, &format,
                                sizeof(format));
  if (status != noErr) {
    talkbox_fail("that device would not accept the format", status);
    talkbox_stop();
    return false;
  }
  AURenderCallbackStruct callback = { talkbox_play, NULL };
  status = AudioUnitSetProperty(talkbox_unit,
                                kAudioUnitProperty_SetRenderCallback,
                                kAudioUnitScope_Input, 0, &callback,
                                sizeof(callback));
  if (status != noErr) {
    talkbox_fail("could not install the output callback", status);
    talkbox_stop();
    return false;
  }
  status = AudioUnitInitialize(talkbox_unit);
  if (status == noErr) {
    atomic_store_explicit(&talkbox_running, true, memory_order_release);
    status = AudioOutputUnitStart(talkbox_unit);
  }
  if (status != noErr) {
    talkbox_fail("could not start that device", status);
    talkbox_stop();
    return false;
  }
  talkbox_channels = channels;
  snprintf(talkbox_device_name, sizeof(talkbox_device_name), "%s", name);
  printf("talkbox: playing on %s, %d-frame blocks, %u-frame ring\n", name,
         block, atomic_load(&talkbox_ring_target));
  return true;
}

// Whether anything has TB on.  On the audio thread.
static bool talkbox_wanted_now(void) {
  return atomic_load_explicit(&audio_talkbox, memory_order_relaxed) ||
    atomic_load_explicit(&mando_pub_talkbox, memory_order_relaxed);
}

// What the microphone heard this block, back onto a stem, while anything
// has TB on: the mandolin's if it's the mandolin's TB, or the synths'.
// `out` is the stems: audio_after_alt_hook.
static void talkbox_return_add(float** out, int nout, int len) {
  int have = whistle_input_block_len;
  whistle_input_block_len = 0;
  float target = talkbox_wanted_now()
    ? atomic_load_explicit(&talkbox_return_gain, memory_order_relaxed) : 0;
  if (have != len || nout < N_STEMS) {
    talkbox_return_now = 0;  // nothing heard: start again from silence
    return;
  }
  if (target == 0 && talkbox_return_now == 0) return;
  bool mando = atomic_load_explicit(&mando_pub_talkbox, memory_order_relaxed);
  int source = mando ? MIX_MANDO_TALKBOX : MIX_TALKBOX;
  float* to = out[source_stem(source)];
  float trim = source_gain(source), peak = 0;
  float step = (float)(1000.0 / (synth_sample_rate * TALKBOX_RETURN_FADE_MS));
  float g = talkbox_return_now;
  for (int i = 0; i < len; i++) {
    g = target > g ? fminf(target, g + step) : fmaxf(target, g - step);
    float back = g * whistle_input_block[i];
    if (fabsf(back) > peak) peak = fabsf(back);
    to[i] += back * trim;
  }
  source_meter(source, peak);
  talkbox_return_now = g;
}

// ---------------------------------------------------------------------------
// Matching the talkbox's mandolin to the dry one: see talkboxmatch.h.
//
// The main thread arms it; the audio thread starts again from nothing when
// it sees that, adds up while the mandolin is on the talkbox, and says done
// once it's heard enough playing.  The main thread reads the sums only then,
// or gives up and sets it idle.
// ---------------------------------------------------------------------------

enum { TBM_IDLE, TBM_ARMED, TBM_RUNNING, TBM_DONE };
static _Atomic int talkbox_match_state = TBM_IDLE;
static TalkboxMatchStats talkbox_match_stats;  // the audio thread's, till done

// What went to the talkbox's device, from talkbox_push.
static void talkbox_match_sent(const float* mono, int len) {
  if (atomic_load_explicit(&talkbox_match_state, memory_order_relaxed) !=
      TBM_RUNNING) {
    return;
  }
  for (int i = 0; i < len; i++) {
    float a = fabsf(mono[i]);
    if (a > talkbox_match_stats.send_peak) talkbox_match_stats.send_peak = a;
  }
}

// Before the return and the mandolin are mixed in, while both this block's
// microphone and mandolin are still there.
static void talkbox_match_listen(int len) {
  int state = atomic_load_explicit(&talkbox_match_state,
                                   memory_order_acquire);
  if (state == TBM_ARMED) {
    memset(&talkbox_match_stats, 0, sizeof(talkbox_match_stats));
    atomic_store_explicit(&talkbox_match_state, TBM_RUNNING,
                          memory_order_relaxed);
  } else if (state != TBM_RUNNING) {
    return;
  }
  if (whistle_input_block_len != len || mando_block_len != len ||
      !atomic_load_explicit(&mando_pub_talkbox, memory_order_relaxed)) {
    return;
  }
  float gain = atomic_load_explicit(&mando_gain, memory_order_relaxed);
  float gate = powf(10.0f, atomic_load_explicit(&mando_pub_gate_db,
                                                memory_order_relaxed) / 20.0f);
  float peak = 0, mic_peak = 0;
  double dry = 0, mic = 0;
  for (int i = 0; i < len; i++) {
    float d = mando_block[i];
    float m = whistle_input_block[i];
    if (fabsf(d) > peak) peak = fabsf(d);
    if (fabsf(m) > mic_peak) mic_peak = fabsf(m);
    dry += (double)(gain * d) * (gain * d);
    mic += (double)m * m;
  }
  TalkboxMatchStats* s = &talkbox_match_stats;
  if (peak >= gate) {
    s->dry_energy += dry;
    s->mic_energy += mic;
    s->playing_frames += len;
    if (mic_peak > s->mic_peak) s->mic_peak = mic_peak;
    if (s->playing_frames >= TBMATCH_PLAYING_S * synth_sample_rate) {
      atomic_store_explicit(&talkbox_match_state, TBM_DONE,
                            memory_order_release);
    }
  } else {
    s->quiet_energy += mic;
    s->quiet_frames += len;
  }
}

// The audio thread's, after the whistle's has taken the block of input: the
// talkbox's return, and the mandolin.
static void talkbox_after_alt(float** out, int nout, int len) {
  talkbox_match_listen(len);
  talkbox_return_add(out, nout, len);
  mando_add(out, nout, len);
}

#endif
