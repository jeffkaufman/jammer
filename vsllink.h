#ifndef JML_VSLLINK_H
#define JML_VSLLINK_H

// Playing into VSL Mixer (~/code/vsl1818/VSLMixer) instead of out of jacks.
//
// With an AudioBox 1818VSL or a MOTU M4 the box is a mixer, and VSL Mixer is
// what does the mixing.  Then jammer plays its stems (macapi.h) into channels
// of that mixer's own -- the bass, the synths, the mandolin, the drums and
// the keys -- beside the ones for its jacks, so each gets the mixer's EQ and
// compression and can go to any output: one each for a sound person, and as
// much of each as a monitor wants.  The other way needs nothing from here:
// jammer listens to the box's inputs itself, the way it listens to the
// Scarlett's, since any number of apps can read one device's inputs.
//
// Between the two apps is a ring in shared memory.  Jammer still opens the
// box for output -- that's what keeps it on the box's clock, so the ring
// never drifts -- but writes silence to it, and its block to the ring.  VSL
// Mixer reads the ring a block or two behind, and only while the heartbeat
// is fresh, so jammer quitting is silence there rather than a stuck loop.
//
// Whenever the output is one of those, then, and only then: the talkbox and
// everything else keep their own devices.  Or, in the rig's mode G, which is
// for having no interface, when it's the Mac's headphone jack; in any other
// mode headphones are just headphones.
//
// The ring also carries which of the rig's modes (rigmode.h) VSL Mixer is in,
// and jammer's asking for another; and what's on each stem, by name, with a
// trim for each that VSL Mixer's faders move (mixsources.h).
//
// The same layout is in VSLMixer/Engine/jammer_link.h; change both
// together, and bump VSL_LINK_MAGIC.

#include <fcntl.h>
#include <mach/mach_time.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#include "rigmode.h"

#define VSL_LINK_1818 "1818"
#define VSL_LINK_M4 "M4"

// What VSL Mixer runs on.  The M4 is called just that, which is too short to
// look for inside other names.
static bool vsl_link_is_device(const char* name) {
  if (strcmp(name, RIG_HEADPHONES) == 0) return !rig_has_inputs(rig());
  return strstr(name, VSL_LINK_1818) != NULL ||
    strcmp(name, VSL_LINK_M4) == 0 || strstr(name, "MOTU M4") != NULL;
}

// VSL Mixer is sandboxed, and the sandbox only lets it share memory under
// an application group's name, which has to start with the team ID.
// shm_open names are at most 31 characters.
// "link5": shared memory can only be sized once, by whichever of the two ran
// first since the Mac started, and earlier versions had smaller ones.
#define VSL_LINK_NAME "C58DMTY76R.jefftk.audio/link5"
#define VSL_LINK_MAGIC 0x4a4d4c35u   // "JML5"
#define VSL_LINK_CHANNELS 5          // macapi.h's stems, in their order
#define VSL_LINK_FRAMES 4096u        // power of two, for the mask
#define VSL_LINK_SOURCES 32          // room for mixsources.h's
#define VSL_SOURCE_NAME 24
#define VSL_SOURCE_DETAIL 40

typedef struct {
  _Atomic uint32_t magic;
  _Atomic uint32_t block;        // frames in jammer's latest write
  _Atomic uint64_t write_pos;    // frames written, ever
  _Atomic uint64_t heartbeat;    // mach_absolute_time() of the latest write
  _Atomic uint32_t want_seq;     // jammer: goes up by one with each request
  _Atomic uint32_t want_mode;    // jammer: a RIG_* (rigmode.h)
  _Atomic uint32_t mode;         // VSL Mixer: the RIG_* it's in
  _Atomic uint32_t board_flags;  // VSL Mixer: VSL_BOARD_*
  _Atomic uint64_t mixer_beat;   // VSL Mixer: mach_absolute_time(), twice a
                                 // second
  // What's on the stems (mixsources.h).  Jammer says what there is, and how
  // it has each trimmed when it starts playing here; from then on a trim is
  // whatever VSL Mixer's fader for it last said, and jammer plays it so and
  // remembers it.
  _Atomic uint32_t n_sources;    // jammer: how many there are, or 0 until it
                                 // has said
  _Atomic uint32_t sources_seq;  // jammer: goes up when a name or a detail
                                 // changes
  _Atomic float trim_db[VSL_LINK_SOURCES];      // either: 0 is as it comes,
                                                // -100 or under is off
  _Atomic float source_peak[VSL_LINK_SOURCES];  // jammer: the loudest sample
                                 // before its trim, since VSL Mixer took it
  uint8_t source_stem[VSL_LINK_SOURCES];        // jammer: the stem it's on,
                                 // or 255 if it isn't to be shown
  uint8_t source_parent[VSL_LINK_SOURCES];      // jammer: the source that's
                                 // the group it's in, or 255 for none
  char source_name[VSL_LINK_SOURCES][VSL_SOURCE_NAME];      // jammer
  char source_detail[VSL_LINK_SOURCES][VSL_SOURCE_DETAIL];  // jammer: the
                                 // voice it's playing, say
  float audio[VSL_LINK_FRAMES][VSL_LINK_CHANNELS];
} VslLink;

// Mapped once and kept: the audio thread may be reading it at any moment.
static VslLink* vsl_link;
static _Atomic bool vsl_link_active;
static char vsl_link_device[256];  // the one it's through; main thread

// VSL Mixer's rate unless it's been changed in its Setup, for when there's no
// microphone to take one from.
#define VSL_LINK_RATE 48000.0

// Playing out of the Mac with nothing coming in, in mode G, so "Automatic" is
// no microphone rather than the laptop's.
static bool vsl_link_no_inputs(void) {
  return atomic_load_explicit(&vsl_link_active, memory_order_relaxed) &&
    !rig_has_inputs(rig());
}

// mixsources.h's: what's on the stems and how each is trimmed, into the link.
static void sources_publish(VslLink* link);

static VslLink* vsl_link_map(void) {
  int fd = shm_open(VSL_LINK_NAME, O_RDWR | O_CREAT, 0600);
  if (fd < 0) {
    printf("vsl link: couldn't open shared memory\n");
    return NULL;
  }
  // Whichever app gets here first sizes it; it can only be sized once.
  struct stat st;
  if (fstat(fd, &st) == 0 && st.st_size == 0) {
    ftruncate(fd, sizeof(VslLink));
  }
  if (fstat(fd, &st) != 0 || st.st_size < (off_t)sizeof(VslLink)) {
    printf("vsl link: shared memory is the wrong size\n");
    close(fd);
    return NULL;
  }
  void* p = mmap(NULL, sizeof(VslLink), PROT_READ | PROT_WRITE, MAP_SHARED,
                 fd, 0);
  close(fd);
  if (p == MAP_FAILED) return NULL;
  VslLink* link = (VslLink*)p;
  uint32_t expected = 0;
  atomic_compare_exchange_strong(&link->magic, &expected, VSL_LINK_MAGIC);
  if (atomic_load(&link->magic) != VSL_LINK_MAGIC) {
    printf("vsl link: VSL Mixer is a different version; not linking\n");
    munmap(p, sizeof(VslLink));
    return NULL;
  }
  return link;
}

// Before the synth opens `device`, by the name it opens it by, so not even
// its first block goes to the box's jacks.  Main thread.
static void vsl_link_choose(const char* device) {
  bool on = device && vsl_link_is_device(device);
  snprintf(vsl_link_device, sizeof(vsl_link_device), "%s", on ? device : "");
  if (on && !vsl_link) vsl_link = vsl_link_map();
  // Jammer's trims are the ones that count: whatever was moved over there
  // while it played somewhere else is replaced.
  if (on && vsl_link) sources_publish(vsl_link);
  atomic_store_explicit(&vsl_link_active, on && vsl_link,
                        memory_order_release);
}

// Last thing on the audio thread, once the block is final: the stems into
// the ring, and silence to the jacks, which `out` is left as.  False if
// it isn't linked, and the stems are still to be played.
static bool vsl_link_push(float** stems, int len) {
  if (!atomic_load_explicit(&vsl_link_active, memory_order_acquire)) {
    return false;
  }
  if (len <= 0) return true;
  VslLink* link = vsl_link;
  uint64_t w = atomic_load_explicit(&link->write_pos, memory_order_relaxed);
  for (int i = 0; i < len; i++) {
    float* frame = link->audio[(w + (uint64_t)i) & (VSL_LINK_FRAMES - 1)];
    for (int ch = 0; ch < VSL_LINK_CHANNELS; ch++) frame[ch] = stems[ch][i];
  }
  atomic_store_explicit(&link->block, (uint32_t)len, memory_order_relaxed);
  atomic_store_explicit(&link->write_pos, w + (uint64_t)len,
                        memory_order_release);
  atomic_store_explicit(&link->heartbeat, mach_absolute_time(),
                        memory_order_release);
  return true;
}

// What's on VSL Mixer's board: somebody's work, rather than nothing or a mode
// as it loads; and whether it's recording.
#define VSL_BOARD_TOUCHED 1
#define VSL_BOARD_RECORDING 2

// The RIG_* VSL Mixer is in, or -1 if it isn't running.  Main thread.
static int vsl_mixer_mode(unsigned* flags) {
  if (!vsl_link) vsl_link = vsl_link_map();
  if (!vsl_link) return -1;
  uint64_t beat = atomic_load_explicit(&vsl_link->mixer_beat,
                                       memory_order_acquire);
  mach_timebase_info_data_t tb;
  mach_timebase_info(&tb);
  // It can be a couple of seconds between them while it opens a device.
  uint64_t timeout = 3000000000ULL * tb.denom / tb.numer;
  uint64_t at = mach_absolute_time();
  if (beat == 0 || (at > beat && at - beat > timeout)) return -1;
  if (flags) *flags = atomic_load(&vsl_link->board_flags);
  return (int)atomic_load(&vsl_link->mode);
}

// Asks VSL Mixer to load a mode, replacing its board.
static void vsl_want_mode(int mode) {
  if (!vsl_link) return;
  atomic_store(&vsl_link->want_mode, (uint32_t)mode);
  atomic_fetch_add_explicit(&vsl_link->want_seq, 1, memory_order_release);
}

#endif
