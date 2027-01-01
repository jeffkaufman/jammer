#ifndef JML_KEY_LAYOUT_H
#define JML_KEY_LAYOUT_H

// The on-screen keyboard: one entry per physical key, giving its position, the
// pseudo-note handle_keypad() expects for it, the labels to print on it, and
// how to decide whether it should be lit.
//
// Two labels: `shortname` is the abbreviation written on the paper tabs stuck
// to the physical keyboard, printed big so the screen and the keyboard match
// at a glance, and `label` spells out what it actually does.
//
// Each key sends a pseudo-note to handle_keypad() in jammermidilib.h.  A
// toggle key's shifted pseudo-note is the select one the number row used to
// send.
//
// Include after jammermidilib.h.

#include <Carbon/Carbon.h>  // kVK_* virtual keycodes

// How a key's lit state is computed.
typedef enum {
  LIT_NEVER,        // momentary; only flashes when struck
  LIT_EP_ON,        // c->on[arg]
  LIT_VOICE,        // arg is one of the selected endpoint's voices
  LIT_DRUM_VOICE,   // drum selected and arg is one of its kits
  LIT_EP_FLAG,      // per-selected-endpoint bool, arg = FLAG_*
  LIT_GLOBAL_FLAG,  // arg = GLOBAL_*
  LIT_MODE,         // musical_mode == arg
  LIT_OCTAVE,       // octave_deltas[selected] is nonzero, sign matches arg
  LIT_VOLUME,       // volume_deltas[selected] is nonzero, sign matches arg
  LIT_WHISTLE_ON,   // the whistle bass is switched on
  LIT_MANDO_ON,     // the mandolin is switched on
  LIT_WIND_ON,      // the Wind is switched on
} LitKind;

// Per-endpoint flags in struct Configuration.
enum {
  FLAG_DOWNBEAT, FLAG_UPBEAT, FLAG_UPBEAT_HIGH, FLAG_DOUBLED,
  FLAG_SHORTISH, FLAG_SHORTER, FLAG_PRE_UNIQUE, FLAG_CHORD, FLAG_VEL,
  FLAG_TALKBOX, FLAG_DUCKED, FLAG_AIR_LOCKED, FLAG_FOLLOWS_AIR, FLAG_DIG_IN,
  // The drum's alone, on voice keys it has no kit on.
  FLAG_BREATH_HARD, FLAG_GRID_HAT,
};

// Globals in jammermidilib.h.
enum {
  GLOBAL_JIG, GLOBAL_DRUM_CHOOSES, GLOBAL_DRUM_CHOOSES_SOME,
  GLOBAL_ALL_DRUMS_DOWNBEAT, GLOBAL_FADED, GLOBAL_SPEECH_PICKS,
  GLOBAL_SPEECH_COMMANDS, GLOBAL_BASS_SWEEP,
  GLOBAL_VOICE_LEAD,
};

// Colour families, so related keys read as a group.
typedef enum {
  GROUP_NONE,      // unbound filler key
  GROUP_TOGGLE,    // turn an endpoint on/off (shift: select it)
  GROUP_VOICE,     // pick the instrument for the selected endpoint
  GROUP_MODIFIER,  // per-endpoint behaviour flags
  GROUP_GLOBAL,    // whole-rig settings
  GROUP_WHISTLE,   // the whistle bass, the Wind and the mandolin, which
                   // aren't fluidsynth's
} KeyGroup;

typedef struct {
  int vk;             // macOS virtual keycode, or -1 for filler
  int note;           // what handle_keypad() receives
  int select_note;    // what shift+key sends instead; 0 for the same
  const char* cap;    // the keyboard letter, printed small in the corner
  const char* shortname;  // the paper tab on the real keyboard, or NULL
  const char* label;  // what it does, spelled out; "\n" splits lines
  KeyGroup group;
  LitKind lit;
  int arg;
  // When the drum endpoint is selected, the voice keys pick drum kits
  // instead.  NULL label means "no different when drums are selected".
  const char* drum_label;
  LitKind drum_lit;
  int drum_arg;
  double row;         // 0 = function row, increasing downwards
  double x;           // left edge, in key units
  double w;           // width, in key units
  double h;           // height in rows; 0 means a normal one-row key
} Key;

#define NOLABEL NULL, LIT_NEVER, 0
#define FILLER NULL, NULL, GROUP_NONE, LIT_NEVER, 0, NOLABEL

static const Key KEYS[] = {
  // ---- function row -------------------------------------------------------
  {kVK_Escape, ESCAPE, 0, "esc", "FR", "RESET", GROUP_GLOBAL, LIT_NEVER, 0,
   NOLABEL, 0, 0, 1.5},
  {kVK_F1, F1, 0, "F1", "ER", "CLEAR\nENDPT", GROUP_MODIFIER, LIT_NEVER, 0,
   NOLABEL, 0, 2, 1},
  {kVK_F2, F2, 0, "F2", "TB", "TALK\nBOX", GROUP_MODIFIER, LIT_EP_FLAG,
   FLAG_TALKBOX,
   NOLABEL, 0, 3, 1},
  // Number recognition: Drum Some, with a spoken number choosing the chord
  // instead of the feet (speech.h).  One of the three ways of choosing, with
  // F5 and F9.
  {kVK_F3, SPEECH_PICKS, 0, "F3", "NR", "NUMBER\nRECOG", GROUP_GLOBAL,
   LIT_GLOBAL_FLAG, GLOBAL_SPEECH_PICKS, NOLABEL, 0, 4, 1},
  {kVK_F4, F4, 0, "F4", "P", "PULSE", GROUP_MODIFIER, LIT_EP_FLAG, FLAG_DUCKED,
   NOLABEL, 0, 5, 1},
  {kVK_F5, F5, 0, "F5", "DS", "DRUM\nSOME", GROUP_GLOBAL, LIT_GLOBAL_FLAG,
   GLOBAL_DRUM_CHOOSES_SOME, NOLABEL, 0, 6, 1},
  {kVK_F6, F6, 0, "F6", "AL", "AIR\nLOCK", GROUP_MODIFIER, LIT_EP_FLAG,
   FLAG_AIR_LOCKED, NOLABEL, 0, 7, 1},
  {kVK_F7, F7, 0, "F7", "AF", "FOLLOW\nAIR", GROUP_MODIFIER, LIT_EP_FLAG,
   FLAG_FOLLOWS_AIR, NOLABEL, 0, 8, 1},
  // Speech recognition: spoken commands, "press foot bass" and the like
  // (speech.h), on or off whatever is choosing the chord.
  {kVK_F8, SPEECH_COMMANDS, 0, "F8", "SR", "SPEECH\nRECOG", GROUP_GLOBAL,
   LIT_GLOBAL_FLAG, GLOBAL_SPEECH_COMMANDS, NOLABEL, 0, 9, 1},
  {kVK_F9, F9, 0, "F9", "DCN", "DRUM\nCHOOSES", GROUP_GLOBAL, LIT_GLOBAL_FLAG,
   GLOBAL_DRUM_CHOOSES, NOLABEL, 0, 10, 1},
  {kVK_F10, F10, 0, "F10", "AADD", "ALL\nDOWN", GROUP_GLOBAL, LIT_GLOBAL_FLAG,
   GLOBAL_ALL_DRUMS_DOWNBEAT, NOLABEL, 0, 11, 1},

  // ---- number row ---------------------------------------------------------
  // ` and 1-9 used to select which endpoint the modifiers act on; that's
  // shift + the endpoint's toggle key now.
  // The Breath Gate: a pad chord that sounds only while you blow, so pulsing
  // the breath chops it, or with S, D or F percussion the breath plays.  An
  // endpoint like the drones, so it toggles and selects like them.
  {kVK_ANSI_Grave, BREATH_GATE, BREATH_GATE_SELECT, "`", "BG",
   "Breath\nGate", GROUP_TOGGLE, LIT_EP_ON, ENDPOINT_BREATH, NOLABEL, 1, 0,
   1},
  // The whistle bass.  Unlike everything else on this keyboard it sends
  // nothing to handle_keypad -- it makes its own sound rather than playing a
  // fluidsynth channel -- so its note is 0 and keypad.h dispatches it by its
  // LIT_WHISTLE_ON marker instead.  Shift selects it, as with an endpoint.
  {kVK_ANSI_1, 0, 0, "1", "WH", "Whistle\nBass", GROUP_WHISTLE,
   LIT_WHISTLE_ON, 0,
   NOLABEL, 1, 1, 1},
  // Two more foot basses, cleared to different rhythmic treatments so they
  // can run alongside the original -- see clear_footbass_2 / _3.  Toggles and
  // selects like any other endpoint, on the green of the qwerty row rather
  // than the whistle's pink, because that is what they are.
  {kVK_ANSI_2, KEY_FOOTBASS_2, KEY_SELECT_FOOTBASS_2, "2", "FB2",
   "Bounce\nBass", GROUP_TOGGLE, LIT_EP_ON,
   ENDPOINT_FOOTBASS_2, NOLABEL, 1, 2, 1},
  {kVK_ANSI_3, KEY_FOOTBASS_3, KEY_SELECT_FOOTBASS_3, "3", "FB3",
   "Skip\nBass", GROUP_TOGGLE, LIT_EP_ON,
   ENDPOINT_FOOTBASS_3, NOLABEL, 1, 3, 1},
  // The breath sweep, which shapes the whole mix as you blow and leaves it be
  // when you don't.  Whole-rig.  "Sweep" first:
  // "bass sweep" would start with the whistle's Bass voice, and a spoken name
  // can't start with another.
  {kVK_ANSI_4, BASS_SWEEP, 0, "4", "SB", "SWEEP\nBASS", GROUP_GLOBAL,
   LIT_GLOBAL_FLAG, GLOBAL_BASS_SWEEP, NOLABEL, 1, 4, 1},
  // The Wind (wind.h): a wind instrument on the piano's upper keys, blown
  // with the breath controller.  Its own sound, like the whistle's, and
  // like it sends nothing to handle_keypad; shift selects it.  (Kick Duck's
  // key, once.)
  {kVK_ANSI_5, 0, 0, "5", "W", "Wind", GROUP_WHISTLE, LIT_WIND_ON, 0,
   NOLABEL, 1, 5, 1},
  // The selected endpoint only when you play hard (dig_in_level).  Not "fade
  // in", which misheard as "fade out" would take the whole rig away.
  {kVK_ANSI_6, DIG_IN, 0, "6", "DI", "DIG\nIN", GROUP_MODIFIER,
   LIT_EP_FLAG, FLAG_DIG_IN, NOLABEL, 1, 6, 1},
  // The piano's own sound, played by jammer rather than the keyboard.
  {kVK_ANSI_7, KEY_KEYBOARD, KEY_SELECT_KEYBOARD, "7", "K", "Key\nboard",
   GROUP_TOGGLE, LIT_EP_ON, ENDPOINT_KEYBOARD, NOLABEL, 1, 7, 1},
  // A second drone bass and chord, for layering two pads.  They sit over I
  // and O, where the first pair are.
  {kVK_ANSI_8, KEY_DRONE_BASS_2, KEY_SELECT_DRONE_BASS_2, "8", "Db2",
   "Pad\nBass", GROUP_TOGGLE, LIT_EP_ON,
   ENDPOINT_DRONE_BASS_2, NOLABEL, 1, 8, 1},
  {kVK_ANSI_9, KEY_DRONE_CHORD_2, KEY_SELECT_DRONE_CHORD_2, "9", "Dc2",
   "Pad\nChord", GROUP_TOGGLE,
   LIT_EP_ON, ENDPOINT_DRONE_CHORD_2, NOLABEL, 1, 9, 1},
  {kVK_ANSI_0, '0', 0, "0", "J/R", "JIG", GROUP_GLOBAL, LIT_GLOBAL_FLAG,
   GLOBAL_JIG, NOLABEL, 1, 10, 1},
  {kVK_ANSI_Minus, '-', 0, "-", "-", "VOL−", GROUP_MODIFIER, LIT_VOLUME,
   -1, NOLABEL, 1, 11, 1},
  {kVK_ANSI_Equal, '=', 0, "=", "+", "VOL+", GROUP_MODIFIER, LIT_VOLUME, 1,
   NOLABEL, 1, 12, 1},
  // Voice leading, for all the drones at once, so none jump while the rest
  // glide.
  {kVK_Delete, VOICE_LEAD_TOGGLE, 0, "del", NULL, "VOICE\nLEAD",
   GROUP_GLOBAL, LIT_GLOBAL_FLAG, GLOBAL_VOICE_LEAD, NOLABEL, 1, 13, 2},

  // ---- qwerty row: turn endpoints on and off, shift to select one ---------
  {kVK_Tab, TAB, KEY_SELECT_DRUM, "tab", "d", "Drum\nKit", GROUP_TOGGLE,
   LIT_EP_ON,
   ENDPOINT_DRUM, NOLABEL, 2, 0, 1.5},
  {kVK_ANSI_Q, 'Q', KEY_SELECT_JAWHARP, "Q", "JH", "Jaw\nharp", GROUP_TOGGLE,
   LIT_EP_ON,
   ENDPOINT_JAWHARP, NOLABEL, 2, 1.5, 1},
  {kVK_ANSI_W, 'W', KEY_SELECT_FOOTBASS, "W", "FB", "Foot\nBass",
   GROUP_TOGGLE, LIT_EP_ON,
   ENDPOINT_FOOTBASS, NOLABEL, 2, 2.5, 1},
  {kVK_ANSI_E, 'E', KEY_SELECT_ARP, "E", "ARP", "Arpeg\ngiator", GROUP_TOGGLE,
   LIT_EP_ON,
   ENDPOINT_ARP, NOLABEL, 2, 3.5, 1},
  {kVK_ANSI_R, 'R', KEY_SELECT_FLEX, "R", "FX", "Flex", GROUP_TOGGLE,
   LIT_EP_ON,
   ENDPOINT_FLEX, NOLABEL, 2, 4.5, 1},
  {kVK_ANSI_T, 'T', KEY_SELECT_LOW, "T", "L", "Low", GROUP_TOGGLE, LIT_EP_ON,
   ENDPOINT_LOW, NOLABEL, 2, 5.5, 1},
  {kVK_ANSI_Y, 'Y', KEY_SELECT_HI, "Y", "H", "Upper", GROUP_TOGGLE, LIT_EP_ON,
   ENDPOINT_HI, NOLABEL, 2, 6.5, 1},
  {kVK_ANSI_U, 'U', KEY_SELECT_OVERLAY, "U", "Ov", "Over\nlay", GROUP_TOGGLE,
   LIT_EP_ON,
   ENDPOINT_OVERLAY, NOLABEL, 2, 7.5, 1},
  {kVK_ANSI_I, 'I', KEY_SELECT_DRONE_BASS, "I", "Db", "Drone\nBass",
   GROUP_TOGGLE, LIT_EP_ON,
   ENDPOINT_DRONE_BASS, NOLABEL, 2, 8.5, 1},
  {kVK_ANSI_O, 'O', KEY_SELECT_DRONE_CHORD, "O", "Dc", "Drone\nChord",
   GROUP_TOGGLE, LIT_EP_ON,
   ENDPOINT_DRONE_CHORD, NOLABEL, 2, 9.5, 1},
  {kVK_ANSI_P, 'P', 0, "P", "II", "DOUB\nLED", GROUP_MODIFIER, LIT_EP_FLAG,
   FLAG_DOUBLED, NOLABEL, 2, 10.5, 1},
  {kVK_ANSI_LeftBracket, '[', 0, "[", "Q", "PRE\nUNIQ", GROUP_MODIFIER,
   LIT_EP_FLAG, FLAG_PRE_UNIQUE, NOLABEL, 2, 11.5, 1},
  {kVK_ANSI_RightBracket, ']', 0, "]", "↑", "OCT+", GROUP_MODIFIER,
   LIT_OCTAVE, 1, NOLABEL, 2, 12.5, 1},
  {kVK_ANSI_Backslash, '\\', 0, "\\", "↓", "OCT−", GROUP_MODIFIER,
   LIT_OCTAVE, -1, NOLABEL, 2, 13.5, 1.5},

  // ---- home row: voices, then note-shape modifiers ------------------------
  {-1, 0, 0, "caps", FILLER, 3, 0, 1.75},
  {kVK_ANSI_A, 'A', 0, "A", NULL, "SynBass\n2", GROUP_VOICE, LIT_VOICE, 39,
   "61\nRim", LIT_DRUM_VOICE, KIT_DTX_61, 3, 1.75, 1},
  {kVK_ANSI_S, 'S', 0, "S", NULL, "SynBass\n1", GROUP_VOICE, LIT_VOICE, 38,
   "Feet", LIT_DRUM_VOICE, KIT_FEET, 3, 2.75, 1},
  {kVK_ANSI_D, 'D', 0, "D", NULL, "Acou\nBass", GROUP_VOICE, LIT_VOICE, 32,
   "Stompy\nFeet", LIT_DRUM_VOICE, KIT_STOMPY_FEET, 3, 3.75, 1},
  {kVK_ANSI_F, 'F', 0, "F", NULL, "Draw\nbar", GROUP_VOICE, LIT_VOICE, 16,
   "62\nSnare", LIT_DRUM_VOICE, KIT_DTX_62, 3, 4.75, 1},
  {kVK_ANSI_G, 'G', 0, "G", NULL, "Fret\nless", GROUP_VOICE, LIT_VOICE, 35,
   "63\nElec 1", LIT_DRUM_VOICE, KIT_DTX_63, 3, 5.75, 1},
  {kVK_ANSI_H, 'H', 0, "H", NULL, "Rock\nOrgan", GROUP_VOICE, LIT_VOICE, 18,
   "Grid\nHat", LIT_EP_FLAG, FLAG_GRID_HAT, 3, 6.75, 1},
  // With the drum selected, the keys of the modifiers it has no use for are
  // kits: DOWN BEAT's and VEL's, which it always has on, and UP HIGH's,
  // CLIPPED's and SHORTER's, which it never does.  The Claps and the Spoons,
  // and three more to put one on.
  {kVK_ANSI_J, 'J', 0, "J", "DB", "DOWN\nBEAT", GROUP_MODIFIER, LIT_EP_FLAG,
   FLAG_DOWNBEAT, "Claps", LIT_DRUM_VOICE, KIT_CLAPS, 3, 7.75, 1},
  {kVK_ANSI_K, 'K', 0, "K", "UB", "UP\nBEAT", GROUP_MODIFIER, LIT_EP_FLAG,
   FLAG_UPBEAT, NOLABEL, 3, 8.75, 1},
  {kVK_ANSI_L, 'L', 0, "L", "UH", "UP\nHIGH", GROUP_MODIFIER, LIT_EP_FLAG,
   FLAG_UPBEAT_HIGH, "Spoons", LIT_DRUM_VOICE, KIT_SPOONS, 3, 9.75, 1},
  {kVK_ANSI_Semicolon, ';', 0, ";", "S", "CLIPPED", GROUP_MODIFIER,
   LIT_EP_FLAG, FLAG_SHORTISH, "", LIT_NEVER, 0, 3, 10.75, 1},
  {kVK_ANSI_Quote, '\'', 0, "'", "SS", "SHORT\nER", GROUP_MODIFIER,
   LIT_EP_FLAG, FLAG_SHORTER, "", LIT_NEVER, 0, 3, 11.75, 1},
  {-1, 0, 0, "return", FILLER, 3, 12.75, 2.25},

  // ---- bottom row: more voices, then note modifiers -----------------------
  {-1, 0, 0, "shift", FILLER, 4, 0, 2.25},
  {kVK_ANSI_Z, 'Z', 0, "Z", NULL, "Pan\nFlute", GROUP_VOICE, LIT_VOICE, 75,
   "64\nLatin", LIT_DRUM_VOICE, KIT_DTX_64, 4, 2.25, 1},
  {kVK_ANSI_X, 'X', 0, "X", NULL, "Vox\nLead", GROUP_VOICE, LIT_VOICE, 85,
   "65\nRim 2", LIT_DRUM_VOICE, KIT_DTX_65, 4, 3.25, 1},
  {kVK_ANSI_C, 'C', 0, "C", NULL, "E.\nPiano", GROUP_VOICE, LIT_VOICE, 4,
   "66\nElec 2", LIT_DRUM_VOICE, KIT_DTX_66, 4, 4.25, 1},
  {kVK_ANSI_V, 'V', 0, "V", NULL, "Bari\nSax", GROUP_VOICE, LIT_VOICE, 67,
   "68\nBassy", LIT_DRUM_VOICE, KIT_DTX_68, 4, 5.25, 1},
  {kVK_ANSI_B, 'B', 0, "B", NULL, "Saw\nLead", GROUP_VOICE, LIT_VOICE, 81,
   "69\n80s 1", LIT_DRUM_VOICE, KIT_DTX_69, 4, 6.25, 1},
  // N and M: the P-85's E.Piano 2 and Grand Piano 2 (common.h).
  {kVK_ANSI_N, 'N', 0, "N", NULL, P85_LABEL, GROUP_VOICE, LIT_VOICE,
   VOICE_P85_EPIANO2,
   "70\n80s 2", LIT_DRUM_VOICE, KIT_DTX_70, 4, 7.25, 1},
  // BREATH HARD on the drum, next to BREATH FILL: a modifier there.
  {kVK_ANSI_M, 'M', 0, "M", NULL, P85_GP2_LABEL, GROUP_VOICE, LIT_VOICE,
   VOICE_P85_GPIANO2,
   "BREATH\nHARD", LIT_EP_FLAG, FLAG_BREATH_HARD, 4, 8.25, 1},
  // CHORD means nothing to the drum, so there it's whether the breath fills
  // out the kit (drum_breath_fills), kept in the drum's chord flag.
  {kVK_ANSI_Comma, ',', 0, ",", "C", "CHORD", GROUP_MODIFIER, LIT_EP_FLAG,
   FLAG_CHORD, "BREATH\nFILL", LIT_EP_FLAG, FLAG_CHORD, 4, 9.25, 1},
  {kVK_ANSI_Period, '.', 0, ".", "V", "VEL", GROUP_MODIFIER, LIT_EP_FLAG,
   FLAG_VEL, "", LIT_NEVER, 0, 4, 10.25, 1},
  {kVK_ANSI_Slash, '/', 0, "/", "f", "FADE\nOUT", GROUP_GLOBAL,
   LIT_GLOBAL_FLAG, GLOBAL_FADED, NOLABEL, 4, 11.25, 1},
  {-1, 0, 0, "shift", FILLER, 4, 12.25, 2.75},

  // ---- bottom row: unused modifiers, then the arrows pick the mode --------
  {-1, 0, 0, "fn", FILLER, 5, 0, 1},
  {-1, 0, 0, "ctrl", FILLER, 5, 1, 1},
  // The mandolin, on the second input (mandolin.h).  Like the whistle it
  // sends nothing to handle_keypad, and shift selects it.  Left option only:
  // the window tells the two apart.
  {kVK_Option, 0, 0, "opt", "M", "Mando\nlin", GROUP_WHISTLE, LIT_MANDO_ON, 0,
   NOLABEL, 5, 2, 1},
  {-1, 0, 0, "cmd", FILLER, 5, 3, 1.25},
  {-1, 0, 0, "space", FILLER, 5, 4.25, 5},
  {-1, 0, 0, "cmd", FILLER, 5, 9.25, 1.25},
  {-1, 0, 0, "opt", FILLER, 5, 10.5, 0.75},
  {kVK_LeftArrow, LEFT, 0, "←", NULL, "MIXO\nLYDIAN", GROUP_GLOBAL, LIT_MODE,
   MODE_MIXO, NOLABEL, 5, 11.25, 1.25},
  {kVK_UpArrow, UP, 0, "↑", NULL, "MAJOR", GROUP_GLOBAL, LIT_MODE,
   MODE_MAJOR, NOLABEL, 5, 12.5, 1.25, 0.5},
  {kVK_DownArrow, DOWN, 0, "↓", NULL, "MINOR", GROUP_GLOBAL, LIT_MODE,
   MODE_MINOR, NOLABEL, 5.5, 12.5, 1.25, 0.5},
  // MODE_BETH_COHENS is the Freygish mode.
  {kVK_RightArrow, RIGHT, 0, "→", NULL, "FRAYG", GROUP_GLOBAL, LIT_MODE,
   MODE_BETH_COHENS, NOLABEL, 5, 13.75, 1.25},
};

#define N_KEYS ((int)(sizeof(KEYS) / sizeof(KEYS[0])))

#define N_LAYOUT_COLS 15.0
#define N_LAYOUT_ROWS 6.0

static const char* ENDPOINT_NAMES[N_ENDPOINTS] = {
  "Jawharp",     // ENDPOINT_JAWHARP
  "Drone Bass",  // ENDPOINT_DRONE_BASS
  "Drone Chord", // ENDPOINT_DRONE_CHORD
  "Foot Bass",   // ENDPOINT_FOOTBASS
  "Arpeggiator", // ENDPOINT_ARP
  "Flex",        // ENDPOINT_FLEX
  "Low",         // ENDPOINT_LOW
  "Upper",       // ENDPOINT_HI
  "Overlay",     // ENDPOINT_OVERLAY
  "Drum Kit",    // ENDPOINT_DRUM
  "Bounce Bass", // ENDPOINT_FOOTBASS_2
  "Skip Bass",   // ENDPOINT_FOOTBASS_3
  "Pad Bass",      // ENDPOINT_DRONE_BASS_2
  "Pad Chord",     // ENDPOINT_DRONE_CHORD_2
  "Breath Gate",   // ENDPOINT_BREATH
  "Keyboard",      // ENDPOINT_KEYBOARD
};

#endif
