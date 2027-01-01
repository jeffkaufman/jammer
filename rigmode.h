#ifndef JML_RIGMODE_H
#define JML_RIGMODE_H

// The setups the rig plays gigs in, from the Rig menu.  Each is an interface,
// what's plugged into which jack, and where everything goes.  The routing is
// VSL Mixer's half (App/RigMode.swift in ~/code/vsl1818/VSLMixer); this is
// jammer's: which jacks it listens to and what it starts with.  Change both
// together.
//
// VSL Mixer has the last word on which one it is.  The menu asks it for one,
// over the link (vsllink.h), and jammer follows whatever it says it's in.
//
// The microphone is always in input 1, but for G, which has no inputs.  The
// drums aren't in any: the DTX500 is only the pedals' MIDI, and their sound is
// jammer's (common.h's DTX_BANK).

#include <stdatomic.h>
#include <stdbool.h>

// The Mac's own headphone jack, as CoreAudio names it, and only there while
// something's plugged into it.
#define RIG_HEADPHONES "External Headphones"

typedef struct {
  const char* label;
  const char* device;    // for resolve_audio_device
  int mando_input;       // the mandolin's jack, from 0, or -1 if it has none
  float mando_gain;      // on it, before jammer hears it
  bool keyboard;         // the piano is jammer's, so the Keyboard starts on
  // What's on each jack, for the menu to say; NULL if it's spare.
  const char* ins[8];
  const char* outs[8];
} RigMode;

enum { RIG_NONE, RIG_A, RIG_B, RIG_C, RIG_D, RIG_E, RIG_F, RIG_G,
       N_RIG_MODES };

// Where the venue runs mains the fiddle still comes here -- for our monitors
// in B, to be recorded in C, E and F -- so it has to be split on its way: a Y
// after its pedals, one side to the venue.
//
// D's mandolin is on one of the M4's line inputs, since the microphone and
// the caller need both its preamps.  5.7 is 15dB, which with the EQ VSL Mixer
// has on it there makes it as loud as it was in input 2, going by the same
// playing into both on 2026-12-30.  That's at one setting of input 2's gain.
//
// G is for when there's no working interface at all: a stereo splitter in the
// headphone jack, and a cable from each side of it to the venue.  The left is
// what only Jeff's monitor wants and the right what Cecilia's wants too, with
// nothing on both, so the venue can put the two together for the mains.  The
// Mac's own microphone isn't used: it would hear the band and the monitors.
static const RigMode RIG_MODES[N_RIG_MODES] = {
  [RIG_NONE] = {"none", NULL, 1, 1, true},
  [RIG_A] = {"A: 1818, we run everything", "1818", 1, 1, true,
             {"microphone", "mandolin", "fiddle", [7] = "caller"},
             {"main left", "main right", [6] = "Jeff's monitor",
              "Cecilia's monitor"}},
  [RIG_B] = {"B: 1818, our monitors, venue mains", "1818", 1, 1, true,
             {"microphone", "mandolin", "fiddle (Y to venue)"},
             {[1] = "keyboard", "percussion", "mandolin", "bass", "synths",
              "Jeff's monitor", "Cecilia's monitor"}},
  [RIG_C] = {"C: 1818, venue runs everything (for recording)", "1818", 1, 1,
             true,
             {"microphone", "mandolin", "fiddle (Y to venue)"},
             {[1] = "keyboard", "percussion", "mandolin", "bass", "synths"}},
  [RIG_D] = {"D: M4, we run everything (emergency)", "M4", 2, 5.7, true,
             {"microphone", "caller", "mandolin", "fiddle, from the pedals"},
             {"main left", "main right", "Jeff's monitor",
              "Cecilia's monitor"}},
  [RIG_E] = {"E: M4, venue runs everything, piano from jammer", "M4", 1, 1,
             true,
             {"microphone", "mandolin", [3] = "fiddle (Y to venue)"},
             {"keyboard", "percussion", "mandolin", "bass + synths"}},
  [RIG_F] = {"F: M4, venue runs everything, piano from the keyboard", "M4", 1,
             1, false,
             {"microphone", "mandolin", [3] = "fiddle (Y to venue)"},
             {"percussion", "mandolin", "bass", "synths"}},
  [RIG_G] = {"G: just the Mac, venue runs everything (emergency)",
             RIG_HEADPHONES, -1, 1, true,
             {NULL},
             {"bass + synths (splitter's left)",
              "keyboard + percussion (splitter's right)"}},
};

static _Atomic int rig_mode = RIG_NONE;

static const RigMode* rig(void) {
  return &RIG_MODES[atomic_load_explicit(&rig_mode, memory_order_relaxed)];
}

static bool rig_has_inputs(const RigMode* r) {
  return r->mando_input >= 0;
}

#endif
