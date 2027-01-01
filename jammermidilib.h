#ifndef JAMMER_MIDI_LIB_H
#define JAMMER_MIDI_LIB_H

// Spec:
// https://www.midi.org/specifications-old/item/table-1-summary-of-midi-message
// https://www.midi.org/specifications-old/item/table-3-control-change-messages-data-bytes-2

//    A    39 Synth Bass 2
//    S    38 Synth Bass 1
//    D    84 Lead 3 (calliope)
//    F    35 Electric Bass (finger)
//    G    26 Acoustic Guitar (nylon)
//    H    28 Electric Guitar (jazz)
//    J    75 Pan Flute
//    K    80 Lead 1 (square)
//    Z     4 Electric Piano 1
//    X    24 Acoustic Guitar (nylon)
//    C    85 Lead 6 (voice)
//    V    64 Soprano Sax
//    B    66 Tenor Sax
//    N    67 Baritone Sax
//    M    81 Lead 2 (sawtooth)

// For every instrument there's a default volume modifier, and also for every
// voice.  Then each combination also has a dynamic modifier, adjusted by +/-.

#define MIDI_DRUM_IN_SNARE 46
#define MIDI_DRUM_IN_SNARE_2 100
#define MIDI_DRUM_IN_KICK 38
#define MIDI_DRUM_IN_KICK_2 42
#define MIDI_DRUM_IN_KICK_3 85
#define MIDI_DRUM_IN_CRASH 59
#define MIDI_DRUM_IN_HIHAT 51

#define MIDI_DRUM_OUT_KICK_1 35
#define MIDI_DRUM_OUT_KICK_2 36
#define MIDI_DRUM_OUT_RIM 37
#define MIDI_DRUM_OUT_SNARE 38
#define MIDI_DRUM_OUT_CLAP 39
#define MIDI_DRUM_OUT_ESNARE 40
#define MIDI_DRUM_OUT_CLOSED_HIHAT 42
#define MIDI_DRUM_OUT_PEDAL_HIHAT 44
#define MIDI_DRUM_OUT_OPEN_HIHAT 46
#define MIDI_DRUM_OUT_RIDE 51
#define MIDI_DRUM_OUT_TAMBOURINE 54
#define MIDI_DRUM_OUT_HI_BONGO 60
#define MIDI_DRUM_OUT_LOW_BONGO 61
#define MIDI_DRUM_OUT_CABASA 69
#define MIDI_DRUM_OUT_MARACAS 70
#define MIDI_DRUM_OUT_CLAVES 75
#define MIDI_DRUM_OUT_HI_WOOD 76
#define MIDI_DRUM_OUT_LOW_WOOD 77

#define MIDI_MAX 127

#define TICK_MS 1  // try to tick every N milliseconds

#define KICK_TIMES_LENGTH 12
#define SNARE_TIMES_LENGTH 12
#define CRASH_TIMES_LENGTH 12
#define HIHAT_TIMES_LENGTH 12

#define NS_PER_SEC 1000000000LL

#include "wind-voices.h"  // the Wind's voices: their names and octaves

#define N_NOTE_DIVISIONS 72
#define N_SUBBEATS (N_NOTE_DIVISIONS)

// The keypad's pseudo-notes (keylayout.h): the function keys are 'a' (97) + N.
#define F1 (98)
#define F2 (99)
#define F3 (100)
#define F4 (101)
#define F5 (102)
#define F6 (103)
#define F7 (104)
#define F9 (106)
#define F10 (107)
#define ESCAPE (109)
#define UP (110)
#define LEFT (111)
#define DOWN (112)
#define RIGHT (113)
#define TAB (114)
// F3 sends SPEECH_PICKS to switch spoken numbers to choosing the chord, and
// F8 SPEECH_COMMANDS to switch spoken commands on.  Up here because the
// values past TAB are the lowercase letters, which are taken.
#define SPEECH_COMMANDS (126)
#define SPEECH_PICKS (127)
// And Sweep Bass on 4, DIG IN on 6, the Keyboard on 7 and the Breath Gate
// on `, toggled and selected, in the gaps: 97 is where F0 would be, and
// there's no F0, and the punctuation isn't otherwise used.  (125 was Kick
// Duck's, on 5, which is the Wind's now and sends nothing here: keypad.h's
// wind_key.)
#define BASS_SWEEP (123)
#define DIG_IN (124)
#define KEY_KEYBOARD (97)
#define KEY_SELECT_KEYBOARD ('&')
#define BREATH_GATE ('(')
#define BREATH_GATE_SELECT (')')
// And the Mac's delete, VOICE LEAD, for every drone at once.
#define VOICE_LEAD_TOGGLE ('*')
// The rest are the character on the key that sends them -- 'W' toggles the
// foot bass, 'J' is DOWNBEAT -- except these, which aren't on the key they
// look like.  Selecting an endpoint was once the number row's job, so
// "select the foot bass" is still '2', though it's shift-W that sends it and
// the 2 key is the second foot bass; and the endpoints added since took
// what letters were left.
#define KEY_SELECT_DRUM ('`')
#define KEY_SELECT_JAWHARP ('1')
#define KEY_SELECT_FOOTBASS ('2')
#define KEY_SELECT_ARP ('3')
#define KEY_SELECT_FLEX ('4')
#define KEY_SELECT_LOW ('5')
#define KEY_SELECT_HI ('6')
#define KEY_SELECT_OVERLAY ('7')
#define KEY_SELECT_DRONE_BASS ('8')
#define KEY_SELECT_DRONE_CHORD ('9')
#define KEY_FOOTBASS_2 ('s')
#define KEY_SELECT_FOOTBASS_2 ('t')
#define KEY_FOOTBASS_3 ('u')
#define KEY_SELECT_FOOTBASS_3 ('v')
#define KEY_DRONE_BASS_2 ('w')
#define KEY_SELECT_DRONE_BASS_2 ('x')
#define KEY_DRONE_CHORD_2 ('y')
#define KEY_SELECT_DRONE_CHORD_2 ('z')

#define MODE_MAJOR 1
#define MODE_MIXO 2
#define MODE_MINOR 3
#define MODE_BETH_COHENS 4

#define MIDI_PEDAL_1 MIDI_DRUM_IN_SNARE
#define MIDI_PEDAL_2 MIDI_DRUM_IN_KICK
#define MIDI_PEDAL_3 MIDI_DRUM_IN_CRASH
#define MIDI_PEDAL_4 MIDI_DRUM_IN_HIHAT

// Virtual pedals made by chording
#define MIDI_PEDAL_12 5  // 1 and 2
#define MIDI_PEDAL_13 6  // 1 and 3
#define MIDI_PEDAL_23 7  // 2 and 3
#define MIDI_PEDAL_24 8  // 2 and 4
#define MIDI_PEDAL_34 9  // 3 and 4
#define MIDI_PEDAL_41 10 // 4 and 1
// others are possible, but not implemented yet

#define MIDI_DRUM_CHORD_INTERVAL_MAX_NS 40000000

// Not every kit here is on a key.  The keyboard bindings are in
// handle_keypad(); the ones left unbound are kits that were measured and
// tuned but aren't wanted on the keyboard right now, and binding one again
// is a single line.
//
// With the drum endpoint selected the voice keys pick a kit instead: the
// percussion set the drum channel plays out of, and the sounds it uses from
// it -- the kick on the downbeat (DB), the snare-ish hit that goes along with
// it when CLIPPED is on, and the hihat-ish sound on the upbeats (UB).
//
// The velocity scales are what keep the kits at one level.  The sets are not
// mixed to match each other at all, so without them switching kits would be
// a jump in volume rather than a change of sound.
//
// kitlevels.c produces these: it renders each sound, measures its perceived
// loudness (loudness.h) against the Standard set, and searches for the velocity that matches.
// Don't hand-edit them without re-running it -- and in particular don't
// reason about them from peak levels, which is how they were first set and
// which was wrong by up to 20dB.  A kick's energy sits where the ear is
// least sensitive, so peak and loudness disagree wildly between a 53Hz kick
// and a 9kHz hat.  These are still a starting point rather than the last
// word: what matters is how they sit in a room.
//
// The kicks are all 6dB up on where the Standard set's kick used to sit, which
// is what the room wanted.  That spends nearly all the Standard kick's
// velocity headroom: at the nominal 90 it plays at 127, so with the drum
// following the foot (VEL) a harder stomp can't make it any louder.
#define KIT_RIM    0
#define KIT_RIM2   1
#define KIT_SNARE  2
#define KIT_CLAP   3
#define KIT_ESNARE 4
#define KIT_RIDE   5
#define KIT_BONGO  6
#define KIT_BLOCK  7
// Auditioned kits, picked by ear out of the sets the jammer never used to
// reach for.  See audition.c.
#define KIT_808_A  8
#define KIT_808_B  9
#define KIT_ROOM2  10
#define KIT_ROOM6  11
#define KIT_SYNTH  12
// The Feet: none of fluidsynth's, but French Canadian foot percussion, the
// Mac's own sound (see feet_tick).
#define KIT_FEET   13
// The Stompy Feet: the Feet, but their kick a heel on a stomp board, miked
// and EQ'd towards a bass drum.  The taps are the Feet's.
#define KIT_STOMPY_FEET 14
// No kit at all: the lit kit's key again.  The pedals and the pattern play
// nothing, leaving the Grid Hat, if it's on, on its own, on the Standard
// set's hat.
#define KIT_NONE   15
// The Bare Feet: barefoot on a wooden floor, the Mac's own sound too, and
// modelled on recordings of it -- a slap of skin over the floor's low
// answer, played as hard as the pedals are hit (see feet_pedal).
#define KIT_BARE_FEET 16
// The Hand Drums: what the Bare Feet first were, their floor ringing at its
// modes' pitches, which sounded more like hand drums than feet.  Played the
// same way.
#define KIT_HAND_DRUMS 17
// The DTX500's own kits, by their numbers on it, sampled (DTX_BANK, common.h),
// so its sound needn't be plugged in.  They play as it does: what the pedals
// hit, as hard as they're hit, and nothing else (kit_only_pedals).
#define KIT_DTX_61 18
#define KIT_DTX_62 19
#define KIT_DTX_63 20
#define KIT_DTX_64 21
#define KIT_DTX_65 22
#define KIT_DTX_66 23
#define KIT_DTX_68 24
#define KIT_DTX_69 25
#define KIT_DTX_70 26
// The Claps and the Spoons: played as the Feet are -- a kick, taps on the
// grid around it that blowing fills out, and the other pedals -- but every
// part a recording of mine (FEET_BANK, common.h; feet_sample): hands, and
// a pair of metal spoons.
#define KIT_CLAPS  27
#define KIT_SPOONS 28
#define N_KITS     29

// Whether the kit is all recordings, played as the Feet are.
static inline bool kit_is_sampled(int kit) {
  return kit == KIT_CLAPS || kit == KIT_SPOONS;
}

// Whether the kit plays the Feet's pattern (feet_tick, feet_pedal).
static inline bool kit_is_feet(int kit) {
  return kit == KIT_FEET || kit == KIT_STOMPY_FEET || kit == KIT_BARE_FEET ||
    kit == KIT_HAND_DRUMS || kit_is_sampled(kit);
}

// Whether the kit has a preset in FEET_BANK: the recorded kits, and the Feet
// and the Stompy Feet, for their snare, ride and hihat pedals.
static inline bool kit_has_samples(int kit) {
  return kit_is_sampled(kit) || kit == KIT_FEET || kit == KIT_STOMPY_FEET;
}

// How far under the rest a kit is, in dB: the Feet, the Claps and the Spoons.
// They were too loud by 7 against the piano and the Wind, by ear, in the mix
// of a recording, and the other kits too quiet by 7, which is in DRUM_LEVEL
// (macapi.h) and so has to come back off these.  The Mac's own steps take it in
// their level (feet_gain), and the recordings on their channels
// (kit_trim_hook), not as velocity, which would be a softer hit's recording.
#define FEET_KITS_TRIM_DB (-14.0)
// The Stompy Feet are the Feet, every part this much louder.  Their kick's
// board was made louder than the Feet's thump, and STOMPY_BOARD_DB takes that
// off, by perceived loudness, so it's as much over the thump as the rest is.
#define STOMPY_LOUDER_DB 3.0
#define STOMPY_BOARD_DB (-6.3)
static inline double kit_trim_db(int kit) {
  if (kit == KIT_STOMPY_FEET) return FEET_KITS_TRIM_DB + STOMPY_LOUDER_DB;
  return kit == KIT_FEET || kit_is_sampled(kit) ? FEET_KITS_TRIM_DB : 0;
}

// Whether the kit is fluidsynth's percussion, which arpeggiate_drum and
// kit_pedal play, rather than something of its own.
static inline bool kit_plays_notes(int kit) {
  return !kit_is_feet(kit) && kit != KIT_NONE;
}

// Whether the kit plays the pedals and only the pedals: no pattern, and the
// breath doesn't change it.
static inline bool kit_only_pedals(int kit) {
  return kit >= KIT_DTX_61 && kit <= KIT_DTX_70;
}

// The soundfont bank the kit's sounds are in.
static inline int kit_bank(int kit) {
  return kit_only_pedals(kit) ? DTX_BANK :
    kit_has_samples(kit) ? FEET_BANK : PERCUSSION_BANK;
}

// The percussion sets, bank 128.  Everything used to come out of Standard,
// because the drum channel was never sent a program change at all.
#define PERC_STANDARD 0
#define PERC_ROOM_2   10
#define PERC_ROOM_6   14
#define PERC_808      25

// Melodic programs, bank 0, for a pitched kick.
#define PROG_SYNTH_DRUM 118

#define NO_PITCHED_KICK -1

typedef struct {
  int program;       // percussion set this kit's sounds come from
  int kick;          // a note in that set, or a pitch when kick_program is set
  int snare;
  int hihat;
  float kick_vel;
  float snare_vel;
  float hihat_vel;
  // A kick from a melodic program instead of a percussion sample: it can be
  // pitched, but it sustains, so it needs its own channel and a note-off.
  int kick_program;
  int kick_gate_ms;
  // The rim and the ride, which only the pedals play (kit_pedal): the
  // set's side stick and ride cymbal, at these scales.
  float rim_vel;
  float ride_vel;
} DrumKit;

// Each of the DTX500's sounds is on the note its pedal plays, and they're
// levelled in the soundfont, against each other as the DTX500 has them.
#define DTX_KIT(number) {number, MIDI_DRUM_OUT_KICK_2, MIDI_DRUM_OUT_RIM, \
                         MIDI_DRUM_OUT_CLOSED_HIHAT, 1, 1, 1, \
                         NO_PITCHED_KICK, 0, 1, 1}

static const DrumKit KITS[N_KITS] = {
  // set            kick                  snare                 hihat
  //   kick_vel snare_vel hihat_vel  pitched kick, gate  rim_vel ride_vel
  [KIT_RIM] = {PERC_STANDARD, MIDI_DRUM_OUT_KICK_2, MIDI_DRUM_OUT_RIM,
               MIDI_DRUM_OUT_CLOSED_HIHAT, 1.41, 0.81, 1.0, NO_PITCHED_KICK, 0,
               0.81, 0.59},
  [KIT_RIM2] = {PERC_STANDARD, MIDI_DRUM_OUT_KICK_1, MIDI_DRUM_OUT_RIM,
                MIDI_DRUM_OUT_CLOSED_HIHAT, 1.41, 1.0, 1.0, NO_PITCHED_KICK, 0,
                0.81, 0.59},
  [KIT_SNARE] = {PERC_STANDARD, MIDI_DRUM_OUT_KICK_2, MIDI_DRUM_OUT_SNARE,
                 MIDI_DRUM_OUT_CLOSED_HIHAT, 1.41, 0.8, 1.0, NO_PITCHED_KICK,
                 0, 0.81, 0.59},
  [KIT_CLAP] = {PERC_STANDARD, MIDI_DRUM_OUT_KICK_2, MIDI_DRUM_OUT_CLAP,
                MIDI_DRUM_OUT_CLOSED_HIHAT, 1.41, 0.93, 1.0, NO_PITCHED_KICK, 0,
                0.81, 0.59},
  [KIT_ESNARE] = {PERC_STANDARD, MIDI_DRUM_OUT_KICK_2, MIDI_DRUM_OUT_ESNARE,
                  MIDI_DRUM_OUT_CLOSED_HIHAT, 1.41, 0.88, 1.0, NO_PITCHED_KICK,
                  0, 0.81, 0.59},
  [KIT_RIDE] = {PERC_STANDARD, MIDI_DRUM_OUT_KICK_2, MIDI_DRUM_OUT_SNARE,
                MIDI_DRUM_OUT_RIDE, 1.41, 0.8, 0.61, NO_PITCHED_KICK, 0,
                0.81, 0.59},
  [KIT_BONGO] = {PERC_STANDARD, MIDI_DRUM_OUT_LOW_BONGO,
                 MIDI_DRUM_OUT_HI_BONGO, MIDI_DRUM_OUT_CABASA,
                 0.88, 1.03, 0.69, NO_PITCHED_KICK, 0, 0.81, 0.59},
  // The claves need nearly full velocity to keep up, so this kit has little
  // headroom left when the foot hits hard.
  [KIT_BLOCK] = {PERC_STANDARD, MIDI_DRUM_OUT_LOW_WOOD, MIDI_DRUM_OUT_HI_WOOD,
                 MIDI_DRUM_OUT_CLAVES, 1.20, 1.11, 1.39, NO_PITCHED_KICK, 0,
                 0.81, 0.59},

  // The 808's two kicks, each with its own set's snare and hat.  The two
  // kicks measure far apart despite near-identical peaks -- 35 is the short
  // one, 36 the long boom -- so they need quite different scales.  The 808's
  // ride is a good deal louder than the Standard set's, and the Rooms' a
  // little.
  [KIT_808_A] = {PERC_808, MIDI_DRUM_OUT_KICK_1, MIDI_DRUM_OUT_SNARE,
                 MIDI_DRUM_OUT_CLOSED_HIHAT, 1.08, 0.54, 0.60,
                 NO_PITCHED_KICK, 0, 0.81, 0.33},
  [KIT_808_B] = {PERC_808, MIDI_DRUM_OUT_KICK_2, MIDI_DRUM_OUT_SNARE,
                 MIDI_DRUM_OUT_CLOSED_HIHAT, 0.99, 0.54, 0.60,
                 NO_PITCHED_KICK, 0, 0.81, 0.33},
  [KIT_ROOM2] = {PERC_ROOM_2, MIDI_DRUM_OUT_KICK_2, MIDI_DRUM_OUT_SNARE,
                 MIDI_DRUM_OUT_CLOSED_HIHAT, 1.26, 0.54, 0.84,
                 NO_PITCHED_KICK, 0, 0.81, 0.49},
  [KIT_ROOM6] = {PERC_ROOM_6, MIDI_DRUM_OUT_KICK_2, MIDI_DRUM_OUT_SNARE,
                 MIDI_DRUM_OUT_CLOSED_HIHAT, 1.23, 0.84, 0.84,
                 NO_PITCHED_KICK, 0, 0.81, 0.49},

  // Synth Drum played at C0, with the 808's snare and hat around it -- the
  // hat can't come from Synth Drum, since note 42 of a melodic program is
  // just a higher note.
  [KIT_SYNTH] = {PERC_808, 12 /* C0 */, MIDI_DRUM_OUT_SNARE,
                 MIDI_DRUM_OUT_CLOSED_HIHAT, 0.60, 0.54, 0.82,
                 PROG_SYNTH_DRUM, 120, 0.81, 0.33},

  // The Feet are the Mac's own, but for their snare, ride and hihat
  // pedals, which are recordings: FEET_BANK's program 0 (feet_sample), or
  // without its soundfont the Standard set, which nothing then plays.
  [KIT_FEET] = {PERC_STANDARD, MIDI_DRUM_OUT_KICK_2, MIDI_DRUM_OUT_RIM,
                MIDI_DRUM_OUT_CLOSED_HIHAT, 1.41, 0.81, 1.0,
                NO_PITCHED_KICK, 0, 0.81, 0.59},
  [KIT_STOMPY_FEET] = {PERC_STANDARD, MIDI_DRUM_OUT_KICK_2, MIDI_DRUM_OUT_RIM,
                       MIDI_DRUM_OUT_CLOSED_HIHAT, 1.41, 0.81, 1.0,
                       NO_PITCHED_KICK, 0, 0.81, 0.59},
  [KIT_BARE_FEET] = {PERC_STANDARD, MIDI_DRUM_OUT_KICK_2, MIDI_DRUM_OUT_RIM,
                     MIDI_DRUM_OUT_CLOSED_HIHAT, 1.41, 0.81, 1.0,
                     NO_PITCHED_KICK, 0, 0.81, 0.59},
  [KIT_HAND_DRUMS] = {PERC_STANDARD, MIDI_DRUM_OUT_KICK_2, MIDI_DRUM_OUT_RIM,
                      MIDI_DRUM_OUT_CLOSED_HIHAT, 1.41, 0.81, 1.0,
                      NO_PITCHED_KICK, 0, 0.81, 0.59},
  [KIT_DTX_61] = DTX_KIT(61),
  [KIT_DTX_62] = DTX_KIT(62),
  [KIT_DTX_63] = DTX_KIT(63),
  [KIT_DTX_64] = DTX_KIT(64),
  [KIT_DTX_65] = DTX_KIT(65),
  [KIT_DTX_66] = DTX_KIT(66),
  [KIT_DTX_68] = DTX_KIT(68),
  [KIT_DTX_69] = DTX_KIT(69),
  [KIT_DTX_70] = DTX_KIT(70),
  // FEET_BANK's programs 1 and 2; feet_sample plays their parts.
  [KIT_CLAPS] = {1, MIDI_DRUM_OUT_KICK_2, MIDI_DRUM_OUT_RIM,
                 MIDI_DRUM_OUT_CLOSED_HIHAT, 1, 1, 1, NO_PITCHED_KICK, 0, 1,
                 1},
  [KIT_SPOONS] = {2, MIDI_DRUM_OUT_KICK_2, MIDI_DRUM_OUT_RIM,
                  MIDI_DRUM_OUT_CLOSED_HIHAT, 1, 1, 1, NO_PITCHED_KICK, 0, 1,
                  1},
  // Never played either, but the Grid Hat's: the Standard set's hat.
  [KIT_NONE] = {PERC_STANDARD, MIDI_DRUM_OUT_KICK_2, MIDI_DRUM_OUT_RIM,
                MIDI_DRUM_OUT_CLOSED_HIHAT, 1.41, 0.81, 1.0,
                NO_PITCHED_KICK, 0, 0.81, 0.59},
};

// The Feet's steps, to the Mac's sound: which (FEET_*, common.h), how hard,
// 0 gentle to 1 a stomp -- or for the Bare Feet's, how hard the foot comes
// down (bare_force) -- how loud, 0-1, and whether it's on the grid, which
// a player's a little behind or ahead of, rather than a pedal's, which is
// when it is.  Called with the lock held.  NULL without the Mac's audio (the
// headless checks), so there the kit isn't on the keys and isn't the default.
static void (*feet_hook)(int kind, double hard, double level,
                         bool on_grid) = NULL;

// Whether FEET_BANK's soundfont is there (common.h), for the Feet's other
// pedals and the recorded kits.  Without it the Feet's pedals are the Mac's
// own taps, and the recorded kits aren't on their keys.
static bool feet_samples = false;

// The last few kicks' velocities, for the Feet's taps (feet_pedal).
#define FEET_KICKS 4
int feet_kick_vels[FEET_KICKS];
int feet_kicks;  // how many there have been, all told

// When the hihat pedal was last hit, and the kick: pedals_have_the_beat.
uint64_t drum_pedal_ns, drum_kick_pedal_ns;
// When the pattern last played a hat between the kicks, or the Feet a tap
// (not the Grid Hat's): a hat pedal just after it is the same hat, a
// little late, and plays nothing more (AUTO_HAT_PEDAL_MS).
uint64_t auto_hat_ns;
#define AUTO_HAT_PEDAL_MS 80

// What the voice keys pick while a drone is selected: Rock Organ, which is
// what the drones have always been, and the pads picked out with pads.c.
// Rock Organ stays on H, where it is for every other endpoint; the rest go
// in the order they were auditioned.  Labels are for the Mac's on-screen
// keyboard, where "\n" splits lines.
//
// Each carries its own channel volume on the drones, one for the bass drones
// and one for the chord drones, since a single low note and a chord two
// octaves up at a different velocity come out nowhere near the same.  These
// replace the per-voice volumes in voices.h while it's a drone playing.
//
// `pads --levels` produces the volumes: every pad as loud, by perceived
// loudness at stage volume (loudness.h), as
// Rock Organ was on that drone before any of this -- channel volume 65 and
// the old velocities of 70 and 30 -- and the chord drones 2dB louder than
// that, since by ear they'd been a little quiet.  Re-run it rather than
// hand-editing, and `pads --check` (part of make test-mac) says if they've
// drifted.
static const struct {
  char note;
  int program;
  const char* label;
  int bass_volume;   // CC7 on Db and Db2
  int chord_volume;  // CC7 on Dc and Dc2
} DRONE_VOICES[] = {
  {'A', 19, "Church\nOrgan",    41,  57},
  {'S', 50, "Synth\nStrings",   74,  64},
  {'D', 54, "Synth\nVoice",     98,  74},
  {'F', 62, "Synth\nBrass 1",   58,  72},
  {'G', 63, "Synth\nBrass 2",   58,  75},
  {'H', 18, "Rock\nOrgan",      40,  55},
  {'Z', 89, "Warm\nPad",        79,  75},
  {'X', 90, "Poly\nsynth",      70,  63},
  {'C', 94, "Halo\nPad",        90,  70},
  {'V', 95, "Sweep\nPad",       71,  63},
};
#define N_DRONE_VOICES ((int)(sizeof(DRONE_VOICES) / sizeof(DRONE_VOICES[0])))

// The DRONE_VOICES entry on this key, or -1.
static int drone_voice_for_note(int note) {
  for (int i = 0; i < N_DRONE_VOICES; i++) {
    if (DRONE_VOICES[i].note == note) return i;
  }
  return -1;
}

// The Breath Gate's voices, on the home row: the percussion the breath
// plays by moving (macapi.h), then the Noise Riser, for builds and drops (see
// the README's "Builds and drops").  And the shakers, on J and K: modifier
// keys, but DOWNBEAT and UPBEAT mean nothing to it.
//
//   Brushes         a jazz kit's brushes, on J: blowing stirs them round
//                   the head, faster and louder the harder you blow
//                   (macapi.h), and nothing else: no slap or tap
//   Tamb Shake      a tambourine, on K, jiggled in the hand on the beat's
//                   grid, 16ths or three a beat in jig time, its jingles
//                   shaken harder the harder you blow (macapi.h)
//   Noise Riser     noise through a filter the breath opens (macapi.h)
//
// They're the Mac's own sound, all percussion, and layers: switched on and
// off one by one, and any of them can play together.  That's all the Breath
// Gate plays.  It used to have a pad under them as well, a drone chord on
// its fluidsynth channel that the breath let through, picked from the row
// below, and a Wobble bass on H; it's still a drone to everything that asks
// (is_drone), with a channel that nothing plays on.
enum {
  BREATH_LAYER_RISER = 1 << 1,
  BREATH_LAYER_GUIRA = 1 << 3,
  BREATH_LAYER_GUIRO = 1 << 4,
  BREATH_LAYER_WASHBOARD = 1 << 5,
  BREATH_LAYER_BRUSHES = 1 << 6,
  BREATH_LAYER_TAMB_SHAKE = 1 << 7,
};
static const struct {
  char note;
  unsigned layer;
  const char* label;
  unsigned fx;  // what it has the Mac's audio play
} BREATH_VOICES[] = {
  {'S', BREATH_LAYER_GUIRA,      "Guira",        BREATH_FX_GUIRA},
  {'D', BREATH_LAYER_GUIRO,      "Guiro",        BREATH_FX_GUIRO},
  {'F', BREATH_LAYER_WASHBOARD,  "Wash\nboard",  BREATH_FX_WASHBOARD},
  {'G', BREATH_LAYER_RISER,      "Noise\nRiser", BREATH_FX_RISER},
  {'J', BREATH_LAYER_BRUSHES,    "Brushes",      BREATH_FX_BRUSH},
  {'K', BREATH_LAYER_TAMB_SHAKE, "Tamb\nShake",  BREATH_FX_TAMB},
};

// The DRONE_VOICES entry on this key for this drone, or -1: the Breath
// Gate has no pads.
static int drone_voice_for(int endpoint, int note) {
  if (endpoint == ENDPOINT_BREATH) return -1;
  return drone_voice_for_note(note);
}
#define N_BREATH_VOICES \
  ((int)(sizeof(BREATH_VOICES) / sizeof(BREATH_VOICES[0])))

// The BREATH_VOICES entry on this key, or -1.
static int breath_voice_for_note(int note) {
  for (int i = 0; i < N_BREATH_VOICES; i++) {
    if (BREATH_VOICES[i].note == note) return i;
  }
  return -1;
}

// The Breath Gate's voice, always: no pad, just its layers.  Negative, so it
// can't be taken for a program.
#define VOICE_BREATH_NO_PAD (-1)

// That rather than a program: nothing for fluidsynth to play.
static inline bool is_breath_percussion(int voice) {
  return voice < 0;
}

// How hard the drones strike their notes: a single bass note, or a chord.
// These were 70 and 30, which left some pads short of Rock Organ's old level
// even at full channel volume -- Halo Pad by 5dB on the bass.  At these,
// every pad in DRONE_VOICES gets there with at least 3dB of channel volume
// to spare, and the volumes there make up the difference.
#define DRONE_BASS_VELOCITY 115
#define DRONE_CHORD_VELOCITY 40

// Which of the pair of volumes a drone takes.  By endpoint rather than by its
// chord flag, so it doesn't change under you when the flag does.
static inline bool is_chord_drone(int endpoint) {
  return endpoint == ENDPOINT_DRONE_CHORD ||
         endpoint == ENDPOINT_DRONE_CHORD_2 ||
         endpoint == ENDPOINT_BREATH;
}

// The drone's own channel volume for this voice, or -1 if it isn't one of
// DRONE_VOICES.
static int drone_volume(int endpoint, int voice) {
  for (int i = 0; i < N_DRONE_VOICES; i++) {
    if (DRONE_VOICES[i].program != voice) continue;
    return is_chord_drone(endpoint) ? DRONE_VOICES[i].chord_volume
                                    : DRONE_VOICES[i].bass_volume;
  }
  return -1;
}

// The jaw harp's own voices.  It plays down at C1-B1, struck again every beat
// with PULSE, so what works there is what starts fast and has bite above
// the fundamental -- which the usual voice keys mostly don't: Pan Flute and
// Drawbar are slow to start, Vox Lead and Rock Organ are mud down there, and
// the plucked and struck ones die away.  Bari Sax, Saw Lead and SynBass 1 stay
// where they are; Charang is from rendering every program at the jaw harp's
// notes, for what starts within about 70ms, holds through the beat, and
// carries above 300Hz.
//
// SynBass 1 and Saw Lead sit higher than the jaw harp's own C1-B1: `octave`
// is how many presses of OCT+ each has built in, on top of any made on the
// key -- one lifts the notes under F#1 an octave, as OCT+ does on the jaw
// harp.  And `chord` is how far CHORD takes each up, in semitones: two
// octaves, as for every other endpoint, for the two that haven't been moved;
// one, or none, for those that have.
//
// The Tuba and the Bass Trombone are the Wind's (windchannel.h), and the two
// of its instruments that go down to C1.  CHORD takes them up one octave, which
// keeps a chord inside their ranges.  The Blown ones are the same two played as
// the Wind plays them (jawharp_blown), and as loud as they are there.
//
// Charang's channel volume matches Bari Sax, by perceived loudness at stage
// volume, as the jaw harp plays it, where it plays it.  So do the Wind's two,
// but on average from half of the breath up, since they get louder with it in
// their own way: at all of it they're a little under, and lower down a little
// over.  The others, -1 here, keep voices.h's, and sit under Bari Sax as they
// did.  The other voice keys are empty.
static const struct {
  char note;
  int program;
  const char* label;
  int volume;
  int octave;
  int chord;
} JAWHARP_VOICES[] = {
  {'A',  84, "Charang",        109, 0, 24},
  {'S',  38, "SynBass\n1",      -1, 1, 12},
  {'V',  67, "Bari\nSax",        -1, 0, 24},
  {'B',  81, "Saw\nLead",        -1, 1,  0},
  {'N',  VOICE_WIND_TUBA, "Tuba",  87, 0, 12},
  {'M',  VOICE_WIND_BASS_TROMBONE, "Bass\nTromb", 100, 0, 12},
  {'X',  VOICE_BLOWN_TUBA, "Blown\nTuba", 87, 0, 12},
  {'C',  VOICE_BLOWN_BASS_TROMBONE, "Blown\nTromb", 87, 0, 12},
};
#define N_JAWHARP_VOICES \
  ((int)(sizeof(JAWHARP_VOICES) / sizeof(JAWHARP_VOICES[0])))

// The JAWHARP_VOICES entry on this key, or -1.
static int jawharp_voice_for_note(int note) {
  for (int i = 0; i < N_JAWHARP_VOICES; i++) {
    if (JAWHARP_VOICES[i].note == note) return i;
  }
  return -1;
}

// The OCT+ presses this voice has built in on the jaw harp.
static int jawharp_octave(int voice) {
  for (int i = 0; i < N_JAWHARP_VOICES; i++) {
    if (JAWHARP_VOICES[i].program == voice) return JAWHARP_VOICES[i].octave;
  }
  return 0;
}

// How far CHORD takes this voice up on the jaw harp, in semitones.
static int jawharp_chord(int voice) {
  for (int i = 0; i < N_JAWHARP_VOICES; i++) {
    if (JAWHARP_VOICES[i].program == voice) return JAWHARP_VOICES[i].chord;
  }
  return 24;
}

// The jaw harp's own channel volume for this voice, or -1 for voices.h's.
static int jawharp_volume(int voice) {
  for (int i = 0; i < N_JAWHARP_VOICES; i++) {
    if (JAWHARP_VOICES[i].program == voice) return JAWHARP_VOICES[i].volume;
  }
  return -1;
}

// The keys that pick a voice for the selected endpoint.
static bool is_voice_key(int note) {
  switch (note) {
  case 'A': case 'S': case 'D': case 'F': case 'G': case 'H':
  case 'Z': case 'X': case 'C': case 'V': case 'B': case 'N': case 'M':
    return true;
  }
  return false;
}

// The voice keys the Keyboard has: just the ones that suit a piano.  Drawbar,
// Rock Organ, E. Piano and the P-85's two.
static bool keyboard_has_voice_key(int note) {
  switch (note) {
  case 'F': case 'H': case 'C': case 'N': case 'M':
    return true;
  }
  return false;
}

// The voice keys N and M are the P-85's E.Piano 2 and Grand Piano 2
// (VOICE_P85_EPIANO2 and VOICE_P85_GPIANO2, in common.h).
#define P85_LABEL "P85\nEP2"
#define P85_GP2_LABEL "P85\nGP2"

#define CHORD_MAJOR 0
#define CHORD_MINOR 1
#define CHORD_DIM   2
#define CHORD_NULL  3

#define MAX_FADE MIDI_MAX

int normalize(int val) {
  if (val > MIDI_MAX) {
    return MIDI_MAX;
  }
  if (val < 0) {
    return 0;
  }
  return val;
}

struct Configuration {
  /* Anything mentioned here should be initialized in clear_configuration */
  int selected_endpoint;
  bool flex_min;

  // The drum's kit, and any more added to it with shift, or KIT_NONE.
  int drum_voice;
  int extra_kits[MAX_VOICES - 1];

  bool on[N_ENDPOINTS];
  bool downbeat[N_ENDPOINTS];
  bool upbeat[N_ENDPOINTS];
  bool upbeat_high[N_ENDPOINTS];
  bool doubled[N_ENDPOINTS];
  int current_note[N_ENDPOINTS];
  int current_fifth[N_ENDPOINTS];
  int current_len[N_ENDPOINTS];
  uint64_t last_arpeggiation[N_ENDPOINTS];
  bool shortish[N_ENDPOINTS];
  bool shorter[N_ENDPOINTS];
  bool pre_unique[N_ENDPOINTS];
  bool chord[N_ENDPOINTS];
  bool vel[N_ENDPOINTS];
  bool dig_in[N_ENDPOINTS];  // only when played hard: dig_in_level

  int volume_deltas[N_ENDPOINTS];
  int voices[N_ENDPOINTS];
  // The ones added to it with shift, or NO_VOICE: layer i + 1's (common.h).
  int extra_voices[N_ENDPOINTS][MAX_VOICES - 1];
  bool talkbox[N_ENDPOINTS];  // TB: to the talkbox rather than its side

  int octave_deltas[N_ENDPOINTS];

  bool air_lockeds[N_ENDPOINTS];
  double locked_airs[N_ENDPOINTS];
  bool follows_air[N_ENDPOINTS];
  bool ducked[N_ENDPOINTS];

  // The Breath Gate's layers that are on, BREATH_LAYER_*, with its pad or
  // without.
  unsigned breath_layers;

  // The drum's: whether blowing has everything hit harder (BREATH HARD, on
  // M), and the Grid Hat, over whichever kit it's on (H).
  bool drum_breath_hard;
  bool drum_grid_hat;
};

#define NO_VOICE (-2)

// TODO: allow multiple of these.
struct Configuration global_config;

// TODO: pass this around
struct Configuration* c = &global_config;

// An endpoint's voice on this layer, 0 its first, or NO_VOICE.
static int layer_voice(int endpoint, int layer) {
  return layer == 0 ? c->voices[endpoint]
                    : c->extra_voices[endpoint][layer - 1];
}

static bool endpoint_has_voice(int endpoint, int voice) {
  for (int layer = 0; layer < MAX_VOICES; layer++) {
    if (layer_voice(endpoint, layer) == voice) return true;
  }
  return false;
}

// Whether the jaw harp's on one of its Blown voices, alone or with others.
// The rest are struck when the breath gets going and let go when it stops.
// These are the Wind's way: the note's there all along, and the breath alone
// says whether and how it sounds, from nothing up, so there's no sound
// without one, even before there's been any.  And a new note is slurred,
// unless it's a bass key struck with no other down, which is tongued, the
// same note again too, and is as hard as the key was struck.  What's not the
// Wind's is that letting the key go doesn't stop it: the note's the jaw
// harp's, and stays until there's another.  Nor does it keep the breath from
// anything else.
static bool jawharp_blown(void) {
  for (int layer = 0; layer < MAX_VOICES; layer++) {
    if (is_blown_wind(layer_voice(ENDPOINT_JAWHARP, layer))) return true;
  }
  return false;
}
// What the bass key that's choosing the note now was struck with, or 0 if it
// isn't a key that is; and whether it was the only one down.
static int blown_velocity;
static bool blown_tongued;
#define BLOWN_VELOCITY 64  // when it isn't a key: not an accent

// And the drum's kit on it, or KIT_NONE.
static int layer_kit(int layer) {
  return layer == 0 ? c->drum_voice : c->extra_kits[layer - 1];
}

static bool drum_has_kit(int kit) {
  for (int layer = 0; layer < MAX_VOICES; layer++) {
    if (layer_kit(layer) == kit) return true;
  }
  return false;
}

// Whether every kit that's on plays only the pedals (kit_only_pedals).
static bool drum_only_pedals(void) {
  if (!kit_only_pedals(c->drum_voice)) return false;
  for (int layer = 1; layer < MAX_VOICES; layer++) {
    int kit = layer_kit(layer);
    if (kit != KIT_NONE && !kit_only_pedals(kit)) return false;
  }
  return true;
}

// Whichever of the Feet kits that are the Mac's own sound is on, the first
// of them, or KIT_NONE.
static int drum_feet_kit(void) {
  for (int layer = 0; layer < MAX_VOICES; layer++) {
    int kit = layer_kit(layer);
    if (kit_is_feet(kit) && !kit_is_sampled(kit)) return kit;
  }
  return KIT_NONE;
}

static bool drum_has_sampled_kit(void) {
  for (int layer = 0; layer < MAX_VOICES; layer++) {
    if (kit_is_sampled(layer_kit(layer))) return true;
  }
  return false;
}

// Whether the Feet's snare, ride and hihat pedals are sounds of their own,
// recordings, played over the taps rather than in place of them: so the
// hihat pedal doesn't take the taps over (pedals_have_the_beat), and isn't
// taken for one of them a little late.  With the recordings there, on
// every kit that plays the Feet's pattern but the Bare Feet and the Hand
// Drums, whose pedals are their own slaps.
static bool feet_pedals_are_extras(void) {
  int kit = drum_feet_kit();
  return feet_samples && kit != KIT_BARE_FEET && kit != KIT_HAND_DRUMS;
}

/* Anything mentioned here should be initialized in voices_reset */

bool piano_notes[MIDI_MAX + 1];
int root_note;
int last_update_bass_note;
int fifth_note;
uint64_t kick_times[KICK_TIMES_LENGTH];
int kick_times_index;
uint64_t snare_times[SNARE_TIMES_LENGTH];
int snare_times_index;
uint64_t crash_times[CRASH_TIMES_LENGTH];
int crash_times_index;
uint64_t hihat_times[HIHAT_TIMES_LENGTH];
int hihat_times_index;
uint64_t next_ns[N_SUBBEATS];
uint64_t current_beat_ns;
uint64_t last_downbeat_ns;
uint64_t next_duck_trough_ns;
uint64_t next_duck_peak_ns;
uint64_t next_downbeat_ns;
int last_fb_vel;
// In practice the foot pedals top out around here, so when the drum chooses
// the notes the foot bass stretches 0-DCN_PEDAL_MAX out to the full 0-127,
// rather than turning the volume up and leaving the top of the range unused.
#define DCN_PEDAL_MAX 80
static int dcn_velocity(int vel) {
  int v = (vel * MIDI_MAX + DCN_PEDAL_MAX / 2) / DCN_PEDAL_MAX;
  return v > MIDI_MAX ? MIDI_MAX : v;
}
bool jig_time;
// The Wind (wind.h): a wind instrument, on 5.  While it's on the piano's
// keys from WIND_KEY_LO up are its fingers and nothing else's -- not Flex's,
// Upper's, Overlay's or the Keyboard's -- one note at a time; and the breath
// is its breath and nothing else's: everything else the breath plays or
// shapes is told there's none (set_breath).  The keys under WIND_KEY_LO go
// on choosing the bass.  The sound is the Mac's audio's, through wind_hook:
// whether it's on, its voice, the note to sound or -1, how hard its key was
// struck, the breath, and its level.
//
// It's selected like the whistle and the mandolin (keypad.h), and then the
// voice keys are WIND_VOICES (wind-voices.h), in their order, ] and \ its
// octave and - and = its volume.
bool wind_on;
bool wind_selected;
int wind_voice;
int wind_octave;   // on top of the voice's own
int wind_volume;   // steps of WIND_VOLUME_STEP_DB from where it starts
#define WIND_OCTAVE_MAX 3
#define WIND_VOLUME_MAX 4
#define WIND_VOLUME_MIN (-8)
#define WIND_VOLUME_STEP_DB 2.0
// Where the piano's bass stops (handle_piano), which is also the bottom of
// a clarinet, D3.
#define WIND_KEY_LO 50
// The voice keys, in WIND_VOICES' order.
static const char WIND_VOICE_KEYS[] = "ASDFGHZXCVBNM";
_Static_assert(sizeof(WIND_VOICE_KEYS) - 1 == N_WIND_VOICES,
               "a key for each of the Wind's voices");
static int wind_voice_for_note(int note) {
  for (int i = 0; i < N_WIND_VOICES; i++) {
    if (WIND_VOICE_KEYS[i] == note) return i;
  }
  return -1;
}
// The keys that are down, oldest first: the newest sounds, and letting it
// go falls back to the one before, which is how a trill is played.
#define WIND_HELD_MAX 16
int wind_held[WIND_HELD_MAX];
int wind_held_velocity[WIND_HELD_MAX];
int n_wind_held;
// The breath controller as it is, whoever it's blowing: `breath`, below, is
// what everything but the Wind hears of it.
int breath_raw;
static void (*wind_hook)(bool on, int voice, int note, int velocity,
                         int breath, double gain) = NULL;

static void update_wind(void) {
  if (!wind_hook) return;
  double gain = pow(10, wind_volume * WIND_VOLUME_STEP_DB / 20);
  int note = -1, velocity = 0;
  if (wind_on && n_wind_held) {
    note = wind_held[n_wind_held - 1] +
      12 * (WIND_VOICES[wind_voice].octave + wind_octave);
    velocity = wind_held_velocity[n_wind_held - 1];
    if (note < 0 || note > MIDI_MAX) note = -1;
  }
  wind_hook(wind_on, wind_voice, note, velocity, breath_raw, gain);
}

static void wind_key_played(unsigned int mode, int note, int velocity) {
  int at = 0;
  while (at < n_wind_held && wind_held[at] != note) at++;
  if (at < n_wind_held) {
    n_wind_held--;
    for (int i = at; i < n_wind_held; i++) {
      wind_held[i] = wind_held[i + 1];
      wind_held_velocity[i] = wind_held_velocity[i + 1];
    }
  }
  if (mode == MIDI_ON) {
    if (n_wind_held == WIND_HELD_MAX) {
      n_wind_held--;
      for (int i = 0; i < n_wind_held; i++) {
        wind_held[i] = wind_held[i + 1];
        wind_held_velocity[i] = wind_held_velocity[i + 1];
      }
    }
    wind_held[n_wind_held] = note;
    wind_held_velocity[n_wind_held] = velocity;
    n_wind_held++;
  }
  update_wind();
}

static void wind_set_voice(int voice) {
  if (voice < 0 || voice >= N_WIND_VOICES) return;
  wind_voice = voice;
  update_wind();
}

static void wind_bump_octave(int by) {
  int octave = wind_octave + by;
  if (octave < -WIND_OCTAVE_MAX || octave > WIND_OCTAVE_MAX) return;
  wind_octave = octave;
  update_wind();
}

static void wind_bump_volume(int by) {
  int volume = wind_volume + by;
  if (volume < WIND_VOLUME_MIN || volume > WIND_VOLUME_MAX) return;
  wind_volume = volume;
  update_wind();
}

// Whether the breath sweep is on, BREATH_FX_SWEEP_BASS (common.h): the harder
// you blow, the more 4 takes the bass out of everything fluidsynth plays; not
// blowing, it leaves it as it was.  update_breath_fx adds the Breath Gate's
// percussion to it.  All the Mac's audio's, through breath_hook.
unsigned breath_fx;
static void (*breath_hook)(int breath, unsigned fx) = NULL;
// Which endpoints have TB on, a bit each, for the Mac's audio to send to the
// talkbox (macapi.h).
static void (*talkbox_hook)(unsigned endpoints) = NULL;
// And how loud the Breath Gate's own sounds are, from its -/+ (mac_gain).
static void (*breath_gain_hook)(double gain) = NULL;
// And how much louder the drum's fluidsynth kit plays for the breath, with
// BREATH HARD on (kit_gain).
static void (*kit_gain_hook)(double gain) = NULL;
// And a kit's own level, kit_trim_db, for the drum channel it's on, and the
// kick's and, for the drum's own, the Grid Hat's with it.
static void (*kit_trim_hook)(int channel, double db) = NULL;
void update_breath_fx(void);
bool allow_all_drums_downbeat;
bool drum_chooses_notes;
bool drum_chooses_some_notes;
// Drum Some with speech choosing instead of the feet (F3): a spoken Nashville
// number picks the chord (nashville_picks_chord, from speech.h), and pedals
// 1, 3 and 4 go back to only keeping time.  drum_chooses_some_notes stays on
// underneath, since everything downstream of the choice is Drum Some's.
bool speech_chooses_notes;
// Spoken commands (F8): "press foot bass", "change key to B flat".  Separate
// from the numbers, so either can be on without the other.  Not musical
// state, so a reset leaves it alone.
bool speech_commands_on;
// VOICE LEAD: the drones move between chords the way a pianist would, each
// voice the shortest way and the notes two chords share held (voice_lead),
// and glide there when a spoken number picks the chord.  All of them or
// none, so nothing jumps while the rest glide.  The Mac's delete.
bool voice_lead_on;
// The spoken number the voice-led drones have been led to ahead of its beat
// (nashville_leads), or 0: until it's made, it's their chord, whatever else
// asks them to play the old one again.
int led_pending_number;
// A glide waiting for the half beat before its chord's, or 0.
int led_scheduled_number;
uint64_t led_scheduled_start, led_scheduled_end;
int musical_mode;
int most_recent_drum_pedal;
uint64_t most_recent_choosy_drum_ts;

// these six are only used when drum_chooses_notes or
// drum_chooses_some_notes
int chord_type;
int chord_note;
int current_drum_pedal_note;
int last_drum_pedal_note;
int prev_chord_type;
int prev_chord_note;

int fade_value;
int fade_target;

int to_root(int note_out) {
  // 24-35
  return note_out % 12 + 24;
}

// The note a pedal (or pair of pedals) picks under the current mode, and the
// kind of chord that goes with it.  No side effects, so the whistle can ask
// what each pedal would give without pressing any of them.
int pedal_note(int pedal, int* chord_type_out) {
  int note = root_note;

  int selected_chord_type = CHORD_MAJOR;

  if (musical_mode == MODE_MINOR && !drum_chooses_some_notes) {
    // Minor is just major where the iv is the i.
    note = to_root(note - 9);
  }

  if (pedal == MIDI_PEDAL_1) {
    if (drum_chooses_some_notes) {
      if (musical_mode == MODE_MAJOR) {
	note += 9;  // vi
	selected_chord_type = CHORD_MINOR;
      } else if (musical_mode == MODE_MINOR || musical_mode == MODE_MIXO) {
	note += 7;  // V
      }
    } else {
      if (musical_mode == MODE_MIXO) {
	note += 10; // bVII
      } else {
	note += 9;  // vi
	selected_chord_type = CHORD_MINOR;
      }
    }
  } else if (pedal == MIDI_PEDAL_12) {
    note += 11;  // VII
    selected_chord_type = CHORD_NULL;
  } else if (pedal == MIDI_PEDAL_13) {
    if (drum_chooses_some_notes) {
      if (musical_mode == MODE_MAJOR) {
	note += 4;  // iii
	selected_chord_type = CHORD_MINOR;
      } else if (musical_mode == MODE_MINOR || musical_mode == MODE_MIXO) {
	note += 5;  // IV
      }
    } else {
      // This one is weird: which note it is depends on what the
      // previous note was.
      if (last_drum_pedal_note == to_root(note + 2) || // ii
	  last_drum_pedal_note == to_root(note + 4)) { // iii
	note += 3;  // biii
      } else if (last_drum_pedal_note == to_root(note)     ||   // I
		 last_drum_pedal_note == to_root(note + 9) ||   // vi
		 last_drum_pedal_note == to_root(note + 11) ) { // VII
	note+= 10; // bVII
      }
      selected_chord_type = CHORD_NULL;
    }
  } else if (pedal == MIDI_PEDAL_2) {
    // pass
  } else if (pedal == MIDI_PEDAL_23) {
    note += 2;  // ii
    selected_chord_type = CHORD_MINOR;
  } else if (pedal == MIDI_PEDAL_24) {
    note += 6;  // bV
    selected_chord_type = CHORD_NULL;
  } else if (pedal == MIDI_PEDAL_3) {
    if (drum_chooses_some_notes) {
      if (musical_mode == MODE_MAJOR || musical_mode == MODE_MIXO ||
	  musical_mode == MODE_BETH_COHENS) {
	// pass  I
      } else if (musical_mode == MODE_MINOR || musical_mode == MODE_MIXO) {
	if (musical_mode == MODE_MINOR) {
	  selected_chord_type = CHORD_MINOR;  // i
	} else {
	  // I
	}
      }
    } else {
      note += 5;  // IV
    }
  } else if (pedal == MIDI_PEDAL_34) {
    if (drum_chooses_some_notes) {
      if (musical_mode == MODE_MAJOR) {
	note += 7;  // V
      } else if (musical_mode == MODE_MINOR || musical_mode == MODE_MIXO) {
	note -= 4;  // bVI
      } else if (musical_mode == MODE_BETH_COHENS) {
	note -= 2;  // bVII
      }
    } else {
      note += 4;  // iii
      selected_chord_type = CHORD_MINOR;
    }
  } else if (pedal == MIDI_PEDAL_4) {
    if (drum_chooses_some_notes) {
      if (musical_mode == MODE_MAJOR) {
	note += 5;  // IV
      } else if (musical_mode == MODE_MINOR || musical_mode == MODE_MIXO) {
	note -= 2;  // bVII
      } else if (musical_mode == MODE_BETH_COHENS) {
	note += 1;  // bII
      }
    } else {
      note += 7;  // V
    }
  } else if (pedal == MIDI_PEDAL_41) {
    if (drum_chooses_some_notes) {
      if (musical_mode == MODE_MAJOR) {
	note += 2;  // ii
	selected_chord_type = CHORD_MINOR;
      } else if (musical_mode == MODE_MINOR || musical_mode == MODE_MIXO) {
	note += 4;  // III
      }
    } else {
      note += 8;  // bVI
      selected_chord_type = CHORD_NULL;
    }
  }

  *chord_type_out = selected_chord_type;
  return to_root(note);
}

void update_drum_pedal_note() {
  bool is_composite_note =
    most_recent_drum_pedal == MIDI_PEDAL_12 ||
    most_recent_drum_pedal == MIDI_PEDAL_13 ||
    most_recent_drum_pedal == MIDI_PEDAL_23 ||
    most_recent_drum_pedal == MIDI_PEDAL_24 ||
    most_recent_drum_pedal == MIDI_PEDAL_34 ||
    most_recent_drum_pedal == MIDI_PEDAL_41;
  if (is_composite_note) {
    // don't update last_drum_pedal_note because current_drum_pedal_note
    // contains not a real note.
  } else {
    last_drum_pedal_note = current_drum_pedal_note;
  }

  int selected_chord_type;
  int note = pedal_note(most_recent_drum_pedal, &selected_chord_type);

  if (selected_chord_type == CHORD_NULL) {
    // Don't use note for chord_note.

    if (is_composite_note) {
      // Composite (two pedal) note: roll back chord that was just started.
      chord_note = prev_chord_note;
      chord_type = prev_chord_type;
    }
  } else {
    prev_chord_note = chord_note;
    prev_chord_type = chord_type;
    chord_type = selected_chord_type;
    chord_note = note;
  }

  current_drum_pedal_note = note;
}

void update_bass(bool force_refresh);

// The foot basses: the original and the two that were added beside it.  They
// play the same bass line and are handled identically everywhere -- the
// octave arithmetic, the note-ending rule, the arpeggiation -- and differ
// only in the flags they are cleared to.  A named test rather than three
// comparisons at each site, because missing one of them is a bug you hear
// rather than see.
static inline bool is_footbass(int endpoint) {
  return endpoint == ENDPOINT_FOOTBASS ||
         endpoint == ENDPOINT_FOOTBASS_2 ||
         endpoint == ENDPOINT_FOOTBASS_3;
}

// The drones: Db and Dc, the second pair beside them, and the Breath Gate,
// which is a drone chord the breath lets through.  Same reasoning as
// is_footbass -- a named test, so none of them can be missed anywhere the
// first is handled.
static inline bool is_drone(int endpoint) {
  return endpoint == ENDPOINT_DRONE_BASS ||
         endpoint == ENDPOINT_DRONE_CHORD ||
         endpoint == ENDPOINT_DRONE_BASS_2 ||
         endpoint == ENDPOINT_DRONE_CHORD_2 ||
         endpoint == ENDPOINT_BREATH;
}

// The endpoints update_bass holds a note on, rather than ones that play on
// the beat: the jawharp and the drones.
static inline bool holds_bass_note(int endpoint) {
  return endpoint == ENDPOINT_JAWHARP || is_drone(endpoint);
}

// The endpoints CHORD builds a chord on -- a fifth, and sometimes a third --
// and so moves up out of the bass.  The ones the piano plays have no chord of
// their own to build: they play what's played.
static inline bool plays_chords(int endpoint) {
  return is_footbass(endpoint) || endpoint == ENDPOINT_ARP ||
         holds_bass_note(endpoint);
}

// Given a note relative to root, convert it into a note relative to fifth.
int to_fifth(int note_out) {
  return fifth_note + (note_out - root_note);
}

// The note an endpoint actually plays for `note` in this voice: up for organs
// and chords, and moved by its octave.
int voice_note(int note, int endpoint, int voice) {
  if (voice == 16 || voice == 18) {
    note += 12;  // organs should be up an octave
  }
  // The jaw harp's voices each go up their own way for a chord, since most
  // sit higher already -- see JAWHARP_VOICES.
  int built_in = endpoint == ENDPOINT_JAWHARP
    ? jawharp_octave(voice) : 0;
  if (c->chord[endpoint] && plays_chords(endpoint)) {
    // chords should be higher
    note += endpoint == ENDPOINT_JAWHARP
      ? jawharp_chord(voice) : 24;
  }

  // Normally this is like:
  //
  //     24 25 26 27 28 29 30 31 32 33 34 35 ->
  //      36 37 38 39 40 41 42 43 44 45 46 47
  //
  // but bass is different.  That goes:
  //
  //     24 25 26 27 28 29 30 31 32 33 34 35 ->
  //      36 37 38 39 40 41 30 31 32 33 34 35
  //       36 37 38 39 40 41 42 43 44 45 46 47
  //

  if (is_footbass(endpoint) ||
      endpoint == ENDPOINT_JAWHARP) {
    int presses = c->octave_deltas[endpoint] + built_in;
    note += (presses / 2) * 12;
    if (presses % 2 == 1) {
      if (to_root(note) < 30) {
        note += 12;
      }
    }
  } else {
    note += c->octave_deltas[endpoint]*12;
  }
  return note;
}

// And in its first.
int endpoint_note(int note, int endpoint) {
  return voice_note(note, endpoint, c->voices[endpoint]);
}

// A note to an endpoint, on `channel` -- its own, or one of a drone's voice
// channels -- in each of its voices, on their layers.  Acoustic Bass takes
// `acoustic_velocity` (arpeggiate_endpoint).
static void send_note_to_voices(int action, int note, int velocity,
                                int acoustic_velocity, int endpoint,
                                int channel) {
  for (int layer = 0; layer < MAX_VOICES; layer++) {
    int voice = layer_voice(endpoint, layer);
    if (voice == NO_VOICE) continue;
    int struck = voice == 32 ? acoustic_velocity : velocity;
    if (is_blown_wind(voice)) {
      struck = blown_velocity ? blown_velocity : BLOWN_VELOCITY;
    }
    send_midi(action, voice_note(note, endpoint, voice), struck,
              layer_channel(channel, layer));
  }
}

void psend_midi(int action, int note, int velocity, int endpoint) {
  if (endpoint != ENDPOINT_DRUM && (action == MIDI_ON || action == MIDI_OFF)) {
    send_note_to_voices(action, note, velocity, velocity, endpoint, endpoint);
    return;
  }
  send_midi(action, note, velocity, endpoint);
}

// The note a pitched kick is holding, and when to let go of it.  A percussion
// sample rings out on its own; a melodic program would sustain forever.
int pitched_kick_note = -1;
uint64_t pitched_kick_off_at = 0;

void end_pitched_kick() {
  if (pitched_kick_note == -1) return;
  send_midi(MIDI_OFF, pitched_kick_note, 0, CHANNEL_PITCHED_KICK);
  pitched_kick_note = -1;
}

// A voice-led drone (VOICE LEAD, the Mac's delete) plays each of its
// notes as a voice of its own, in a slot, so the next chord can keep the
// notes it shares and move the rest the shortest way -- and, since each slot
// has a channel of its own (macapi.h's voice channels), glide them there by
// bending that channel.
#define MAX_LED_NOTES 3
// Per slot: the note it's sounding, or heading for, as handed to psend_midi,
// or -1; the key it's holding down, which a bend moves away from; and the
// bend, where it is and where it's gliding, in semitones.
int led_notes[N_ENDPOINTS][MAX_LED_NOTES];
int led_keys[N_ENDPOINTS][MAX_LED_NOTES];
double led_bend[N_ENDPOINTS][MAX_LED_NOTES];
double led_bend_from[N_ENDPOINTS][MAX_LED_NOTES];
double led_bend_to[N_ENDPOINTS][MAX_LED_NOTES];
uint64_t led_glide_start[N_ENDPOINTS][MAX_LED_NOTES];
uint64_t led_glide_end[N_ENDPOINTS][MAX_LED_NOTES];  // 0 if not gliding

static int led_channel(int endpoint, int slot) {
  return voice_channel_base(endpoint) + slot;
}

// Let go of a drone's voices: the notes (the caller's CC123 has done that,
// since the voice channels follow the drone's) and the bends.
static void led_clear(int endpoint) {
  for (int k = 0; k < MAX_LED_NOTES; k++) {
    if (led_bend[endpoint][k] != 0) {
      voice_bend(led_channel(endpoint, k), 0);
    }
    led_notes[endpoint][k] = -1;
    led_keys[endpoint][k] = -1;
    led_bend[endpoint][k] = 0;
    led_glide_end[endpoint][k] = 0;
  }
}

void endpoint_notes_off(int endpoint) {
  // send an explicit all notes off command
  psend_midi(MIDI_CC, 123, 0, endpoint);
  led_clear(endpoint);

  // The pitched kick sounds on its own channel, but it belongs to the drum
  // endpoint: switching the drum off should stop it too.
  if (endpoint == ENDPOINT_DRUM) {
    end_pitched_kick();
  }
}

void all_notes_off() {
  for (int endpoint = 0; endpoint < N_ENDPOINTS; endpoint++) {
    endpoint_notes_off(endpoint);
  }
  // Not an endpoint, but it can be holding a note.  send_midi() rather than
  // psend_midi(), which would index the per-endpoint arrays with it.
  end_pitched_kick();
  send_midi(MIDI_CC, 123, 0, CHANNEL_PITCHED_KICK);
}

// Set up the selected endpoint's voice on this layer, if it has one.
static void reload_layer(struct Configuration* c, int layer) {
  int endpoint = c->selected_endpoint;
  int voice = layer_voice(endpoint, layer);
  if (voice == NO_VOICE) return;
  if (is_breath_percussion(voice)) return;  // no program to set up
  int volume_delta = c->volume_deltas[endpoint];
  bool pan = endpoint_home_right(endpoint);

  if (endpoint != ENDPOINT_JAWHARP && c->ducked[endpoint]) {
    volume_delta += 20;
  }
  select_endpoint_voice(endpoint, layer,
                        voice % 128, voice / 128,
                        volume_delta, pan);
}

void reload_voice_setting(struct Configuration* c) {
  for (int layer = 0; layer < MAX_VOICES; layer++) reload_layer(c, layer);
}

// The drum's side: its channel, and on the Mac the kick's and the Grid
// Hat's with it (macapi.h), and the pitched kick's, and its TB, for them and
// the Feet (update_breath_fx).  Apart from its volume, which is only ever
// sent when -/+ ask for it.
void send_drum_pan(void) {
  int value = endpoint_home_right(ENDPOINT_DRUM) ? MIDI_MAX : 0;
  send_midi(MIDI_CC, CC_PAN, value, CHANNEL_DRUM);
  send_midi(MIDI_CC, CC_BALANCE, value, CHANNEL_DRUM);
  send_midi(MIDI_CC, CC_PAN, value, CHANNEL_PITCHED_KICK);
  send_midi(MIDI_CC, CC_BALANCE, value, CHANNEL_PITCHED_KICK);
  update_breath_fx();
}

// Point the drum channel at this kit's percussion set, and set up the
// pitched-kick channel if it has one.  Has to run whenever the kit changes,
// and at startup, because until the jammer started doing this the drum
// channel just sat on whatever program it powered up with.  It's the only kit
// on after: toggle_extra_kit adds more.
void select_drum_kit(int kit) {
  c->drum_voice = kit;
  for (int i = 0; i < MAX_VOICES - 1; i++) c->extra_kits[i] = KIT_NONE;
  const DrumKit* k = &KITS[kit];

  choose_voice(CHANNEL_DRUM, kit_bank(kit), k->program);
  // The Grid Hat plays the kit's own hat, to blend with it.
  choose_voice(CHANNEL_HAT, kit_bank(kit), k->program);
  if (kit_trim_hook) kit_trim_hook(CHANNEL_DRUM, kit_trim_db(kit));
  update_breath_fx();  // how much harder blowing has it play (kit_gain)

  end_pitched_kick();
  if (k->kick_program == NO_PITCHED_KICK) return;

  choose_voice(CHANNEL_PITCHED_KICK, 0, k->kick_program);
  send_midi(MIDI_CC, CC_07, MIDI_MAX, CHANNEL_PITCHED_KICK);
  send_midi(MIDI_CC, CC_11, fade_value, CHANNEL_PITCHED_KICK);
  send_drum_pan();
}

// A pitched kick sustains; a percussion sample doesn't.  Called every tick.
void maybe_end_pitched_kick() {
  if (pitched_kick_note == -1) return;
  if (now() >= pitched_kick_off_at) end_pitched_kick();
}

void drone_endpoint_off(int endpoint);
void send_expression(int endpoint);

// Put the selected endpoint on this voice, and only this one:
// toggle_extra_voice adds more.
void select_voice(struct Configuration* c, int voice) {
  // A held note has to be struck again to sound in the new voice, and a
  // drone only strikes a note it doesn't think is already sounding -- so it
  // has to forget this one, or changing a pad's voice silences it.
  if (holds_bass_note(c->selected_endpoint)) {
    drone_endpoint_off(c->selected_endpoint);
  }
  endpoint_notes_off(c->selected_endpoint);
  c->voices[c->selected_endpoint] = voice;
  for (int i = 0; i < MAX_VOICES - 1; i++) {
    c->extra_voices[c->selected_endpoint][i] = NO_VOICE;
  }
  reload_voice_setting(c);
  // The Blown voices hear the breath before there's been any; the rest don't.
  if (c->selected_endpoint == ENDPOINT_JAWHARP) {
    send_expression(ENDPOINT_JAWHARP);
  }
  if (is_footbass(c->selected_endpoint) ||
      c->selected_endpoint == ENDPOINT_ARP ||
      holds_bass_note(c->selected_endpoint)) {
    update_bass(/*force_refresh=*/true);
  }
  update_breath_fx();  // the Breath Gate may have changed what it plays
}

void clear_jawharp() {
  select_voice(c, 67);
}

void clear_drone_bass(int voice) {
  select_voice(c, voice);
  c->shorter[c->selected_endpoint] = true;
}

void clear_drone_chord(int voice) {
  select_voice(c, voice);
  c->chord[c->selected_endpoint] = true;
  c->shorter[c->selected_endpoint] = true;
}

void clear_footbass() {
  select_voice(c, 39);
  c->downbeat[ENDPOINT_FOOTBASS] = true;
  c->upbeat[ENDPOINT_FOOTBASS] = true;
  c->upbeat_high[ENDPOINT_FOOTBASS] = true;
  c->doubled[ENDPOINT_FOOTBASS] = false;
}

// The foot bass with a shorter note and the doubling on: what you got by
// pressing FB, then SS, then II.
void clear_footbass_2() {
  select_voice(c, 39);
  c->downbeat[ENDPOINT_FOOTBASS_2] = true;
  c->upbeat[ENDPOINT_FOOTBASS_2] = true;
  c->upbeat_high[ENDPOINT_FOOTBASS_2] = true;
  c->shorter[ENDPOINT_FOOTBASS_2] = true;
  c->doubled[ENDPOINT_FOOTBASS_2] = true;
}

// And with both short flags, the doubling, no downbeat, and SynBass 1 rather
// than SynBass 2: FB, S, the S key's voice, SS, DB off, II.  Both short flags
// together is a real setting rather than a redundant one -- maybe_end_notes
// halves for one and quarters for the other, so the pair is an eighth.
void clear_footbass_3() {
  select_voice(c, 38);
  c->downbeat[ENDPOINT_FOOTBASS_3] = false;
  c->upbeat[ENDPOINT_FOOTBASS_3] = true;
  c->upbeat_high[ENDPOINT_FOOTBASS_3] = true;
  c->shortish[ENDPOINT_FOOTBASS_3] = true;
  c->shorter[ENDPOINT_FOOTBASS_3] = true;
  c->doubled[ENDPOINT_FOOTBASS_3] = true;
}

// "Kick . hat hat": the kick pedal's kick, and hats on the upbeat and the
// predown, which blowing fills out (see DRUM_FILL_FROM) -- the Feet's
// "thump . tap tap".  And BREATH FILL on, the drum's CHORD.  All for once
// there's a kit on that has a pattern: it starts on the DTX500's 61, which is
// only the pedals.
void clear_drum() {
  // Its volume, which it never used to be sent -- it sat on fluidsynth's
  // default until -/+ moved it -- and its kit.
  for (int i = 0; i < MAX_VOICES - 1; i++) {
    c->extra_voices[ENDPOINT_DRUM][i] = NO_VOICE;  // it has extra_kits
  }
  reload_voice_setting(c);
  select_drum_kit(KIT_DTX_61);
  c->downbeat[ENDPOINT_DRUM] = true;
  c->upbeat[ENDPOINT_DRUM] = true;
  c->upbeat_high[ENDPOINT_DRUM] = false;
  c->doubled[ENDPOINT_DRUM] = false;
  c->pre_unique[ENDPOINT_DRUM] = true;
  c->chord[ENDPOINT_DRUM] = true;
  c->drum_breath_hard = true;
  c->drum_grid_hat = false;
  c->vel[ENDPOINT_DRUM] = true;
  // On its side, the right, and not the talkbox.
  c->talkbox[ENDPOINT_DRUM] = false;
  send_drum_pan();
}

void clear_arp() {
  select_voice(c, 38);

  c->downbeat[ENDPOINT_ARP] = true;
  c->upbeat[ENDPOINT_ARP] = true;
  c->upbeat_high[ENDPOINT_ARP] = true;
  c->doubled[ENDPOINT_ARP] = true;
}

void clear_flex() {
  select_voice(c, 81);

  c->flex_min = false;
}

void clear_low() {
  select_voice(c, 39);
}

void clear_high() {
  select_voice(c, 16);
}

void clear_overlay() {
  select_voice(c, 18);
}

// The piano as a piano: the P-85's grand, and each note as hard as it's
// struck.
void clear_keyboard() {
  select_voice(c, VOICE_P85_GPIANO2);
  c->vel[ENDPOINT_KEYBOARD] = true;
}

int last_duck_val;  // PULSE's swell, as the ducking last set it
extern int breath;  // below: the breath controller's
bool breath_heard;  // whether it's sent anything yet

// An endpoint's expression, CC11, before the fade: PULSE's swell on one it's
// on -- a little under on the jaw harp -- the breath on the jaw harp without
// it, once there's been one, and full on the rest.
int endpoint_level(int endpoint) {
  if (c->ducked[endpoint]) {
    return endpoint == ENDPOINT_JAWHARP ? last_duck_val * 0.8 : last_duck_val;
  }
  if (endpoint == ENDPOINT_JAWHARP && (breath_heard || jawharp_blown())) {
    return normalize(breath);
  }
  return MIDI_MAX;
}

// An endpoint's expression: its level times the fade.  The fade, the breath
// and PULSE all work through CC11, and each used to set it outright, so the
// next breath or swell undid a fade -- a fade out never stayed out on the
// jaw harp, or on anything pulsing.  Flex without PULSE is flex_val's, which
// folds in its breath and the fade itself.
void send_expression(int endpoint) {
  if (endpoint == ENDPOINT_FLEX && !c->ducked[endpoint]) return;
  psend_midi(MIDI_CC, CC_11, endpoint_level(endpoint) * fade_value / MAX_FADE,
             endpoint);
}

void update_fade(int endpoint) {
  send_expression(endpoint);
}

void update_fades() {
  for (int endpoint = 0; endpoint < N_ENDPOINTS; endpoint++) {
    update_fade(endpoint);
  }
  send_midi(MIDI_CC, CC_11, fade_value, CHANNEL_PITCHED_KICK);
}

void progress_fades() {
  if (fade_target == fade_value) return;
  fade_value += (fade_target < fade_value ? -1 : 1);
  update_fades();
}

void clear_endpoint() {
  c->on[c->selected_endpoint] = false;
  c->downbeat[c->selected_endpoint] = true;
  c->upbeat[c->selected_endpoint] = false;
  c->upbeat_high[c->selected_endpoint] = false;
  c->doubled[c->selected_endpoint] = false;
  c->current_note[c->selected_endpoint] = -1;
  c->current_fifth[c->selected_endpoint] = -1;
  c->current_len[c->selected_endpoint] = 0;
  c->last_arpeggiation[c->selected_endpoint] = 0;
  c->shortish[c->selected_endpoint] = false;
  c->shorter[c->selected_endpoint] = false;
  c->pre_unique[c->selected_endpoint] = false;
  c->chord[c->selected_endpoint] = false;
  c->vel[c->selected_endpoint] = false;
  c->dig_in[c->selected_endpoint] = false;
  c->talkbox[c->selected_endpoint] = false;
  c->octave_deltas[c->selected_endpoint] = 0;
  c->air_lockeds[c->selected_endpoint] = false;
  c->locked_airs[c->selected_endpoint] = 0;
  c->follows_air[c->selected_endpoint] = false;
  c->ducked[c->selected_endpoint] = false;

  switch (c->selected_endpoint) {
  case ENDPOINT_JAWHARP: clear_jawharp(); break;
  case ENDPOINT_FOOTBASS: clear_footbass(); break;
  case ENDPOINT_FOOTBASS_2: clear_footbass_2(); break;
  case ENDPOINT_FOOTBASS_3: clear_footbass_3(); break;
  case ENDPOINT_DRUM: clear_drum(); break;
  case ENDPOINT_ARP: clear_arp(); break;
  case ENDPOINT_FLEX: clear_flex(); break;
  case ENDPOINT_LOW: clear_low(); break;
  case ENDPOINT_HI: clear_high(); break;
  case ENDPOINT_OVERLAY: clear_overlay(); break;
  case ENDPOINT_KEYBOARD: clear_keyboard(); break;
  // The first drones start on Rock Organ, the second on Warm Pad, so that
  // layering them is two different sounds out of the box.
  case ENDPOINT_DRONE_BASS: clear_drone_bass(18); break;
  case ENDPOINT_DRONE_CHORD: clear_drone_chord(18); break;
  case ENDPOINT_DRONE_BASS_2: clear_drone_bass(89); break;
  case ENDPOINT_DRONE_CHORD_2: clear_drone_chord(89); break;
  // The Breath Gate starts as the Brushes alone, with no pad: switch it on
  // and stir them with the breath.  A pad's key under it adds one.
  case ENDPOINT_BREATH:
    clear_drone_chord(VOICE_BREATH_NO_PAD);
    c->breath_layers = BREATH_LAYER_BRUSHES;
    update_breath_fx();
    break;
  }

  update_fade(c->selected_endpoint);
}

// Whether the Keyboard is on after a reset: only where its stem has an
// output to itself, which is for the platform to say (the Mac's
// keys_own_output).  Anywhere else it would be doubling a keyboard that's
// playing its own sound out of its own jacks.
static bool (*keyboard_starts_on_hook)(void) = NULL;

// What the rig's mode has on, after a reset or when the mode changes.
static void start_rig_endpoints(void) {
  bool keyboard = keyboard_starts_on_hook && keyboard_starts_on_hook();
  if (!keyboard) endpoint_notes_off(ENDPOINT_KEYBOARD);
  c->on[ENDPOINT_KEYBOARD] = keyboard;
}

void clear_configuration() {
  for (int i = 0; i < N_ENDPOINTS; i++) {
    c->volume_deltas[i] = 0;
  }
  for (int i = 0 ; i < N_ENDPOINTS; i++) {
    c->selected_endpoint = i;
    clear_endpoint();
  }
  // The Keyboard starts on, where it has an output of its own: it's the
  // piano, which is there to be played, as the mandolin is.  And so does the
  // drum, which is all the drums there are.  Nothing else does.
  start_rig_endpoints();
  c->on[ENDPOINT_DRUM] = true;
  // The loop above leaves the selection on whatever it cleared last, so say
  // what we actually want to start on.
  c->selected_endpoint = ENDPOINT_DRUM;
}

void clear_status() {
  feet_kicks = 0;
  drum_pedal_ns = 0;
  drum_kick_pedal_ns = 0;
  auto_hat_ns = 0;
  for (int i = 0; i <= MIDI_MAX; i++) {
    piano_notes[i] = false;
  }
  root_note = to_root(26);  // D @ 37Hz
  fifth_note = to_root(root_note + 7);
  last_update_bass_note = 0;

  for (int i = 0; i < KICK_TIMES_LENGTH; i++) {
    kick_times[i] = 0;
  }
  kick_times_index = 0;

  for (int i = 0; i < SNARE_TIMES_LENGTH; i++) {
    snare_times[i] = 0;
  }
  snare_times_index = 0;

  for (int i = 0; i < CRASH_TIMES_LENGTH; i++) {
    crash_times[i] = 0;
  }
  crash_times_index = 0;

  for (int i = 0; i < HIHAT_TIMES_LENGTH; i++) {
    hihat_times[i] = 0;
  }
  hihat_times_index = 0;

  for (int i = 0; i < N_SUBBEATS; i++) {
    next_ns[i] = 0;
  }

  current_beat_ns = 0;
  last_downbeat_ns = 0;
  next_duck_trough_ns = 0;
  next_duck_peak_ns = 0;

  jig_time = false;
  if (wind_on) breath = breath_raw;  // the breath is everyone's again
  wind_on = false;
  wind_selected = false;
  wind_voice = 0;
  wind_octave = 0;
  wind_volume = 0;
  n_wind_held = 0;
  update_wind();
  breath_fx = 0;
  update_breath_fx();
  allow_all_drums_downbeat = false;

  drum_chooses_notes = false;
  drum_chooses_some_notes = false;
  speech_chooses_notes = false;
  voice_lead_on = false;
  led_pending_number = 0;
  led_scheduled_number = 0;
  musical_mode = MODE_MAJOR;
  most_recent_drum_pedal = MIDI_PEDAL_2;
  most_recent_choosy_drum_ts = 0;
  chord_type = CHORD_MAJOR;
  chord_note = root_note;
  prev_chord_type = chord_type;
  prev_chord_note = chord_note;
  current_drum_pedal_note = root_note;
  last_drum_pedal_note = root_note;

  fade_value = MAX_FADE;
  fade_target = MAX_FADE;
}

void voices_reset() {
  clear_configuration();
  clear_status();

  // clear_configuration() broadcast CC11 to every endpoint using the old
  // fade_value, which on the very first run is 0 -- expression 0 is silence.
  // clear_status() then resets fade_value in memory but has nothing to send
  // it with, and progress_fades() won't, because target and value now agree.
  // So push the restored fade out explicitly.  Same story after a fade-out
  // followed by a reset.
  update_fades();
}


//  The flex organ follows flex_breath, which follows breath.
int flex_breath = 0;
int last_flex_val = 1;
// Flex's expression: the breath, and the fade on top of it.  Flex uses
// expression for its breath, which is the channel the fade works through
// everywhere else, so here the two are multiplied rather than one of them
// overwriting the other -- otherwise the next breath undid the fade out.
int flex_val() {
  int val = flex_breath;
  if (c->flex_min) {
    val += 60;
  }
  return val * fade_value / MAX_FADE;
}

// Only some endpoints use this, and some only use it some of the time:
//  * Always in use for jawharp
int current_note[N_ENDPOINTS];

int breath = 0;  // current value from breath controller

// The Mac's own sounds on an endpoint -- the Feet, the Breath Gate's layers
// -- have no channel volume for -/+ to set, so they take this gain instead:
// what the same change to CC7 does to a voice at voices.h's usual 70, which
// fluidsynth hears as the square of the ratio.
#define MAC_GAIN_VOLUME 70.0
static double mac_gain(int endpoint) {
  double volume = MAC_GAIN_VOLUME + c->volume_deltas[endpoint];
  volume = fmax(0, fmin(MIDI_MAX, volume));
  return pow(volume / MAC_GAIN_VOLUME, 2);
}

// And for a step of one of the Feet kits that are the Mac's own sound, with
// the kit's trim.
static double feet_gain(int kit) {
  return mac_gain(ENDPOINT_DRUM) * pow(10, kit_trim_db(kit) / 20);
}

// With BREATH HARD, a fluidsynth kit's notes go up in velocity the harder
// it's blown (kit_boost), but only as far as 127, where a kick already is at
// a firm hit.  So the Mac turns the kit's channels up too, by up to this
// much, as the Feet get louder stomped (FEET_STOMP_LOUDER): about +6dB.
#define KIT_BREATH_GAIN 1.0
static double drum_breath(void);
static double kit_gain(void) {
  if (!kit_plays_notes(c->drum_voice) || kit_only_pedals(c->drum_voice)) {
    return 1;
  }
  return 1 + KIT_BREATH_GAIN * drum_breath();
}

// Tell the Mac's audio what the breath is doing and how hard you're blowing:
// the sweep if it's on, and the Breath Gate's percussion if it's on and on
// one of those voices.  And which endpoints have TB on, for those and for
// everything else.
void update_breath_fx(void) {
  unsigned fx = breath_fx;
  if (talkbox_hook) {
    unsigned talkbox = 0;
    for (int ep = 0; ep < N_ENDPOINTS; ep++) {
      if (c->talkbox[ep]) talkbox |= 1u << ep;
    }
    talkbox_hook(talkbox);
  }
  if (c->on[ENDPOINT_BREATH]) {
    for (int i = 0; i < N_BREATH_VOICES; i++) {
      if (c->breath_layers & BREATH_VOICES[i].layer) {
        fx |= BREATH_VOICES[i].fx;
      }
    }
  }
  if (breath_hook) breath_hook(breath, fx);
  if (breath_gain_hook) breath_gain_hook(mac_gain(ENDPOINT_BREATH));
  if (kit_gain_hook) kit_gain_hook(kit_gain());
}

// A layer key on the Breath Gate: switch that layer on or off, alongside the
// others.
void toggle_breath_layer(unsigned layer) {
  c->breath_layers ^= layer;
  update_breath_fx();
}

void toggle_breath_fx(unsigned fx) {
  breath_fx ^= fx;
  update_breath_fx();
}
double leakage = 0;  // set by calculate_breath_speeds()
double breath_gain = 0;  // set by calculate_breath_speeds()
double max_air = 0; // set by calculate_breath_speeds()
double air = 0;  // maintained by update_air()

char active_note() {
  if (drum_chooses_notes || drum_chooses_some_notes) {
    return current_drum_pedal_note;
  }
  return root_note;
}

char active_chord() {
  if (drum_chooses_notes || drum_chooses_some_notes) {
    return chord_note;
  }
  return root_note;
}

void drone_endpoint_off(int endpoint) {
  if (current_note[endpoint] != -1) {
    endpoint_notes_off(endpoint);
    current_note[endpoint] = -1;
  }
}

bool downbeat(int subbeat) {
  return subbeat % 72 == 0;
}
int preup_subbeat(void) { return jig_time ? (72/3-3) : (72/4); }
int upbeat_subbeat(void) { return jig_time ? (2*72/3-3) : (72/2-1); }
bool preup(int subbeat) {
  return subbeat == preup_subbeat();
}
bool upbeat(int subbeat) {
  return subbeat == upbeat_subbeat();
}
bool predown(int subbeat) {
  if (jig_time) return false;  // This beat doesn't happen in jig time.
  return subbeat == (3*72/4);
}

void select_note(int subbeat, bool chord, bool send_downbeat,
                 bool send_upbeat, bool upbeat_high, bool pre_unique,
                 bool doubled, int* selected_note, bool* send_note) {
  if (chord) {
    *selected_note += 12;
  }

  if (downbeat(subbeat)) {
    *send_note = send_downbeat;
  } else if (upbeat(subbeat)) {
    *send_note = send_upbeat;
    if (upbeat_high && pre_unique) {
      *selected_note += 24;
    } else if (upbeat_high || pre_unique) {
      *selected_note += 12;
    }
  } else if (preup(subbeat) && !jig_time) {
    *send_note = send_downbeat && doubled;
    if (pre_unique) {
      if (upbeat_high) {
        *selected_note += 12;
      } else {
        *selected_note += 7;
      }
    }
  } else if (predown(subbeat) || preup(subbeat)) {
    *send_note = send_upbeat && doubled;

    if (upbeat_high && pre_unique) {
      *selected_note += 36;
    } else if (pre_unique) {
      *selected_note += 12 + 7;
    } else if (upbeat_high) {
      *selected_note += 12;
    }
  }
}

bool should_end_note(int current_len, bool is_shortish, bool is_shorter) {
  if (current_len != -1 && (is_shortish || is_shorter)) {
    int threshold = jig_time ? 24 : 18;  // kept if shortish only
    if (is_shortish && is_shorter) {
      threshold /= 3;
    } else if (is_shorter) {
      threshold /= 2;
    }
    if (current_len >= threshold) {
      return true;
    }
  }
  return false;
}

// DIG IN (6): an endpoint that's only there when you play hard.  Notes struck
// at DIG_IN_FROM or softer don't sound, from there they fade in, and by
// DIG_IN_FULL they're as they'd be without it.  Each note on its own, as it's
// struck.
#define DIG_IN_FROM 80
#define DIG_IN_FULL 96

// How much of its usual velocity a note struck this hard gets, 0-1.
static double dig_in_level(int endpoint, int struck) {
  if (!c->dig_in[endpoint]) return 1;
  double x = (double)(struck - DIG_IN_FROM) / (DIG_IN_FULL - DIG_IN_FROM);
  return x < 0 ? 0 : x > 1 ? 1 : x;
}

// That much of a velocity.  At least 1 of one that isn't silent, since a note
// on at 0 is a note off.
static int dig_in_velocity(int velocity, double level) {
  if (level == 1) return velocity;
  int v = (int)lround(velocity * level);
  return v < 1 ? 1 : v;
}

void arpeggiate_endpoint(int endpoint, int subbeat, uint64_t current_time, bool drone) {
  if (!c->on[endpoint]) return;
  if (drone && c->current_note[endpoint] == -1) return;

  if (c->current_note[endpoint] != -1) {
    c->current_len[endpoint]++;
  }

  int note_out = active_note();
  int selected_note = note_out;
  int fifth = to_fifth(selected_note);
  bool send_note = false;

  select_note(subbeat, c->chord[endpoint], c->downbeat[endpoint],
              c->upbeat[endpoint], c->upbeat_high[endpoint], c->pre_unique[endpoint],
              c->doubled[endpoint], &selected_note, &send_note);
  select_note(subbeat, c->chord[endpoint], c->downbeat[endpoint],
              c->upbeat[endpoint], c->upbeat_high[endpoint], c->pre_unique[endpoint],
              c->doubled[endpoint], &fifth, &send_note);

  bool end_note = send_note ||
    (!(is_footbass(endpoint) && drum_chooses_notes) &&
     should_end_note(c->current_len[endpoint], c->shortish[endpoint],
                     c->shorter[endpoint]));

  if (end_note && c->current_note[endpoint] != -1) {
    psend_midi(MIDI_OFF, c->current_note[endpoint], 0, endpoint);
    if (c->current_fifth[endpoint] != -1) {
      psend_midi(MIDI_OFF, c->current_fifth[endpoint], 0, endpoint);
    }

    c->current_note[endpoint] = -1;
    c->current_fifth[endpoint] = -1;
    c->current_len[endpoint] = -1;
  }

  if (send_note) {
    // The pedals' range stretched out to the piano's, for DIG IN.
    double level = dig_in_level(endpoint, dcn_velocity(last_fb_vel));
    if (selected_note != -1 && level > 0) {
      int vel = c->vel[endpoint] ? last_fb_vel : 90;
      if (c->vel[endpoint] && drum_chooses_notes) {
        vel = dcn_velocity(vel);
      }
      // Acoustic Bass, softer on its high notes.
      int acoustic_vel = selected_note > note_out ? vel - 20 : vel;
      vel = dig_in_velocity(vel, level);
      acoustic_vel = dig_in_velocity(acoustic_vel, level);

      c->current_note[endpoint] = selected_note;
      c->current_fifth[endpoint] = fifth;
      c->current_len[endpoint] = 0;

      send_note_to_voices(MIDI_ON, c->current_note[endpoint], vel,
                          acoustic_vel, endpoint, endpoint);

      if (c->chord[endpoint]) {
        send_note_to_voices(MIDI_ON, c->current_fifth[endpoint], vel,
                            acoustic_vel, endpoint, endpoint);
      }

      c->last_arpeggiation[endpoint] = current_time;
    }
  }
}

// When the kit's kick last sounded, so a kick pedal hit that didn't start a
// beat can tell it still needs one.
uint64_t kit_kick_ns;

// Once the hihat pedal (4) has been hit since the kick, the rest of the
// beat's in-between steps are the pedal's to play: the kit's hats and the
// Feet's taps -- those the modifier keys put in and those blowing fills in
// -- leave it to it.  So the kick alone gets "kick . hat hat", and the hat
// pedal can take over from it, and hand it back, a beat at a time.  The
// other pedals leave it be.  By the kick pedal rather than the beat, since
// another pedal can start a beat of its own (estimate_tempo).

static bool pedals_have_the_beat(void) {
  return drum_pedal_ns > drum_kick_pedal_ns;
}

// The breath and the drum, every kit alike, the Feet included: the modifier
// keys set the pattern, and blowing fills in the steps they leave out -- the
// preup, the upbeat and the predown, whichever of DOUBLED, UPBEAT and PRE
// UNIQ are off -- from nothing at DRUM_FILL_FROM to as loud as the rest by
// DRUM_FILL_FULL, and has everything hit harder the harder it's blown, by
// DRUM_FULL as hard as it goes.  The drum starts on DOWNBEAT, UPBEAT and PRE
// UNIQ (clear_drum), so at rest "kick . hat hat", and blowing fills the gap.
// The filling in is BREATH FILL's, the CHORD key, which the drum has no
// other use for, and the hitting harder BREATH HARD's, on M, next to it:
// each on to start with, and either can be off without the other.
#define DRUM_FILL_FROM 0.15
#define DRUM_FILL_FULL 0.5
#define DRUM_FULL 0.9
// On fluidsynth's kits, how much harder: every note's velocity up to this
// much more.
#define KIT_BREATH_BOOST 0.35

// 0 below `from`, 1 above `full`, and in a line between.
static double hat_ramp(double blown, double from, double full) {
  double x = (blown - from) / (full - from);
  return x < 0 ? 0 : x > 1 ? 1 : x;
}

// How hard the breath has the drum play, 0 at rest to 1: always at rest
// with BREATH HARD off.
static double drum_breath(void) {
  if (!c->drum_breath_hard) return 0;
  return hat_ramp(breath_blown(breath), BREATH_GATE_SHUT, DRUM_FULL);
}

// How loud a step that `on` leaves out plays, against the rest: all of it
// if it's on, and blowing fills it in if it isn't.
// Whether blowing fills out the kit: BREATH FILL, kept in the drum's chord
// flag.
static bool drum_breath_fills(void) {
  return c->chord[ENDPOINT_DRUM];
}

static double drum_step_level(bool on) {
  if (on) return 1;
  if (!drum_breath_fills()) return 0;
  return hat_ramp(breath_blown(breath), DRUM_FILL_FROM, DRUM_FILL_FULL);
}

static double kit_boost(void) {
  return 1 + KIT_BREATH_BOOST * drum_breath();
}

// The kit's kick, at the drum's velocity.
void play_kit_kick(uint64_t current_time) {
  if (!kit_plays_notes(c->drum_voice)) return;  // the Feet thump their own
  if (kit_only_pedals(c->drum_voice)) return;  // kit_pedal's
  int vel = (c->vel[ENDPOINT_DRUM] ? last_fb_vel : 90) * kit_boost();
  const DrumKit* kit = &KITS[c->drum_voice];
  kit_kick_ns = current_time;
  if (kit->kick_program == NO_PITCHED_KICK) {
    send_midi(MIDI_ON,
              kit->kick,
              vel * kit->kick_vel,
              CHANNEL_KICK);
  } else {
    // Retrigger cleanly if the last one is somehow still held.
    end_pitched_kick();
    send_midi(MIDI_ON,
              kit->kick,
              vel * kit->kick_vel,
              CHANNEL_PITCHED_KICK);
    pitched_kick_note = kit->kick;
    pitched_kick_off_at = current_time + kit->kick_gate_ms * 1000000LL;
  }
}

void arpeggiate_drum(int subbeat, uint64_t current_time) {
  if (!c->on[ENDPOINT_DRUM]) return;
  // The Feet play on their own grid, feet_tick, not the kit's.
  if (!kit_plays_notes(c->drum_voice)) return;
  if (kit_only_pedals(c->drum_voice)) return;

  double vel = (c->vel[ENDPOINT_DRUM] ? last_fb_vel : 90) * kit_boost();

  const DrumKit* kit = &KITS[c->drum_voice];

  if (downbeat(subbeat) && c->downbeat[ENDPOINT_DRUM]) {
    play_kit_kick(current_time);

    float snare_min = 65.0;
    float snare_max = 110.0;
    if (c->shortish[ENDPOINT_DRUM] && last_fb_vel > snare_min) {
      float snare_vel = vel * kit->snare_vel;
      if (last_fb_vel < snare_max) {
        snare_vel = ((last_fb_vel - snare_min) /
                     (snare_max - snare_min)) * snare_vel;
      }

      psend_midi(MIDI_ON,
                 kit->snare,
                 snare_vel,
                 ENDPOINT_DRUM);
    }
  }


  if (downbeat(subbeat) && c->upbeat_high[ENDPOINT_DRUM]) {
    psend_midi(MIDI_ON,
               kit->hihat,
               vel * 1.0 * kit->hihat_vel,
               ENDPOINT_DRUM);
  }


  // The hats between: those the keys leave out filled in by the breath.
  // Unless the pedals are playing them.
  if (pedals_have_the_beat()) return;
  double level = 0;
  if (upbeat(subbeat)) {
    level = drum_step_level(c->upbeat[ENDPOINT_DRUM]);
    if (c->upbeat[ENDPOINT_DRUM] &&
        !c->upbeat_high[ENDPOINT_DRUM] &&
	!c->doubled[ENDPOINT_DRUM] &&
	!c->pre_unique[ENDPOINT_DRUM]) {
      level *= 1.4;
    }
    level *= 0.88;
  } else if (preup(subbeat)) {
    level = 0.74 * drum_step_level(c->doubled[ENDPOINT_DRUM]);
  } else if (predown(subbeat)) {
    level = 0.88 * drum_step_level(c->pre_unique[ENDPOINT_DRUM]);
  }
  int hat_vel = (int)(vel * level * kit->hihat_vel);
  if (hat_vel > 0) {
    psend_midi(MIDI_ON,
               kit->hihat,
               hat_vel,
               ENDPOINT_DRUM);
    auto_hat_ns = current_time;
  }
}

// A hard hit on the DTX500's pedal 3 can set pedal 4 off too, barely, in the
// same moment.  On its kits pedal 4 cuts pedal 3 off, so that would leave
// nothing of the hit: a pedal 4 this soon after a pedal 3, and this much softer,
// isn't one.
#define CROSSTALK_MS 25
#define CROSSTALK_VEL 0.2
static uint64_t dtx_ride_ns;
static int dtx_ride_vel;

// A drum pedal on one of the DTX500's kits, on this layer: that pedal's sound,
// as hard as it's hit.
static void dtx_pedal(int layer, int note_in, int velocity) {
  const DrumKit* kit = &KITS[layer_kit(layer)];
  int drum = layer_channel(CHANNEL_DRUM, layer);
  if (velocity <= 0) return;
  uint64_t t = now();
  switch (note_in) {
  case MIDI_DRUM_IN_KICK:
    send_midi(MIDI_ON, kit->kick, velocity,
              layer_channel(CHANNEL_KICK, layer));
    break;
  case MIDI_DRUM_IN_SNARE:
    send_midi(MIDI_ON, MIDI_DRUM_OUT_RIM, velocity, drum);
    break;
  case MIDI_DRUM_IN_CRASH:
    dtx_ride_ns = t;
    dtx_ride_vel = velocity;
    send_midi(MIDI_ON, MIDI_DRUM_OUT_RIDE, velocity, drum);
    break;
  case MIDI_DRUM_IN_HIHAT:
    if (t - dtx_ride_ns < CROSSTALK_MS * 1000000ULL &&
        velocity < CROSSTALK_VEL * dtx_ride_vel) {
      break;
    }
    send_midi(MIDI_ON, kit->hihat, velocity, drum);
    break;
  }
}

// A drum pedal on one of fluidsynth's kits: its own sound, whenever it's
// hit, beat or no beat, and whether or not the pedals are choosing notes --
// the snare (pedal 1) the set's rim, the hihat (4) its closed hat, and the
// crash (3) its ride.  The kick (2) is the kit's kick, with DOWNBEAT on:
// count_drum_hit and arpeggiate_drum see to that.  At the pedal's velocity
// with VEL on, as the kick is, and harder the harder it's blown.  And not at
// all if it's `late_hat`, the pattern's own hat a little late.
//
// The DTX500's kits play every hit, each that's on; any other of fluidsynth's
// plays only as the first kit, since none has a key to add it with.
void kit_pedal(int note_in, int velocity, bool late_hat) {
  if (!c->on[ENDPOINT_DRUM]) return;
  for (int layer = 0; layer < MAX_VOICES; layer++) {
    if (kit_only_pedals(layer_kit(layer))) dtx_pedal(layer, note_in, velocity);
  }
  if (late_hat || !kit_plays_notes(c->drum_voice) ||
      kit_only_pedals(c->drum_voice)) {
    return;
  }
  const DrumKit* kit = &KITS[c->drum_voice];
  int note;
  float scale;
  if (note_in == MIDI_DRUM_IN_SNARE) {
    note = MIDI_DRUM_OUT_RIM;
    scale = kit->rim_vel;
  } else if (note_in == MIDI_DRUM_IN_HIHAT) {
    note = kit->hihat;
    scale = kit->hihat_vel;
  } else if (note_in == MIDI_DRUM_IN_CRASH) {
    note = MIDI_DRUM_OUT_RIDE;
    scale = kit->ride_vel;
  } else {
    return;
  }
  if (velocity <= 0) return;
  double vel = (c->vel[ENDPOINT_DRUM] ? velocity : 90) * kit_boost();
  psend_midi(MIDI_ON, note, (int)(vel * scale), ENDPOINT_DRUM);
}

// Called on each beat, before its notes are played, with the lock held.  For
// changes that have to land on a beat -- speech.h's -- to land on this one
// rather than just after it.
static void (*before_beat_hook)(void) = NULL;

void arpeggiate(int subbeat, uint64_t current_time, bool drone, bool running) {
  if (subbeat == 0 && running && before_beat_hook) before_beat_hook();
  arpeggiate_endpoint(ENDPOINT_FOOTBASS, subbeat, current_time, drone);
  arpeggiate_endpoint(ENDPOINT_FOOTBASS_2, subbeat, current_time, drone);
  arpeggiate_endpoint(ENDPOINT_FOOTBASS_3, subbeat, current_time, drone);
  if (running || c->shorter[ENDPOINT_DRUM]) {
    arpeggiate_drum(subbeat, current_time);
  }
  arpeggiate_endpoint(ENDPOINT_ARP, subbeat, current_time, drone);
}

uint64_t delta(uint64_t a, uint64_t b) {
  return a > b ? a - b : b - a;
}

uint64_t min(uint64_t a, uint64_t b) {
  return a < b ? a : b;
}

uint64_t best_match_hit(uint64_t target, uint64_t* hits, int hit_len) {
  uint64_t best_error = NS_PER_SEC;  // default to being way off
  for (int i = 0; i < hit_len; i++) {
    uint64_t error = delta(target, hits[i]);
    if (error < best_error) {
      best_error = error;
    }
  }
  return best_error;
}

float estimate_tempo_helper(uint64_t current_time, bool consider_high) {
  // Take a super naive approach: for each candidate tempo, consider
  // how much error that would imply for each recent hit we've seen,
  // and take the tempo with the lowest error.
  //
  // If the hit doesn't fit the pattern, don't give up, treat it as
  // an extra hit and ignore it.

  float best_bpm = -1;
  // something way high, in case we fail to find anything
  uint64_t best_error = NS_PER_SEC * 100L;

  int n_downbeats_to_consider = 4;

  for (float candidate_bpm = 70;
       candidate_bpm < 140;
       candidate_bpm += 0.25) {

    uint64_t whole_note_ns = (uint64_t)(60.0 * NS_PER_SEC / candidate_bpm);
    uint64_t candidate_error = 0;

    // Look for a kick or snare (or maybe anything) on every past downbeat
    for (int i = 0; i < n_downbeats_to_consider; i++) {
      uint64_t target = current_time - (i+1)*whole_note_ns;
      uint64_t error =
        min(best_match_hit(target, kick_times, KICK_TIMES_LENGTH),
            best_match_hit(target, snare_times, SNARE_TIMES_LENGTH));

      if (consider_high) {
	error = min(error,
		    best_match_hit(target, crash_times, CRASH_TIMES_LENGTH));
	error = min(error,
		    best_match_hit(target, hihat_times, HIHAT_TIMES_LENGTH));
      }

      candidate_error += error;
    }

    if (candidate_error < best_error) {
      best_error = candidate_error;
      best_bpm = candidate_bpm;
    }
  }

  if (best_bpm < 0) {
    printf("best_bpm = %.2f : not expected\n", best_bpm);
    return best_bpm;
  }

  uint64_t whole_beat = (uint64_t)(60.0 * NS_PER_SEC / best_bpm);

  // Allow error of up to 1/32 note on each of the downbeats.
  uint64_t max_allowed_error = (whole_beat * n_downbeats_to_consider) / 32;

  bool acceptable_error = best_error < max_allowed_error;

  if (!acceptable_error) {
    return -1;
  }

  return best_bpm;
}


void estimate_tempo(uint64_t current_time, int note_in) {
  uint64_t beat_was = current_beat_ns;
  current_beat_ns = 0;

  float best_bpm = estimate_tempo_helper(current_time, /*consider_high=*/ false);
  if (best_bpm < 0 && (allow_all_drums_downbeat || drum_chooses_notes)) {
    best_bpm = estimate_tempo_helper(current_time, /*consider_high=*/ true);
  }

  if (best_bpm <= 0) {
    // A pedal other than the kick that fits no tempo is a hit between the
    // beats, not the end of them: the beat the kick's keeping carries on,
    // and the Feet's taps and the Grid Hat with it.
    if (note_in != MIDI_DRUM_IN_KICK) current_beat_ns = beat_was;
    if (drum_chooses_notes) {
      arpeggiate(0, current_time, /*drone=*/false, /*running=*/false);
    }
    return;
  }

  // We have a tempo: best_bpm
  printf("Tempo selected: %f\n", best_bpm);
  
  uint64_t whole_beat = (uint64_t)(60.0 * NS_PER_SEC / best_bpm);
  current_beat_ns = whole_beat;

  arpeggiate(0, current_time, /*drone=*/false, /*running=*/true);
  last_downbeat_ns = current_time;

  next_ns[0] = current_time;
  for (int i = 1; i < N_SUBBEATS; i++) {
    next_ns[i] = next_ns[i-1] + (whole_beat)/72;
    if (i == (jig_time ? 60 : 50)) {
      next_duck_peak_ns = next_ns[i];
    } else if (i == (jig_time ? 30 : 20)) {
      next_duck_trough_ns = next_ns[i];
    } else if (i == N_SUBBEATS - 1) {
      next_downbeat_ns = next_ns[i];
    }
  }
}

void count_drum_hit(int note_in) {
  uint64_t current_time = now();

  // When drum_chooses_some_notes only pedals 1, 3, and 4 should
  // affect the most recent pedal; otherwise we want to use all
  // pedals.
  if (drum_chooses_notes ||
      (drum_chooses_some_notes && !speech_chooses_notes &&
       (note_in == MIDI_PEDAL_1 ||
	note_in == MIDI_PEDAL_3 ||
	note_in == MIDI_PEDAL_4))) {
    int prev_pedal = most_recent_drum_pedal;
    most_recent_drum_pedal = note_in;    

    if (current_time - most_recent_choosy_drum_ts <
	MIDI_DRUM_CHORD_INTERVAL_MAX_NS) {
      if ((prev_pedal == MIDI_PEDAL_1 && note_in == MIDI_PEDAL_2) ||
	  (prev_pedal == MIDI_PEDAL_2 && note_in == MIDI_PEDAL_1)) {
	most_recent_drum_pedal = MIDI_PEDAL_12;
      } else if ((prev_pedal == MIDI_PEDAL_1 && note_in == MIDI_PEDAL_3) ||
		 (prev_pedal == MIDI_PEDAL_3 && note_in == MIDI_PEDAL_1)) {
	most_recent_drum_pedal = MIDI_PEDAL_13;
      } else if ((prev_pedal == MIDI_PEDAL_2 && note_in == MIDI_PEDAL_3) ||
		 (prev_pedal == MIDI_PEDAL_3 && note_in == MIDI_PEDAL_2)) {
	most_recent_drum_pedal = MIDI_PEDAL_23;
      } else if ((prev_pedal == MIDI_PEDAL_2 && note_in == MIDI_PEDAL_4) ||
		 (prev_pedal == MIDI_PEDAL_4 && note_in == MIDI_PEDAL_2)) {
	most_recent_drum_pedal = MIDI_PEDAL_24;
      } else if ((prev_pedal == MIDI_PEDAL_3 && note_in == MIDI_PEDAL_4) ||
		 (prev_pedal == MIDI_PEDAL_4 && note_in == MIDI_PEDAL_3)) {
	most_recent_drum_pedal = MIDI_PEDAL_34;
      } else if ((prev_pedal == MIDI_PEDAL_4 && note_in == MIDI_PEDAL_1) ||
		 (prev_pedal == MIDI_PEDAL_1 && note_in == MIDI_PEDAL_4)) {
	most_recent_drum_pedal = MIDI_PEDAL_41;
      }
    }    
  
    update_drum_pedal_note();
    most_recent_choosy_drum_ts = current_time;
  }

  if (note_in == MIDI_DRUM_IN_KICK) {
    kick_times[kick_times_index] = current_time;
    estimate_tempo(current_time, note_in);
    kick_times_index = (kick_times_index+1) % KICK_TIMES_LENGTH;
    // With the kit playing the kick, every kick on the pedal is one, not
    // just those that start a beat: an extra kick between beats doesn't fit
    // the tempo, so starts no beat, and went unheard.
    if (c->on[ENDPOINT_DRUM] && c->downbeat[ENDPOINT_DRUM] &&
        kit_kick_ns != current_time) {
      play_kit_kick(current_time);
    }
  } else if (note_in == MIDI_DRUM_IN_SNARE) {
    snare_times[snare_times_index] = current_time;
    estimate_tempo(current_time, note_in);
    snare_times_index = (snare_times_index+1) % SNARE_TIMES_LENGTH;
  } else if (note_in == MIDI_DRUM_IN_CRASH) {
    crash_times[crash_times_index] = current_time;
    estimate_tempo(current_time, note_in);
    crash_times_index = (crash_times_index+1) % CRASH_TIMES_LENGTH;
  } else if (note_in == MIDI_DRUM_IN_HIHAT) {
    hihat_times[hihat_times_index] = current_time;
    estimate_tempo(current_time, note_in);
    hihat_times_index = (hihat_times_index+1) % HIHAT_TIMES_LENGTH;
  }
}

// A spoken Nashville number, 1-7, while speech is choosing: that degree
// of the major scale on the root, with the chord the major key puts there --
// I ii iii IV V vi vii-diminished.  Always the major key, whatever the arrow
// keys say, the way a number chart reads; the arrows still steer what the
// whistle snaps to.
static const int NASHVILLE_DEGREE[7] = {0, 2, 4, 5, 7, 9, 11};
static const int NASHVILLE_QUALITY[7] = {
  CHORD_MAJOR, CHORD_MINOR, CHORD_MINOR, CHORD_MAJOR, CHORD_MAJOR,
  CHORD_MINOR, CHORD_DIM,
};

void nashville_leads(int number, uint64_t due);
static void lead_now(int number, uint64_t until);
static uint64_t lead_beat_ns(uint64_t t);

void nashville_picks_chord(int number) {
  if (!speech_chooses_notes || number < 1 || number > 7) return;
  // Made before the voice-led drones have set off -- a beat come a little
  // early, or no beat to wait for -- they glide there anyway: to where
  // they'd have got to, or over half a beat from now.
  if (led_pending_number != number) {
    uint64_t t = now();
    bool scheduled = led_scheduled_number == number &&
                     led_scheduled_end > t;
    lead_now(number, scheduled ? led_scheduled_end
                               : t + lead_beat_ns(t) / 2);
  }
  if (led_scheduled_number == number) led_scheduled_number = 0;

  // What update_drum_pedal_note does with a pedal's note, minus the pedal.
  int note = to_root(root_note + NASHVILLE_DEGREE[number - 1]);
  last_drum_pedal_note = current_drum_pedal_note;
  prev_chord_note = chord_note;
  prev_chord_type = chord_type;
  chord_type = NASHVILLE_QUALITY[number - 1];
  chord_note = note;
  current_drum_pedal_note = note;
  update_bass(/*force_refresh=*/false);
  if (led_pending_number == number) led_pending_number = 0;
}

// Play in another key: the root the bass lines and drones are built on.
// When the drum or a voice has picked a chord, that chord moves
// with the key -- the IV stays the IV -- or everything built on it would stay
// in the old key until the next chord was picked.
void change_key(int pitch_class) {
  int shift = to_root(pitch_class) - root_note;
  current_drum_pedal_note = to_root(current_drum_pedal_note + shift);
  last_drum_pedal_note = to_root(last_drum_pedal_note + shift);
  chord_note = to_root(chord_note + shift);
  prev_chord_note = to_root(prev_chord_note + shift);
  root_note = to_root(pitch_class);
  fifth_note = to_root(root_note + 7);
  update_bass(/*force_refresh=*/false);
}

// The notes of the chord a chord drone plays on note_out: the root, the third
// when the feet or a voice have said which, and the fifth.  `type` is the
// chord's CHORD_*, when they have.  Returns how many.
int drone_chord_notes(int note_out, int type, int endpoint, int* out) {
  int n = 0;
  out[n++] = to_root(note_out);
  if (// chord_type isn't defined when reading notes from piano
      (drum_chooses_notes || drum_chooses_some_notes) &&
      // need to turn on thirds
      c->shortish[endpoint]) {
    out[n++] = to_root(note_out + (type == CHORD_MAJOR ? 4 : 3));
  }

  int fifth = note_out + 7;
  if (// chord_type isn't defined when reading notes from piano
      (drum_chooses_notes || drum_chooses_some_notes) &&
      type == CHORD_DIM) {
    fifth -= 1;
  }
  out[n++] = to_root(fifth);
  return n;
}

void send_chord(int note_out, int vel, int endpoint) {
  int notes[MAX_LED_NOTES];
  int n = drone_chord_notes(note_out, chord_type, endpoint, notes);
  for (int i = 0; i < n; i++) psend_midi(MIDI_ON, notes[i], vel, endpoint);
}

// How far a voicing is from the one before it: how far each note would have
// to move to reach the nearest note of the other, both ways, plus a pull back
// towards the drones' usual octave so a long run of chords can't wander off
// the keyboard, and against a voicing spreading past an octave.
static double voicing_cost(const int* now, int n, const int* was, int m) {
  double cost = 0;
  for (int i = 0; i < n; i++) {
    int best = 99;
    for (int j = 0; j < m; j++) {
      if (abs(now[i] - was[j]) < best) best = abs(now[i] - was[j]);
    }
    cost += best;
  }
  for (int j = 0; j < m; j++) {
    int best = 99;
    for (int i = 0; i < n; i++) {
      if (abs(now[i] - was[j]) < best) best = abs(now[i] - was[j]);
    }
    cost += best;
  }
  int lo = now[0], hi = now[0], sum = 0;
  for (int i = 0; i < n; i++) {
    if (now[i] < lo) lo = now[i];
    if (now[i] > hi) hi = now[i];
    sum += now[i];
  }
  cost += 0.5 * fabs((double)sum / n - 29.5);  // the middle of to_root's 24-35
  if (hi - lo > 12) cost += 2 * (hi - lo - 12);
  return cost;
}

// Strike or let go of a slot's note, straight, with no bend.
static void led_strike(int endpoint, int slot, int note, int vel) {
  int channel = led_channel(endpoint, slot);
  if (led_bend[endpoint][slot] != 0) voice_bend(channel, 0);
  led_bend[endpoint][slot] = 0;
  led_glide_end[endpoint][slot] = 0;
  send_note_to_voices(MIDI_ON, note, vel, vel, endpoint, channel);
  led_keys[endpoint][slot] = note;
}

static void led_release(int endpoint, int slot) {
  if (led_keys[endpoint][slot] == -1) return;
  send_note_to_voices(MIDI_OFF, led_keys[endpoint][slot], 0, 0, endpoint,
                      led_channel(endpoint, slot));
  led_keys[endpoint][slot] = -1;
}

// Play these notes on a drone the way a pianist would move between chords:
// each voice to the nearest note of the new chord, in whichever octave that
// is, and the notes the two chords share held rather than struck again.  The
// same chord again is struck again, as it would be without voice leading.
//
// With glide_until in the future, the voices that move glide there by then
// instead of being struck again -- the Mac's, and only within a bend's
// reach.  Otherwise they move at once.
void voice_lead(int endpoint, const int* want, int n, int vel,
                uint64_t glide_until) {
  int* slot_note = led_notes[endpoint];
  int was[MAX_LED_NOTES];
  int m = 0;
  for (int k = 0; k < MAX_LED_NOTES; k++) {
    if (slot_note[k] != -1) was[m++] = slot_note[k];
  }

  int best[MAX_LED_NOTES];
  if (m == 0) {
    // Nothing to lead from: whatever was sounding goes, and the chord comes
    // in where it would without voice leading.
    drone_endpoint_off(endpoint);
    for (int i = 0; i < n; i++) {
      led_strike(endpoint, i, want[i], vel);
      slot_note[i] = want[i];
    }
    return;
  }

  // Every note in the octave it's in, or one either side: 3^n voicings.
  double best_cost = 1e9;
  int combos = 1;
  for (int i = 0; i < n; i++) combos *= 3;
  for (int combo = 0; combo < combos; combo++) {
    int now_notes[MAX_LED_NOTES];
    int k = combo;
    bool ok = true;
    for (int i = 0; i < n; i++) {
      now_notes[i] = want[i] + 12 * (k % 3 - 1);
      k /= 3;
      if (now_notes[i] < 17 || now_notes[i] > 47) ok = false;
      for (int j = 0; j < i; j++) if (now_notes[j] == now_notes[i]) ok = false;
    }
    if (!ok) continue;
    double cost = voicing_cost(now_notes, n, was, m);
    if (cost < best_cost) {
      best_cost = cost;
      memcpy(best, now_notes, sizeof(int) * n);
    }
  }

  // The same chord again: strike it again.
  bool same = n == m;
  for (int i = 0; i < n && same; i++) {
    bool found = false;
    for (int j = 0; j < m; j++) if (was[j] == best[i]) found = true;
    same = found;
  }
  if (same) {
    for (int k = 0; k < MAX_LED_NOTES; k++) {
      if (slot_note[k] == -1) continue;
      led_release(endpoint, k);
      led_strike(endpoint, k, slot_note[k], vel);
    }
    return;
  }

  // Which slot each new note goes to: the one that has least far to move,
  // with an empty slot only for a note none of the sounding ones should go
  // to.  Every way of putting n notes in the slots: at most 3! of them.
  int assign[MAX_LED_NOTES], best_assign[MAX_LED_NOTES];
  int least = 1 << 30;
  for (int a = 0; a < MAX_LED_NOTES * MAX_LED_NOTES * MAX_LED_NOTES; a++) {
    int x = a;
    bool ok = true;
    int cost = 0;
    for (int i = 0; i < MAX_LED_NOTES; i++) {
      assign[i] = x % MAX_LED_NOTES;
      x /= MAX_LED_NOTES;
    }
    for (int i = 0; i < n && ok; i++) {
      for (int j = 0; j < i; j++) if (assign[j] == assign[i]) ok = false;
      int from = slot_note[assign[i]];
      cost += from == -1 ? 50 : abs(best[i] - from);
    }
    if (ok && cost < least) {
      least = cost;
      memcpy(best_assign, assign, sizeof(assign));
    }
  }

  uint64_t t = now();
  bool glide = glide_until > t;
  int target[MAX_LED_NOTES] = {-1, -1, -1};
  for (int i = 0; i < n; i++) target[best_assign[i]] = best[i];
  for (int k = 0; k < MAX_LED_NOTES; k++) {
    if (target[k] == slot_note[k]) continue;  // held, or already heading there
    if (target[k] == -1) {
      led_release(endpoint, k);
      led_bend[endpoint][k] = 0;
      led_glide_end[endpoint][k] = 0;
    } else if (slot_note[k] != -1 && glide &&
               abs(target[k] - led_keys[endpoint][k]) <= VOICE_BEND_RANGE) {
      led_bend_from[endpoint][k] = led_bend[endpoint][k];
      led_bend_to[endpoint][k] = target[k] - led_keys[endpoint][k];
      led_glide_start[endpoint][k] = t;
      led_glide_end[endpoint][k] = glide_until;
    } else {
      led_release(endpoint, k);
      led_strike(endpoint, k, target[k], vel);
    }
    slot_note[k] = target[k];
  }
}

// Move the gliding voices along.  Every tick.
void advance_glides(void) {
  uint64_t t = 0;
  for (int endpoint = 0; endpoint < N_ENDPOINTS; endpoint++) {
    for (int k = 0; k < MAX_LED_NOTES; k++) {
      uint64_t end = led_glide_end[endpoint][k];
      if (end == 0) continue;
      if (t == 0) t = now();
      uint64_t start = led_glide_start[endpoint][k];
      double x = t >= end ? 1 : (double)(t - start) / (double)(end - start);
      double bend = led_bend_from[endpoint][k] +
        (led_bend_to[endpoint][k] - led_bend_from[endpoint][k]) * x;
      if (fabs(bend - led_bend[endpoint][k]) > 0.005 || x >= 1) {
        voice_bend(led_channel(endpoint, k), bend);
        led_bend[endpoint][k] = bend;
      }
      if (x >= 1) led_glide_end[endpoint][k] = 0;
    }
  }
}

void update_bass(bool force_refresh) {
  int bass_out = active_note();
  int chord_out = active_chord();

  bool note_changed = bass_out != last_update_bass_note;

  uint64_t current_time = now();
  if (current_time - last_downbeat_ns > NS_PER_SEC && note_changed) {
    arpeggiate(0, current_time, /*drone=*/true, /*running=*/false);
  }

  last_update_bass_note = bass_out;

  for (int endpoint = 0; endpoint < N_ENDPOINTS; endpoint++) {
    if (!holds_bass_note(endpoint)) continue;
    int note_out = c->chord[endpoint] ? chord_out : bass_out;
    int type = chord_type;
    bool led = is_drone(endpoint) && voice_lead_on;
    if (led && led_pending_number && speech_chooses_notes) {
      // Already on their way to a spoken chord that hasn't been made yet:
      // that's theirs, and a breath or Pulse striking them again mustn't pull
      // them back to the old one.
      note_out = to_root(root_note + NASHVILLE_DEGREE[led_pending_number - 1]);
      type = NASHVILLE_QUALITY[led_pending_number - 1];
    }

    if (!c->on[endpoint]) continue;
    if (is_breath_percussion(c->voices[endpoint])) continue;
    if (current_note[endpoint] == note_out &&
        !(drum_chooses_notes && c->shorter[endpoint])) continue;
    if (endpoint == ENDPOINT_JAWHARP &&
	(breath < 3 && !c->ducked[endpoint] && !jawharp_blown())) continue;
    if (endpoint != ENDPOINT_JAWHARP && !note_changed && !force_refresh) {
      continue;
    }

    int vel = MIDI_MAX;
    if (is_drone(endpoint)) {
      vel = c->chord[endpoint] ? DRONE_CHORD_VELOCITY : DRONE_BASS_VELOCITY;
    }

    if (led) {
      int want[MAX_LED_NOTES] = {note_out};
      int n = c->chord[endpoint]
        ? drone_chord_notes(note_out, type, endpoint, want) : 1;
      voice_lead(endpoint, want, n, vel, /*glide_until=*/0);
    } else {
      // SHORTER has the pedals strike the same note again.
      bool again = current_note[endpoint] == note_out;
      drone_endpoint_off(endpoint);
      if (endpoint == ENDPOINT_JAWHARP && jawharp_blown()) {
        psend_midi(MIDI_CC, CC_TONGUED,
                   blown_tongued || again ? MIDI_MAX : 0, endpoint);
      }
      if (c->chord[endpoint]) {
        send_chord(note_out, vel, endpoint);
      } else {
        psend_midi(MIDI_ON, note_out, vel, endpoint);
      }
    }
    current_note[endpoint] = note_out;
  }
}

// A spoken number has been heard, to be made on the beat at `due`: the
// drones with VOICE LEAD on glide to its chord over the half beat before
// that, each voice from its note to the new chord's (voice_lead), so they
// arrive as the chord is made -- the beat the pedals', or 116 BPM's.  Until
// then they stay on the old chord with everything else.  Heard too late for
// that, they glide from now to the beat; with no beat to wait for (`due` 0,
// or gone), over half a beat from now.  Only drones that are sounding; the
// rest pick the chord up when it's made, as everything else does.
static uint64_t lead_beat_ns(uint64_t t) {
  return current_beat_ns > 0 && t - last_downbeat_ns < 3 * current_beat_ns / 2
    ? current_beat_ns : 60 * NS_PER_SEC / 116;
}

// Start the voice-led drones gliding to this number's chord, to get there by
// `until`.
static void lead_now(int number, uint64_t until) {
  led_pending_number = number;
  int note = to_root(root_note + NASHVILLE_DEGREE[number - 1]);
  int type = NASHVILLE_QUALITY[number - 1];
  for (int endpoint = 0; endpoint < N_ENDPOINTS; endpoint++) {
    if (!is_drone(endpoint) || !voice_lead_on || !c->on[endpoint]) continue;
    if (is_breath_percussion(c->voices[endpoint])) continue;
    if (current_note[endpoint] == -1 || current_note[endpoint] == note) {
      continue;
    }
    int want[MAX_LED_NOTES] = {note};
    int n = c->chord[endpoint]
      ? drone_chord_notes(note, type, endpoint, want) : 1;
    voice_lead(endpoint, want, n,
               c->chord[endpoint] ? DRONE_CHORD_VELOCITY
                                  : DRONE_BASS_VELOCITY, until);
    current_note[endpoint] = note;
  }
}

void nashville_leads(int number, uint64_t due) {
  if (!speech_chooses_notes || number < 1 || number > 7) return;
  uint64_t t = now();
  uint64_t half = lead_beat_ns(t) / 2;
  if (due <= t) {
    led_scheduled_number = 0;
    lead_now(number, t + half);
  } else if (due - half <= t) {
    led_scheduled_number = 0;
    lead_now(number, due);
  } else if (led_pending_number != number) {
    led_scheduled_number = number;
    led_scheduled_start = due - half;
    led_scheduled_end = due;
  }
}

// Start a waiting glide when its time comes.  Every tick.
void advance_lead_schedule(void) {
  if (!led_scheduled_number || now() < led_scheduled_start) return;
  int number = led_scheduled_number;
  led_scheduled_number = 0;
  lead_now(number, led_scheduled_end);
}

// A piano key, `struck` this hard, to an endpoint that would play it at
// `velocity`.  Note offs always go through: DIG IN may have been switched on
// since the note was struck.
static void piano_to_endpoint(unsigned int mode, int note, int struck,
                              int velocity, int endpoint) {
  if (mode == MIDI_ON) {
    double level = dig_in_level(endpoint, struck);
    if (level == 0) return;
    velocity = dig_in_velocity(velocity, level);
  }
  psend_midi(mode, note, velocity, endpoint);
}

void handle_piano(unsigned int mode, unsigned int note_in, unsigned int val) {
  if (note_in > MIDI_MAX) {
    return;
  }

  piano_notes[note_in] = (mode == MIDI_ON);

  unsigned int max_bass = 50;
  bool is_bass = note_in < max_bass;

  // When lifting a finger off, fall back to the lowest finger that is still down.
  if (is_bass) {
    int root_candidate_note_in = -1;
    if (mode == MIDI_ON) {
      root_candidate_note_in = note_in;
    } else {
      for (int i = 0; i < max_bass; i++) {
        if (piano_notes[i]) {
          root_candidate_note_in = i;
          break;
        }
      }
    }
    if (root_candidate_note_in != -1) {
      int new_root = to_root(root_candidate_note_in);
      if (mode == MIDI_ON) {
        blown_velocity = val;
        blown_tongued = true;
        for (int i = 0; i < max_bass; i++) {
          if (piano_notes[i] && i != note_in) blown_tongued = false;
        }
        // The same note again, which is nothing to anything else.
        if (new_root == root_note && blown_tongued && jawharp_blown() &&
            c->on[ENDPOINT_JAWHARP] && !c->ducked[ENDPOINT_JAWHARP]) {
          drone_endpoint_off(ENDPOINT_JAWHARP);
          update_bass(/*force_refresh=*/false);
        }
      }
      if (new_root != root_note) {
        root_note = new_root;
        fifth_note = to_root(new_root + 7);
        update_bass(/*force_refresh=*/false);
      }
      blown_velocity = 0;
      blown_tongued = false;
    }
  }

  // The Wind's keys are the Wind's alone.
  if (wind_on && note_in >= WIND_KEY_LO) {
    wind_key_played(mode, note_in, val);
    return;
  }

  if (c->on[ENDPOINT_FLEX]) {
    piano_to_endpoint(mode, note_in, val, MIDI_MAX, ENDPOINT_FLEX);
  }
  if (c->on[ENDPOINT_LOW] && is_bass) {
    piano_to_endpoint(mode, note_in, val, c->vel[ENDPOINT_LOW] ? val : 75,
                      ENDPOINT_LOW);
  }
  if (c->on[ENDPOINT_HI] && !is_bass) {
    piano_to_endpoint(mode, note_in, val, c->vel[ENDPOINT_HI] ? val : 75,
                      ENDPOINT_HI);
  }
  if (c->on[ENDPOINT_OVERLAY]) {
    piano_to_endpoint(mode, note_in, val, c->vel[ENDPOINT_OVERLAY] ? val : 75,
                      ENDPOINT_OVERLAY);
  }
  if (c->on[ENDPOINT_KEYBOARD]) {
    piano_to_endpoint(mode, note_in, val, c->vel[ENDPOINT_KEYBOARD] ? val : 75,
                      ENDPOINT_KEYBOARD);
  }
}

// The Wind on or off.  Coming on, it takes its keys from whatever had them:
// any that are down stop sounding there.  They don't start on the Wind, and
// going off, the ones that are down don't start anywhere else: a key plays
// what it was struck as.  And it takes the breath, and gives it back.
void set_breath(int val);
void toggle_wind(void) {
  wind_on = !wind_on;
  n_wind_held = 0;
  if (wind_on) {
    static const int theirs[] = {ENDPOINT_FLEX, ENDPOINT_HI,
                                 ENDPOINT_OVERLAY, ENDPOINT_KEYBOARD};
    for (int note = WIND_KEY_LO; note <= MIDI_MAX; note++) {
      if (!piano_notes[note]) continue;
      for (int i = 0; i < 4; i++) {
        if (c->on[theirs[i]]) psend_midi(MIDI_OFF, note, 0, theirs[i]);
      }
    }
  }
  if (breath_heard) set_breath(wind_on ? 0 : breath_raw);
  update_wind();
}

void full_reset() {
  voices_reset();
  all_notes_off();
}

void toggle_air_locked() {
  c->air_lockeds[c->selected_endpoint] = !c->air_lockeds[c->selected_endpoint];
  c->locked_airs[c->selected_endpoint] = air;
}

void toggle_follows_air() {
  c->follows_air[c->selected_endpoint] = !c->follows_air[c->selected_endpoint];
  psend_midi(MIDI_CC, CC_11,
	     c->follows_air[c->selected_endpoint] ? 0 : MIDI_MAX,
	     c->selected_endpoint);
}

void toggle_ducked() {
  c->ducked[c->selected_endpoint] = !c->ducked[c->selected_endpoint];
  if (c->selected_endpoint == ENDPOINT_FLEX) {
    psend_midi(MIDI_CC, CC_11,
               c->ducked[c->selected_endpoint] ? 0 : MIDI_MAX,
               c->selected_endpoint);
  } else {
    send_expression(c->selected_endpoint);
  }
  reload_voice_setting(c);
  update_bass(/*force_refresh=*/true);
}

void toggle_endpoint(int endpoint) {
  c->selected_endpoint = endpoint;
  endpoint_notes_off(c->selected_endpoint);
  c->on[c->selected_endpoint] = !c->on[c->selected_endpoint];

  if (holds_bass_note(endpoint)) {
    if (c->on[endpoint]) {
      update_bass(/*force_refresh=*/true);
    } else {
      drone_endpoint_off(endpoint);
    }
  }
  update_breath_fx();  // the Breath Gate's percussion comes and goes with it
}

// Whether the voice key being pressed has shift with it (keypad.h's
// strike_key_locked), and so adds its voice or kit to those that are on, or
// takes it back off, rather than replacing them.
static bool voice_key_adds;

// Add a kit to the ones that are on, or take it off if it's one of them.
static void toggle_extra_kit(int kit) {
  if (c->drum_voice == KIT_NONE) {
    select_drum_kit(kit);
    return;
  }
  int* extra = c->extra_kits;
  if (c->drum_voice == kit) {
    // The next takes its place, on the drum's own channel.
    int rest[MAX_VOICES - 1];
    memcpy(rest, extra, sizeof(rest));
    int next = KIT_NONE;
    for (int i = 0; i < MAX_VOICES - 1 && next == KIT_NONE; i++) {
      next = rest[i];
      rest[i] = KIT_NONE;
    }
    select_drum_kit(next);
    memcpy(extra, rest, sizeof(rest));
    return;
  }
  int spare = -1;
  for (int i = MAX_VOICES - 2; i >= 0; i--) {
    if (extra[i] == kit) {
      extra[i] = KIT_NONE;
      return;
    }
    if (extra[i] == KIT_NONE) spare = i;
  }
  if (spare < 0) {
    printf("already %d kits on; not adding another\n", MAX_VOICES);
    return;
  }
  extra[spare] = kit;
  if (kit_plays_notes(kit) || kit_has_samples(kit)) {
    choose_voice(layer_channel(CHANNEL_DRUM, spare + 1), kit_bank(kit),
                 KITS[kit].program);
    if (kit_trim_hook) {
      kit_trim_hook(layer_channel(CHANNEL_DRUM, spare + 1), kit_trim_db(kit));
    }
  }
}

// A kit's key: that kit alone, or if it already is, no kit at all.  With shift
// it's added to the ones that are on.
void pick_drum_kit(int kit) {
  if (voice_key_adds) {
    toggle_extra_kit(kit);
    return;
  }
  bool alone = c->drum_voice == kit;
  for (int i = 0; i < MAX_VOICES - 1; i++) {
    if (c->extra_kits[i] != KIT_NONE) alone = false;
  }
  select_drum_kit(alone ? KIT_NONE : kit);
}

// A key that changes how a held note is played -- OCT, CHORD -- cuts the
// note off, and the endpoints that hold one, the jaw harp and the drones,
// have to strike it again: they only strike a note they don't think is
// sounding, so they'd otherwise stay silent until the chord changed.
static void restrike_held_note(int endpoint) {
  if (!holds_bass_note(endpoint)) return;
  drone_endpoint_off(endpoint);
  update_bass(/*force_refresh=*/true);
}

// Add a voice to the ones the selected endpoint's playing, or take it off if
// it's one of them -- but never the last.
static void toggle_extra_voice(int voice) {
  int endpoint = c->selected_endpoint;
  int* extra = c->extra_voices[endpoint];
  if (c->voices[endpoint] == voice) {
    int next = 0;
    while (next < MAX_VOICES - 1 && extra[next] == NO_VOICE) next++;
    if (next == MAX_VOICES - 1) return;
    // The next takes its place, on the endpoint's own channel, so what's
    // sounding has to stop: its note offs would go to the wrong one.
    if (holds_bass_note(endpoint)) drone_endpoint_off(endpoint);
    endpoint_notes_off(endpoint);
    c->voices[endpoint] = extra[next];
    extra[next] = NO_VOICE;
    reload_layer(c, 0);
    restrike_held_note(endpoint);
    return;
  }
  int spare = -1;
  for (int i = MAX_VOICES - 2; i >= 0; i--) {
    if (extra[i] == voice) {
      extra[i] = NO_VOICE;
      send_midi(MIDI_CC, 123, 0, layer_channel(endpoint, i + 1));
      return;
    }
    if (extra[i] == NO_VOICE) spare = i;
  }
  if (spare < 0) {
    printf("already %d voices on; not adding another\n", MAX_VOICES);
    return;
  }
  // What's sounding carries on, and the new voice comes in on the next note --
  // but for a note that's held, which it has to be struck for.
  extra[spare] = voice;
  reload_layer(c, spare + 1);
  restrike_held_note(endpoint);
}

// A voice's key: that voice alone, or with shift, as well.
static void pick_voice(int voice) {
  if (!voice_key_adds) {
    select_voice(c, voice);
    return;
  }
  toggle_extra_voice(voice);
  if (c->selected_endpoint == ENDPOINT_JAWHARP) {
    send_expression(ENDPOINT_JAWHARP);  // as select_voice does
  }
}

void handle_keypad(unsigned int mode, unsigned char note_in, unsigned int val) {
  if (mode != MIDI_ON) return;

  printf("recv: %c\n", note_in);

  if (c->selected_endpoint == ENDPOINT_DRUM) {
    switch (note_in) {
    case 'A': pick_drum_kit(KIT_DTX_61); return;
    case 'S': if (feet_hook) pick_drum_kit(KIT_FEET); return;
    case 'D': if (feet_hook) pick_drum_kit(KIT_STOMPY_FEET); return;
    case 'F': pick_drum_kit(KIT_DTX_62); return;
    case 'G': pick_drum_kit(KIT_DTX_63); return;
    case 'H': c->drum_grid_hat = !c->drum_grid_hat; return;
    case 'M':
      c->drum_breath_hard = !c->drum_breath_hard;
      update_breath_fx();  // kit_gain
      return;
    case 'Z': pick_drum_kit(KIT_DTX_64); return;
    case 'X': pick_drum_kit(KIT_DTX_65); return;
    case 'C': pick_drum_kit(KIT_DTX_66); return;
    case 'V': pick_drum_kit(KIT_DTX_68); return;
    case 'B': pick_drum_kit(KIT_DTX_69); return;
    case 'N': pick_drum_kit(KIT_DTX_70); return;
    // The drum has no use for DOWN BEAT's and VEL's keys, which it always
    // has on, or for UP HIGH's, CLIPPED's and SHORTER's, which it never
    // does: they're for kits.
    case 'J': if (feet_samples) pick_drum_kit(KIT_CLAPS); return;
    case 'L': if (feet_samples) pick_drum_kit(KIT_SPOONS); return;
    case ';': case '\'': case '.': return;
    }
  }

  // With a drone selected the voice keys pick from its own short list of
  // pads instead -- see DRONE_VOICES.  Keys without one do nothing, for the
  // same reason as with the drum: falling through would put a voice on the
  // drone that isn't on the keyboard.
  if (c->selected_endpoint == ENDPOINT_BREATH) {
    int index = breath_voice_for_note(note_in);
    if (index >= 0) {
      toggle_breath_layer(BREATH_VOICES[index].layer);
      return;
    }
  }
  // The jaw harp's voice keys are its own too -- see JAWHARP_VOICES.  Those
  // without one do nothing, rather than pick a voice that isn't on them.
  if (c->selected_endpoint == ENDPOINT_JAWHARP) {
    int index = jawharp_voice_for_note(note_in);
    if (index >= 0) {
      pick_voice(JAWHARP_VOICES[index].program);
      return;
    }
    if (is_voice_key(note_in)) return;
  }
  if (is_drone(c->selected_endpoint)) {
    int index = drone_voice_for(c->selected_endpoint, note_in);
    if (index >= 0) {
      pick_voice(DRONE_VOICES[index].program);
      return;
    }
    if (is_voice_key(note_in)) return;
  }
  // The Keyboard has only some of the usual voices, and its other voice keys
  // do nothing.
  if (c->selected_endpoint == ENDPOINT_KEYBOARD && is_voice_key(note_in) &&
      !keyboard_has_voice_key(note_in)) {
    return;
  }

  switch (note_in) {
  case ESCAPE:
    full_reset();
    return;
  case F1:
    clear_endpoint();
    return;
  case F2:
    c->talkbox[c->selected_endpoint] = !c->talkbox[c->selected_endpoint];
    update_breath_fx();  // the talkbox, and the Breath Gate's own
    return;
  case '-':
    c->volume_deltas[c->selected_endpoint] -= 5;
    reload_voice_setting(c);
    update_breath_fx();  // and the Breath Gate's own sounds
    return;
  case '=': // +
    c->volume_deltas[c->selected_endpoint] += 5;
    reload_voice_setting(c);
    update_breath_fx();  // and the Breath Gate's own sounds
    return;
  case KEY_SELECT_DRUM:
    c->selected_endpoint = ENDPOINT_DRUM;
    return;
  case TAB:
    toggle_endpoint(ENDPOINT_DRUM);
    return;
  case KEY_SELECT_JAWHARP:
    c->selected_endpoint = ENDPOINT_JAWHARP;
    return;
  case 'Q':
    toggle_endpoint(ENDPOINT_JAWHARP);
    return;
  case KEY_SELECT_FOOTBASS:
    c->selected_endpoint = ENDPOINT_FOOTBASS;
    return;
  case 'W':
    toggle_endpoint(ENDPOINT_FOOTBASS);
    update_bass(/*force_refresh=*/true);
    return;
  case KEY_SELECT_ARP:
    c->selected_endpoint = ENDPOINT_ARP;
    return;
  case 'E':
    toggle_endpoint(ENDPOINT_ARP);
    update_bass(/*force_refresh=*/true);
    return;
  // The extra foot basses, on the 2 and 3 keys.
  case KEY_SELECT_FOOTBASS_2:
    c->selected_endpoint = ENDPOINT_FOOTBASS_2;
    return;
  case KEY_FOOTBASS_2:
    toggle_endpoint(ENDPOINT_FOOTBASS_2);
    update_bass(/*force_refresh=*/true);
    return;
  case KEY_SELECT_FOOTBASS_3:
    c->selected_endpoint = ENDPOINT_FOOTBASS_3;
    return;
  case KEY_FOOTBASS_3:
    toggle_endpoint(ENDPOINT_FOOTBASS_3);
    update_bass(/*force_refresh=*/true);
    return;
  case KEY_SELECT_FLEX:
    c->selected_endpoint = ENDPOINT_FLEX;
    return;
  case 'R':
    toggle_endpoint(ENDPOINT_FLEX);
    return;
  case KEY_SELECT_LOW:
    c->selected_endpoint = ENDPOINT_LOW;
    return;
  case 'T':
    toggle_endpoint(ENDPOINT_LOW);
    return;
  case KEY_SELECT_HI:
    c->selected_endpoint = ENDPOINT_HI;
    return;
  case 'Y':
    toggle_endpoint(ENDPOINT_HI);
    return;
  case KEY_SELECT_OVERLAY:
    c->selected_endpoint = ENDPOINT_OVERLAY;
    return;
  case 'U':
    toggle_endpoint(ENDPOINT_OVERLAY);
    return;
  case KEY_SELECT_DRONE_BASS:
    c->selected_endpoint = ENDPOINT_DRONE_BASS;
    return;
  case 'I':
    toggle_endpoint(ENDPOINT_DRONE_BASS);
    return;
  case KEY_SELECT_DRONE_CHORD:
    c->selected_endpoint = ENDPOINT_DRONE_CHORD;
    return;
  case 'O':
    toggle_endpoint(ENDPOINT_DRONE_CHORD);
    return;
  // The second drones, on the 8 and 9 keys.
  case KEY_SELECT_DRONE_BASS_2:
    c->selected_endpoint = ENDPOINT_DRONE_BASS_2;
    return;
  case KEY_DRONE_BASS_2:
    toggle_endpoint(ENDPOINT_DRONE_BASS_2);
    return;
  case KEY_SELECT_DRONE_CHORD_2:
    c->selected_endpoint = ENDPOINT_DRONE_CHORD_2;
    return;
  case KEY_DRONE_CHORD_2:
    toggle_endpoint(ENDPOINT_DRONE_CHORD_2);
    return;

  case 'J':
    c->downbeat[c->selected_endpoint] = !c->downbeat[c->selected_endpoint];
    return;
  case 'K':
    c->upbeat[c->selected_endpoint] = !c->upbeat[c->selected_endpoint];
    return;
  case 'P':
    c->doubled[c->selected_endpoint] = !c->doubled[c->selected_endpoint];
    return;
  case '[':
    c->pre_unique[c->selected_endpoint] = !c->pre_unique[c->selected_endpoint];
    return;
  case ']':
    endpoint_notes_off(c->selected_endpoint);
    c->octave_deltas[c->selected_endpoint]++;
    restrike_held_note(c->selected_endpoint);
    return;
  case '\\':
    endpoint_notes_off(c->selected_endpoint);
    c->octave_deltas[c->selected_endpoint]--;
    restrike_held_note(c->selected_endpoint);
    return;
  case 'L':
    c->upbeat_high[c->selected_endpoint] = !c->upbeat_high[c->selected_endpoint];
    return;
  case ';':
    c->shortish[c->selected_endpoint] = !c->shortish[c->selected_endpoint];
    return;
  case '\'':
    c->shorter[c->selected_endpoint] = !c->shorter[c->selected_endpoint];
    return;
  case ',':
    c->chord[c->selected_endpoint] = !c->chord[c->selected_endpoint];
    endpoint_notes_off(c->selected_endpoint);
    restrike_held_note(c->selected_endpoint);
    return;
  case '.':
    c->vel[c->selected_endpoint] = !c->vel[c->selected_endpoint];
    return;
  case VOICE_LEAD_TOGGLE:
    voice_lead_on = !voice_lead_on;
    // A voice-led drone plays its notes on the voice channels rather than its
    // own: move the sounding ones across now, so the first chord change after
    // has voices to glide.
    for (int endpoint = 0; endpoint < N_ENDPOINTS; endpoint++) {
      if (is_drone(endpoint)) drone_endpoint_off(endpoint);
    }
    update_bass(/*force_refresh=*/true);
    return;
  case '/':
    fade_target = fade_target == 0 ? MAX_FADE : 0;
    return;
  case F4:
    toggle_ducked();
    return;
  case F5:
    // From speech choosing, this hands the choice back to the feet rather
    // than switching Drum Some off: asking for Drum Some is asking for the
    // feet to choose.
    if (speech_chooses_notes) {
      speech_chooses_notes = false;
      return;
    }
    drum_chooses_some_notes = !drum_chooses_some_notes;
    if (drum_chooses_some_notes) {
      most_recent_drum_pedal = MIDI_PEDAL_3;
    }
    return;
  case SPEECH_COMMANDS:
    speech_commands_on = !speech_commands_on;
    return;
  case SPEECH_PICKS:
    speech_chooses_notes = !speech_chooses_notes;
    led_pending_number = 0;
    led_scheduled_number = 0;
    // It is Drum Some underneath, so it comes and goes with it, and it can't
    // share the job with the drum picking every note.
    drum_chooses_some_notes = speech_chooses_notes;
    if (speech_chooses_notes) {
      drum_chooses_notes = false;
      most_recent_drum_pedal = MIDI_PEDAL_3;
    }
    return;
  case F6:
    toggle_air_locked();
    return;
  case F7:
    toggle_follows_air();
    return;
  case '0':
    jig_time = !jig_time;
    return;
  case BASS_SWEEP:
    toggle_breath_fx(BREATH_FX_SWEEP_BASS);
    return;
  case DIG_IN:
    c->dig_in[c->selected_endpoint] = !c->dig_in[c->selected_endpoint];
    return;
  case KEY_SELECT_KEYBOARD:
    c->selected_endpoint = ENDPOINT_KEYBOARD;
    return;
  case KEY_KEYBOARD:
    toggle_endpoint(ENDPOINT_KEYBOARD);
    return;
  case BREATH_GATE_SELECT:
    c->selected_endpoint = ENDPOINT_BREATH;
    return;
  case BREATH_GATE:
    toggle_endpoint(ENDPOINT_BREATH);
    return;
  case F10:
    allow_all_drums_downbeat = !allow_all_drums_downbeat;
    return;
  case F9:
    drum_chooses_notes = !drum_chooses_notes;
    if (drum_chooses_notes && speech_chooses_notes) {
      speech_chooses_notes = false;
      drum_chooses_some_notes = false;
    }
    if (drum_chooses_notes) {
      // The drum picking notes is only useful with a foot bass to play them,
      // so switching it on brings up the setup that goes with it.  Set rather
      // than toggle, so it lands the same way however things were left.
      c->selected_endpoint = ENDPOINT_FOOTBASS;
      c->upbeat[ENDPOINT_FOOTBASS] = false;  // on by default for foot bass
      c->vel[ENDPOINT_FOOTBASS] = true;
      c->octave_deltas[ENDPOINT_FOOTBASS] = 1;
      c->volume_deltas[ENDPOINT_FOOTBASS] = 0;  // see DCN_PEDAL_MAX instead
      if (!c->on[ENDPOINT_FOOTBASS]) {
        toggle_endpoint(ENDPOINT_FOOTBASS);
      }
      select_voice(c, 32);  // acoustic bass; refreshes the bass note for us
    }
    return;
  case UP:
    musical_mode = MODE_MAJOR;
    return;
  case LEFT:
    musical_mode = MODE_MIXO;
    return;
  case DOWN:
    musical_mode = MODE_MINOR;
    return;
  case RIGHT:
    musical_mode = MODE_BETH_COHENS;
    return;
  // punchy
  case 'A': pick_voice(39); return;
  case 'S': pick_voice(38); return;
  case 'D': pick_voice(32); return;
    // rejected 12, 0, 8, 45, 33, 5, 12
  case 'N': pick_voice(VOICE_P85_EPIANO2); return;
  case 'F': pick_voice(16); return;
  case 'M': pick_voice(VOICE_P85_GPIANO2); return;
  case 'G': pick_voice(35); return;
  case 'H': pick_voice(18); return;
  // continuous
  case 'Z': pick_voice(75); return;
  case 'X': pick_voice(85); return;
  case 'C': pick_voice(4); return;
  case 'V': pick_voice(67); return;
  case 'B': pick_voice(81); return;
  }
}

void feet_pedal(int note_in, int velocity, uint64_t current_time);  // below

void handle_feet(unsigned int mode, unsigned int note_in, unsigned int val) {
  if (mode != MIDI_ON) {
    return;
  }

  if (note_in == MIDI_DRUM_IN_KICK_2 ||
      note_in == MIDI_DRUM_IN_KICK_3) {
    note_in = MIDI_DRUM_IN_KICK;
  } else if (note_in == MIDI_DRUM_IN_SNARE_2) {
    note_in = MIDI_DRUM_IN_SNARE;
  }
  
  if (note_in == MIDI_DRUM_IN_KICK || drum_chooses_notes) {
    last_fb_vel = val;
  }

  //printf("foot: %d %d\n", note_in, val);
  if (note_in == MIDI_DRUM_IN_KICK) {
    drum_kick_pedal_ns = now();
  } else if (note_in == MIDI_DRUM_IN_HIHAT) {
    drum_pedal_ns = now();
  }
  // A hat pedal just after the pattern's own hat was meant to be that one:
  // it takes the rest of the beat over, above, but doesn't play it again.
  bool late_hat = note_in == MIDI_DRUM_IN_HIHAT &&
    now() - auto_hat_ns < AUTO_HAT_PEDAL_MS * 1000000ULL;
  if (!late_hat || feet_pedals_are_extras()) feet_pedal(note_in, val, now());
  kit_pedal(note_in, val, late_hat);
  count_drum_hit(note_in);
  if (drum_chooses_notes ||
      (drum_chooses_some_notes &&
       note_in != MIDI_DRUM_IN_KICK)) {
    update_bass(/*force_refresh=*/false);
  }
}

void handle_cc(unsigned int cc, unsigned int val) {
  // The piano's sustain pedal: the Keyboard's, on or off, so that one
  // switched off with the pedal down still hears it come up.
  if (cc == CC_SUSTAIN) {
    send_midi(MIDI_CC, CC_SUSTAIN, val, ENDPOINT_KEYBOARD);
    return;
  }
  if (cc != CC_BREATH && cc != CC_11) {
    printf("Unknown Control change %d\n", cc);
    return;
  }

  // The Wind's, while it's on, and then nobody else's.
  breath_raw = val;
  breath_heard = true;
  update_wind();
  if (wind_on) val = 0;
  if (wind_on && breath == 0) return;
  set_breath(val);
}

// The breath, for everything it plays or shapes but the Wind.
void set_breath(int val) {
  breath = val;
  update_breath_fx();

  // pass other control change to all synths that care about it:
  for (int endpoint = 0; endpoint < N_ENDPOINTS; endpoint++) {
    if (endpoint != ENDPOINT_JAWHARP &&
        endpoint != ENDPOINT_FLEX) {
      continue;
    }
    if (c->ducked[endpoint]) continue;
    int use_val = normalize(val);

    if (endpoint == ENDPOINT_JAWHARP) {
      bool blown = jawharp_blown();
      if (breath < 10 && !blown) {
        drone_endpoint_off(ENDPOINT_JAWHARP);
      } else if (breath > 20 || blown) {
        update_bass(/*force_refresh=*/false);
      }
    }

    if (endpoint == ENDPOINT_FLEX) {
      flex_breath = use_val;
      use_val = flex_val();
      last_flex_val = use_val;
      psend_midi(MIDI_CC, CC_11, use_val, endpoint);
    } else {
      send_expression(endpoint);  // the jaw harp's breath, faded
    }
  }
}

const char* note_str(int note) {
  switch (note % 12) {
  case 0:
    return "C ";
  case 1:
    return "Db";
  case 2:
    return "D ";
  case 3:
    return "Eb";
  case 4:
    return "E ";
  case 5:
    return "F ";
  case 6:
    return "F#";
  case 7:
    return "G ";
  case 8:
    return "G#";
  case 9:
    return "A ";
  case 10:
    return "Bb";
  case 11:
    return "B ";
  default:
    return "??";
  }
}

void calculate_breath_speeds() {
  // We're modeling a bag that gets blown up from the breath controller and then
  // slowly deflates on its own.  Each tick we want to put `breath` air into the
  // bag, and let out some air for leakage.
  //
  // We want a pretty big stretchy bag, because we want to be able to take a
  // breath without losing the energy.  I can comfortably take a breath in half
  // a second, so lets say a 5s half life.
  int half_life_ms = 5000;
  int half_life_ticks = half_life_ms / TICK_MS;

  // To make the bag lose half its air in a given number of ticks we want:
  //
  //   leakage^half_life_ticks = 0.5
  //
  // So, what's leakage?  Take the log of both sides, reorder, then
  // exponentiate:
  //
  //   ln(leakage^half_life_ticks) = ln(0.5)
  //   half_life_ticks * ln(leakage) = ln(0.5)
  //   ln(leakage) = ln(0.5) / half_life_ticks
  //   leakage = e^(ln(0.5) / half_life_ticks)
  leakage = exp(log(0.5) / half_life_ticks);
  printf("Calculated that to leak half the air in %dms (%d ticks) we "
         "should scale by %.4f on each tick.\n", half_life_ms, half_life_ticks,
         leakage);

  // Model the bag as being a bit bigger than MIDI_MAX in order to allow
  // holding the synth at MIDI_MAX without constant breath.  Specifically, we
  // want half a second of breath=0 to bring the bag from its maximum volume
  // down to MIDI_MAX.
  int half_a_second_ticks = 1000 / TICK_MS;
  double half_a_second_leakage = pow(leakage, half_a_second_ticks);
  max_air = 1/half_a_second_leakage * MIDI_MAX;
  printf("Calculated that in half a second we leak down to %.0f%% full, so "
         "we should oversize the bag to %.0f%%\n", half_a_second_leakage*100,
         1/half_a_second_leakage*100);

  // Lets's blow the bag up linearly (ignoring leakage).
  // TODO: play with making the bag get somewhat full quickly, but then take
  // more effort to get all the way full.
  int fill_time_ms = 1000;
  int fill_time_ticks = fill_time_ms / TICK_MS;
  breath_gain = max_air / fill_time_ticks / MIDI_MAX;
  printf("Calculated that to fill the bag to %.2f at max breath in %dms "
         "(%d ticks) we should inflate by %.6f of the breath value each tick\n",
         max_air, fill_time_ms, fill_time_ticks, breath_gain);
}

void jml_setup() {
  calculate_breath_speeds();
  full_reset();

  for (int i = 0; i < N_ENDPOINTS; i++) {
    current_note[i] = -1;
  }
}

void update_air() {
  // see calculate_breath_speeds()
  air *= leakage;
  air += breath * breath_gain;
  if (air > max_air) {
    air = max_air;
  }
  // It's ok that air > MIDI_MAX (because max_air > MIDI_MAX) because
  // everything that uses this will only allow a max of MIDI_MAX.
}

int last_air_val = 0;
void forward_air() {
  int val = air;

  int flex_value = flex_val();

  if (val > MIDI_MAX) {
    val = MIDI_MAX;
  }

  if (val != last_air_val) {
    for (int endpoint = 0; endpoint < N_ENDPOINTS; endpoint++) {
      if (c->follows_air[endpoint]) {
	psend_midi(MIDI_CC, CC_11,
		   c->air_lockeds[endpoint] ? c->locked_airs[endpoint] : val,
		   endpoint);
      }
    }

    last_air_val = val;
  }
  if (flex_value != last_flex_val) {
    psend_midi(MIDI_CC, CC_11, flex_value, ENDPOINT_FLEX);
    last_flex_val = flex_value;
  }
}

void duck() {
  bool any_ducked = false;
  for (int endpoint = 0; endpoint < N_ENDPOINTS; endpoint++) {
    if (c->ducked[endpoint]) {
      any_ducked = true;
    }
  }
  if (!any_ducked) return;

  uint64_t current_time = now();

  // Curve ramps down to 0 at next_duck_trough_ns, then up
  // to target_peak at next_duck_peak_ns, and back.  All linear.
  int target_peak = MIDI_MAX;
  
  uint64_t peak_to_peak = next_downbeat_ns - last_downbeat_ns;
  uint64_t future_trough_ns = next_duck_trough_ns + peak_to_peak;
  uint64_t past_peak_ns = next_duck_peak_ns - peak_to_peak;
  
  int duck_val;
  if (current_time >= future_trough_ns) {
    duck_val = 0;
  } else if (current_time >= next_duck_peak_ns) {
    // Ramping down to 0 at future_trough_ns
    uint64_t swell_time = future_trough_ns - next_duck_peak_ns;
    uint64_t progress = current_time - next_duck_peak_ns;
    duck_val = target_peak * (swell_time - progress) / swell_time;
  } else if (current_time >= next_duck_trough_ns) {
    // Ramping up to target_peak  at next_duck_peak_ns
    uint64_t swell_time = next_duck_peak_ns - next_duck_trough_ns;
    uint64_t progress = current_time - next_duck_trough_ns;
    duck_val = target_peak * progress / swell_time;
  } else {
    // Ramping down to 0 at next_duck_trough_ns
    uint64_t swell_time = next_duck_trough_ns - past_peak_ns;
    uint64_t progress = current_time - past_peak_ns;
    duck_val = target_peak * (swell_time - progress) / swell_time;	  
  }

  if (last_duck_val != duck_val) {
    last_duck_val = duck_val;
    for (int endpoint = 0; endpoint < N_ENDPOINTS; endpoint++) {
      if (c->ducked[endpoint]) {
	send_expression(endpoint);
	if (holds_bass_note(endpoint)) {
	  if (duck_val < 3 && current_note[endpoint] != -1) {
	    drone_endpoint_off(endpoint);
	  } else if (current_note[endpoint] == -1) {
	    update_bass(/*force_refresh=*/true);
	  }
	}
      }
    }
    last_duck_val = duck_val;
  }  
}

void trigger_subbeats() {
  uint64_t current_time = now();

  for (int i = 1 /* 0 is triggered by kick directly */; i < N_SUBBEATS; i++) {
    if (next_ns[i] > 0 && current_time > next_ns[i]) {
      arpeggiate(i, current_time, /*drone=*/false, /*running=*/true);
      next_ns[i] = 0;
    }
  }
}

// Per foot bass, because each one carries its own short flags and so its own
// threshold: the whole point of the extra two is that they let go at
// different times from the original.
static void maybe_end_footbass_notes(int endpoint) {
  if (!c->shortish[endpoint] && !c->shorter[endpoint]) return;

  int threshold = NS_PER_SEC;
  if (c->shortish[endpoint]) {
    threshold /= 2;
  }
  if (c->shorter[endpoint]) {
    threshold /= 4;
  }

  if (now() - c->last_arpeggiation[endpoint] > threshold) {
    endpoint_notes_off(endpoint);
  }
}

void maybe_end_notes() {
  if (!drum_chooses_notes) return;
  maybe_end_footbass_notes(ENDPOINT_FOOTBASS);
  maybe_end_footbass_notes(ENDPOINT_FOOTBASS_2);
  maybe_end_footbass_notes(ENDPOINT_FOOTBASS_3);
}

// The beat, and where it started: the pedals' if they've kept time within
// the last couple of beats, or 116 BPM's from `start`.  Whether it's the
// pedals'.
#define BREATH_DEFAULT_BEAT_NS (60 * NS_PER_SEC / 116)

static bool breath_grid(uint64_t t, uint64_t start, uint64_t* beat,
                        uint64_t* origin) {
  *beat = BREATH_DEFAULT_BEAT_NS;
  *origin = start;
  if (current_beat_ns > 0 && t - last_downbeat_ns < 2 * current_beat_ns) {
    *beat = current_beat_ns;
    *origin = last_downbeat_ns;
    return true;
  }
  return false;
}

// The tambourine's velocity, against the kit's snare on the Standard kit:
// FluidR3's tambourine is the same in every percussion set, and within half a
// dB of that snare at the same velocity, so it takes the snare's scale.
#define TAMB_VEL 0.81

// The drum's Grid Hat: the kit's own hat on the beat's grid for as
// long as you blow, as hard as you're blowing.  16ths, or three to a beat in
// jig time, from barely there just past the gate to as hard as they go by
// HAT_MAIN_FULL, every other one a little softer; and blowing on up past
// HAT_EXTRA_FROM, more between them, halfway, fading up from nothing until
// by HAT_EXTRA_FULL they're as loud as the softer ones and it's 32nds, or
// six to a beat in jig time.  On the pedals' grid while they're going, where
// the foot bass plays -- leaning off it the way the foot bass does, its
// upbeat a subbeat early and in jig time its lilt -- and from the start of
// the breath at an even 116 BPM when they aren't.  On a channel of its own,
// set to the kit's percussion set (select_drum_kit), so it blends with the
// kit -- the first, with more than one on -- and panned with the drum.  Over
// the Feet it's theirs, a toe's tap
// (the Mac's), and with no kit the Standard set's hat.  With the drum on and H switching it on, a layer over
// whichever kit's playing, which it leaves be, as the drum's modifier keys
// leave it: it's for over a drum synth the pedals play, the Feet or a kit,
// or on its own.
#define HAT_MAIN_FULL 0.8
#define HAT_EXTRA_FROM 0.35
#define HAT_EXTRA_FULL 0.95
#define HAT_SOFTEST 6
#define HAT_HARDEST 120
#define HAT_OFF 0.8       // the one between, against the one on the grid's 8th
// Level with the soundfont's tambourine at TAMB_VEL: the 808's hat is about
// 2.4dB louder at the same velocity.  That's the 808's; another kit's hat
// is as much louder or quieter as its scale, levelled by kitlevels, is
// against the 808's.
#define HAT_VEL (TAMB_VEL * 0.87)
#define HAT_808_VEL 0.60
#define HAT_MAX_STEPS 12

bool hat_open;
uint64_t hat_origin_ns;
int hat_grid;             // which grid it's on, or -1 for none yet
uint64_t hat_last_step_ns;  // when the last step it played was due

// Where in the beat's N_SUBBEATS the hat plays: the main ones, on the foot
// bass's own grid with the pedals and evenly without, each followed by the
// one halfway to the next.  How many.
static int hat_steps(bool pedals, int* at) {
  int main[4];
  int n_main;
  if (!pedals) {
    n_main = jig_time ? 3 : 4;
    for (int i = 0; i < n_main; i++) main[i] = i * N_SUBBEATS / n_main;
  } else if (jig_time) {
    n_main = 3;
    main[0] = 0;
    main[1] = preup_subbeat();
    main[2] = upbeat_subbeat();
  } else {
    n_main = 4;
    main[0] = 0;
    main[1] = preup_subbeat();
    main[2] = upbeat_subbeat();
    main[3] = 3 * N_SUBBEATS / 4;  // the foot bass's predown
  }
  for (int i = 0; i < n_main; i++) {
    int next = i + 1 < n_main ? main[i + 1] : N_SUBBEATS;
    at[2 * i] = main[i];
    at[2 * i + 1] = (main[i] + next) / 2;
  }
  return 2 * n_main;
}

// The Feet's, below, for the Grid Hat over them.
#define FEET_VEL_FULL 100.0
static double feet_hard(void);
static double feet_vel_level(double velocity);
static double bare_force(double velocity);
static int bare_base(void);
static int feet_sample_velocity(double level, double hard);
#define FEET_NOTE_TAP 42
#define BARE_AUTO_HAT 0.5  // -6dB: see bare_force

void breath_hat_tick(void) {
  double blown = breath_blown(breath);
  if (!c->on[ENDPOINT_DRUM] || !c->drum_grid_hat ||
      blown < BREATH_GATE_SHUT) {
    hat_open = false;
    return;
  }
  uint64_t t = now();
  if (!hat_open) {
    if (blown <= BREATH_GATE_OPEN) return;
    hat_open = true;
    hat_origin_ns = t;
    hat_grid = -1;
    hat_last_step_ns = 0;
  }

  uint64_t beat, origin;
  bool pedals = breath_grid(t, hat_origin_ns, &beat, &origin);
  int at[HAT_MAX_STEPS];
  int n = hat_steps(pedals, at);
  int64_t subbeats = (int64_t)(t - origin) * N_SUBBEATS / (int64_t)beat;
  int into = (int)(subbeats % N_SUBBEATS);
  int k = n - 1;
  while (k > 0 && at[k] > into) k--;
  // When the step it's in was due.  Steps are told apart by that rather than
  // counted, since each kick starts the pedals' grid again: a kick a little
  // late comes just after the downbeat the hat's already played, and mustn't
  // play it again, and one a little early skips what's left of the beat.
  uint64_t step_ns = origin + (uint64_t)(subbeats / N_SUBBEATS) * beat +
    (uint64_t)at[k] * beat / N_SUBBEATS;
  uint64_t gap = beat / N_SUBBEATS * 4;
  int grid = 2 * pedals + jig_time;
  if (grid != hat_grid) {
    // A breath just starting, or onto or off the pedals' grid, or into or
    // out of jig time: now if this step has only just begun, or the next.
    if (into - at[k] >= 3 && step_ns > hat_last_step_ns) {
      hat_last_step_ns = step_ns;
    }
    hat_grid = grid;
  }
  if (step_ns < hat_last_step_ns + gap) return;
  hat_last_step_ns = step_ns;

  double velocity;
  if (k % 2 == 0) {
    velocity = HAT_SOFTEST + (HAT_HARDEST - HAT_SOFTEST) *
      hat_ramp(blown, BREATH_GATE_SHUT, HAT_MAIN_FULL);
    if (k % 4) velocity *= HAT_OFF;
  } else {
    velocity = HAT_HARDEST * HAT_OFF *
      hat_ramp(blown, HAT_EXTRA_FROM, HAT_EXTRA_FULL);
  }
  // Over the Feet, their hat: a toe's tap, the hihat pedal's, as if hit
  // this hard -- the hardest as a firm 100 -- and landing as hard as the
  // breath has every step.
  if (kit_is_sampled(c->drum_voice)) {
    // Over a recorded kit, its tap.
    double as_hit = velocity * FEET_VEL_FULL / HAT_HARDEST;
    if (as_hit < 1) return;
    send_midi(MIDI_ON, FEET_NOTE_TAP,
              feet_sample_velocity(feet_vel_level(as_hit), feet_hard()),
              CHANNEL_HAT);
    return;
  }
  if (kit_is_feet(c->drum_voice) && feet_hook) {
    double as_hit = velocity * FEET_VEL_FULL / HAT_HARDEST;
    if (as_hit < 1) return;
    if (bare_base() >= 0) {
      feet_hook(bare_base() + BARE_HIHAT, bare_force(as_hit),
                BARE_AUTO_HAT * feet_gain(c->drum_voice), true);
      return;
    }
    feet_hook(FEET_TAP, feet_hard(),
              feet_vel_level(as_hit) * feet_gain(c->drum_voice), true);
    return;
  }
  const DrumKit* kit = &KITS[c->drum_voice];
  int v = (int)(velocity * HAT_VEL * kit->hihat_vel / HAT_808_VEL);
  if (v < 1) return;
  send_midi(MIDI_ON, kit->hihat, normalize(v), CHANNEL_HAT);
}

// The drum's Feet kit: French Canadian foot percussion -- a fiddler's
// leather shoes on a well-sprung wooden floor.  Each drum pedal is a step
// of its own whenever it's hit, beat or no beat (feet_pedal): the kick a
// thump, with DOWNBEAT on, the hihat a tap, the snare a lower one and the
// ride lower still.  And while the pedals are keeping a beat, the grid
// fills in as the modifier keys say, as they do for every kit (see
// DRUM_FILL_FROM): toes on the foot bass's preup, upbeat and predown with
// DOUBLED, UPBEAT and PRE UNIQ, leaning as the Grid Hat's 16ths do -- in
// jig time the lilted preup and the upbeat, and no predown.  The drum
// starts on UPBEAT and PRE UNIQ, so at rest a gentle "thump . tap tap", or
// in jig time "thump . tap".  Only ever within the beat the last pedal hit
// started, so they stop with the kicks.  Blowing fills in those left out,
// and has every step hit harder, until by DRUM_FULL they're stomps.  Their
// sound's the Mac's own, through feet_hook (macapi.h).
// With the drum on and the Feet its kit; UP HIGH, CLIPPED, SHORTER and VEL
// are for fluidsynth's kits, and the Feet leave them be.
bool feet_live;
int feet_jig;
uint64_t feet_last_step_ns;  // when the last step it played was due

static bool feet_playing(void) {
  return c->on[ENDPOINT_DRUM] &&
    (drum_feet_kit() != KIT_NONE || drum_has_sampled_kit());
}

static double feet_hard(void) {
  return drum_breath();
}

// A drum pedal: its own step, whether or not there's a beat -- the kick
// (pedal 2) the thump, with DOWNBEAT on, the hihat (4) a tap, the snare (1)
// a lower one and the ride (3) a lower one still.  Heard when it's hit, as a
// drum is, and as hard: its velocity sets how loud, a firm 100 at the level the rest are set at,
// softer quieter and harder louder, by FEET_VEL_CURVE; and over 100, hit
// harder too, towards a stomp, by up to FEET_VEL_HARD at 127, on top of the
// breath's.  The grid's taps go by the last FEET_KICKS kicks' velocities,
// on average, the same way, so they follow how hard the kick's being
// played; before there've been any, as a firm 100.
#define FEET_VEL_CURVE 1.5
#define FEET_VEL_HARD 0.35
// The Feet's and the Stompy Feet's snare, half of it the Bare Feet's slap:
// the two as loud as each other, and together as loud as the tap alone,
// which is the tap at 1/sqrt 2 and the slap, 9dB louder as the Bare Feet
// have it, at 0.35 of that.  And the Feet's stomp is 15dB louder, the
// slap's only 2dB, so the slap FEET_SLAP_STOMP louder again stomped.
#define FEET_SNARE_OWN M_SQRT1_2
#define FEET_SNARE_SLAP (M_SQRT1_2 * 0.345)
#define FEET_SLAP_STOMP 4.0


// The Bare Feet go by how hard the foot comes down, all of it, rather than
// a level and a stomp: the recordings they're modelled on are each sound
// played softly and firmly, and some harder still, and in between and past
// them the sound follows along from one to the next (macapi.h's
// bare_take).  A firm 100 is BARE_FIRM, where the firm ones were, 40 about
// where the soft ones were, and 127 past the firm ones; and blowing, with
// BREATH HARD on, harder again, by up to BARE_BREATH.  Their loudness is
// the recordings', so `level` is only the drum's volume, and the grid's
// steps' levels.  And the grid's duller steps, the preup and predown, are
// the kick's, BARE_LIGHT lighter: a light kick, as the heel just touches.
// The hats nobody's foot plays -- the grid's upbeat and the Grid Hat --
// BARE_AUTO_HAT as loud as the hat pedal's, so they sit under it, and the
// grid's predown (PRE UNIQ) as much under the rest.
#define BARE_FIRM 0.7
#define BARE_BREATH 0.35
#define BARE_LIGHT 0.4

static double bare_force(double velocity) {
  return BARE_FIRM * velocity / FEET_VEL_FULL + BARE_BREATH * feet_hard();
}

// The kit's kick, the Bare Feet's or the Hand Drums', or -1 for another.
static int bare_base(void) {
  int kit = drum_feet_kit();
  return kit == KIT_BARE_FEET ? FEET_BARE_KICK :
    kit == KIT_HAND_DRUMS ? FEET_HAND_KICK : -1;
}

// A pedal's Feet step as theirs.  The Bare Feet's hihat and ride pedals
// play each other's: the ride's slap on the hat pedal and the hihat's
// lighter one on the ride pedal.  The grid's hats are still the hihat's.
static int bare_kind(int kind) {
  bool bare = drum_feet_kit() == KIT_BARE_FEET;
  switch (kind) {
  case FEET_TAP: return bare_base() + (bare ? BARE_RIDE : BARE_HIHAT);
  case FEET_TAP_LOW: return bare_base() + BARE_SNARE;
  case FEET_TAP_LOWER: return bare_base() + (bare ? BARE_HIHAT : BARE_RIDE);
  default: return bare_base() + BARE_KICK;
  }
}

// How loud and how much harder, for `velocity`.
static double feet_vel_level(double velocity) {
  return pow(velocity / FEET_VEL_FULL, FEET_VEL_CURVE);
}

static double feet_vel_hard(double velocity) {
  return FEET_VEL_HARD *
    fmax(0, (velocity - FEET_VEL_FULL) / (127 - FEET_VEL_FULL));
}

// The last few kicks' velocity, on average, or a firm 100 before any.
static double feet_kick_velocity(void) {
  int n = feet_kicks < FEET_KICKS ? feet_kicks : FEET_KICKS;
  if (!n) return FEET_VEL_FULL;
  double sum = 0;
  for (int i = 0; i < n; i++) sum += feet_kick_vels[i];
  return sum / n;
}

// The recorded kits' parts, and the Feet's pedals': notes in FEET_BANK's
// presets (feet-extras-sf2.py's KITS).  The kick, the tap on the grid's
// upbeat and predown, the fill on its preup, and the snare, ride and hihat
// pedals.  (FEET_NOTE_TAP's above, for the Grid Hat.)
#define FEET_NOTE_KICK 36
#define FEET_NOTE_FILL 43
#define FEET_NOTE_SNARE 37
#define FEET_NOTE_RIDE 51
#define FEET_NOTE_HIHAT 46
// The soundfont has every part as loud as every other at the same velocity,
// by Zwicker loudness, and 40 phons from velocity 1 to 127
// (feet-extras-sf2.py's RANGE_PHON), each velocity its own recording, a
// harder hit for a harder one.  So a step's level and how hard it lands are
// a velocity: a firm 100 for a level of 1, and a stomp as much louder as the
// Feet's is (feet.h's FEET_STOMP_LOUDER).
#define FEET_SAMPLE_DB_PER_VEL (40.0 / 126)
#define FEET_SAMPLE_STOMP_DB 5.1
// The predown's tap against the upbeat's, softer, as the Feet's is duller.
#define FEET_SAMPLE_PREDOWN 0.7
// How far a step's velocity wanders, each way.
#define FEET_SAMPLE_VARY 4

static int feet_sample_velocity(double level, double hard) {
  if (level <= 0) return 0;
  double v = FEET_VEL_FULL +
    (20 * log10(level) + FEET_SAMPLE_STOMP_DB * hard) / FEET_SAMPLE_DB_PER_VEL;
  return v < 1 ? 1 : v > 127 ? 127 : (int)(v + 0.5);
}

// A part, on every recorded kit that's on; and a pedal's on the Feet or the
// Stompy Feet too, once for the two of them, since it's the same sound.
static void feet_sample(int note, double level, double hard) {
  int velocity = feet_sample_velocity(level, hard);
  if (!feet_samples || velocity < 1) return;
  // No two alike, as a player's aren't: a little harder or softer, which is
  // another recording as well as another level.
  static uint32_t seed = 12345;
  seed = seed * 1664525u + 1013904223u;
  velocity += (int)(seed >> 16) % (2 * FEET_SAMPLE_VARY + 1) - FEET_SAMPLE_VARY;
  velocity = velocity < 1 ? 1 : velocity > 127 ? 127 : velocity;
  bool pedal = note == FEET_NOTE_SNARE || note == FEET_NOTE_RIDE ||
    note == FEET_NOTE_HIHAT;
  bool feet_done = false;
  for (int layer = 0; layer < MAX_VOICES; layer++) {
    int kit = layer_kit(layer);
    if (!kit_is_sampled(kit)) {
      if (!pedal || feet_done || !kit_has_samples(kit)) continue;
      feet_done = true;
    }
    send_midi(MIDI_ON, note, velocity,
              layer_channel(note == FEET_NOTE_KICK ? CHANNEL_KICK
                                                   : CHANNEL_DRUM, layer));
  }
}

void feet_pedal(int note_in, int velocity, uint64_t current_time) {
  if (!feet_playing()) return;
  int kind = note_in == MIDI_DRUM_IN_KICK ? FEET_THUMP :
             note_in == MIDI_DRUM_IN_HIHAT ? FEET_TAP :
             note_in == MIDI_DRUM_IN_SNARE ? FEET_TAP_LOW :
             note_in == MIDI_DRUM_IN_CRASH ? FEET_TAP_LOWER : -1;
  if (kind < 0 || velocity <= 0) return;
  bool extras = feet_pedals_are_extras();
  if (kind == FEET_THUMP) {
    feet_kick_vels[feet_kicks++ % FEET_KICKS] = velocity;
    if (!c->downbeat[ENDPOINT_DRUM]) return;
  }
  // The recorded kits' part, and with the recordings the Feet's pedals'.
  if (kind == FEET_THUMP || extras) {
    feet_sample(kind == FEET_THUMP ? FEET_NOTE_KICK :
                kind == FEET_TAP ? FEET_NOTE_HIHAT :
                kind == FEET_TAP_LOW ? FEET_NOTE_SNARE : FEET_NOTE_RIDE,
                feet_vel_level(velocity),
                fmin(1, feet_hard() + feet_vel_hard(velocity)));
  }
  // The grid mustn't play a step of its own on top of the kick, or of a
  // pedal that's one of its taps.
  if (kind == FEET_THUMP || !extras) feet_last_step_ns = current_time;
  // And the Mac's own: the kick, and without the recordings the rest.
  if (drum_feet_kit() == KIT_NONE || !feet_hook) return;
  if (kind != FEET_THUMP && extras) return;
  if (kind == FEET_THUMP) {
    // With the Feet and the Stompy Feet both on, both their kicks; the rest
    // of their steps are the same ones.
    if (drum_has_kit(KIT_STOMPY_FEET)) {
      kind = FEET_BOARD;
      if (drum_has_kit(KIT_FEET)) {
        feet_hook(FEET_THUMP, fmin(1, feet_hard() + feet_vel_hard(velocity)),
                  feet_vel_level(velocity) * feet_gain(KIT_FEET), false);
      }
    }
  }
  double gain = kind == FEET_BOARD
    ? feet_gain(KIT_STOMPY_FEET) * pow(10, STOMPY_BOARD_DB / 20)
    : feet_gain(drum_feet_kit());
  if (bare_base() >= 0) {
    feet_hook(bare_kind(kind), bare_force(velocity), gain, false);
  } else if (kind == FEET_TAP_LOW) {
    // The snare: half its own tap and half the Bare Feet's slap, as loud
    // together as the tap alone, and the slap following it louder
    // stomped.
    double hard = fmin(1, feet_hard() + feet_vel_hard(velocity));
    feet_hook(kind, hard, FEET_SNARE_OWN * feet_vel_level(velocity) *
              gain, false);
    feet_hook(FEET_BARE_SNARE, bare_force(velocity), FEET_SNARE_SLAP *
              pow(FEET_SLAP_STOMP, hard) * gain, false);
  } else {
    feet_hook(kind, fmin(1, feet_hard() + feet_vel_hard(velocity)),
              feet_vel_level(velocity) * gain, false);
  }
}

// The taps, on the grid.
void feet_tick(void) {
  uint64_t t = now(), beat, origin;
  if (!feet_playing() || !breath_grid(t, t, &beat, &origin)) {
    feet_live = false;
    return;
  }
  // Only in the beat the last pedal hit started: when the kicks stop, the
  // last beat's taps are the last, and a kick that's late leaves a gap
  // until it comes, rather than the grid carrying on without it.
  if (t - origin >= beat) return;
  int at[HAT_MAX_STEPS];
  int n = hat_steps(true, at);
  int64_t subbeats = (int64_t)(t - origin) * N_SUBBEATS / (int64_t)beat;
  int into = (int)(subbeats % N_SUBBEATS);
  int k = n - 1;
  while (k > 0 && at[k] > into) k--;
  k -= k % 2;  // only the main ones: the hat's between them aren't steps
  // As the Grid Hat tells its steps apart, by when each was due.
  uint64_t step_ns = origin + (uint64_t)(subbeats / N_SUBBEATS) * beat +
    (uint64_t)at[k] * beat / N_SUBBEATS;
  uint64_t gap = beat / N_SUBBEATS * 4;
  if (!feet_live || feet_jig != jig_time) {
    // Just started, or into or out of jig time: now if this step has only
    // just begun, or the next.
    if (into - at[k] >= 3 && step_ns > feet_last_step_ns) {
      feet_last_step_ns = step_ns;
    }
    feet_live = true;
    feet_jig = jig_time;
  }
  if (step_ns < feet_last_step_ns + gap) return;
  feet_last_step_ns = step_ns;
  // The downbeat's the pedal's own, feet_pedal: a late one comes after the
  // grid's got there, and its step waits for it.  And the rest are the
  // pedals' too, once they've played one of them this beat -- unless the
  // pedals are sounds of their own, over the taps.
  if (k == 0 || (pedals_have_the_beat() && !feet_pedals_are_extras())) return;
  // The upbeat's a toe's bright tap; the preup and predown duller.
  bool upbeat = at[k] == upbeat_subbeat();
  double level = drum_step_level(
    upbeat ? c->upbeat[ENDPOINT_DRUM] :
    at[k] == preup_subbeat() ? c->doubled[ENDPOINT_DRUM] :
    c->pre_unique[ENDPOINT_DRUM]);
  if (level <= 0) return;
  double velocity = feet_kick_velocity();
  auto_hat_ns = t;
  // The recorded kits: a tap on the upbeat and a softer one on the predown,
  // and the fill on the preup.
  bool preup = at[k] == preup_subbeat();
  feet_sample(preup ? FEET_NOTE_FILL : FEET_NOTE_TAP,
              (upbeat || preup ? 1 : FEET_SAMPLE_PREDOWN) * level *
              feet_vel_level(velocity),
              fmin(1, feet_hard() + feet_vel_hard(velocity)));
  if (drum_feet_kit() == KIT_NONE || !feet_hook) return;
  if (bare_base() >= 0) {
    bool predown = !upbeat && at[k] != preup_subbeat();
    feet_hook(bare_base() + (upbeat ? BARE_HIHAT : BARE_KICK),
              bare_force(velocity) - (upbeat ? 0 : BARE_LIGHT),
              (upbeat || predown ? BARE_AUTO_HAT : 1) * level *
              feet_gain(drum_feet_kit()), true);
    auto_hat_ns = t;
    return;
  }
  feet_hook(upbeat ? FEET_TAP : FEET_TAP_SOFT,
            fmin(1, feet_hard() + feet_vel_hard(velocity)),
            level * feet_vel_level(velocity) * feet_gain(drum_feet_kit()),
            true);
  auto_hat_ns = t;
}

// Tell the Mac's audio about the music, every tick.
static void (*music_hook)(const MusicState* state) = NULL;

void publish_music(void) {
  if (!music_hook) return;
  MusicState m;
  m.bass_note = active_note();
  m.chord_root = active_chord();
  bool known = drum_chooses_notes || drum_chooses_some_notes;
  m.chord_third = !known ? 0 : chord_type == CHORD_MAJOR ? 4 : 3;
  m.chord_fifth = known && chord_type == CHORD_DIM ? 6 : 7;
  m.beat_start_ns = last_downbeat_ns;
  m.beat_ns = current_beat_ns;
  m.jig = jig_time;
  // The trance gate's 16ths, where the foot bass plays: the beat's 8ths are
  // the downbeat and upbeat -- and in jig time the preup between them -- and
  // its 16ths fall between those.  Not evenly: the foot bass leans each off
  // the grid (see preup and upbeat), and in jig time that's the lilt.
  int eighths[3] = {0, preup_subbeat(), upbeat_subbeat()};
  int n_eighths = jig_time ? 3 : 2;
  if (!jig_time) eighths[1] = upbeat_subbeat();
  m.n_gate_steps = 0;
  for (int i = 0; i < n_eighths; i++) {
    int next = i + 1 < n_eighths ? eighths[i + 1] : N_SUBBEATS;
    m.gate_steps[m.n_gate_steps++] = eighths[i];
    // Straight, the 16th between is the foot bass's own preup and predown.
    m.gate_steps[m.n_gate_steps++] = !jig_time
      ? (i == 0 ? preup_subbeat() : 3*72/4)
      : (eighths[i] + next) / 2;
  }
  for (int endpoint = 0; endpoint < N_ENDPOINTS; endpoint++) {
    // The trance gate: a drone's II and Q, which drones have no other use
    // for, chop it on the beat's grid -- 8ths, 16ths, or both for 1 . 3 4.
    m.trance_gate[endpoint] = !is_drone(endpoint) ? TRANCE_GATE_NONE :
      c->doubled[endpoint] + 2 * c->pre_unique[endpoint];
  }
  music_hook(&m);
}

uint64_t tick_n = 0;
void jml_tick() {

  // play startup chime, quietly: it's to say the rig is up, not to be heard
  // across the room
  if (tick_n == 0) {
    psend_midi(MIDI_ON, 28, 30, ENDPOINT_LOW);
  } else if (tick_n == 500) {
    psend_midi(MIDI_OFF, 28, 30, ENDPOINT_LOW);
    psend_midi(MIDI_ON, 33, 30, ENDPOINT_LOW);
  } else if (tick_n == 2000) {
    psend_midi(MIDI_OFF, 33, 30, ENDPOINT_LOW);
  }

  // Called every TICK_MS
  update_air();
  forward_air();
  duck();
  trigger_subbeats();
  maybe_end_notes();
  maybe_end_pitched_kick();
  breath_hat_tick();
  feet_tick();
  advance_lead_schedule();
  advance_glides();
  publish_music();

  // We fade from 100 to 0 over 4000ms, so we want to progress every 40 ticks.
  if (tick_n % 40 == 0) {
    progress_fades();
  }

  tick_n++;
}

#endif
