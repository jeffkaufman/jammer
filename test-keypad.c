// Checks that every key in the on-screen layout actually drives jammermidilib,
// and that the lit state follows.  Runs without a synth or a window:
//
//   make test-mac

#include <assert.h>
#include <stdio.h>
#include <unistd.h>

#include "macapi.h"
#include "jammermidilib.h"
#include "voices.h"
#include "whistle.h"
#include "speechwords.h"
#include "speechgate.h"
#include "speechtiming.h"
#include "speechland.h"
#include "keylayout.h"
#include "keypad.h"
#include "numrec.h"
#include "loudness.h"
#include "talkboxmatch.h"

static int failures = 0;

// The MIDI tap, defined with the builds-and-drops tests below, which the
// drone tests above them use too.
static int n_tapped;
static void tap_midi(int action, int note, int velocity, int channel);
static int count_tapped(int action, int note, int channel);

#define CHECK(cond, ...) do {                                   \
    if (!(cond)) {                                              \
      printf("FAIL %s:%d: ", __FILE__, __LINE__);               \
      printf(__VA_ARGS__);                                      \
      printf("\n");                                             \
      failures++;                                               \
    }                                                           \
  } while (0)

static const Key* key_for_cap(const char* cap) {
  for (int i = 0; i < N_KEYS; i++) {
    if (strcmp(KEYS[i].cap, cap) == 0 && KEYS[i].label) return &KEYS[i];
  }
  return NULL;
}

static const Key* key_for_cap_note(int note) {
  for (int i = 0; i < N_KEYS; i++) {
    if (KEYS[i].label && KEYS[i].note == note) return &KEYS[i];
  }
  return NULL;
}

static void press(const char* cap) {
  const Key* key = key_for_cap(cap);
  assert(key && "no such key in the layout");
  keypad_key(key->note);
}

// The whole dispatch the window does, whistle included, so the tests exercise
// the routing rather than just the half below it: what
// -[JammerView strikeKeyAtIndex:selecting:] calls.
static void strike(const char* cap, bool selecting) {
  const Key* key = key_for_cap(cap);
  assert(key && "no such key in the layout");
  strike_key_locked(key, selecting);
}

// Shift + an endpoint's on/off key, which is how you pick which endpoint the
// modifier keys act on.
static void select_ep(const char* cap) {
  const Key* key = key_for_cap(cap);
  assert(key && "no such key in the layout");
  assert(key->select_note && "that key doesn't select an endpoint");
  keypad_key(key->select_note);
}

static bool lit(const char* cap) {
  const Key* key = key_for_cap(cap);
  assert(key);
  return key_is_lit(key);
}

// Every bound key should reach a case handle_keypad() knows about, and no two
// keys should send the same thing.
static void test_layout_is_sane() {
  for (int i = 0; i < N_KEYS; i++) {
    const Key* k = &KEYS[i];
    CHECK(k->cap != NULL, "key %d has no cap", i);
    if (!k->label) {
      CHECK(k->vk == -1 || k->note == 0,
            "unbound key %s still has a note", k->cap);
      continue;
    }
    // The whistle and the mandolin aren't fluidsynth channels and don't go
    // through handle_keypad, so their keys deliberately send nothing.
    bool whistle_key_entry = (k->lit == LIT_WHISTLE_ON ||
                              k->lit == LIT_MANDO_ON ||
                              k->lit == LIT_WIND_ON);
    CHECK(whistle_key_entry || k->note != 0,
          "bound key %s sends nothing", k->cap);
    CHECK(!whistle_key_entry || k->note == 0,
          "whistle key %s shouldn't reach handle_keypad", k->cap);
    CHECK(k->vk >= 0, "bound key %s has no virtual keycode", k->cap);
    CHECK(!k->select_note || k->lit == LIT_EP_ON,
          "key %s shift-selects but isn't an endpoint toggle", k->cap);
    for (int j = i + 1; j < N_KEYS; j++) {
      if (!KEYS[j].label) continue;
      CHECK(k->note == 0 || KEYS[j].note != k->note,
            "keys %s and %s both send %d", k->cap, KEYS[j].cap, k->note);
      CHECK(KEYS[j].vk != k->vk,
            "keys %s and %s share keycode %d", k->cap, KEYS[j].cap, k->vk);
      CHECK(!k->select_note || KEYS[j].select_note != k->select_note,
            "keys %s and %s both select %d", k->cap, KEYS[j].cap,
            k->select_note);
    }
  }

  // Nothing should overlap on screen.
  for (int i = 0; i < N_KEYS; i++) {
    for (int j = i + 1; j < N_KEYS; j++) {
      const Key* a = &KEYS[i];
      const Key* b = &KEYS[j];
      double ah = a->h > 0 ? a->h : 1, bh = b->h > 0 ? b->h : 1;
      bool x_overlap = a->x < b->x + b->w && b->x < a->x + a->w;
      bool y_overlap = a->row < b->row + bh && b->row < a->row + ah;
      CHECK(!(x_overlap && y_overlap),
            "keys %s and %s overlap", a->cap, b->cap);
    }
    CHECK(KEYS[i].x + KEYS[i].w <= N_LAYOUT_COLS + 0.001,
          "key %s runs off the right edge", KEYS[i].cap);
  }
}

static void test_select_and_toggle() {
  full_reset();

  select_ep("Q");  // shift-Q: select jawharp
  CHECK(c->selected_endpoint == ENDPOINT_JAWHARP,
        "shift-Q didn't select jawharp");
  CHECK(!c->on[ENDPOINT_JAWHARP], "selecting shouldn't switch anything on");
  CHECK(key_is_selected_endpoint(key_for_cap("Q")), "Q should show as selected");
  CHECK(!key_is_selected_endpoint(key_for_cap("W")), "W should not");

  CHECK(!lit("Q"), "jawharp starts off");
  press("Q");  // toggle jawharp on
  CHECK(c->on[ENDPOINT_JAWHARP], "Q didn't turn the jawharp on");
  CHECK(lit("Q"), "Q should be lit once the jawharp is on");
  CHECK(key_is_selected_endpoint(key_for_cap("Q")),
        "toggling shouldn't move the selection");
  press("Q");
  CHECK(!c->on[ENDPOINT_JAWHARP], "Q didn't turn the jawharp back off");

  // Every endpoint is reachable, and selecting never toggles.
  for (int i = 0; i < N_KEYS; i++) {
    if (!KEYS[i].select_note) continue;
    bool was_on = c->on[KEYS[i].arg];
    keypad_key(KEYS[i].select_note);
    CHECK(c->selected_endpoint == KEYS[i].arg,
          "shift-%s didn't select endpoint %d", KEYS[i].cap, KEYS[i].arg);
    CHECK(c->on[KEYS[i].arg] == was_on,
          "shift-%s changed whether its endpoint was on", KEYS[i].cap);
  }
}

static void test_voices() {
  full_reset();

  select_ep("R");  // select flex
  press("C");  // electric piano
  CHECK(c->voices[ENDPOINT_FLEX] == 4, "C didn't pick voice 4");
  CHECK(lit("C"), "C should be lit for the endpoint using voice 4");
  CHECK(!lit("Z"), "Z should not be lit");

  press("Z");  // pan flute
  CHECK(c->voices[ENDPOINT_FLEX] == 75, "Z didn't pick voice 75");
  CHECK(lit("Z") && !lit("C"), "lit voice didn't move to Z");

  // With drums selected the same keys pick drum sounds instead.
  select_ep("tab");
  CHECK(c->selected_endpoint == ENDPOINT_DRUM, "shift-tab didn't select drums");
  press("Z");
  press("A");
  CHECK(c->drum_voice == KIT_DTX_61, "A didn't pick the DTX500's 61");
  CHECK(lit("A"), "A should be lit for 61");
  // The lit kit's key again: no kit at all, and nothing lit.
  press("A");
  CHECK(c->drum_voice == KIT_NONE && !lit("A") && !lit("Z"),
        "A again should switch the kit off");
  press("A");
  CHECK(c->drum_voice == KIT_DTX_61 && lit("A"), "and A again should pick 61");
  CHECK(c->voices[ENDPOINT_FLEX] == 75, "picking a drum changed a voice");

  press("Z");
  CHECK(c->drum_voice == KIT_DTX_64, "Z didn't pick the DTX500's 64");
  CHECK(lit("Z"), "Z should be lit for 64");
  // The rest of the DTX500's.
  static const struct { const char* key; int kit, number; } DTX_KEYS[] = {
    {"A", KIT_DTX_61, 61}, {"F", KIT_DTX_62, 62}, {"G", KIT_DTX_63, 63},
    {"X", KIT_DTX_65, 65}, {"C", KIT_DTX_66, 66}, {"V", KIT_DTX_68, 68},
    {"B", KIT_DTX_69, 69}, {"N", KIT_DTX_70, 70}, {"Z", KIT_DTX_64, 64},
  };
  for (int i = 0; i < 9; i++) {
    press(DTX_KEYS[i].key);
    CHECK(c->drum_voice == DTX_KEYS[i].kit && lit(DTX_KEYS[i].key) &&
          KITS[c->drum_voice].program == DTX_KEYS[i].number &&
          kit_bank(c->drum_voice) == DTX_BANK &&
          atoi(key_current_label(key_for_cap(DTX_KEYS[i].key))) ==
          DTX_KEYS[i].number,
          "%s should be the DTX500's %d", DTX_KEYS[i].key,
          DTX_KEYS[i].number);
  }
  CHECK(c->voices[ENDPOINT_FLEX] == 75, "picking a kit changed a voice");
  // F1 puts the kit back too, as it does every other endpoint's voice.
  press("F1");
  CHECK(c->drum_voice == KIT_DTX_61 && lit("A") && !lit("Z"),
        "F1 on the drum should go back to the first kit");
  press("Z");

  // The voice keys with no kit on them do nothing at all with the drum
  // selected -- in particular they must not fall through and set a melodic
  // voice on a channel that's playing a percussion set.
  // S and D are the Feet and the Stompy Feet, but only with the Mac's sound
  // for them, and there's none here.
  const char* blank[] = {"S", "D"};
  for (int i = 0; i < (int)(sizeof(blank) / sizeof(blank[0])); i++) {
    int was_kit = c->drum_voice;
    int was_voice = c->voices[ENDPOINT_DRUM];
    press(blank[i]);
    CHECK(c->drum_voice == was_kit, "%s changed the kit; it should be blank",
          blank[i]);
    CHECK(c->voices[ENDPOINT_DRUM] == was_voice,
          "%s set a melodic voice on the drum channel", blank[i]);
    CHECK(!lit(blank[i]), "%s should not light up with the drum selected",
          blank[i]);
  }

  // Each kit names sounds the drum channel can actually play.
  for (int kit = 0; kit < N_KITS; kit++) {
    CHECK(KITS[kit].kick > 0 && KITS[kit].snare > 0 && KITS[kit].hihat > 0,
          "a kit is missing a sound");
  }

  // No kit on the keyboard uses a pitched kick at the moment, but the
  // support is still there and still has to work: selecting such a kit sets
  // its own channel up, the gate releases the note, and silencing the drum
  // beats the gate to it.  A held melodic note doesn't decay on its own.
  select_drum_kit(KIT_SYNTH);
  CHECK(KITS[c->drum_voice].kick_program != NO_PITCHED_KICK,
        "KIT_SYNTH should have a pitched kick");
  CHECK(KITS[c->drum_voice].kick_gate_ms > 0,
        "a pitched kick needs a gate or it drones");

  pitched_kick_note = KITS[c->drum_voice].kick;
  pitched_kick_off_at = now() + NS_PER_SEC;
  maybe_end_pitched_kick();
  CHECK(pitched_kick_note != -1, "the gate ended the kick early");
  pitched_kick_off_at = now();
  maybe_end_pitched_kick();
  CHECK(pitched_kick_note == -1, "the gate never ended the kick");

  pitched_kick_note = KITS[c->drum_voice].kick;
  endpoint_notes_off(ENDPOINT_DRUM);
  CHECK(pitched_kick_note == -1,
        "silencing the drum left the pitched kick ringing");

  select_drum_kit(KIT_RIM);
  CHECK(KITS[c->drum_voice].kick_program == NO_PITCHED_KICK,
        "the Rim kit shouldn't have a pitched kick");
  CHECK(pitched_kick_note == -1,
        "switching off a pitched-kick kit left a note sounding");
}

static void test_modifier_flags() {
  full_reset();
  select_ep("E");  // select the arp

  CHECK(!lit("["), "pre unique starts off for the arp");
  press("[");
  CHECK(c->pre_unique[ENDPOINT_ARP], "[ didn't set pre unique");
  CHECK(lit("["), "[ should be lit");
  press("[");
  CHECK(!c->pre_unique[ENDPOINT_ARP], "[ didn't clear pre unique");

  select_ep("W");  // select the foot bass
  press(",");
  CHECK(c->chord[ENDPOINT_FOOTBASS] && lit(","), "comma didn't set chord");

  // Flags are per endpoint, so switching endpoints switches what's lit.
  select_ep("E");  // select the arp
  CHECK(!lit(","), "chord leaked from the foot bass to the arp");
}

// A modifier the selected endpoint never reads draws dead, and dark even if
// it's set, since being on does nothing.
static void test_ignored_flags_are_dead() {
  full_reset();

  select_ep("R");  // flex: played from the piano, always at full velocity
  CHECK(key_is_dead(key_for_cap("P")), "II should be dead on Flex");
  CHECK(key_is_dead(key_for_cap("J")) && !lit("J"),
        "DOWN BEAT is set by default but should be dead and dark on Flex");
  CHECK(key_is_dead(key_for_cap(".")), "VEL should be dead on Flex");
  CHECK(key_is_dead(key_for_cap(",")), "CHORD should be dead on Flex");
  CHECK(!key_is_dead(key_for_cap("]")), "OCT+ should be live on Flex");
  CHECK(!key_is_dead(key_for_cap("F4")), "PULSE should be live on Flex");

  // Nor does it move Flex up, which it used to: the two octaves are for the
  // chord it builds, and the piano's endpoints don't build one.
  int plain = endpoint_note(40, ENDPOINT_FLEX);
  press(",");
  CHECK(endpoint_note(40, ENDPOINT_FLEX) == plain,
        "CHORD shouldn't move Flex's notes");
  press(",");

  select_ep("T");  // low: the piano's velocity, if asked
  CHECK(!key_is_dead(key_for_cap(".")), "VEL should be live on Low");
  CHECK(key_is_dead(key_for_cap(";")), "CLIPPED should be dead on Low");

  select_ep("W");  // the foot bass reads everything
  for (int i = 0; i < N_KEYS; i++) {
    CHECK(!key_is_dead(&KEYS[i]), "%s should be live on the foot bass",
          KEYS[i].cap);
  }

  select_ep("tab");  // the drum: no pitch to move, and CHORD's BREATH FILL
  select_drum_kit(KIT_RIM);
  CHECK(!key_is_dead(key_for_cap(",")), "BREATH FILL should be live on the "
        "drum");
  CHECK(key_is_dead(key_for_cap("]")) && key_is_dead(key_for_cap("\\")),
        "OCT should be dead on the drum");
  CHECK(!key_is_dead(key_for_cap("P")), "II should be live on the drum");

  select_ep("Q");  // the jawharp holds a note: no rhythm
  CHECK(key_is_dead(key_for_cap("P")) && key_is_dead(key_for_cap("K")),
        "II and UP BEAT should be dead on the jawharp");
  CHECK(!key_is_dead(key_for_cap("'")), "SHORTER re-strikes the jawharp");

  select_ep("I");  // a drone: II and Q are its trance gate
  CHECK(!key_is_dead(key_for_cap("P")) && !key_is_dead(key_for_cap("[")),
        "II and Q should be live on a drone");
  CHECK(key_is_dead(key_for_cap("L")), "UP HIGH should be dead on a drone");
}

static void test_octave_and_volume() {
  full_reset();
  select_ep("T");

  CHECK(!lit("]") && !lit("\\"), "octave starts at 0");
  press("]");
  CHECK(c->octave_deltas[ENDPOINT_LOW] == 1, "] didn't raise the octave");
  CHECK(lit("]") && !lit("\\"), "only OCT+ should be lit");
  press("\\");
  press("\\");
  CHECK(c->octave_deltas[ENDPOINT_LOW] == -1, "\\ didn't lower the octave");
  CHECK(lit("\\") && !lit("]"), "only OCT- should be lit");

  press("=");
  CHECK(c->volume_deltas[ENDPOINT_LOW] == 5, "= didn't raise the volume");
  CHECK(lit("="), "VOL+ should be lit");
  press("-");
  press("-");
  CHECK(c->volume_deltas[ENDPOINT_LOW] == -5, "- didn't lower the volume");
  CHECK(lit("-") && !lit("="), "only VOL- should be lit");
}

static void test_musical_mode() {
  full_reset();
  CHECK(musical_mode == MODE_MAJOR && lit("↑"), "starts in major");
  press("↓");
  CHECK(musical_mode == MODE_MINOR, "down arrow didn't select minor");
  CHECK(lit("↓") && !lit("↑"), "lit mode didn't move");
}

// Turning the drum's note-picking on should leave the foot bass set up to
// play what it picks, however things happened to be beforehand.
static void test_drum_picks_notes_defaults() {
  full_reset();

  press("F9");
  CHECK(drum_chooses_notes, "F9 didn't turn drum-picks-notes on");
  CHECK(c->on[ENDPOINT_FOOTBASS], "F9 didn't turn the foot bass on");
  CHECK(c->selected_endpoint == ENDPOINT_FOOTBASS,
        "F9 didn't select the foot bass");
  CHECK(c->voices[ENDPOINT_FOOTBASS] == 32, "F9 didn't pick acoustic bass");
  CHECK(!c->upbeat[ENDPOINT_FOOTBASS], "F9 didn't clear upbeat");
  CHECK(c->vel[ENDPOINT_FOOTBASS], "F9 didn't set vel");
  CHECK(c->octave_deltas[ENDPOINT_FOOTBASS] == 1, "F9 didn't set oct+");
  CHECK(c->volume_deltas[ENDPOINT_FOOTBASS] == 0, "F9 didn't clear the volume");

  // Off and on again lands in the same place rather than toggling back.
  press("F9");
  CHECK(!drum_chooses_notes, "F9 didn't turn drum-picks-notes off");
  CHECK(c->on[ENDPOINT_FOOTBASS], "turning it off shouldn't stop the bass");
  press("F9");
  CHECK(c->on[ENDPOINT_FOOTBASS] && c->voices[ENDPOINT_FOOTBASS] == 32 &&
        !c->upbeat[ENDPOINT_FOOTBASS] && c->vel[ENDPOINT_FOOTBASS] &&
        c->octave_deltas[ENDPOINT_FOOTBASS] == 1 &&
        c->volume_deltas[ENDPOINT_FOOTBASS] == 0,
        "a second F9 didn't leave the same setup");

  // And it overrides whatever the foot bass was doing before.
  full_reset();
  select_ep("W");
  press("Z");  // pan flute
  press("\\");  // octave down
  press("-");   // and quieter
  CHECK(c->upbeat[ENDPOINT_FOOTBASS], "upbeat is on by default for foot bass");
  CHECK(c->octave_deltas[ENDPOINT_FOOTBASS] == -1, "octave should be down");
  CHECK(c->volume_deltas[ENDPOINT_FOOTBASS] == -5, "volume should be down");
  press("F9");
  CHECK(c->voices[ENDPOINT_FOOTBASS] == 32 && !c->upbeat[ENDPOINT_FOOTBASS] &&
        c->vel[ENDPOINT_FOOTBASS] &&
        c->octave_deltas[ENDPOINT_FOOTBASS] == 1 &&
        c->volume_deltas[ENDPOINT_FOOTBASS] == 0,
        "F9 didn't override the earlier setup");

  // The pedals top out around 80, so that's stretched to the full 127.
  CHECK(dcn_velocity(0) == 0 && dcn_velocity(40) == 64 &&
        dcn_velocity(80) == 127 && dcn_velocity(110) == 127,
        "pedal velocities should stretch 0-80 to 0-127");
}

static void test_globals() {
  full_reset();
  press("0");
  CHECK(jig_time && lit("0"), "0 didn't toggle jig time");
  press("F9");
  CHECK(drum_chooses_notes && lit("F9"), "F9 didn't toggle drum-picks-notes");
  press("/");
  CHECK(fade_target == 0 && lit("/"), "/ didn't fade out");
  press("/");
  CHECK(fade_target == MAX_FADE && !lit("/"), "/ didn't fade back in");

  press("esc");
  CHECK(!jig_time && !drum_chooses_notes,
        "escape didn't reset");
}

// The breath sweep, and the Breath Gate's percussion, are told what's on
// and how hard you're blowing whenever either changes, and escape switches
// it all off.
static int told_breath;
static unsigned told_fx;
static double told_breath_gain;
static void record_breath_gain(double gain) {
  told_breath_gain = gain;
}

static void record_breath(int breath, unsigned fx) {
  told_breath = breath;
  told_fx = fx;
}

// Which endpoints have TB on, as the Mac's audio is told.
static unsigned told_talkbox;
static void record_talkbox(unsigned endpoints) {
  told_talkbox = endpoints;
}

// The Breath Gate's own sounds and the Feet, as play_breath_instruments mixes
// them, onto the synths' stem, `l`, and the drums', `r` -- the left and the
// right of a two-output device -- and the talkbox's buses, `tb_l` and
// `tb_r`, or let go if they're NULL.
static void play_breath_sides(float* l, float* r, float* tb_l, float* tb_r,
                              int len, double sr) {
  static float spare[5][4800];
  float* buses[N_BUSES];
  buses[BUS_KEYS] = spare[4];
  buses[BUS_BASS] = spare[2];
  buses[BUS_SYNTHS] = l;
  buses[BUS_MANDOLIN] = spare[3];
  buses[BUS_DRUMS] = r;
  buses[BUS_TALKBOX_LEFT] = tb_l ? tb_l : spare[0];
  buses[BUS_TALKBOX_RIGHT] = tb_r ? tb_r : spare[1];
  play_breath_instruments(buses, len, sr);
}

static void test_breath_fx() {
  full_reset();
  breath_hook = record_breath;
  press("4");
  CHECK(told_fx == BREATH_FX_SWEEP_BASS && lit("4"),
        "4 didn't switch the sweep on");
  handle_cc(CC_BREATH, 90);
  CHECK(told_breath == 90, "the breath effects weren't told the breath");
  press("4");
  CHECK(told_fx == 0 && !lit("4"), "4 again didn't switch the sweep off");
  press("4");
  press("esc");
  CHECK(told_fx == 0 && !lit("4"), "escape didn't switch the sweep off");
  breath_hook = NULL;
  full_reset();
}

// The Breath Gate on `: a drone chord like Dc, starting on Warm Pad, whose
// voice keys are the drones' pads plus its own percussion on S, D and F.  On
// one of those it plays no notes, and the Mac's audio is told to play it
// instead -- only while it's on.
static void test_breath_gate() {
  full_reset();
  breath_hook = record_breath;
  const Key* key = key_for_cap("`");
  CHECK(key && key->lit == LIT_EP_ON && key->arg == ENDPOINT_BREATH,
        "` isn't the Breath Gate");
  CHECK(is_drone(ENDPOINT_BREATH) && c->chord[ENDPOINT_BREATH] &&
        c->voices[ENDPOINT_BREATH] == VOICE_BREATH_NO_PAD &&
        c->breath_layers == BREATH_LAYER_BRUSHES,
        "the Breath Gate should start as the Brushes alone, with no pad");

  press("`");
  CHECK(c->on[ENDPOINT_BREATH] && c->selected_endpoint == ENDPOINT_BREATH,
        "` didn't switch the Breath Gate on and select it");
  CHECK(lit("J") && !lit("A") && !lit("C"),
        "J should show the Brushes on, and no pad");
  CHECK(told_fx == BREATH_FX_BRUSH, "the Brushes should be all the Mac "
        "plays");

  // Its voices are layers: each on and off by itself, and none of them
  // plays a note.  They're the home row, the blue keys.
  handle_cc(CC_BREATH, 60);
  const char* caps[] = {"S", "D", "F", "G"};
  unsigned fxs[] = {BREATH_FX_GUIRA, BREATH_FX_GUIRO, BREATH_FX_WASHBOARD,
                    BREATH_FX_RISER};
  const char* labels[] = {"Guira", "Guiro", "Wash\nboard", "Noise\nRiser"};
  for (int i = 0; i < 4; i++) {
    const Key* k = key_for_cap(caps[i]);
    CHECK(!drone_key_is_dead(k), "%s should be alive on the Breath Gate",
          caps[i]);
    CHECK(strcmp(key_current_label(k), labels[i]) == 0,
          "%s should show %s on the Breath Gate", caps[i], labels[i]);
    press(caps[i]);
    CHECK((told_fx & fxs[i]) && lit(caps[i]), "%s didn't switch on", caps[i]);
    CHECK((told_fx & BREATH_FX_BRUSH) && lit("J"),
          "%s shouldn't have stopped the Brushes", caps[i]);
    press(caps[i]);
    CHECK(!(told_fx & fxs[i]) && !lit(caps[i]),
          "%s again didn't switch it off", caps[i]);
  }

  press("J");
  press("G");
  press("S");
  CHECK(told_fx == (BREATH_FX_RISER | BREATH_FX_GUIRA) &&
        lit("G") && lit("S") && !lit("J") &&
        c->breath_layers == (BREATH_LAYER_RISER | BREATH_LAYER_GUIRA),
        "the riser and the guira should both be on, alone");
  press("`");
  CHECK(told_fx == 0, "switching it off didn't stop its layers");
  press("`");
  CHECK(told_fx == (BREATH_FX_RISER | BREATH_FX_GUIRA),
        "switching it back on didn't");

  // It has no pad: H, where the Wobble was, and the bottom row, where its
  // pads were, do nothing, and no breath or chord plays a note on it.
  const char* gone[] = {"H", "Z", "X", "C", "V", "B", "N", "M"};
  for (int i = 0; i < 8; i++) {
    const Key* k = key_for_cap(gone[i]);
    CHECK(breath_voice_for_note(k->note) < 0 && drone_voice_on_key(k) < 0 &&
          drone_key_is_dead(k),
          "%s should be empty on the Breath Gate", gone[i]);
    press(gone[i]);
    CHECK(c->voices[ENDPOINT_BREATH] == VOICE_BREATH_NO_PAD && !lit(gone[i]) &&
          told_fx == (BREATH_FX_RISER | BREATH_FX_GUIRA),
          "%s shouldn't do anything on the Breath Gate", gone[i]);
  }
  update_bass(/*force_refresh=*/true);
  handle_cc(CC_BREATH, 0);
  handle_cc(CC_BREATH, 60);
  CHECK(current_note[ENDPOINT_BREATH] == -1,
        "the Breath Gate shouldn't play notes");
  handle_cc(CC_BREATH, 0);

  // The other drones still leave B, N and M empty, and keep all ten pads.
  select_ep("9");
  CHECK(drone_key_is_dead(key_for_cap("B")), "B should be empty on Dc2");
  CHECK(strcmp(key_current_label(key_for_cap("A")), "Church\nOrgan") == 0,
        "A should still be a pad on Dc2");
  breath_hook = NULL;
  full_reset();
}

// The kit table asks for bank 128, but it's the platform's choose_voice that
// has to pass it through, and the rest of the tests stub or skip that.  When
// it clamped the bank to 127 every kit silently became a grand piano on the
// drum channel, and nothing here noticed.  So: a real synth, and read the
// program back off the channel.
static void test_percussion_bank_reaches_the_synth() {
  if (access("FluidR3_GM.sf2", R_OK) != 0) {
    printf("no soundfont here, skipping the percussion bank check\n");
    return;
  }

  // A synth with no audio driver: we only want to ask it what it's set to.
  fl_settings = new_fluid_settings();
  fluid_settings_setint(fl_settings, "synth.midi-channels", 48);
  fluid_settings_setstr(fl_settings, "synth.midi-bank-select", "gm");
  fl_synth = new_fluid_synth(fl_settings);
  fl_sfont_id = fluid_synth_sfload(fl_synth, "FluidR3_GM.sf2", 1);
  CHECK(fl_sfont_id != FLUID_FAILED, "couldn't load the soundfont");
  if (fl_sfont_id == FLUID_FAILED) return;

  int sfont, bank, program;

  select_drum_kit(KIT_808_A);
  fluid_synth_get_program(fl_synth, CHANNEL_DRUM, &sfont, &bank, &program);
  CHECK(bank == PERCUSSION_BANK,
        "drum channel is on bank %d, want the percussion bank %d",
        bank, PERCUSSION_BANK);
  CHECK(program == KITS[KIT_808_A].program,
        "drum channel is on set %d, want %d", program,
        KITS[KIT_808_A].program);

  select_drum_kit(KIT_SYNTH);
  fluid_synth_get_program(fl_synth, CHANNEL_PITCHED_KICK, &sfont, &bank,
                          &program);
  CHECK(bank == 0, "a pitched kick is a melodic program, so bank 0, not %d",
        bank);
  CHECK(program == KITS[KIT_SYNTH].kick_program,
        "pitched-kick channel is on program %d, want %d", program,
        KITS[KIT_SYNTH].kick_program);

  select_drum_kit(KIT_RIM);
  fluid_synth_get_program(fl_synth, CHANNEL_DRUM, &sfont, &bank, &program);
  CHECK(bank == PERCUSSION_BANK && program == KITS[KIT_RIM].program,
        "going back to a Standard kit left the drum channel on %d-%d",
        bank, program);

  // The kick has a channel of its own, which has to follow the drum
  // channel's kit.
  CHECK(CHANNEL_KICK != CHANNEL_DRUM && CHANNEL_KICK >= N_ENDPOINTS &&
        CHANNEL_KICK != CHANNEL_PITCHED_KICK,
        "the kick's channel should be a spare one of its own");
  fluid_synth_get_program(fl_synth, CHANNEL_KICK, &sfont, &bank, &program);
  CHECK(bank == PERCUSSION_BANK && program == KITS[KIT_RIM].program,
        "the kick's channel is on %d-%d, not the drum channel's kit",
        bank, program);

  delete_fluid_synth(fl_synth);
  delete_fluid_settings(fl_settings);
  fl_synth = NULL;
  fl_settings = NULL;
}

// N and M are the P-85's E.Piano 2 and Grand Piano 2: ordinary voice keys, so
// any endpoint can have them -- the foot basses too -- and J and K stay DOWN
// BEAT and UP BEAT everywhere.
static void test_p85_voice_keys() {
  full_reset();

  select_ep("U");  // Overlay
  CHECK(strcmp(key_current_label(key_for_cap("N")), P85_LABEL) == 0 &&
        strcmp(key_current_label(key_for_cap("M")), P85_GP2_LABEL) == 0,
        "N and M should say they're the P-85's E.Piano 2 and Grand Piano 2");
  press("N");
  CHECK(c->voices[ENDPOINT_OVERLAY] == VOICE_P85_EPIANO2 && lit("N") &&
        !lit("M"), "N should pick the P-85's E.Piano 2, not %d",
        c->voices[ENDPOINT_OVERLAY]);
  press("M");
  CHECK(c->voices[ENDPOINT_OVERLAY] == VOICE_P85_GPIANO2 && lit("M") &&
        !lit("N"), "M should pick the P-85's Grand Piano 2, not %d",
        c->voices[ENDPOINT_OVERLAY]);
  press("C");
  CHECK(c->voices[ENDPOINT_OVERLAY] == 4 && lit("C") && !lit("M"),
        "C should take Overlay back to the E.Piano");

  // J and K on Overlay are its (unused) DOWN BEAT and UP BEAT again, not
  // voices.
  int voice = c->voices[ENDPOINT_OVERLAY];
  press("J");
  press("K");
  CHECK(c->voices[ENDPOINT_OVERLAY] == voice,
        "J and K on Overlay shouldn't pick a voice");
  press("J");
  press("K");

  // A foot bass can have them too.
  select_ep("W");
  int fb = c->selected_endpoint;
  press("M");
  CHECK(c->voices[fb] == VOICE_P85_GPIANO2 && lit("M"),
        "M should give a foot bass the P-85's Grand Piano 2, not %d",
        c->voices[fb]);
  press("N");
  CHECK(c->voices[fb] == VOICE_P85_EPIANO2 && lit("N"),
        "N should give a foot bass the P-85's E.Piano 2, not %d",
        c->voices[fb]);

  // On the drum M is still BREATH HARD.
  select_ep("tab");
  bool hard = c->drum_breath_hard;
  press("M");
  CHECK(c->drum_breath_hard != hard, "M on the drum should flip BREATH HARD");
  press("M");

  // And the speech recognizer is told what to call them.
  static char phrases[600][48];
  int n = all_spoken_phrases(phrases, 600);
  bool ep2 = false, gp2 = false;
  for (int i = 0; i < n; i++) {
    if (strcmp(phrases[i], "rhodes") == 0) ep2 = true;
    if (strcmp(phrases[i], "grand piano 2") == 0) gp2 = true;
  }
  CHECK(ep2 && gp2, "the recognizer should know \"rhodes\" and "
        "\"grand piano 2\"");
}

// The P-85 comes from its own soundfont when it's there, and FluidR3's
// E.Piano when it isn't -- and being loaded mustn't shadow FluidR3's bank 0.
static void test_p85_reaches_the_synth() {
  if (access("FluidR3_GM.sf2", R_OK) != 0) {
    printf("no soundfont here, skipping the P-85 check\n");
    return;
  }
  fl_settings = new_fluid_settings();
  fluid_settings_setint(fl_settings, "synth.midi-channels", 48);
  fluid_settings_setstr(fl_settings, "synth.midi-bank-select", "gm");
  fl_synth = new_fluid_synth(fl_settings);
  fl_sfont_id = fluid_synth_sfload(fl_synth, "FluidR3_GM.sf2", 1);
  fl_p85_sfont_id = -1;
  fl_p85_gp2_sfont_id = -1;
  int sfont, bank, program;

  full_reset();
  select_ep("U");
  press("N");
  fluid_synth_get_program(fl_synth, ENDPOINT_OVERLAY, &sfont, &bank, &program);
  CHECK(sfont == fl_sfont_id && bank == 0 && program == P85_FALLBACK_PROGRAM,
        "without the P-85 soundfont Overlay should fall back to FluidR3's "
        "E.Piano, not %d:%d-%d", sfont, bank, program);
  press("M");
  fluid_synth_get_program(fl_synth, ENDPOINT_OVERLAY, &sfont, &bank, &program);
  CHECK(sfont == fl_sfont_id && bank == 0 &&
        program == P85_GP2_FALLBACK_PROGRAM,
        "without the P-85 Grand Piano 2 soundfont M should fall "
        "back to FluidR3's Grand Piano, not %d:%d-%d", sfont, bank, program);
  press("C");

  const char* p85 = "samples/p85-epiano2/p85-epiano2.sf2";
  if (access(p85, R_OK) == 0) {
    fl_p85_sfont_id = fluid_synth_sfload(fl_synth, p85, 0);
    CHECK(fl_p85_sfont_id != FLUID_FAILED, "couldn't load %s", p85);
    press("C");
    press("N");
    fluid_synth_get_program(fl_synth, ENDPOINT_OVERLAY, &sfont, &bank,
                            &program);
    CHECK(sfont == fl_p85_sfont_id && bank == P85_BANK && program == 0,
          "with the P-85 soundfont Overlay should play it, not %d:%d-%d",
          sfont, bank, program);
    // A program change that doesn't name a soundfont still gets FluidR3.
    fluid_synth_program_change(fl_synth, ENDPOINT_LOW, 0);
    fluid_synth_get_program(fl_synth, ENDPOINT_LOW, &sfont, &bank, &program);
    CHECK(sfont == fl_sfont_id,
          "the P-85 soundfont shadowed FluidR3's Grand Piano");
  } else {
    printf("no %s, skipping the loaded half of the P-85 check\n", p85);
  }

  const char* gp2 = "samples/p85-gpiano2/p85-gpiano2.sf2";
  if (access(gp2, R_OK) == 0) {
    fl_p85_gp2_sfont_id = fluid_synth_sfload(fl_synth, gp2, 0);
    CHECK(fl_p85_gp2_sfont_id != FLUID_FAILED, "couldn't load %s", gp2);
    select_ep("U");
    press("M");
    fluid_synth_get_program(fl_synth, ENDPOINT_OVERLAY, &sfont, &bank,
                            &program);
    CHECK(sfont == fl_p85_gp2_sfont_id && bank == P85_BANK && program == 1,
          "with the Grand Piano 2 soundfont M should play it, not "
          "%d:%d-%d", sfont, bank, program);
    fluid_synth_program_change(fl_synth, ENDPOINT_LOW, 0);
    fluid_synth_get_program(fl_synth, ENDPOINT_LOW, &sfont, &bank, &program);
    CHECK(sfont == fl_sfont_id,
          "the P-85 Grand Piano 2 soundfont shadowed FluidR3's Grand Piano");
  } else {
    printf("no %s, skipping the Grand Piano 2 half of the P-85 check\n", gp2);
  }

  full_reset();
  delete_fluid_synth(fl_synth);
  delete_fluid_settings(fl_settings);
  fl_synth = NULL;
  fl_settings = NULL;
  fl_p85_sfont_id = -1;
  fl_p85_gp2_sfont_id = -1;
}

// The two foot basses on 2 and 3 exist to be the original plus a fixed set of
// flags, so what's worth pinning down is exactly which flags -- a derivation
// nobody can check by looking at it is one that quietly drifts.
static void test_extra_footbasses() {
  full_reset();

  struct { const char* cap; int endpoint; const char* name; }
  keys[] = {
    {"2", ENDPOINT_FOOTBASS_2, "foot bass 2"},
    {"3", ENDPOINT_FOOTBASS_3, "foot bass 3"},
  };

  for (int i = 0; i < 2; i++) {
    const Key* key = key_for_cap(keys[i].cap);
    CHECK(key != NULL && key->lit == LIT_EP_ON &&
          key->arg == keys[i].endpoint,
          "%s isn't the %s key", keys[i].cap, keys[i].name);

    CHECK(!c->on[keys[i].endpoint], "%s starts off", keys[i].name);
    press(keys[i].cap);
    CHECK(c->on[keys[i].endpoint], "%s didn't switch %s on",
          keys[i].cap, keys[i].name);
    CHECK(lit(keys[i].cap), "%s should be lit once %s is on",
          keys[i].cap, keys[i].name);
    press(keys[i].cap);
    CHECK(!c->on[keys[i].endpoint], "%s didn't switch %s back off",
          keys[i].cap, keys[i].name);

    select_ep(keys[i].cap);
    CHECK(c->selected_endpoint == keys[i].endpoint,
          "shift-%s didn't select %s", keys[i].cap, keys[i].name);
  }

  // 2 is the foot bass with a shorter note and the doubling: FB + SS + II.
  CHECK(c->downbeat[ENDPOINT_FOOTBASS_2], "fb2 keeps the downbeat");
  CHECK(c->upbeat[ENDPOINT_FOOTBASS_2], "fb2 keeps the upbeat");
  CHECK(c->upbeat_high[ENDPOINT_FOOTBASS_2], "fb2 keeps the high upbeat");
  CHECK(c->shorter[ENDPOINT_FOOTBASS_2], "fb2 is SS");
  CHECK(c->doubled[ENDPOINT_FOOTBASS_2], "fb2 is II");
  CHECK(!c->shortish[ENDPOINT_FOOTBASS_2], "fb2 is not S");
  CHECK(c->voices[ENDPOINT_FOOTBASS_2] == 39,
        "fb2 plays the foot bass's own voice");

  // 3 adds the shortish, drops the downbeat, and takes the S key's voice:
  // FB + S + s + SS + DB off + II.
  CHECK(!c->downbeat[ENDPOINT_FOOTBASS_3], "fb3 has the downbeat off");
  CHECK(c->upbeat[ENDPOINT_FOOTBASS_3], "fb3 keeps the upbeat");
  CHECK(c->upbeat_high[ENDPOINT_FOOTBASS_3], "fb3 keeps the high upbeat");
  CHECK(c->shortish[ENDPOINT_FOOTBASS_3], "fb3 is S");
  CHECK(c->shorter[ENDPOINT_FOOTBASS_3], "fb3 is SS");
  CHECK(c->doubled[ENDPOINT_FOOTBASS_3], "fb3 is II");
  CHECK(c->voices[ENDPOINT_FOOTBASS_3] == 38,
        "fb3 plays SynBass 1, the S key's voice");

  // And the one they were derived from is untouched by any of it.
  CHECK(c->downbeat[ENDPOINT_FOOTBASS] && c->upbeat[ENDPOINT_FOOTBASS] &&
        c->upbeat_high[ENDPOINT_FOOTBASS] &&
        !c->shortish[ENDPOINT_FOOTBASS] && !c->shorter[ENDPOINT_FOOTBASS] &&
        !c->doubled[ENDPOINT_FOOTBASS] &&
        c->voices[ENDPOINT_FOOTBASS] == 39,
        "the original foot bass should be exactly as it was");

  // They are foot basses everywhere it matters, not just in their defaults.
  CHECK(is_footbass(ENDPOINT_FOOTBASS_2) && is_footbass(ENDPOINT_FOOTBASS_3),
        "both should count as foot basses");
  CHECK(!is_footbass(ENDPOINT_ARP) && !is_footbass(ENDPOINT_DRUM),
        "and nothing else should");

  // The pitched kick moved out of the endpoints' way to make room; if it
  // ever moves back on top of one, a kit's kick plays down an endpoint.
  CHECK(CHANNEL_PITCHED_KICK >= N_ENDPOINTS,
        "the pitched kick is sitting on endpoint %d", CHANNEL_PITCHED_KICK);
}

// The whistle is an instrument on this keyboard but not an endpoint, so the
// thing to check is that the selection actually redirects the shared keys --
// and, just as much, that it puts them back.
// A note held into the vocoder keeps sounding: the gate that keeps the room
// out mustn't take a long note for the room.  It used to, after about five
// seconds.  And once the note stops, the room alone doesn't drone the chord,
// even a room that's got louder -- once it's been that loud long enough.
static double vocoder_rms(double hz, double level, double seconds) {
  double chord_hz[VOCODER_VOICES], chord_weight[VOCODER_VOICES];
  int n = vocoder_chord(chord_hz, chord_weight);
  static double phase;
  static uint32_t r = 7;
  double sum = 0;
  int frames = (int)(48000 * seconds), tail = 4800;
  for (int i = 0; i < frames; i++) {
    phase += hz / 48000;
    if (phase >= 1) phase -= 1;
    r ^= r << 13;
    r ^= r >> 17;
    r ^= r << 5;
    double room = 0.001 * ((double)r / 2147483648.0 - 1);
    float in = (float)(level * sin(2 * M_PI * phase) + room);
    float out = vocoder_process(&vocoder, in, chord_hz, chord_weight, n, 1);
    if (i >= frames - tail) sum += (double)out * out;
  }
  return sqrt(sum / tail);
}

// Each vocal effect makes a sound of the voice, and none of the room: the
// gate in front of them keeps the band in the microphone out of the PA.
static void test_voice_fx() {
  // Robot rings with the whole chord, the third once it's known.
  VfxBlock chord;
  atomic_store(&audio_chord_root, 26);  // D
  atomic_store(&audio_chord_third, 3);  // minor
  atomic_store(&audio_chord_fifth, 7);
  vfx_block(&chord);
  CHECK(fabs(chord.carrier_hz[0] - midi_hz(50)) < 1e-6 &&
        fabs(chord.carrier_hz[1] - midi_hz(53)) < 1e-6 &&
        chord.carrier_weight[1] > 0 &&
        fabs(chord.carrier_hz[2] - midi_hz(57)) < 1e-6,
        "Robot should ring D, F and A for D minor");
  atomic_store(&audio_chord_third, 0);
  vfx_block(&chord);
  CHECK(chord.carrier_weight[1] == 0, "and no third before it's known");

  // Voice Bass goes an octave under the voice, whatever the rig is playing:
  // a voice at 150Hz comes out at 75Hz, over a G bass or any other.
  atomic_store(&audio_bass_note, 31);   // G, which it should pay no mind
  vfx_prepare(48000);
  vfx_block(&chord);
  static float sung[48000];
  double phase = 0;
  for (int i = 0; i < 48000; i++) {
    phase += 150.0 / 48000;
    if (phase >= 1) phase -= 1;
    double v = 0;
    for (int h = 1; h <= 20; h++) v += sin(2 * M_PI * h * phase) / (h * h);
    if (i == 24000) atomic_store(&audio_bass_note, 28);  // E, midway
    sung[i] = vfx_process(VFX_BASS, (float)(0.1 * v), &chord);
  }
  CHECK(fabs(vfx.pitch_hz - 150) < 3,
        "Voice Bass heard %.1fHz for a voice at 150Hz", vfx.pitch_hz);
  CHECK(fabs(vfx.sub_hz - 75) < 2, "Voice Bass's sub is at %.1fHz, not 75",
        vfx.sub_hz);
  // And what comes out is at 75Hz: the lag its last half second best
  // matches itself at, over a bass's range.
  int best_lag = 0;
  double best = -1;
  for (int lag = 48000 / 200; lag <= 48000 / 50; lag++) {
    double xy = 0, xx = 0, yy = 0;
    for (int i = 24000; i < 48000 - lag; i++) {
      xy += (double)sung[i] * sung[i + lag];
      xx += (double)sung[i] * sung[i];
      yy += (double)sung[i + lag] * sung[i + lag];
    }
    double r = xy / sqrt(xx * yy + 1e-20);
    if (r > best) {
      best = r;
      best_lag = lag;
    }
  }
  CHECK(fabs(48000.0 / best_lag - 75) < 2,
        "Voice Bass came out at %.0fHz, not 75", 48000.0 / best_lag);
  // Without clicks, as the voice's pitch moves and it stops and starts: no
  // sample jumps further from the last than a smooth signal at that level
  // could.  Grains that changed length partway through jumped ten times that.
  vfx_prepare(48000);
  vfx_block(&chord);
  double worst = 0, prev = 0;
  phase = 0;
  for (int i = 0; i < 48000 * 6; i++) {
    double t = i / 48000.0, ft = fmod(t, 1.0);
    double on = fmin(1, fmin(ft / 0.01, fmax(0, (0.8 - ft) / 0.01)));
    phase += (165 + 35 * sin(2 * M_PI * t / 3)) / 48000;
    if (phase >= 1) phase -= 1;
    double v = 0;
    for (int h = 1; h <= 20; h++) v += sin(2 * M_PI * h * phase) / (h * h);
    float y = vfx_process(VFX_BASS, (float)(on * 0.1 * v + 0.0005 * sin(i)),
                          &chord);
    if (i > 48000 && fabs(y - prev) > worst) worst = fabs(y - prev);
    prev = y;
  }
  CHECK(worst < 0.02, "Voice Bass clicks: a %.3f jump in one sample", worst);
  atomic_store(&audio_bass_note, 26);

  // Saw Bass goes an octave under the voice too.
  vfx_prepare(48000);
  phase = 0;
  for (int i = 0; i < 48000; i++) {
    phase += 150.0 / 48000;
    if (phase >= 1) phase -= 1;
    double v = 0;
    for (int h = 1; h <= 20; h++) v += sin(2 * M_PI * h * phase) / (h * h);
    sung[i] = vfx_process(VFX_SAW, (float)(0.1 * v), &chord);
  }
  CHECK(fabs(vfx.sub_hz - 75) < 2, "Saw Bass is at %.1fHz, not 75",
        vfx.sub_hz);
  double saw_rms = 0;
  for (int i = 24000; i < 48000; i++) saw_rms += (double)sung[i] * sung[i];
  CHECK(sqrt(saw_rms / 24000) > 0.01, "Saw Bass is silent");

  // Wah goes an octave under a voice at 150Hz too: the output's best
  // self-match over a bass's range is at 75Hz.
  int more[] = {VFX_WAH};
  for (int m = 0; m < 1; m++) {
    vfx_prepare(48000);
    phase = 0;
    for (int i = 0; i < 48000; i++) {
      phase += 150.0 / 48000;
      if (phase >= 1) phase -= 1;
      double v = 0;
      for (int h = 1; h <= 20; h++) v += sin(2 * M_PI * h * phase) / (h * h);
      sung[i] = vfx_process(more[m], (float)(0.1 * v), &chord);
    }
    double want = 75;
    int lag = 0;
    double best_r = -1;
    for (int l = 48000 / 200; l <= 48000 / 30; l++) {
      double xy = 0, xx = 0, yy = 0;
      for (int i = 24000; i < 48000 - l; i++) {
        xy += (double)sung[i] * sung[i + l];
        xx += (double)sung[i] * sung[i];
        yy += (double)sung[i + l] * sung[i + l];
      }
      double r = xy / sqrt(xx * yy + 1e-20);
      if (r > best_r + 1e-3) {  // the first of equals: the fundamental
        best_r = r;
        lag = l;
      }
    }
    CHECK(fabs(48000.0 / lag - want) < 2, "%s came out at %.1fHz, not %.1f",
          WHISTLE_FX[more[m]].name, 48000.0 / lag, want);
  }

  // Both basses at once share the one pitch, listened for once a sample, and
  // both sound: the way whistle_mix runs them side by side.
  vfx_prepare(48000);
  phase = 0;
  double both[2] = {0, 0};
  for (int i = 0; i < 48000; i++) {
    phase += 150.0 / 48000;
    if (phase >= 1) phase -= 1;
    double v = 0;
    for (int h = 1; h <= 20; h++) v += sin(2 * M_PI * h * phase) / (h * h);
    VfxInput in = vfx_input((float)(0.1 * v), true);
    float a = vfx_effect(VFX_BASS, in, &chord);
    float s2 = vfx_effect(VFX_SAW, in, &chord);
    if (i >= 24000) {
      both[0] += (double)a * a;
      both[1] += (double)s2 * s2;
    }
  }
  CHECK(fabs(vfx.sub_hz - 75) < 2 && fabs(vfx.pitch_hz - 150) < 3,
        "both basses together are at %.1fHz, not 75", vfx.sub_hz);
  CHECK(both[0] > 0 && both[1] > 0, "both basses together should sound");

  for (int fx = VFX_ROBOT; fx < N_VFX; fx++) {
    vfx_prepare(48000);
    VfxBlock b;
    vfx_block(&b);
    static uint32_t r = 3;
    double voice = 0, room = 0, phase = 0;
    for (int i = 0; i < 48000 * 4; i++) {
      r ^= r << 13;
      r ^= r >> 17;
      r ^= r << 5;
      double hiss = 0.001 * ((double)r / 2147483648.0 - 1);
      // Two seconds of room, then a second of a voice at 150Hz, then the
      // room again, for as long as a tail might ring.
      bool talking = i >= 48000 * 2 && i < 48000 * 3;
      phase += 150.0 / 48000;
      if (phase >= 1) phase -= 1;
      double v = 0;
      for (int h = 1; h <= 20; h++) v += sin(2 * M_PI * h * phase) / (h * h);
      float in = (float)(hiss + (talking ? 0.1 * v : 0));
      float out = vfx_process(fx, in, &b);
      double e = (double)out * out;
      if (talking) voice += e;
      else if (i < 48000 * 2) room += e;
    }
    voice = sqrt(voice / 48000);
    room = sqrt(room / (48000 * 2));
    CHECK(voice > 0.005, "%s is %.4f for a voice", WHISTLE_FX[fx].name, voice);
    CHECK(room < voice * 0.01, "%s lets the room through: %.4f",
          WHISTLE_FX[fx].name, room);
  }
}

// The whistle guard keeps whistled notes out of the vocal effects and lets
// a voice through, going by the whistle's own pitch detector: a whistle at
// 1kHz and a vowel at 150Hz, each a second long, after the room.
static double guarded_share(bool whistle) {
  static struct Engine e;
  engine_init(&e, 48000);
  pitch_set_gate(&e.detector, (float)whistle_gate_margin(5));
  WhistleGuard g;
  whistle_guard_init(&g, 48000);
  static uint32_t r = 9;
  double phase = 0, in_energy = 0, out_energy = 0;
  for (int i = 0; i < 48000 * 2; i++) {
    r ^= r << 13;
    r ^= r >> 17;
    r ^= r << 5;
    double x = 0.0005 * ((double)r / 2147483648.0 - 1);
    if (i >= 48000) {
      double t = (i - 48000) / 48000.0;
      double env = fmin(1, t / 0.01) * fmin(1, (1 - t) / 0.01);
      phase += (whistle ? 1000.0 : 150.0) / 48000;
      if (phase >= 1) phase -= 1;
      double v = 0;
      if (whistle) {
        v = sin(2 * M_PI * phase);
      } else {
        for (int h = 1; h <= 20; h++) v += sin(2 * M_PI * h * phase) / (h * h);
      }
      x += 0.1 * env * v;
    }
    float l, rr;
    engine_process_stereo(&e, (float)x, &l, &rr);
    float y = whistle_guard_run(&g, (float)x, e.detector.hint.voiced ||
      e.detector.hint.confidence > WHISTLE_GUARD_CONFIDENCE);
    if (i >= 48000) {
      in_energy += x * x;
      out_energy += (double)y * y;
    }
  }
  return out_energy / in_energy;
}

static void test_whistle_guard() {
  double whistled = guarded_share(true), spoken = guarded_share(false);
  CHECK(whistled < 0.05, "%.0f%% of a whistle got through to the effects",
        100 * whistled);
  CHECK(spoken > 0.9, "only %.0f%% of a voice got through to the effects",
        100 * spoken);
}

// The effects' own gate: a voice under it doesn't open them, however quiet
// the room, and one over it does.
static void test_fx_gate() {
  for (int db = -20; db >= -40; db -= 20) {
    room_gate_threshold = pow(10, db / 20.0);
    RoomGate g;
    room_gate_init(&g, 48000);
    double phase = 0, open = 0;
    for (int i = 0; i < 48000; i++) {
      phase += 300.0 / 48000;
      if (phase >= 1) phase -= 1;
      float in = (float)(i < 24000 ? 0 : 0.03 * sin(2 * M_PI * phase));
      open = room_gate_run(&g, in);
    }
    CHECK(db == -20 ? open == 0 : open == 1,
          "a -30dB voice against a %ddB gate left it %.2f open", db, open);
  }
  room_gate_threshold = pow(10, VFX_GATE_DEFAULT_DB / 20.0);

  // The menu's None switches them all off.
  whistle_choose_fx(VFX_BIT(VFX_ROBOT) | VFX_BIT(VFX_BASS));
  CHECK(atomic_load(&whistle_pub_fx) ==
          (VFX_BIT(VFX_ROBOT) | VFX_BIT(VFX_BASS)),
        "two effects didn't reach the audio");
  whistle_choose_fx(0);
  CHECK(atomic_load(&whistle_pub_fx) == 0, "None didn't switch them off");
  whistle_fx_gate_db = -30;
  whistle_publish();
  CHECK(atomic_load(&whistle_pub_fx_gate_db) == -30,
        "the gate didn't reach the audio");
  whistle_fx_gate_db = VFX_GATE_DEFAULT_DB;
  whistle_publish();
}

static void test_vocoder_holds() {
  vocoder_prepare(&vocoder, 48000);
  vocoder_rms(0, 0, 3);
  double early = vocoder_rms(1000, 0.05, 1);
  CHECK(early > 0.01, "the vocoder should sound for a note (%.4f)", early);
  double late = vocoder_rms(1000, 0.05, 14);
  CHECK(late > early * 0.5,
        "a note held 15s into the vocoder faded from %.4f to %.4f", early,
        late);
  double room = vocoder_rms(0, 0, 5);
  CHECK(room < early * 0.05, "the room alone droned the vocoder (%.4f)", room);
  vocoder_rms(1000, 0.01, 25);
  double louder = vocoder_rms(1000, 0.01, 1);
  CHECK(louder < early * 0.05,
        "a room that got louder still droned it after 25s (%.4f)", louder);
}

// The mandolin: on from the start, left option on and off and shift-left
// option to select it, its voices on the keys, and its sound through.
static void test_mandolin() {
  full_reset();
  whistle_reset();
  mando_reset();

  const Key* opt = key_for_cap("opt");
  CHECK(opt != NULL && opt->lit == LIT_MANDO_ON && opt->vk == kVK_Option,
        "left option should be the mandolin");
  CHECK(mando_on && lit("opt"), "the mandolin should start on");

  strike("opt", false);
  CHECK(!mando_on && !lit("opt"), "option didn't switch the mandolin off");
  CHECK(mando_selected && key_is_selected_endpoint(opt),
        "toggling should select, as it does the whistle");
  strike("opt", false);
  CHECK(mando_on, "option didn't switch it back on");

  // Selecting the whistle or an endpoint takes the keys back, and selecting
  // the mandolin takes them from the whistle.
  strike("1", true);
  CHECK(whistle_selected && !mando_selected,
        "shift-1 should select the whistle instead");
  strike("opt", true);
  CHECK(mando_selected && !whistle_selected && mando_on,
        "shift-option should select the mandolin without switching it");
  CHECK(!key_is_selected_endpoint(key_for_cap("1")), "nor show the whistle");

  // Its voices, each on and off, and nothing an endpoint's.
  select_ep("R");
  strike("opt", true);
  int flex_voice = c->voices[ENDPOINT_FLEX];
  for (int v = 0; v < N_MANDO_VOICES; v++) {
    char cap[2] = {(char)MANDO_VOICES[v].note, 0};
    const Key* key = key_for_cap_note(MANDO_VOICES[v].note);
    CHECK(key != NULL && !key_is_dead(key), "%s should be live",
          MANDO_VOICES[v].name);
    CHECK(key && strcmp(key_current_label(key), MANDO_VOICES[v].label) == 0,
          "%s's key should say so", MANDO_VOICES[v].name);
    strike(key ? key->cap : cap, false);
    CHECK(mando_voices == MANDO_BIT(v) && key && key_is_lit(key),
          "%s's key didn't switch it on", MANDO_VOICES[v].name);
    strike(key ? key->cap : cap, false);
    CHECK(mando_voices == 0, "%s's key didn't switch it off",
          MANDO_VOICES[v].name);
  }
  CHECK(c->voices[ENDPOINT_FLEX] == flex_voice,
        "a mandolin voice key changed an endpoint's voice");
  CHECK(key_is_dead(key_for_cap("K")) && key_is_dead(key_for_cap(";")) &&
        key_is_dead(key_for_cap("]")), "keys it doesn't use should be dead");
  bool flex_downbeat = c->downbeat[ENDPOINT_FLEX];
  strike("J", false);
  strike("J", false);
  strike("K", false);
  CHECK(c->downbeat[ENDPOINT_FLEX] == flex_downbeat,
        "the row keys should be the mandolin's, not the endpoint's");
  // F2 is its TB: the mandolin to the talkbox, not the endpoint's.
  bool flex_talkbox = c->talkbox[ENDPOINT_FLEX];
  CHECK(!key_is_dead(key_for_cap("F2")) && !lit("F2"),
        "F2 should be the mandolin's TB, off");
  strike("F2", false);
  CHECK(mando_talkbox && atomic_load(&mando_pub_talkbox) && lit("F2") &&
        c->talkbox[ENDPOINT_FLEX] == flex_talkbox,
        "F2 should send the mandolin to the talkbox, not an endpoint");
  strike("F2", false);
  CHECK(!mando_talkbox && !atomic_load(&mando_pub_talkbox),
        "F2 again should bring the mandolin back");
  strike("F2", false);
  select_ep("R");
  strike("R", true);
  CHECK(!mando_selected, "shift over an endpoint should take the keys back");

  // esc: back to on, with nothing over it.
  mando_on = false;
  mando_voices = MANDO_BIT(MANDO_BOOST);
  strike("esc", false);
  CHECK(mando_on && !mando_voices && !mando_selected && !mando_talkbox,
        "esc should leave the mandolin on and plain, off the talkbox");
}

// A block of the mandolin through, from `in`, `n` samples at 48kHz; the
// last one's output.
static float mando_left_peak;  // what mando_run's last block put on the synths' stem

static float mando_run(double hz, double amp, int n, bool harmonics) {
  static float in[480];
  float last = 0;
  static double phase;
  for (int done = 0; done < n; done += 480) {
    for (int i = 0; i < 480; i++) {
      phase += hz / 48000;
      double x = sin(2 * M_PI * phase);
      if (harmonics) {
        x += 0.5 * sin(4 * M_PI * phase) + 0.3 * sin(6 * M_PI * phase);
      }
      in[i] = (float)(amp * x);
    }
    mando_process(in, 480, 48000);
    last = mando_block[479] + mando_voice_block[479];
    float stems[N_STEMS][480] = {{0}};
    float* out[N_STEMS];
    for (int b = 0; b < N_STEMS; b++) out[b] = stems[b];
    const float* left = stems[BUS_SYNTHS];
    mando_add(out, N_STEMS, 480);
    mando_left_peak = 0;
    for (int i = 0; i < 480; i++) {
      mando_left_peak = fmaxf(mando_left_peak, fabsf(left[i]));
    }
    float gain = atomic_load(&mando_gain);  // mando_add's, which it scales by
    CHECK(fabs(stems[BUS_MANDOLIN][479] - gain * mando_block[479]) < 1e-6 &&
          fabs(left[479] - gain * mando_voice_block[479]) < 1e-6 &&
          stems[BUS_BASS][479] == 0 && stems[BUS_DRUMS][479] == 0,
          "the mandolin on its stem and its voices on the synths'");
  }
  return last;
}

static void test_mandolin_sound() {
  mando_reset();
  mando_prepare(48000);

  // Straight through, then louder, then muted for the tuner, then off.
  float in = 0;
  mando_run(440, 0.1, 4800, false);
  for (int i = 0; i < 480; i++) {
    CHECK(fabsf(mando_block[i]) <= 0.1001f, "straight through went over");
  }
  double peak = 0;
  for (int i = 0; i < 480; i++) peak = fmax(peak, fabs(mando_block[i]));
  CHECK(fabs(peak - 0.1) < 0.002, "straight through peaks at %.4f", peak);
  (void)in;

  mando_voices = MANDO_BIT(MANDO_BOOST);
  mando_publish();
  mando_run(440, 0.1, 4800, false);
  peak = 0;
  for (int i = 0; i < 480; i++) peak = fmax(peak, fabs(mando_block[i]));
  CHECK(fabs(20 * log10(peak / 0.1) - 6) < 0.3, "Boost is %+.1fdB, not +6",
        20 * log10(peak / 0.1));

  // The tuner, to a cent, on each open string and harmonics.
  mando_voices = MANDO_BIT(MANDO_TUNER) | MANDO_BIT(MANDO_BOOST);
  mando_publish();
  for (int s = 0; s < 4; s++) {
    double hz = 440 * pow(2, (MANDO_STRINGS[s] - 69) / 12.0);
    mando_run(hz * pow(2, 7 / 1200.0), 0.05, 9600, s % 2);
    double heard = atomic_load(&mando_meter_hz) / 100.0;
    double cents = 1200 * log2(heard / hz);
    CHECK(fabs(cents - 7) < 1.5, "the tuner heard string %d %+.1f cents off,"
          " not +7", s + 1, cents);
    peak = 0;
    for (int i = 0; i < 480; i++) peak = fmax(peak, fabs(mando_block[i]));
    CHECK(peak < 1e-6, "the tuner should mute the mandolin");
  }
  mando_run(440, 0.0001, 9600, false);
  CHECK(atomic_load(&mando_meter_hz) == 0, "the tuner heard a note in hiss");

  // Bass: the whistle's, reaching down to the mandolin's G.
  mando_voices = MANDO_BIT(MANDO_BASS);
  mando_publish();
  mando_run(196, 0.2, 24000, true);
  const struct PitchHint* h = &mando.engine.detector.hint;
  CHECK(h->voiced && fabs(1200 * log2(h->freq / 196)) < 20,
        "the Bass didn't find a mandolin's G (%s, %.1fHz)",
        h->voiced ? "voiced" : "unvoiced", h->freq);

  // And the rest make a sound over it: all but Breath FX, which is a
  // setting.
  for (int v = MANDO_VOCODER; v < N_MANDO_VOICES; v++) {
    if (v == MANDO_BREATH || v >= MANDO_DRIVE) continue;
    mando_prepare(48000);
    mando_voices = MANDO_BIT(v);
    mando_publish();
    float dry[480];
    mando_run(330, 0.2, 24000, true);
    memcpy(dry, mando_voice_block, sizeof(dry));
    CHECK(mando_left_peak > 0.05, "%s isn't on the left",
          MANDO_VOICES[v].name);
    mando_on = true;
    mando_voices = 0;
    mando_publish();
    mando_run(330, 0.2, 4800, true);
    double diff = 0;
    for (int i = 0; i < 480; i++) diff = fmax(diff, fabs(dry[i]));
    CHECK(diff > 0.05, "%s made nothing", MANDO_VOICES[v].name);
  }

  // Its own gate: a -30dB mandolin under a -20dB gate plays neither of the
  // voices that make something out of nothing, and over a -40dB one plays
  // them, whatever the whistle's gate says.  The others pass what comes in,
  // gate or no gate.
  int gated[] = {MANDO_VOCODER, MANDO_BASS, MANDO_SYNTH, MANDO_DRONE,
                 MANDO_SHIMMER};
  for (int g = 0; g < 5; g++) {
    int v = gated[g];
    bool gates = v == MANDO_VOCODER || v == MANDO_BASS || v == MANDO_SYNTH;
    for (int db = -20; db >= -40; db -= 20) {
      mando_prepare(48000);
      whistle_fx_gate_db = -60 - db;
      mando_voices = MANDO_BIT(v);
      mando_set_gate(db);
      mando_run(330, 0, 48000, true);
      mando_run(330, 0.03 / 1.8, 24000, true);
      peak = 0;
      for (int i = 0; i < 480; i++) {
        peak = fmax(peak, fabs(mando_voice_block[i]));
      }
      CHECK(db == -20 && gates ? peak < 1e-3 : peak > 1e-3,
            "a -30dB mandolin against a %ddB gate gave %s %.4f", db,
            MANDO_VOICES[v].name, peak);
    }
  }
  whistle_fx_gate_db = VFX_GATE_DEFAULT_DB;
  mando_set_gate(VFX_GATE_DEFAULT_DB);

  // Its level: all of it, the mandolin and its voices, wherever they go.
  mando_prepare(48000);
  mando_voices = MANDO_BIT(MANDO_VOCODER);
  mando_publish();
  atomic_store(&mando_gain, 0.5f * MANDO_GAIN);
  mando_run(330, 0.2, 24000, true);  // checks both sides are halved
  CHECK(mando_left_peak > 0.01, "halved, the voices should still be heard");
  atomic_store(&mando_gain, MANDO_GAIN);

  mando_on = false;
  mando_publish();
  mando_run(440, 0.1, 4800, false);
  peak = 0;
  for (int i = 0; i < 480; i++) peak = fmax(peak, fabs(mando_block[i]));
  CHECK(peak < 1e-6, "switched off, the mandolin should be silent");
  mando_reset();
}

// A strummed mandolin chord, G3 D4 B4 G5, each string a plucked, decaying
// saw-ish tone, struck every `period` samples: or, `scratch`, a muted chop,
// a burst of noise dying in 15ms.  Sample `i`.
static float mando_strum(long i, long period, bool scratch) {
  static const double hz[4] = {196.0, 293.66, 493.88, 783.99};
  long t = i % period;
  double since = (double)t / 48000;
  if (scratch) {
    static uint32_t noise = 12345;
    noise ^= noise << 13;
    noise ^= noise >> 17;
    noise ^= noise << 5;
    return (float)(0.3 * exp(-since / 0.015) *
                   ((double)noise / 2147483648.0 - 1));
  }
  double x = 0;
  for (int s = 0; s < 4; s++) {
    for (int h = 1; h <= 6; h++) {
      x += sin(2 * M_PI * hz[s] * h * since) / (h * 1.5);
    }
  }
  return (float)(0.06 * exp(-since / 0.4) * x);
}

// Run `seconds` of strums through, returning the RMS of the right (the
// mandolin) and of the voices, over the last `measure_s` of it.
static void mando_strums(double seconds, long period, bool scratch,
                         double measure_s, double* dry_rms,
                         double* voice_rms) {
  long total = (long)(seconds * 48000), from = total -
    (long)(measure_s * 48000);
  static long i;
  double dry = 0, voice = 0;
  long n = 0;
  for (long done = 0; done < total; done += 480) {
    float in[480];
    for (int k = 0; k < 480; k++) {
      in[k] = seconds > 0 && period > 0
        ? mando_strum(i++, period, scratch) : 0;
    }
    mando_process(in, 480, 48000);
    if (done < from) continue;
    for (int k = 0; k < 480; k++) {
      dry += mando_block[k] * mando_block[k];
      voice += mando_voice_block[k] * mando_voice_block[k];
      n++;
    }
  }
  if (dry_rms) *dry_rms = sqrt(dry / fmax(1, n));
  if (voice_rms) *voice_rms = sqrt(voice / fmax(1, n));
}

// The signal's level at `hz`, by Goertzel, over the first `n` of `buf`,
// Hann windowed so a tone a little off `hz` still counts.
static double goertzel(const float* buf, int n, double hz) {
  double k = 2 * cos(2 * M_PI * hz / 48000), a = 0, b = 0;
  for (int i = 0; i < n; i++) {
    double w = 0.5 - 0.5 * cos(2 * M_PI * i / n);
    double c = w * buf[i] + k * a - b;
    b = a;
    a = c;
  }
  return sqrt(a * a + b * b - k * a * b) / n;
}

// A second of the mandolin's G through the Bass, and the RMS of the voices
// over the last half of it.
static double mando_bass_rms(void) {
  mando_run(196, 0.2, 24000, true);
  double sum = 0;
  for (int b = 0; b < 50; b++) {
    mando_run(196, 0.2, 480, true);
    for (int i = 0; i < 480; i++) {
      sum += mando_voice_block[i] * mando_voice_block[i];
    }
  }
  return sqrt(sum / (50 * 480));
}

static void test_mandolin_effects() {
  mando_reset();
  mando_prepare(48000);
  double plain, voice;
  mando_strums(3, 24000, false, 2, &plain, NULL);

  // Breath FX: no voices with the breath at rest, 300% at full, and the
  // mandolin itself left alone.
  double full, rest, dry_rest;
  mando_prepare(48000);
  mando_voices = MANDO_BIT(MANDO_DRONE);
  mando_publish();
  mando_strums(2, 24000, false, 1, NULL, &full);
  mando_prepare(48000);
  mando_voices = MANDO_BIT(MANDO_DRONE) | MANDO_BIT(MANDO_BREATH);
  mando_publish();
  atomic_store(&audio_breath, 0);
  mando_strums(2, 24000, false, 1, &dry_rest, &rest);
  CHECK(rest / full < 0.01,
        "at rest Breath FX left the voices at %.2f", rest / full);
  CHECK(fabs(dry_rest / plain - 1) < 0.01, "and moved the mandolin");
  mando_prepare(48000);
  atomic_store(&audio_breath, BREATH_FULL);
  mando_strums(2, 24000, false, 1, NULL, &rest);
  CHECK(fabs(rest / full - MANDO_BREATH_HIGH) < 0.03,
        "at full Breath FX left the voices at %.2f", rest / full);

  // A breath controller near rest flickers between two steps: the level
  // should glide between them, not jump from block to block, or Shimmer's
  // tail crackles.
  mando_prepare(48000);
  mando_voices = MANDO_BIT(MANDO_SHIMMER) | MANDO_BIT(MANDO_BREATH);
  mando_publish();
  double lowest = 10, highest = 0;
  for (int b = 0; b < 200; b++) {
    atomic_store(&audio_breath, BREATH_FLOOR + 1 + b % 2);
    mando_strums(0.01, 12000, false, 0.01, NULL, NULL);
    if (b < 100) continue;
    lowest = fmin(lowest, mando.breath);
    highest = fmax(highest, mando.breath);
  }
  CHECK(highest < 1.3 * lowest,
        "a flickering breath moved the effects from %.3f to %.3f", lowest,
        highest);
  atomic_store(&audio_breath, 0);

  // And Drive: pushed harder the harder it's blown -- dirtier, a sine
  // coming out with more of its harmonics -- and staying about as loud as
  // Drive without it.
  double chain_full, chain_breath;
  mando_prepare(48000);
  mando_voices = MANDO_BIT(MANDO_DRIVE);
  mando_publish();
  mando_strums(2, 24000, false, 1, &chain_full, NULL);
  int pushes[] = {0, (BREATH_FLOOR + BREATH_FULL) / 2, BREATH_FULL};
  double dirt[3];
  for (int b = 0; b < 3; b++) {
    mando_prepare(48000);
    mando_voices = MANDO_BIT(MANDO_DRIVE) | MANDO_BIT(MANDO_BREATH);
    mando_publish();
    atomic_store(&audio_breath, pushes[b]);
    mando_strums(2, 24000, false, 1, &chain_breath, NULL);
    printf("mandolin: drive %+.1fdB against Drive at a breath of %d\n",
           20 * log10(chain_breath / chain_full), pushes[b]);
    CHECK(fabs(20 * log10(chain_breath / chain_full)) < 3,
          "Breath FX left Drive %+.1fdB at a breath of %d",
          20 * log10(chain_breath / chain_full), pushes[b]);
    static float pushed[48000];
    mando_run(330, 0.03, 9600, false);
    for (int k = 0; k < 100; k++) {
      mando_run(330, 0.03, 480, false);
      memcpy(pushed + 480 * k, mando_block, sizeof(float) * 480);
    }
    dirt[b] = (goertzel(pushed, 48000, 990) + goertzel(pushed, 48000, 1650)) /
              goertzel(pushed, 48000, 330);
  }
  CHECK(dirt[0] < dirt[1] && dirt[1] < dirt[2] && dirt[2] > 5 * dirt[0],
        "Breath FX should push Drive harder the harder it's blown (%.3f %.3f "
        "%.3f)", dirt[0], dirt[1], dirt[2]);
  atomic_store(&audio_breath, 0);

  // And the Bass, a switch: none with no breath, all of it with any.  On a
  // G string, since its pitch tracker follows one note, not a chord.
  double bass_full, bass_breath;
  mando_prepare(48000);
  mando_voices = MANDO_BIT(MANDO_BASS);
  mando_publish();
  bass_full = mando_bass_rms();
  int breaths[] = {0, BREATH_FLOOR + 2, BREATH_FULL};
  for (int b = 0; b < 3; b++) {
    mando_prepare(48000);
    mando_voices = MANDO_BIT(MANDO_BASS) | MANDO_BIT(MANDO_BREATH);
    mando_publish();
    atomic_store(&audio_breath, breaths[b]);
    bass_breath = mando_bass_rms();
    double want = b ? 1 : 0;
    CHECK(fabs(bass_breath / bass_full - want) < 0.02,
          "with a breath of %d Breath FX left the Bass at %.2f",
          breaths[b], bass_breath / bass_full);
  }
  atomic_store(&audio_breath, 0);

  // Boost: on the voices too.
  double boosted;
  mando_prepare(48000);
  mando_voices = MANDO_BIT(MANDO_DRONE) | MANDO_BIT(MANDO_BOOST);
  mando_publish();
  mando_strums(2, 24000, false, 1, NULL, &boosted);
  CHECK(fabs(boosted / full - MANDO_BOOST_GAIN) < 0.02,
        "Boost took the voices %.2fx", boosted / full);

  // The chain: Leslie at the mandolin's level, Drive 6dB over, and each
  // doing what it says.
  static float heard[48000];
  int chain[] = {MANDO_DRIVE, MANDO_LESLIE};
  for (int c = 0; c < 2; c++) {
    mando_prepare(48000);
    mando_voices = MANDO_BIT(chain[c]);
    mando_publish();
    double through;
    mando_strums(3, 24000, false, 2, &through, &voice);
    printf("mandolin: %s %+.1fdB against the mandolin\n",
           MANDO_VOICES[chain[c]].name, 20 * log10(through / plain));
    double want = chain[c] == MANDO_DRIVE ? 6 : 0;
    CHECK(fabs(20 * log10(through / plain) - want) < 2 && voice == 0,
          "%s is %+.1fdB against the mandolin", MANDO_VOICES[chain[c]].name,
          20 * log10(through / plain));
  }

  // The outputs' limiter: Driven and Boosted, with the volume all the way up
  // and a loud mandolin, over whatever else is on each side of a two-output
  // device, and neither side goes over it; nor does each stem's own output
  // on a device with four.
  mando_prepare(48000);
  mando_voices = MANDO_BIT(MANDO_DRIVE) | MANDO_BIT(MANDO_BOOST) |
                 MANDO_BIT(MANDO_DRONE);
  mando_publish();
  atomic_store(&audio_breath, BREATH_FULL);
  for (int nout = 2; nout <= 4; nout += 2) {
    float limit_peak = 0, limit_in = 0;
    memset(out_limiter, 0, sizeof(out_limiter));
    for (int b = 0; b < 100; b++) {
      float in[480], stems[N_STEMS][480] = {{0}}, outs[4][480] = {{0}};
      float* stem[N_STEMS];
      float* out[4];
      for (int k = 0; k < N_STEMS; k++) stem[k] = stems[k];
      for (int k = 0; k < 4; k++) out[k] = outs[k];
      for (int k = 0; k < 480; k++) {
        in[k] = mando_strum(b * 480 + k, 12000, false);
        stems[BUS_SYNTHS][k] = stems[BUS_DRUMS][k] = 0.5f;
      }
      mando_process(in, 480, 48000);
      for (int k = 0; k < 480; k++) {
        limit_in = fmaxf(limit_in, fabsf(0.5f + atomic_load(&mando_gain) *
                                           mando_block[k]));
      }
      mando_add(stem, N_STEMS, 480);
      stems_to_outputs(stem, out, nout, 480, 48000);
      for (int k = 0; k < 480; k++) {
        for (int ch = 0; ch < nout; ch++) {
          limit_peak = fmaxf(limit_peak, fabsf(outs[ch][k]));
        }
      }
    }
    CHECK(limit_in > 1.2 && limit_peak <= OUT_LIMIT + 1e-6,
          "with %d outputs the limiter let %.2f through of %.2f", nout,
          limit_peak, limit_in);
  }
  memset(out_limiter, 0, sizeof(out_limiter));
  atomic_store(&audio_breath, 0);

  // The Leslie: flat out without Breath FX; with it, the breath its motor,
  // and each rotor taking its time -- the horn up in about a second, the
  // drum in several, and both coasting back down.
  mando_prepare(48000);
  mando_voices = MANDO_BIT(MANDO_LESLIE);
  mando_publish();
  atomic_store(&audio_breath, 0);
  mando_strums(2, 24000, false, 1, NULL, NULL);
  CHECK(mando.leslie.horn_hz == LESLIE_HORN_HZ &&
        mando.leslie.drum_hz == LESLIE_DRUM_HZ,
        "without Breath FX the Leslie should stay fast");
  mando_prepare(48000);
  mando_voices = MANDO_BIT(MANDO_LESLIE) | MANDO_BIT(MANDO_BREATH);
  mando_publish();
  mando_strums(12, 24000, false, 1, &chain_breath, NULL);
  CHECK(fabs(mando.leslie.horn_hz - LESLIE_HORN_SLOW_HZ) < 0.05 &&
        fabs(mando.leslie.drum_hz - LESLIE_DRUM_SLOW_HZ) < 0.05,
        "at rest the Leslie should turn slow (%.2f %.2f)",
        mando.leslie.horn_hz, mando.leslie.drum_hz);
  CHECK(fabs(20 * log10(chain_breath / plain)) < 2,
        "and Breath FX shouldn't fade it out (%+.1fdB)",
        20 * log10(chain_breath / plain));
  atomic_store(&audio_breath, BREATH_FULL);
  mando_strums(1, 24000, false, 1, NULL, NULL);
  double horn_1s = mando.leslie.horn_hz, drum_1s = mando.leslie.drum_hz;
  CHECK(horn_1s > 0.9 * LESLIE_HORN_HZ && drum_1s < 0.6 * LESLIE_DRUM_HZ,
        "a second of full breath should have the horn up and the drum "
        "still coming (%.2f %.2f)", horn_1s, drum_1s);
  mando_strums(6, 24000, false, 1, NULL, NULL);
  CHECK(mando.leslie.horn_hz > 0.99 * LESLIE_HORN_HZ &&
        mando.leslie.drum_hz > 0.95 * LESLIE_DRUM_HZ,
        "blown long enough the Leslie should be fast (%.2f %.2f)",
        mando.leslie.horn_hz, mando.leslie.drum_hz);
  atomic_store(&audio_breath, (BREATH_FLOOR + BREATH_FULL) / 2);
  mando_strums(12, 24000, false, 1, NULL, NULL);
  double half = (LESLIE_HORN_SLOW_HZ + LESLIE_HORN_HZ) / 2;
  CHECK(fabs(mando.leslie.horn_hz - half) < 0.5,
        "half a breath should hold the horn about halfway (%.2f)",
        mando.leslie.horn_hz);
  atomic_store(&audio_breath, 0);
  mando_strums(1, 24000, false, 1, NULL, NULL);
  CHECK(mando.leslie.horn_hz < mando.leslie.drum_hz * LESLIE_HORN_HZ /
                                 LESLIE_DRUM_HZ,
        "letting go, the horn should slow quicker than the drum (%.2f %.2f)",
        mando.leslie.horn_hz, mando.leslie.drum_hz);

  // Drive: a sine comes out with harmonics.
  mando_prepare(48000);
  mando_voices = MANDO_BIT(MANDO_DRIVE);
  mando_publish();
  mando_run(330, 0.1, 9600, false);
  for (int b = 0; b < 100; b++) {
    mando_run(330, 0.1, 480, false);
    memcpy(heard + 480 * b, mando_block, sizeof(float) * 480);
  }
  double fundamental = goertzel(heard, 48000, 330);
  double harmonics = goertzel(heard, 48000, 660) +
                     goertzel(heard, 48000, 990);
  CHECK(harmonics > 0.1 * fundamental,
        "Drive left a sine clean (%.3f of harmonics)",
        harmonics / fundamental);

  // Leslie: a steady note comes out swinging in level.
  mando_prepare(48000);
  mando_voices = MANDO_BIT(MANDO_LESLIE);
  mando_publish();
  mando_run(2000, 0.1, 9600, false);
  double lo = 1, hi = 0;
  for (int b = 0; b < 200; b++) {
    mando_run(2000, 0.1, 480, false);
    double rms = 0;
    for (int i = 0; i < 480; i++) rms += mando_block[i] * mando_block[i];
    rms = sqrt(rms / 480);
    lo = fmin(lo, rms);
    hi = fmax(hi, rms);
  }
  CHECK(hi > 1.5 * lo, "the Leslie didn't swing (%.3f to %.3f)", lo, hi);

  // Synth: the chord, whatever the mandolin plays, near its level.
  atomic_store(&audio_chord_root, 2);  // D major
  atomic_store(&audio_chord_third, 4);
  atomic_store(&audio_chord_fifth, 7);
  mando_prepare(48000);
  mando_voices = MANDO_BIT(MANDO_SYNTH);
  mando_publish();
  mando_strums(3, 24000, false, 2, NULL, &voice);
  printf("mandolin: synth %+.1fdB against the mandolin\n",
         20 * log10(voice / plain));
  CHECK(fabs(20 * log10(voice / plain)) < 6,
        "the Synth is %+.1fdB against the mandolin",
        20 * log10(voice / plain));
  // Boost leaves the Synth where it is.
  double synth_boosted;
  mando_prepare(48000);
  mando_voices = MANDO_BIT(MANDO_SYNTH) | MANDO_BIT(MANDO_BOOST);
  mando_publish();
  mando_strums(3, 24000, false, 2, NULL, &synth_boosted);
  CHECK(fabs(synth_boosted / voice - 1) < 0.02,
        "Boost took the Synth %.2fx", synth_boosted / voice);
  mando_prepare(48000);
  mando_voices = MANDO_BIT(MANDO_SYNTH);
  mando_publish();
  mando_run(440, 0.1, 9600, false);
  for (int b = 0; b < 100; b++) {
    mando_run(440, 0.1, 480, false);
    memcpy(heard + 480 * b, mando_voice_block, sizeof(float) * 480);
  }
  double d3 = goertzel(heard, 48000, midi_hz(50));
  double a_note = goertzel(heard, 48000, 440);
  double c3 = goertzel(heard, 48000, midi_hz(48));
  CHECK(d3 > 3 * c3 && d3 > a_note,
        "the Synth should play D, not what the mandolin does (%.4f %.4f "
        "%.4f)", d3, a_note, c3);
  // And only by what's pitched: scratches as loud as the strums play
  // hardly any of it.
  double scratch_in, scratch_out, strum_in, strum_out;
  mando_prepare(48000);
  mando_strums(3, 12000, true, 2, &scratch_in, &scratch_out);
  mando_prepare(48000);
  mando_strums(3, 12000, false, 2, &strum_in, &strum_out);
  CHECK(strum_out / strum_in > 10 * (scratch_out / scratch_in),
        "the Synth took scratches (%.4f) nearly as well as chords (%.4f)",
        scratch_out / scratch_in, strum_out / strum_in);
  atomic_store(&audio_chord_root, 0);
  atomic_store(&audio_chord_third, 0);
  atomic_store(&audio_chord_fifth, 7);

  // Shimmer: rings after pitched strums, hardly at all after scratches of
  // as much level, and rings on after it's switched off, until it dies.
  double scratch_dry, pitched_dry, scratched, pitched;
  mando_prepare(48000);
  mando_voices = MANDO_BIT(MANDO_SHIMMER);
  mando_publish();
  mando_strums(3, 12000, true, 2, &scratch_dry, &scratched);
  mando_prepare(48000);
  mando_strums(3, 12000, false, 2, &pitched_dry, &pitched);
  printf("mandolin: shimmer %+.1fdB against the mandolin, scratches "
         "%+.1fdB\n", 20 * log10(pitched / pitched_dry),
         20 * log10(scratched / scratch_dry));
  CHECK(pitched / pitched_dry > 8 * (scratched / scratch_dry),
        "Shimmer took scratches (%.4f) nearly as well as chords (%.4f)",
        scratched / scratch_dry, pitched / pitched_dry);
  CHECK(fabs(20 * log10(pitched / pitched_dry) + 4) < 3,
        "Shimmer is %+.1fdB against the mandolin",
        20 * log10(pitched / pitched_dry));
  mando_voices = 0;
  mando_publish();
  double tail;
  mando_strums(0.5, 0, false, 0.2, NULL, &tail);
  CHECK(tail > pitched * 0.05, "Shimmer's tail should ring on (%.4f)", tail);
  mando_strums(20, 0, false, 1, NULL, &tail);
  CHECK(tail < 1e-4, "Shimmer's tail should die away, not build (%.5f)",
        tail);
  mando_reset();
}

// A sine at `hz` through the mandolin for `n` samples, keeping what came out
// on the right (`chain`) or the left into `got`.
static void mando_tone(double hz, double amp, int n, bool chain, float* got) {
  for (int b = 0; b * 480 < n; b++) {
    mando_run(hz, amp, 480, false);
    if (got) {
      memcpy(got + 480 * b, chain ? mando_block : mando_voice_block,
             sizeof(float) * 480);
    }
  }
}

// The pedals keeping time, a beat every `beat_ms` from `from_ms` on the
// clock the blocks are on, as the music hook would say at the block
// starting `at_ms`.
static void mando_pedals(double at_ms, double from_ms, double beat_ms) {
  audio_block_ns = (uint64_t)(1e9 + at_ms * 1e6);
  double beats = floor((at_ms - from_ms) / beat_ms);
  atomic_store(&audio_beat_start_ns,
               (uint64_t)(1e9 + (from_ms + beats * beat_ms) * 1e6));
  atomic_store(&audio_beat_ns, (uint64_t)(beat_ms * 1e6));
}

// RMS over each of `n` stretches of `got`, each `each` samples.
static void mando_levels(const float* got, int n, int each, double* rms) {
  for (int k = 0; k < n; k++) {
    double sum = 0;
    for (int i = 0; i < each; i++) sum += got[k * each + i] * got[k * each + i];
    rms[k] = sqrt(sum / each);
  }
}

// A sine through the mandolin with the pedals keeping a 500ms beat: how loud
// it came out over each 10ms of the last beat, which started as `rms` does.
static void mando_in_time(double hz, double* rms) {
  static float got[24000];
  // Four seconds, the pedals' beats at 3ms past each half second, and the
  // last beat kept: from 3503ms, blocks 353 to 399.
  for (int b = 0; b < 400; b++) {
    mando_pedals(b * 10, 3, 500);
    mando_run(hz, 0.1, 480, false);
    if (b >= 353) {
      memcpy(got + 480 * (b - 353), mando_block, sizeof(float) * 480);
    }
  }
  mando_levels(got, 47, 480, rms);
}

// The effects that know the chord and the beat.
static void test_mandolin_chord_effects() {
  mando_reset();
  atomic_store(&audio_chord_root, 2);  // D major: D F# A
  atomic_store(&audio_chord_third, 4);
  atomic_store(&audio_chord_fifth, 7);
  static float got[48000];
  double plain, voice;
  mando_prepare(48000);
  mando_strums(3, 24000, false, 2, &plain, NULL);

  // Drone: a note in the chord rings on after it stops; one out of it
  // hardly rings; and on a change of chord the old one's ring dies.
  double ring[2];
  double notes[2] = {midi_hz(69), midi_hz(68)};  // A, in it; G#, not
  for (int k = 0; k < 2; k++) {
    mando_prepare(48000);
    mando_voices = MANDO_BIT(MANDO_DRONE);
    mando_publish();
    mando_tone(notes[k], 0.1, 24000, false, NULL);
    mando_tone(notes[k], 0, 24000, false, got);
    mando_levels(got + 19200, 1, 4800, &ring[k]);  // 400-500ms after
  }
  CHECK(ring[0] > 0.01 && ring[0] > 20 * ring[1],
        "the Drone should ring on for A in D (%.4f), not G# (%.4f)",
        ring[0], ring[1]);
  mando_prepare(48000);
  mando_tone(notes[0], 0.1, 24000, false, NULL);
  atomic_store(&audio_chord_root, 3);  // E flat
  mando_tone(notes[0], 0, 24000, false, got);
  double changed;
  mando_levels(got + 19200, 1, 4800, &changed);
  CHECK(changed < 0.01 * ring[0],
        "a change should damp the old chord's strings (%.5f of %.4f)",
        changed, ring[0]);
  atomic_store(&audio_chord_root, 2);
  mando_prepare(48000);
  mando_strums(3, 24000, false, 2, NULL, &voice);
  printf("mandolin: drone %+.1fdB against the mandolin\n",
         20 * log10(voice / plain));
  CHECK(fabs(20 * log10(voice / plain)) < 6,
        "the Drone is %+.1fdB against the mandolin",
        20 * log10(voice / plain));

  // The new chain: at the mandolin's level.
  int chain[] = {MANDO_RESONATOR, MANDO_HARM_TREM, MANDO_TREMOLO};
  for (int c = 0; c < 3; c++) {
    mando_prepare(48000);
    mando_voices = MANDO_BIT(chain[c]);
    mando_publish();
    double through;
    mando_strums(3, 24000, false, 2, &through, &voice);
    printf("mandolin: %s %+.1fdB against the mandolin\n",
           MANDO_VOICES[chain[c]].name, 20 * log10(through / plain));
    CHECK(fabs(20 * log10(through / plain)) < 2 && voice == 0,
          "%s is %+.1fdB against the mandolin", MANDO_VOICES[chain[c]].name,
          20 * log10(through / plain));
  }

  // Resonator: a note in the chord through much louder than one out of it.
  double reso[2];
  for (int k = 0; k < 2; k++) {
    mando_prepare(48000);
    mando_voices = MANDO_BIT(MANDO_RESONATOR);
    mando_publish();
    mando_tone(notes[k], 0.1, 24000, true, NULL);
    mando_tone(notes[k], 0.1, 4800, true, got);
    mando_levels(got, 1, 4800, &reso[k]);
  }
  CHECK(reso[0] > 2 * reso[1],
        "the Resonator should favour A in D (%.4f) over G# (%.4f)",
        reso[0], reso[1]);

  // Tremolo: in step with the pedals, full on each 8th and down between.
  double rms[47];
  mando_prepare(48000);
  mando_voices = MANDO_BIT(MANDO_TREMOLO);
  mando_publish();
  mando_in_time(2000, rms);
  double top = 0;
  for (int k = 0; k < 47; k++) top = fmax(top, rms[k]);
  // 10ms each: the beat at 0, the 8th at 25, the 16ths at 12 and 37.
  CHECK(rms[0] > 0.8 * top && rms[25] > 0.8 * top && rms[12] < 0.4 * top &&
        rms[37] < 0.4 * top,
        "the Tremolo should be full on the 8ths and down between "
        "(%.3f %.3f %.3f %.3f of %.3f)", rms[0], rms[12], rms[25], rms[37],
        top);
  // And with Breath FX at rest, none of it.
  mando_prepare(48000);
  mando_voices = MANDO_BIT(MANDO_TREMOLO) | MANDO_BIT(MANDO_BREATH);
  mando_publish();
  atomic_store(&audio_breath, 0);
  mando_in_time(2000, rms);
  double lo = 1, hi = 0;
  for (int k = 0; k < 47; k++) {
    lo = fmin(lo, rms[k]);
    hi = fmax(hi, rms[k]);
  }
  CHECK(hi < 1.05 * lo, "Breath FX at rest should leave no Tremolo "
        "(%.3f to %.3f)", lo, hi);

  // Harm Trem: the lows loudest on the beat and the highs half a beat on.
  double low[47], high[47];
  mando_prepare(48000);
  mando_voices = MANDO_BIT(MANDO_HARM_TREM);
  mando_publish();
  mando_in_time(100, low);
  mando_prepare(48000);
  mando_in_time(4000, high);
  CHECK(low[0] > 2 * low[25] && high[25] > 2 * high[0],
        "Harm Trem should swell the lows on the beat (%.3f %.3f) and the "
        "highs off it (%.3f %.3f)", low[0], low[25], high[0], high[25]);

  atomic_store(&audio_beat_start_ns, 0);
  atomic_store(&audio_beat_ns, 0);
  atomic_store(&audio_chord_root, 0);
  atomic_store(&audio_chord_third, 0);
  atomic_store(&audio_chord_fifth, 7);
  mando_reset();
}

// Record Mandolin: the second input as it came, sample for sample, whatever
// the mandolin was doing to it, and a header that says how long it is.
// Match Talkbox to Mandolin's deciding: the right send moved by however
// far the return was off, and nothing moved when what's wrong is a knob
// outside jammer.
static void test_talkbox_match() {
  const double rate = 48000;
  double frames = TBMATCH_PLAYING_S * rate;
  // The return 6dB quieter than the dry mandolin: the send doubles.
  TalkboxMatchStats s = {
    .dry_energy = frames * 0.01, .mic_energy = frames * 0.01 / 4,
    .quiet_energy = rate * 1e-6, .playing_frames = frames,
    .quiet_frames = rate, .mic_peak = 0.5f, .send_peak = 0.1f,
  };
  TalkboxMatchResult r = talkbox_match_decide(&s, 0.6, 2.0, 1.0, rate);
  CHECK(r.outcome == TBMATCH_OK, "a plain match came out %d", r.outcome);
  CHECK(fabs(r.send_volume - 1.2) < 1e-6, "6dB quiet should double the send, "
        "not %f", r.send_volume);
  CHECK(fabs(r.off_db + 6.02) < 0.01, "off by %f, not -6dB", r.off_db);
  // The return's gain counts: at 0.5 the same is 12dB quiet.
  r = talkbox_match_decide(&s, 0.3, 2.0, 0.5, rate);
  CHECK(r.outcome == TBMATCH_OK && fabs(r.send_volume - 1.2) < 1e-6,
        "the return's gain wasn't taken into account: %f", r.send_volume);
  // Too loud comes down.
  TalkboxMatchStats loud = s;
  loud.mic_energy = s.dry_energy * 4;
  r = talkbox_match_decide(&loud, 1.0, 2.0, 1.0, rate);
  CHECK(r.outcome == TBMATCH_OK && fabs(r.send_volume - 0.5) < 1e-6,
        "6dB loud should halve the send, not %f", r.send_volume);
  // Past the slider's top: as far as it goes, and how far short.
  r = talkbox_match_decide(&s, 1.5, 2.0, 1.0, rate);
  CHECK(r.outcome == TBMATCH_SEND_MAXED && r.send_volume == 2.0 &&
        fabs(r.short_db - 20 * log10(1.5)) < 0.01,
        "a maxed send came out %d, %f, %fdB short", r.outcome,
        r.send_volume, r.short_db);
  // Sending so much the device would clip: kept under its ceiling.
  TalkboxMatchStats hot = s;
  hot.send_peak = 0.6f;
  r = talkbox_match_decide(&hot, 0.6, 2.0, 1.0, rate);
  CHECK(r.outcome == TBMATCH_DEVICE_CLIPS &&
        fabs(r.send_volume - 0.6 * TBMATCH_SEND_CEILING / 0.6) < 1e-6,
        "a clipping device came out %d, %f", r.outcome, r.send_volume);
  // The knobs outside jammer: nothing set.
  TalkboxMatchStats clip = s;
  clip.mic_peak = 1.0f;
  r = talkbox_match_decide(&clip, 0.6, 2.0, 1.0, rate);
  CHECK(r.outcome == TBMATCH_MIC_CLIPS && r.send_volume == 0.6,
        "a clipping microphone came out %d, %f", r.outcome, r.send_volume);
  TalkboxMatchStats buried = s;
  buried.quiet_energy = rate * 0.01 / 4 / 2;  // the room 3dB under
  r = talkbox_match_decide(&buried, 0.6, 2.0, 1.0, rate);
  CHECK(r.outcome == TBMATCH_BURIED && r.send_volume == 0.6,
        "a buried return came out %d", r.outcome);
  TalkboxMatchStats silent = s;
  silent.mic_energy = 0;
  r = talkbox_match_decide(&silent, 0.6, 2.0, 1.0, rate);
  CHECK(r.outcome == TBMATCH_NOTHING_BACK && r.send_volume == 0.6,
        "nothing back came out %d", r.outcome);
  TalkboxMatchStats unplayed = {0};
  r = talkbox_match_decide(&unplayed, 0.6, 2.0, 1.0, rate);
  CHECK(r.outcome == TBMATCH_NOT_PLAYED && r.send_volume == 0.6,
        "no playing came out %d", r.outcome);
}

static void test_mandolin_recording() {
  mando_reset();
  mando_prepare(48000);
  mando_voices = MANDO_BIT(MANDO_DRIVE) | MANDO_BIT(MANDO_SHIMMER);
  mando_publish();
  const char* path = "/tmp/jammer-test-mandolin.wav";
  CHECK(mando_rec_start(path, 48000), "couldn't start recording");
  CHECK(mando_rec_running(), "it should say it's recording");
  static float sent[48000];
  for (int b = 0; b < 100; b++) {
    float in[480];
    for (int i = 0; i < 480; i++) {
      in[i] = sent[b * 480 + i] = mando_strum(b * 480 + i, 12000, b % 3);
    }
    mando_process(in, 480, 48000);
  }
  double seconds = mando_rec_stop();
  CHECK(!mando_rec_running(), "and that it's stopped");
  CHECK(fabs(seconds - 1) < 1e-9, "recorded %.3fs of 1", seconds);
  mando_process(sent, 480, 48000);  // after it stopped: not recorded
  long long n = 0;
  double rate = 0;
  float* got = nr_read_wav(path, &n, &rate);
  CHECK(got && n == 48000 && rate == 48000,
        "read back %lld samples at %.0fHz", n, rate);
  if (got && n == 48000) {
    CHECK(memcmp(got, sent, sizeof(sent)) == 0,
          "the recording isn't the input as it came");
  }
  free(got);
  FILE* f = fopen(path, "rb");
  unsigned char h[44] = {0};
  if (f) {
    fread(h, 1, 44, f);
    fclose(f);
  }
  unsigned data = h[40] | h[41] << 8 | h[42] << 16 | (unsigned)h[43] << 24;
  CHECK(data == 48000 * 4, "the header says %u bytes, not %d", data,
        48000 * 4);
  CHECK(atomic_load(&mando_rec_dropped) == 0, "dropped blocks");
  unlink(path);
  mando_reset();
}

static void test_whistle() {
  full_reset();
  whistle_reset();

  const Key* one = key_for_cap("1");
  CHECK(one != NULL && one->lit == LIT_WHISTLE_ON,
        "the 1 key should be the whistle");

  // Every voice key resolves to a preset that exists.
  for (int i = 0; i < N_WHISTLE_VOICES; i++) {
    CHECK(whistle_engine_voice[i] > 0 ||
          (!WHISTLE_VOICES[i].preset &&
           whistle_engine_voice[i] == WHISTLE_VOICES[i].own) ||
          (WHISTLE_VOICES[i].own == WHISTLE_PASS_THROUGH &&
           whistle_engine_voice[i] == 0),
          "no preset for whistle voice %s", WHISTLE_VOICES[i].label);
    const Key* key = key_for_cap_note(WHISTLE_VOICES[i].note);
    CHECK(key != NULL, "no key sends %d for %s", WHISTLE_VOICES[i].note,
          WHISTLE_VOICES[i].preset);
    CHECK(key == NULL || key->group == GROUP_VOICE,
          "%s isn't a voice key", key ? key->cap : "?");
  }

  // Toggling, and selecting without toggling.
  strike("1", false);
  CHECK(whistle_on, "1 didn't switch the whistle on");
  CHECK(lit("1"), "1 should be lit once the whistle is on");
  CHECK(whistle_selected, "toggling should select, as it does an endpoint");
  select_ep("R");
  strike("1", true);
  CHECK(whistle_selected, "shift-1 didn't select the whistle");
  CHECK(whistle_on, "selecting shouldn't switch it off");
  CHECK(key_is_selected_endpoint(one), "1 should show as selected");

  // While it is selected the voice keys are its, and no endpoint's voice
  // changes underneath.
  select_ep("R");                      // flex, and it keeps the selection
  strike("1", true);                   // back to the whistle
  int flex_voice = c->voices[ENDPOINT_FLEX];
  strike("D", false);                  // reese
  CHECK(whistle_voice == 2, "D didn't pick the third whistle voice");
  CHECK(c->voices[ENDPOINT_FLEX] == flex_voice,
        "a whistle voice key changed an endpoint's voice");
  CHECK(lit("D"), "D should be lit for the whistle voice it picked");
  CHECK(!lit("A"), "A shouldn't be lit for a voice that isn't picked");
  CHECK(!key_is_selected_endpoint(key_for_cap("R")),
        "no endpoint is selected while the whistle is");

  // Every voice key is one of the whistle's: B passes the microphone
  // through, as the engine's voice 0, 6dB under the whistle's level.
  CHECK(!whistle_key_is_dead(key_for_cap("N")), "N shouldn't draw as dead");
  CHECK(!whistle_key_is_dead(key_for_cap("D")), "D shouldn't");
  CHECK(!whistle_key_is_dead(key_for_cap("B")), "B shouldn't");
  int before = atomic_load(&whistle_pub_target_gain);
  strike("B", false);
  CHECK(WHISTLE_VOICES[whistle_voice].own == WHISTLE_PASS_THROUGH &&
        lit("B") && !lit("D") && c->voices[ENDPOINT_FLEX] == flex_voice,
        "B should pick Pass Through");
  CHECK(atomic_load(&whistle_pub_voice) == 0,
        "Pass Through should be the engine's raw input");
  CHECK(abs(2 * atomic_load(&whistle_pub_target_gain) - before) <= 1,
        "Pass Through should be 6dB down (%d against %d)",
        atomic_load(&whistle_pub_target_gain), before);
  strike("D", false);
  CHECK(whistle_voice == 2 && atomic_load(&whistle_pub_target_gain) == before,
        "D should bring Reese back at its level");

  // J is the vocoder, which the engine doesn't know about: a layer over
  // the voice rather than a voice, so the voice keeps playing beside it.
  strike("J", false);
  CHECK((atomic_load(&whistle_pub_fx) == VFX_BIT(VFX_VOCODER)) && lit("J") && lit("D") &&
        whistle_voice == 2, "J should layer the vocoder over Reese");
  CHECK(atomic_load(&whistle_pub_vocoder_gain) > 0 &&
        atomic_load(&whistle_pub_target_gain) > 0,
        "the vocoder and the voice should both be heard");
  strike("F", false);
  CHECK((atomic_load(&whistle_pub_fx) == VFX_BIT(VFX_VOCODER)) && lit("J") && lit("F"),
        "a voice key shouldn't stop the vocoder");
  // The lit voice again silences it, for the vocoder alone; any voice key
  // brings one back, and switching the vocoder off leaves it silenced.
  strike("F", false);
  CHECK(atomic_load(&whistle_pub_target_gain) == 0 && !lit("F") &&
        atomic_load(&whistle_pub_vocoder_gain) > 0,
        "F again should leave the vocoder on its own");
  strike("F", false);
  CHECK(atomic_load(&whistle_pub_target_gain) > 0 && lit("F"),
        "F a third time should bring the voice back");
  strike("F", false);
  strike("D", false);
  CHECK(atomic_load(&whistle_pub_target_gain) > 0 && lit("D") &&
        whistle_voice == 2, "another voice key should bring a voice back");
  strike("D", false);
  strike("J", false);
  CHECK(atomic_load(&whistle_pub_target_gain) == 0 && !lit("D") &&
        !lit("J") && atomic_load(&whistle_pub_fx) == 0,
        "whistle, vocoder, voice, vocoder: nothing should be left playing");
  strike("D", false);
  CHECK(atomic_load(&whistle_pub_target_gain) > 0 && lit("D"),
        "a voice key should bring the voice back");
  strike("D", false);
  CHECK(atomic_load(&whistle_pub_target_gain) > 0,
        "with no vocoder, the lit voice again shouldn't silence it");
  strike("J", false);
  strike("F", false);
  // Over a breath voice, the vocoder's all there is to hear.
  strike("N", false);
  CHECK(atomic_load(&whistle_pub_vocoder_gain) > 0 &&
        atomic_load(&whistle_pub_target_gain) == 0 &&
        atomic_load(&whistle_pub_breath) == WHISTLE_BREATH_WHISTLE,
        "Whistle Breath should breathe under the vocoder, silently");
  strike("J", false);
  CHECK(!(atomic_load(&whistle_pub_fx) == VFX_BIT(VFX_VOCODER)) && !lit("J") &&
        atomic_load(&whistle_pub_vocoder_gain) == 0, "J again didn't stop it");
  strike("D", false);

  // N and M are the breath voices: the audio's told which to listen for,
  // and only while the whistle's on.
  strike("N", false);
  CHECK(atomic_load(&whistle_pub_breath) == WHISTLE_BREATH_WHISTLE && lit("N"),
        "N didn't pick Whistle Breath");
  // Which listens with its own gate and full level, not the bass's.
  CHECK(atomic_load(&whistle_pub_gate) == whistle_breath_gate &&
        atomic_load(&whistle_pub_breath_level_full) ==
          whistle_breath_level_full,
        "Whistle Breath should use its own gate and full level");
  CHECK(c->voices[ENDPOINT_FLEX] == flex_voice, "N reached the endpoint");
  // M is Blow Noise, a layer over the voice: it breathes while the bass
  // plays, and M again switches it off.
  strike("D", false);
  strike("M", false);
  CHECK(atomic_load(&whistle_pub_breath) == WHISTLE_BREATH_BLOW && lit("M") &&
        lit("D") && whistle_voice == 2 &&
        atomic_load(&whistle_pub_target_gain) > 0 &&
        strcmp(key_current_label(key_for_cap("M")), "Blow\nNoise") == 0,
        "M should breathe over Reese, with Reese still sounding");
  strike("M", false);
  CHECK(atomic_load(&whistle_pub_breath) == 0 && !lit("M") && lit("D"),
        "M again should switch Blow Noise off");
  strike("M", false);
  // Whistle Breath has the breath controller while it's the voice.
  strike("N", false);
  CHECK(atomic_load(&whistle_pub_breath) == WHISTLE_BREATH_WHISTLE &&
        lit("M"), "Whistle Breath should have the breath under Blow Noise");
  strike("D", false);
  CHECK(atomic_load(&whistle_pub_breath) == WHISTLE_BREATH_BLOW,
        "and give it back to Blow Noise after");
  strike("1", false);
  CHECK(!whistle_on && atomic_load(&whistle_pub_breath) == 0,
        "switching the whistle off should stop it breathing");
  strike("1", false);
  CHECK(atomic_load(&whistle_pub_breath) == WHISTLE_BREATH_BLOW,
        "and switching it back on should start it again");
  strike("M", false);
  CHECK(atomic_load(&whistle_pub_breath) == 0, "M didn't stop the breathing");
  CHECK(atomic_load(&whistle_pub_gate) == whistle_gate,
        "the bass should be back on its own gate");

  // Octave and volume act on the whistle, within the engine's limits.
  int flex_octave = c->octave_deltas[ENDPOINT_FLEX];
  strike("]", false);
  strike("]", false);
  CHECK(whistle_octave == 2, "] didn't move the whistle octave");
  CHECK(c->octave_deltas[ENDPOINT_FLEX] == flex_octave,
        "] moved an endpoint's octave while the whistle was selected");
  CHECK(lit("]"), "] should be lit once the octave has moved");
  for (int i = 0; i < 10; i++) strike("]", false);
  CHECK(whistle_octave == SYNTH_OCTAVE_SHIFT,
        "the octave should stop at the engine's limit");
  for (int i = 0; i < 20; i++) strike("\\", false);
  CHECK(whistle_octave == -SYNTH_OCTAVE_SHIFT,
        "and at the other one");

  // The trim starts at the top -- see WHISTLE_VOLUME_DEFAULT -- so it moves
  // down first and back up after.
  CHECK(whistle_volume == WHISTLE_VOLUME_DEFAULT,
        "the whistle volume should start at its default");
  strike("-", false);
  CHECK(whistle_volume == WHISTLE_VOLUME_DEFAULT - 1,
        "- didn't move the whistle volume");
  CHECK(lit("-"), "- should be lit once the volume has moved");
  strike("=", false);
  CHECK(whistle_volume == WHISTLE_VOLUME_DEFAULT, "= didn't move it back");
  CHECK(!lit("-"), "- shouldn't be lit once it's back at the default");
  for (int i = 0; i < 20; i++) strike("=", false);
  CHECK(whistle_volume == 9, "the volume should stop at 9");
  for (int i = 0; i < 20; i++) strike("-", false);
  CHECK(whistle_volume == 0, "and at 0");

  // Per-endpoint flags are swallowed rather than applied to whoever was
  // selected last.
  bool flex_chord = c->chord[ENDPOINT_FLEX];
  strike(",", false);
  CHECK(c->chord[ENDPOINT_FLEX] == flex_chord,
        "a modifier key reached an endpoint while the whistle was selected");
  CHECK(whistle_key_is_dead(key_for_cap(",")), ", should draw as dead");

  // The whistle guard keeps whistling out of the effects only while there's
  // a whistle-controlled voice playing.
  CHECK(atomic_load(&whistle_pub_guard) == whistle_on,
        "the guard should follow the whistle being on");
  bool was_on = whistle_on;
  if (!whistle_on) strike("1", false);
  CHECK(atomic_load(&whistle_pub_guard), "a voice playing should be guarded");
  strike("J", false);
  strike("D", false);
  if (whistle_voice_muted) strike("D", false);  // D, sounding, whatever it was
  strike("D", false);  // and D again, silenced under the vocoder
  CHECK(whistle_voice_muted && !atomic_load(&whistle_pub_guard),
        "with the voice silenced, there's nothing to guard");
  strike("D", false);
  CHECK(atomic_load(&whistle_pub_guard), "and with it back, there is");
  strike("J", false);
  strike("1", false);
  CHECK(!atomic_load(&whistle_pub_guard), "nor with the whistle off");
  if (was_on) strike("1", false);

  // The vocoder and the effects beside it: each its key on and off, and any
  // of them together.
  const char* fx_keys[] = {"J", "K", "L", ";", "'"};
  const char* fx_labels[] = {"Vocoder", "Robot", "Voice\nBass", "Saw\nBass",
                             "Wah\nBass"};
  unsigned all = 0;
  for (int i = 0; i < 5; i++) {
    int fx = VFX_VOCODER + i;
    strike(fx_keys[i], false);
    all |= VFX_BIT(fx);
    CHECK(atomic_load(&whistle_pub_fx) == all && lit(fx_keys[i]) &&
          !whistle_key_is_dead(key_for_cap(fx_keys[i])) &&
          strcmp(key_current_label(key_for_cap(fx_keys[i])),
                 fx_labels[i]) == 0,
          "%s should add %s to the rest", fx_keys[i], fx_labels[i]);
  }
  strike("K", false);
  CHECK(atomic_load(&whistle_pub_fx) == (all & ~VFX_BIT(VFX_ROBOT)) &&
        !lit("K") && lit("J") && lit("L"),
        "K again should switch Robot off and leave the rest");
  whistle_choose_fx(0);
  CHECK(whistle_key_is_dead(key_for_cap(",")), ", should be dead");

  // F2 moves the effects to the second input -- when there is one.
  atomic_store(&whistle_input_count, 1);
  CHECK(whistle_key_is_dead(key_for_cap("F2")),
        "F2 should be dead with only one input");
  strike("F2", false);
  CHECK(!whistle_fx_mic, "F2 shouldn't pick an input that isn't there");
  atomic_store(&whistle_input_count, 2);
  CHECK(!whistle_key_is_dead(key_for_cap("F2")) &&
        strcmp(key_current_label(key_for_cap("F2")), "FX MIC\n1") == 0,
        "F2 should offer the effects' input with two");
  strike("F2", false);
  CHECK(whistle_fx_mic && atomic_load(&whistle_pub_fx_mic) && lit("F2") &&
        strcmp(key_current_label(key_for_cap("F2")), "FX MIC\n2") == 0,
        "F2 didn't move the effects to the second input");
  strike("F2", false);
  CHECK(!whistle_fx_mic && !atomic_load(&whistle_pub_fx_mic),
        "F2 again didn't move them back");
  atomic_store(&whistle_input_count, 0);

  // Both inputs come through the ring together, in step.
  whistle_ring_reset();
  float first[4] = {1, 2, 3, 4}, second[4] = {5, 6, 7, 8}, a[4], b[4];
  whistle_push_input(first, second, 4);
  whistle_pop_input(a, b, 4);
  CHECK(a[2] == 3 && b[2] == 7, "the second input didn't come through");
  whistle_push_input(first, NULL, 4);
  whistle_pop_input(a, b, 4);
  CHECK(a[3] == 4 && b[3] == 0, "no second input should read as silence");

  // Toggles still toggle, and toggling or shift-selecting an endpoint hands
  // the keys back to it.
  bool low_was_on = c->on[ENDPOINT_LOW];
  strike("T", false);
  CHECK(c->on[ENDPOINT_LOW] != low_was_on,
        "an endpoint toggle stopped working while the whistle was selected");
  CHECK(!whistle_selected, "toggling an endpoint didn't leave the whistle");
  CHECK(c->selected_endpoint == ENDPOINT_LOW, "...or didn't select it");
  strike("T", false);                  // put it back

  strike("1", true);
  CHECK(whistle_selected, "shift-1 didn't reselect the whistle");
  strike("T", true);
  CHECK(!whistle_selected, "shift on an endpoint didn't leave the whistle");
  CHECK(c->selected_endpoint == ENDPOINT_LOW, "...or didn't select it");
  CHECK(!whistle_key_is_dead(key_for_cap(",")),
        ", should be live again once an endpoint is selected");

  // And now the same keys mean what they always meant.
  int whistle_was = whistle_voice;
  press("C");
  CHECK(c->voices[ENDPOINT_LOW] == 4, "C didn't pick voice 4 for the endpoint");
  CHECK(whistle_voice == whistle_was, "C moved the whistle voice too");

  // esc resets the instrument but not the setup knobs.
  strike("1", true);
  strike("G", false);
  whistle_gate = 7;
  whistle_level_full = 2;
  strike("esc", false);
  CHECK(!whistle_on && !whistle_selected, "esc didn't reset the whistle");
  CHECK(whistle_voice == 0 && whistle_octave == 0, "...or its voice/octave");
  CHECK(whistle_volume == WHISTLE_VOLUME_DEFAULT, "...or its volume");
  CHECK(whistle_gate == 7 && whistle_level_full == 2,
        "esc shouldn't touch the setup knobs");
  whistle_gate = 5;
  whistle_level_full = 5;

  // The gate knob sits five steps up from whistle-synth's: its 0, 11.9x the
  // room, is 5 here, and every step is still 2dB.
  CHECK(fabs(whistle_gate_margin(5) - 1.5 * pow(10, 0.9)) < 1e-9,
        "gate 5 should be whistle-synth's 0");
  CHECK(fabs(whistle_gate_margin(9) / whistle_gate_margin(8) -
             pow(10, -0.1)) < 1e-9, "gate steps should be 2dB apart");
}

// The second drones on 8 and 9, and the drones' own list of pads on the voice
// keys.
static void test_drones() {
  full_reset();

  struct { const char* cap; int endpoint; int like; const char* name; }
  keys[] = {
    {"8", ENDPOINT_DRONE_BASS_2, ENDPOINT_DRONE_BASS, "drone bass 2"},
    {"9", ENDPOINT_DRONE_CHORD_2, ENDPOINT_DRONE_CHORD, "drone chord 2"},
  };

  for (int i = 0; i < 2; i++) {
    const Key* key = key_for_cap(keys[i].cap);
    CHECK(key != NULL && key->lit == LIT_EP_ON &&
          key->arg == keys[i].endpoint,
          "%s isn't the %s key", keys[i].cap, keys[i].name);

    // Cleared like the drone it's a second copy of, except that it starts
    // on Warm Pad rather than Rock Organ.
    int e = keys[i].endpoint, o = keys[i].like;
    CHECK(c->chord[e] == c->chord[o] && c->shorter[e] == c->shorter[o],
          "%s should start out like the first one", keys[i].name);
    CHECK(c->voices[o] == 18 && c->voices[e] == 89,
          "%s should start on Warm Pad", keys[i].name);
    CHECK(is_drone(e) && holds_bass_note(e),
          "%s should count as a drone", keys[i].name);

    CHECK(!c->on[e], "%s starts off", keys[i].name);
    press(keys[i].cap);
    CHECK(c->on[e], "%s didn't switch %s on", keys[i].cap, keys[i].name);
    CHECK(c->selected_endpoint == e, "toggling %s didn't select it",
          keys[i].name);
    CHECK(current_note[e] != -1, "%s is on but holding no note",
          keys[i].name);
    press(keys[i].cap);
    CHECK(!c->on[e], "%s didn't switch %s back off", keys[i].cap,
          keys[i].name);
    CHECK(current_note[e] == -1, "%s is off but still holding a note",
          keys[i].name);

    select_ep("R");
    select_ep(keys[i].cap);
    CHECK(c->selected_endpoint == e, "shift-%s didn't select %s",
          keys[i].cap, keys[i].name);
  }
  CHECK(!is_drone(ENDPOINT_JAWHARP) && holds_bass_note(ENDPOINT_JAWHARP),
        "the jawharp holds a note but isn't a drone");
  CHECK(!holds_bass_note(ENDPOINT_FOOTBASS) && !is_drone(ENDPOINT_DRUM),
        "nothing else is a drone");

  // Every pad on the list is on a voice key, and picks and lights there, on
  // each of the four drones.
  int drones[] = {ENDPOINT_DRONE_BASS, ENDPOINT_DRONE_CHORD,
                  ENDPOINT_DRONE_BASS_2, ENDPOINT_DRONE_CHORD_2};
  for (int d = 0; d < 4; d++) {
    c->selected_endpoint = drones[d];
    for (int v = 0; v < N_DRONE_VOICES; v++) {
      const Key* key = key_for_cap_note(DRONE_VOICES[v].note);
      CHECK(key && key->group == GROUP_VOICE, "pad %d isn't on a voice key",
            DRONE_VOICES[v].program);
      if (!key) continue;
      keypad_key(key->note);
      CHECK(c->voices[drones[d]] == DRONE_VOICES[v].program,
            "%s didn't pick %d on endpoint %d", key->cap,
            DRONE_VOICES[v].program, drones[d]);
      CHECK(key_is_lit(key), "%s should be lit for the pad it picked",
            key->cap);
      CHECK(drone_voice_on_key(key) == v, "%s should draw as its pad",
            key->cap);
    }
  }
  CHECK(drone_voice_for_note('H') >= 0 &&
        DRONE_VOICES[drone_voice_for_note('H')].program == 18,
        "Rock Organ should still be on H");

  // OCT and CHORD on a sounding drone strike it again, moved: they used to
  // cut it off and leave it silent until the next chord.
  midi_tap = tap_midi;
  select_ep("I");
  if (!c->on[ENDPOINT_DRONE_BASS]) press("I");
  CHECK(current_note[ENDPOINT_DRONE_BASS] != -1, "Db should be sounding");
  const char* movers[] = {"]", "\\", ","};
  for (int m = 0; m < 3; m++) {
    n_tapped = 0;
    press(movers[m]);
    CHECK(count_tapped(MIDI_CC, 123, ENDPOINT_DRONE_BASS) >= 1 &&
          count_tapped(MIDI_ON, -1, ENDPOINT_DRONE_BASS) >= 1 &&
          current_note[ENDPOINT_DRONE_BASS] != -1,
          "%s on a sounding drone should strike it again (%d note-ons)",
          movers[m], count_tapped(MIDI_ON, -1, ENDPOINT_DRONE_BASS));
  }
  press(",");  // back to a bass drone
  press("I");
  midi_tap = NULL;

  // The voice keys with no pad do nothing, and draw dead.
  select_ep("I");
  press("Z");
  const char* blank[] = {"B", "N", "M"};
  for (int i = 0; i < 3; i++) {
    press(blank[i]);
    CHECK(c->voices[ENDPOINT_DRONE_BASS] == 89,
          "%s changed the drone's voice; it should be blank", blank[i]);
    CHECK(drone_key_is_dead(key_for_cap(blank[i])), "%s should draw dead",
          blank[i]);
    CHECK(!lit(blank[i]), "%s shouldn't light", blank[i]);
  }

  // And everywhere else the voice keys are the usual ones again.
  select_ep("R");
  press("A");
  CHECK(c->voices[ENDPOINT_FLEX] == 39, "A should be SynBass 2 on flex");
  CHECK(drone_voice_on_key(key_for_cap("A")) < 0 &&
        !drone_key_is_dead(key_for_cap("B")),
        "the drone labels shouldn't follow you off the drones");
  CHECK(CHANNEL_PITCHED_KICK >= N_ENDPOINTS,
        "the pitched kick is sitting on endpoint %d", CHANNEL_PITCHED_KICK);
}

// F3, number recognition: Drum Some with a spoken number choosing the chord
// instead of the feet, and how it gives way to the other ways of choosing.
static void test_speech_picks() {
  full_reset();
  root_note = to_root(26);  // D
  fifth_note = to_root(root_note + 7);
  press("F3");
  CHECK(speech_chooses_notes && drum_chooses_some_notes,
        "F3 didn't switch on speech choosing");
  CHECK(lit("F3") && !lit("F5"), "F3 should light, and F5 shouldn't");
  CHECK(!speech_commands_on && !lit("F8"),
        "F3 shouldn't switch on spoken commands");

  nashville_picks_chord(6);
  CHECK(active_note() == to_root(35) && chord_type == CHORD_MINOR,
        "six should pick the vi, minor");

  // The feet keep time but don't choose.
  handle_feet(MIDI_ON, MIDI_PEDAL_3, 100);
  handle_feet(MIDI_ON, MIDI_PEDAL_4, 100);
  CHECK(active_note() == to_root(35), "a pedal changed the chord");

  // F5 hands the choice back to the feet, leaving Drum Some on.
  press("F5");
  CHECK(!speech_chooses_notes && drum_chooses_some_notes && lit("F5"),
        "F5 should switch to the feet choosing");
  handle_feet(MIDI_ON, MIDI_PEDAL_4, 100);
  CHECK(active_note() == to_root(26 + 5), "the feet didn't take over");
  press("F5");
  CHECK(!drum_chooses_some_notes, "F5 again should switch Drum Some off");

  // F3 off takes Drum Some with it; F9 and escape both end it.
  press("F3");
  press("F3");
  CHECK(!speech_chooses_notes && !drum_chooses_some_notes,
        "F3 off should leave neither on");
  press("F3");
  press("F9");
  CHECK(drum_chooses_notes && !speech_chooses_notes &&
        !drum_chooses_some_notes, "F9 should take over from speech");
  press("F9");
  press("F3");
  press("esc");
  CHECK(!speech_chooses_notes && !drum_chooses_some_notes,
        "escape should end speech choosing");
}

// F8, speech recognition: spoken commands, on and off by themselves, whatever
// is choosing the chord.
static void test_speech_commands() {
  full_reset();
  speech_commands_on = false;  // a reset leaves it alone
  press("F8");
  CHECK(speech_commands_on && lit("F8"), "F8 didn't switch on commands");
  CHECK(!speech_chooses_notes && !drum_chooses_some_notes && !lit("F3"),
        "F8 shouldn't touch how the chord is chosen");
  press("F3");
  CHECK(speech_commands_on && speech_chooses_notes,
        "F3 and F8 should both be on");
  press("F9");
  CHECK(speech_commands_on && !speech_chooses_notes,
        "F9 should take over from F3 and leave F8 alone");
  press("F9");
  press("F3");
  press("F8");
  CHECK(!speech_commands_on && speech_chooses_notes,
        "F8 off should leave F3 on");
  press("F3");
  CHECK(!speech_commands_on && !speech_chooses_notes, "both should be off");

  // A reset ends number recognition but not spoken commands.
  press("F3");
  press("F8");
  press("esc");
  CHECK(!speech_chooses_notes && speech_commands_on,
        "escape should end F3 and leave F8");
  press("F8");
}

static SwAction next_action(const char* const* words, int n, int* consumed,
                            bool settled);

// Spoken Nashville numbers: which words count, acting on a transcription
// that revises itself, and the chord each number gives.
static void test_nashville_numbers() {
  CHECK(nw_number_for_word("Four") == 4 && nw_number_for_word("seven.") == 7 &&
        nw_number_for_word("1") == 1 && nw_number_for_word("SIX") == 6,
        "number words and digits should count");
  CHECK(!nw_number_for_word("for") && !nw_number_for_word("to") &&
        !nw_number_for_word("8") && !nw_number_for_word("eleven") &&
        !nw_number_for_word(""), "those shouldn't count");

  // "go to" then revised to "go two": the revision counts, once.
  static char names[256][SW_NAME_MAX];
  static int keys[256];
  int n_names = key_spoken_names(names, keys, 256);
  int consumed = 0;
  const char* first[] = {"go", "to"};
  CHECK(next_action(first, 2, &consumed, false).kind == SW_NONE,
        "'to' isn't a number");
  const char* revised[] = {"go", "two"};
  SwAction a = next_action(revised, 2, &consumed, false);
  CHECK(a.kind == SW_NUMBER && a.value == 2, "the revision to 'two'");
  CHECK(next_action(revised, 2, &consumed, false).kind == SW_NONE,
        "acted on twice");
  const char* more[] = {"go", "two", "and", "five", "four"};
  a = next_action(more, 5, &consumed, false);
  SwAction b = next_action(more, 5, &consumed, false);
  CHECK(a.value == 5 && b.value == 4 &&
        next_action(more, 5, &consumed, false).kind == SW_NONE,
        "later numbers should each come once, in order");
  (void)n_names;
}

// Runs the parser against the buttons as they're named right now.
static SwAction next_action(const char* const* words, int n, int* consumed,
                            bool settled) {
  static char names[256][SW_NAME_MAX];
  static int keys[256];
  int n_names = key_spoken_names(names, keys, 256);
  SwVocab buttons = {(const char (*)[SW_NAME_MAX])names, keys, n_names};
  SwVocab modes = sw_mode_vocab(MODE_MAJOR, MODE_MINOR, MODE_MIXO,
                                MODE_BETH_COHENS);
  return sw_next_action(words, n, consumed, &buttons, &modes, settled);
}

// The whole of what a phrase does, settled, as "press <cap>" / "select <cap>"
// / "<number>" separated by spaces, for comparing in one go.
static const char* phrase(const char* const* words, int n, bool settled) {
  static char out[256];
  out[0] = '\0';
  int consumed = 0;
  SwAction a;
  while ((a = next_action(words, n, &consumed, settled)).kind != SW_NONE) {
    char one[32];
    if (a.kind == SW_NUMBER) {
      snprintf(one, sizeof(one), "%d", a.value);
    } else if (a.kind == SW_KEY || a.kind == SW_MODE) {
      snprintf(one, sizeof(one), "%s=%d", a.kind == SW_KEY ? "key" : "mode",
               a.value);
    } else {
      snprintf(one, sizeof(one), "%s %s",
               a.kind == SW_PRESS ? "press" : "select", KEYS[a.value].cap);
    }
    if (out[0]) strcat(out, " ");
    strcat(out, one);
  }
  return out;
}

// "press <button>": the keyword, the names, and waiting for a name that
// could still grow.
static void test_spoken_presses() {
  full_reset();
  whistle_reset();
  select_ep("W");  // the foot bass, where they all do something

  // Every key that does something has a name.
  static char names[256][SW_NAME_MAX];
  static int keys[256];
  int n = key_spoken_names(names, keys, 256);
  for (int i = 0; i < N_KEYS; i++) {
    if (!KEYS[i].label) continue;
    bool named = false;
    for (int k = 0; k < n; k++) if (keys[k] == i) named = true;
    CHECK(named, "key %s has no spoken name", KEYS[i].cap);
  }

  // And in no state is one key's name the same as another's, or the start of
  // it: a name that's the start of another has to wait to see whether it's
  // going to grow, and saying the longer one with a pause in it presses the
  // shorter.
  for (int state = 0; state < 6; state++) {
    static const char* STATES[] = {"flex", "drum", "drone", "whistle",
                                   "breath gate", "jaw harp"};
    whistle_reset();
    c->selected_endpoint = state == 1 ? ENDPOINT_DRUM :
                           state == 2 ? ENDPOINT_DRONE_BASS :
                           state == 4 ? ENDPOINT_BREATH :
                           state == 5 ? ENDPOINT_JAWHARP : ENDPOINT_FLEX;
    if (state == 3) whistle_selected = true;
    n = key_spoken_names(names, keys, 256);
    for (int j = 0; j < n; j++) {
      for (int k = 0; k < n; k++) {
        if (j == k || keys[j] == keys[k]) continue;
        CHECK(strncmp(names[j], names[k], strlen(names[j])) != 0,
              "with %s selected, %s's '%s' is the start of %s's '%s'",
              STATES[state], KEYS[keys[j]].cap, names[j], KEYS[keys[k]].cap,
              names[k]);
      }
    }
  }
  whistle_reset();
  c->selected_endpoint = ENDPOINT_FLEX;

#define PHRASE(settled, ...) \
  phrase((const char*[]){__VA_ARGS__}, \
         (int)(sizeof((const char*[]){__VA_ARGS__}) / sizeof(char*)), settled)

  CHECK(strcmp(PHRASE(true, "foot", "bass"), "") == 0,
        "a name without 'press' shouldn't press anything");
  CHECK(strcmp(PHRASE(false, "press", "foot", "bass"), "press W") == 0,
        "'press foot bass' needn't wait: nothing longer starts that way");
  CHECK(strcmp(PHRASE(false, "press", "bounce", "bass", "two"),
               "press 2 2") == 0,
        "'press bounce bass' then a separate two");
  CHECK(strcmp(PHRASE(false, "Press", "skip", "bass"), "press 3") == 0,
        "skip bass");
  CHECK(strcmp(PHRASE(false, "press", "drum", "kit", "four"),
               "press tab 4") == 0, "'press drum kit four'");
  CHECK(strcmp(PHRASE(false, "press", "drum"), "") == 0,
        "'press drum' is the start of three names; wait");
  CHECK(strcmp(PHRASE(true, "press", "drum"), "") == 0,
        "and 'drum' on its own isn't any of them");
  CHECK(strcmp(PHRASE(false, "press", "drum", "chooses", "notes"),
               "press F9") == 0, "drum chooses notes");
  CHECK(strcmp(PHRASE(true, "press", "drum", "chooses"), "") == 0,
        "the cut-short label isn't a name of its own");
  CHECK(strcmp(PHRASE(false, "press", "speech", "recognition"),
               "press F8") == 0, "speech recognition");
  CHECK(strcmp(PHRASE(false, "press", "whistle", "bass"), "press 1") == 0,
        "whistle bass");
  CHECK(strcmp(PHRASE(false, "press", "pad", "chord"), "press 9") == 0,
        "pad chord");
  CHECK(strcmp(PHRASE(false, "press", "talk", "box"), "press F2") == 0,
        "talk box");
  CHECK(strcmp(PHRASE(false, "press", "pulse"), "press F4") == 0, "pulse");
  CHECK(strcmp(PHRASE(false, "press", "arpeggiator"), "press E") == 0,
        "arpeggiator");
  CHECK(strcmp(PHRASE(false, "press", "upper"), "press Y") == 0, "upper");
  CHECK(strcmp(PHRASE(false, "press", "mixolydian"), "press ←") == 0,
        "mixolydian");
  CHECK(strcmp(PHRASE(true, "press", "banana", "four"), "") == 0,
        "a keyword that names nothing should be dropped, with what followed "
        "it: the four was part of the misheard name, not a chord");
  select_ep("W");  // the foot bass, which has lengths to shorten
  // Not "shortish", heard as "shorter", nor "shorty", which "shorter" was
  // then heard as: nothing like the key beside it.
  CHECK(strcmp(PHRASE(true, "press", "clipped"), "press ;") == 0, "clipped");
  CHECK(strcmp(PHRASE(true, "press", "shorter"), "press '") == 0, "shorter");
  c->selected_endpoint = ENDPOINT_FLEX;
  CHECK(strcmp(PHRASE(true, "press", "bass", "one"), "press S") == 0,
        "'press bass one' is how the recognizer writes 'press synbass 1'");
  CHECK(strcmp(PHRASE(true, "press", "send", "bass", "one"), "press S") == 0,
        "and on the way there, 'press send bass one'");
  CHECK(strcmp(PHRASE(true, "press", "synth", "bass", "two"), "press A") == 0,
        "synth bass 2");
  CHECK(strcmp(PHRASE(true, "press", "octave", "up"), "press ]") == 0,
        "aliases should work");
  CHECK(strcmp(PHRASE(true, "select", "skip", "bass"), "select 3") == 0,
        "select");
  CHECK(strcmp(PHRASE(true, "press", "warm", "pad"), "") == 0,
        "warm pad isn't on any key unless a drone is selected");

  // The recognizer hands words over slowly: "press" can sit alone past the
  // settle time before "foot bass" arrives, and mustn't be thrown away.
  {
    int consumed = 0;
    const char* early[] = {"press"};
    CHECK(next_action(early, 1, &consumed, true).kind == SW_NONE &&
          consumed == 0, "a lone 'press' should keep waiting, even settled");
    const char* later[] = {"press", "foot", "bass"};
    SwAction a = next_action(later, 3, &consumed, true);
    CHECK(a.kind == SW_PRESS && a.value == key_for_cap("W") - KEYS,
          "'foot bass' arriving after a settled 'press' should press W");
    const char* half[] = {"change", "key"};
    consumed = 0;
    CHECK(next_action(half, 2, &consumed, true).kind == SW_NONE &&
          consumed == 0, "'change key' should wait for its key");
  }

  // A first guess that fits no name is revised soon after, so while the
  // speaker is still going the "press" waits rather than being dropped.
  {
    int consumed = 0;
    const char* guess[] = {"press", "our", "page"};
    CHECK(next_action(guess, 3, &consumed, false).kind == SW_NONE &&
          consumed == 0, "'press our page' should wait for a revision");
    const char* revised[] = {"press", "arpeggiator"};
    SwAction a = next_action(revised, 2, &consumed, false);
    CHECK(a.kind == SW_PRESS && a.value == key_for_cap("E") - KEYS,
          "the revision to 'press arpeggiator' should press E");
    char title[48];
    key_spoken_title(key_for_cap("E"), title, sizeof(title));
    CHECK(strcmp(title, "arpeggiator") == 0, "E should be called '%s'",
          title);
  }

  // After a lead-in, sound-alikes count; bare, they don't.
  CHECK(strcmp(PHRASE(false, "press", "foot", "base"), "press W") == 0,
        "'foot base' should be foot bass");
  CHECK(strcmp(PHRASE(false, "pressed", "pad", "cord"), "press 9") == 0,
        "'pressed pad cord' should be pad chord");
  CHECK(strcmp(PHRASE(true, "for"), "") == 0,
        "a bare 'for' mustn't pick the IV");
  CHECK(strcmp(PHRASE(true, "set", "mode", "to", "minor"), "") == 0,
        "'set' isn't a lead-in: it sounds too much like 'seven'");
  CHECK(strcmp(PHRASE(true, "change", "key", "too", "F"), "key=5") == 0,
        "change key too F");

  // Changing key and mode.
  CHECK(strcmp(PHRASE(false, "change", "key", "to", "A", "now"),
               "key=9") == 0, "change key to A");
  // A key is one word, so it's acted on as soon as it's heard, with nothing
  // to wait for: not "E" for "ef", or "B" for "bee".
  CHECK(strcmp(PHRASE(false, "change", "key", "to", "B"), "key=11") == 0,
        "B, at once");
  CHECK(strcmp(PHRASE(false, "change", "key", "to", "E"), "key=4") == 0,
        "E, at once, not waiting to see if it's 'ef'");
  CHECK(strcmp(PHRASE(false, "change", "key", "two", "D"), "key=2") == 0,
        "D, with 'to' heard as 'two'");
  CHECK(strcmp(PHRASE(true, "change", "key", "to", "see"), "key=0") == 0,
        "a sound-alike letter");
  CHECK(strcmp(PHRASE(false, "change", "key", "to"), "") == 0,
        "no key yet: wait for it");
  CHECK(strcmp(PHRASE(true, "change", "key", "G"), "key=7") == 0,
        "'to' is optional");
  char want[32];
  snprintf(want, sizeof(want), "mode=%d", MODE_MINOR);
  CHECK(strcmp(PHRASE(false, "change", "mode", "to", "minor"), want) == 0,
        "change mode to minor");
  snprintf(want, sizeof(want), "mode=%d", MODE_BETH_COHENS);
  CHECK(strcmp(PHRASE(false, "change", "mode", "to", "freygish"), want) == 0,
        "change mode to freygish");
  CHECK(strcmp(PHRASE(true, "change", "the", "key", "to", "A"), "") == 0,
        "not quite the phrase: nothing");
  CHECK(strcmp(PHRASE(true, "change", "key", "to", "banana", "five"),
               "") == 0, "a key that names nothing takes what followed with it");
  // And what's said after that, once it's over, is heard as ever.
  {
    int consumed = 0;
    const char* first[] = {"press", "banana"};
    CHECK(next_action(first, 2, &consumed, true).kind == SW_NONE,
          "a misheard press should do nothing");
    const char* then[] = {"press", "banana", "four"};
    CHECK(next_action(then, 3, &consumed, true).kind == SW_NUMBER,
          "a number said after the misheard press was dropped should count");
  }

  // The voice keys answer to whatever they show.
  select_ep("I");
  CHECK(strcmp(PHRASE(true, "press", "warm", "pad"), "press Z") == 0,
        "with a drone selected, warm pad is on Z");
  CHECK(strcmp(PHRASE(true, "press", "vox", "lead"), "") == 0,
        "and vox lead isn't anywhere");
  CHECK(strcmp(PHRASE(true, "press", "saw", "lead"), "") == 0,
        "and B, N and M do nothing, so don't answer");
  select_ep("tab");
  CHECK(strcmp(PHRASE(true, "press", "kit", "66"), "press C") == 0 &&
        strcmp(PHRASE(true, "press", "kit", "sixty", "six"), "press C") == 0,
        "with the drum selected, kit 66 is on C");
  strike("1", true);
  CHECK(strcmp(PHRASE(true, "press", "reese"), "press D") == 0,
        "with the whistle selected, reese is on D");
  CHECK(strcmp(PHRASE(true, "press", "frequency", "modulator"), "press G") == 0,
        "frequency modulator");
  CHECK(strcmp(PHRASE(true, "press", "sub", "fm"), "press H") == 0, "sub fm");
  CHECK(strcmp(PHRASE(true, "press", "high", "drawbar"), "press C") == 0,
        "high drawbar");
  whistle_reset();

  CHECK(key_selects(key_for_cap("W")) && key_selects(key_for_cap("1")) &&
        !key_selects(key_for_cap("J")), "which keys shift-select");

  // And they do what they say.
  full_reset();
  const char* words[] = {"change", "key", "to", "E"};
  int consumed = 0;
  SwAction a = next_action(words, 4, &consumed, true);
  CHECK(a.kind == SW_KEY, "change key to E");
  change_key(a.value);
  CHECK(root_note == to_root(4) && fifth_note == to_root(11),
        "change_key should move the root and the fifth");
#undef PHRASE
}

// The recognizer's dictionary (all_spoken_phrases, and speechphrases.c from
// it) only helps if what it's taught is what the matcher accepts: every
// phrase has to be some button's name in some state, and every word given a
// pronunciation has to be in some phrase.
static void test_speech_dictionary() {
  full_reset();
  static char known[1024][SW_NAME_MAX];
  int n_known = 0;
  select_drum_kit(KIT_RIM);  // a kit the pattern's keys do something on
  feet_samples = true;       // and the recorded kits on their keys
  for (int state = 0; state < 10; state++) {
    whistle_reset();
    mando_reset();
    wind_selected = state == 9;
    c->selected_endpoint = state == 1 ? ENDPOINT_DRUM :
                           state == 2 ? ENDPOINT_DRONE_BASS :
                           state == 4 ? ENDPOINT_BREATH :
                           state == 5 ? ENDPOINT_JAWHARP :
                           state == 7 ? ENDPOINT_OVERLAY :
                           state == 8 ? ENDPOINT_FOOTBASS : ENDPOINT_FLEX;
    if (state == 3) whistle_selected = true;
    if (state == 6) mando_selected = true;
    static char names[256][SW_NAME_MAX];
    static int keys[256];
    int n = key_spoken_names(names, keys, 256);
    for (int i = 0; i < n && n_known < 1024; i++) {
      snprintf(known[n_known++], SW_NAME_MAX, "%s", names[i]);
    }
  }
  whistle_reset();
  feet_samples = false;

  static char phrases[512][48];
  int n = all_spoken_phrases(phrases, 512);
  CHECK(n > 50, "only %d phrases", n);
  for (int i = 0; i < n; i++) {
    char name[SW_NAME_MAX];
    sw_name(phrases[i], name, sizeof(name));
    bool found = false;
    for (int k = 0; k < n_known; k++) {
      if (strcmp(known[k], name) == 0) found = true;
    }
    CHECK(found, "the recognizer is taught '%s', which presses nothing",
          phrases[i]);
    CHECK(!strchr(phrases[i], '\n'), "'%s' has a line break", phrases[i]);
  }

  for (int p = 0; p < (int)(sizeof(SW_PRONUNCIATIONS) /
                            sizeof(SW_PRONUNCIATIONS[0])); p++) {
    bool used = strcmp(SW_PRONUNCIATIONS[p].word, "mixolydian") == 0 ||
                strcmp(SW_PRONUNCIATIONS[p].word, "freygish") == 0;
    for (int i = 0; i < n; i++) {
      if (strstr(phrases[i], SW_PRONUNCIATIONS[p].word)) used = true;
    }
    CHECK(used, "'%s' has a pronunciation but isn't in any phrase",
          SW_PRONUNCIATIONS[p].word);
  }
}

// The fast number recognizer's review: a recording that sounds like another
// word more than its own is found, worst first, unless it's been reviewed;
// and a review's label wins over the prompt when learning.
static void nr_add_word(NrModel* m, int label, float value, int session,
                        bool reviewed) {
  float feat[20][NR_DIM];
  for (int i = 0; i < 20; i++) {
    for (int d = 0; d < NR_DIM; d++) {
      // A little different each frame and each recording, around `value`.
      feat[i][d] = value + 0.05f * (float)((i * 7 + d * 3 + session) % 5);
    }
  }
  nr_model_add(m, label, feat, 20, 0, session, session * 1000,
               session * 1000 + 800, reviewed);
}

static void test_numrec_unusual() {
  NrParams p = nr_default_params(-20);
  NrModel m = {0};
  int session = 0;
  for (int i = 0; i < 4; i++) nr_add_word(&m, 0, 0, session++, false);  // one
  for (int i = 0; i < 4; i++) nr_add_word(&m, 1, 5, session++, false);  // two
  int odd = session;
  nr_add_word(&m, 0, 5, session++, false);  // "one", said like "two"
  nr_model_finish(&m, &p);
  NrUnusual u[8];
  int n = nr_find_unusual(&m, &p, u, 8);
  CHECK(n == 1 && m.t[u[0].index].session == odd && u[0].nearest == 1 &&
        u[0].score > 1, "the 'one' that sounds like 'two' should be found");
  nr_model_free(&m);

  memset(&m, 0, sizeof(m));
  session = 0;
  for (int i = 0; i < 4; i++) nr_add_word(&m, 0, 0, session++, false);
  for (int i = 0; i < 4; i++) nr_add_word(&m, 1, 5, session++, false);
  nr_add_word(&m, 0, 5, session++, true);  // the same, but reviewed
  nr_model_finish(&m, &p);
  CHECK(nr_find_unusual(&m, &p, u, 8) == 0,
        "a reviewed recording shouldn't be asked about again");
  nr_model_free(&m);

  CHECK(nr_review_label("four") == 3 && nr_review_label("other") == NR_OTHER &&
        nr_review_label("drop") == NR_DROP && nr_review_label("x") == -1,
        "review labels");

  // A review wins over the prompt that was up: a burst of noise under the
  // prompt "four", reviewed as "six", is learned as six; reviewed as
  // "drop", not at all.
  double rate = 48000;
  long long len = (long long)(rate * 3);
  float* x = calloc((size_t)len, sizeof(float));
  uint32_t r = 1;
  for (long long i = (long long)(rate * 1.5); i < (long long)(rate * 1.9);
       i++) {
    r = r * 1664525 + 1013904223;
    x[i] = 0.3f * ((float)(r >> 8) / 8388608.0f - 1);
  }
  NrPrompt prompts[] = {{0, "four"}};
  NrParams sp = nr_default_params(-30);
  memset(&m, 0, sizeof(m));
  nr_learn_session(&m, x, len, rate, prompts, 1, NULL, 0, false, &sp, 0);
  CHECK(m.n == 1 && m.t[0].label == 3 && !m.t[0].reviewed,
        "unreviewed, it's what the prompt said");
  long long start = m.t[0].sample;
  nr_model_free(&m);
  NrReview six = {start, 5};
  nr_learn_session(&m, x, len, rate, prompts, 1, &six, 1, false, &sp, 0);
  CHECK(m.n == 1 && m.t[0].label == 5 && m.t[0].reviewed,
        "reviewed as six, it's six");
  nr_model_free(&m);
  NrReview drop = {start + 100, NR_DROP};
  nr_learn_session(&m, x, len, rate, prompts, 1, &drop, 1, false, &sp, 0);
  CHECK(m.n == 0, "reviewed as drop, it's not learned");
  nr_model_free(&m);
  free(x);
}

// The gate in front of the speech recognizer: quiet comes out as silence,
// and loud comes through with a little before it and a little after.
static void test_speech_gate() {
  SpeechGate g;
  sg_init(&g, 48000);
  g.threshold = 0.1f;  // -20dB
  int second = 48000, w = g.window;
  static float in[48000 * 3], out[48000 * 3 + 480];
  // A second of room, a tenth of a second of talking, then more room.
  for (int i = 0; i < 3 * second; i++) {
    bool talking = i >= second && i < second + second / 10;
    in[i] = talking ? 0.5f : 0.01f;
  }
  int n = sg_process(&g, in, 3 * second, out);
  CHECK(n == 3 * second - SG_PRE_WINDOWS * w,
        "everything but any look-ahead should be out, got %d", n);
  CHECK(!sg_open(&g), "the gate should have closed again");
  CHECK(sg_windows_since_loud(&g) == (3 * second - second - second / 10) / w,
        "the last loud window is where the talking stopped");

  // It comes out late, but in order: out[i] is in[i], gated.
  int start = second, end = second + second / 10;
  CHECK(out[start - 20 * w] == 0,
        "room 200ms before the talking should be silent");
  CHECK(out[start - 5 * w] == (SG_PRE_WINDOWS >= 5 ? 0.01f : 0),
        "the 50ms just before the talking: only with enough look-ahead");
  CHECK(out[start + 100] == 0.5f, "the talking itself should");
  CHECK(out[end + 20 * w] == 0.01f,
        "200ms after, the hold should still be open");
  CHECK(out[end + 40 * w] == 0, "400ms after, it should be shut again");
}

// When a spoken number lands: on the pedal beat nearest
// SPEECH_BEATS_AFTER_ONSET beats after its onset, with a pedal up to a
// quarter beat early taking it; once that's gone, the next beat rather than
// now; and without pedals, that many beats after the onset.  A borderline
// call goes with where the changes before it fell, a whole number of chords
// back.
// speechland.h: which of the two recognizers' words are one word, and the
// line the numbers wait in.
static void test_speech_same_word() {
  const uint64_t ms = 1000000ULL, s = 1000 * ms;
  SlQueue q = {0};
  // The fast recognizer takes "four", said from 10s to 10.3s, at 10.4s.
  sl_fast_took(&q, 4, 10 * s, 10 * s + 300 * ms, 10 * s + 400 * ms);
  // Apple reporting that word is the word again, whatever it made of it.
  CHECK(sl_fast_claims(&q, 4, 10 * s, true, 10 * s + 20 * ms, 11 * s),
        "Apple hearing the number the fast path took should be dropped");
  CHECK(sl_fast_claims(&q, 5, 10 * s + 50 * ms, true, 0, 11 * s),
        "Apple mishearing the word the fast path took should be dropped");
  // Apple never reported the "four" -- it wrote "for" -- and now hears a
  // "one" that the fast path left to it: a different word, and it's a chord
  // change.  This is the call a count of unclaimed numbers used to lose.
  CHECK(!sl_fast_claims(&q, 1, 11 * s, true, 11 * s, 11 * s + 600 * ms),
        "a later number only Apple heard shouldn't be taken for the fast "
        "path's earlier one");
  // The same if the talking never stopped, so it's all one utterance: a
  // number that began after the fast one's ended is a second word.
  CHECK(!sl_fast_claims(&q, 1, 10 * s, true, 10 * s + 700 * ms, 11 * s),
        "a second number in the same utterance is a second word");
  // With nothing found said where Apple heard it, only the number can say.
  CHECK(sl_fast_claims(&q, 4, 0, false, 0, 11 * s),
        "the same number with no onset should be taken for the same word");
  CHECK(!sl_fast_claims(&q, 1, 0, false, 0, 11 * s),
        "another number with no onset should be a new word");
  // And not for ever.
  CHECK(!sl_fast_claims(&q, 4, 10 * s, true, 0, 10 * s + 400 * ms +
                        SL_TAKEN_NS + ms),
        "a word taken long ago isn't one Apple is still reporting");
  // More taken than it remembers: the oldest are forgotten, not the newest.
  for (int i = 0; i < SL_MAX_TAKEN + 3; i++) {
    sl_fast_took(&q, 2, (20 + i) * s, (20 + i) * s + 200 * ms, (20 + i) * s);
  }
  uint64_t last = (20 + SL_MAX_TAKEN + 2) * s;
  CHECK(sl_fast_claims(&q, 2, last, true, 0, last + 500 * ms),
        "the latest word taken should be remembered");

  // The line.  Apple's word waits; the same word from Apple again is one
  // landing; the fast recognizer disagreeing takes its place and its time.
  q = (SlQueue){0};
  SlLanding w = {.number = 4, .onset_ns = 30 * s, .due = 31 * s,
                 .earliest = 31 * s - 100 * ms, .fast = false, .beat = 7};
  CHECK(sl_add(&q, &w) == SL_NEW && q.n_waiting == 1, "a new word waits");
  SlLanding again = w;
  again.onset_ns += 100 * ms;
  CHECK(sl_add(&q, &again) == SL_ALREADY && q.n_waiting == 1,
        "the same number from nearly the same onset is the same word");
  SlLanding fast = {.number = 5, .onset_ns = 30 * s + 30 * ms,
                    .due = 31 * s + 500 * ms, .fast = true, .beat = 8};
  CHECK(sl_add(&q, &fast) == SL_REPLACED && q.n_waiting == 1 &&
        q.waiting[0].number == 5 && q.waiting[0].fast &&
        q.waiting[0].due == 31 * s && fast.due == 31 * s && fast.beat == 7,
        "the fast recognizer's word should replace Apple's, at Apple's time");
  SlLanding apple = {.number = 6, .onset_ns = 30 * s, .due = 32 * s};
  CHECK(sl_add(&q, &apple) == SL_FAST_STANDS && q.waiting[0].number == 5,
        "the fast recognizer's word should stand against Apple's");
  SlLanding next = {.number = 1, .onset_ns = 31 * s, .due = 32 * s,
                    .earliest = 32 * s - 100 * ms};
  CHECK(sl_add(&q, &next) == SL_NEW && q.n_waiting == 2,
        "a word from a later onset is a new one");

  // Landing: on a pedal beat from `earliest`, and at `due` without one.
  SlLanding out;
  CHECK(!sl_next_ready(&q, 31 * s - 200 * ms, true, &out),
        "a beat too early to reach the landing shouldn't make it");
  CHECK(!sl_next_ready(&q, 31 * s - 50 * ms, false, &out),
        "a landing shouldn't be made before its time without a beat");
  CHECK(sl_next_ready(&q, 31 * s - 50 * ms, true, &out) && out.number == 5 &&
        q.n_waiting == 1, "a beat within reach should make the landing");
  CHECK(!sl_next_ready(&q, 31 * s - 50 * ms, true, &out),
        "and only that one");
  CHECK(sl_next_ready(&q, 32 * s, false, &out) && out.number == 1 &&
        q.n_waiting == 0, "a landing's own time should make it");
  for (int i = 0; i < SL_MAX_WAITING; i++) {
    CHECK(!sl_full(&q), "the line shouldn't fill early");
    SlLanding x = {.number = 1 + i % 7, .onset_ns = (40 + i) * s};
    sl_add(&q, &x);
  }
  CHECK(sl_full(&q), "the line should know when it's full");
  CHECK(sl_take(&q, 0).onset_ns == 40 * s && q.n_waiting == SL_MAX_WAITING - 1
        && q.waiting[0].onset_ns == 41 * s,
        "taking the first should leave the rest in order");
}

static void test_speech_landing() {
  const uint64_t ms = 1000000ULL, beat = 500 * ms, onset = 10 * NS_PER_SEC;
  const uint64_t after = (uint64_t)(SPEECH_BEATS_AFTER_ONSET * beat);
  const long b0 = 100;  // the pedal at `onset` is beat 100
  // A word started on a beat lands on the beat nearest `after` on.
  long k = (long)((after + beat / 2) / beat);
  uint64_t want = onset + (uint64_t)k * beat;
  SpeechLandingTime l = speech_landing_time(onset, beat, onset, b0,
                                            onset + 400 * ms, NULL);
  CHECK(l.due == want && l.earliest == l.due - beat / 4 && l.beat == b0 + k,
        "a number should land on the pedal beat nearest its time");
  // Started a little before or after the grid's beat: the same beat.
  l = speech_landing_time(onset + 60 * ms, beat, onset, b0, onset + 400 * ms,
                          NULL);
  CHECK(l.due == want, "a word started just after a beat should land there");
  l = speech_landing_time(onset - 60 * ms, beat, onset, b0, onset + 400 * ms,
                          NULL);
  CHECK(l.due == want, "a word started just before a beat should too");
  // Half a beat either way of `after` is where it changes over.
  l = speech_landing_time(want + beat / 2 - after + 10 * ms, beat, onset, b0,
                          onset + 900 * ms, NULL);
  CHECK(l.due == want + beat,
        "a word started later than that should land a beat later");
  // A pedal more than a beat back still sets the grid.
  l = speech_landing_time(onset, beat, onset - 3 * beat, b0 - 3,
                          onset + 400 * ms, NULL);
  CHECK(l.due == want && l.beat == b0 + k,
        "the grid should run on past the last pedal");
  // However quick the word was.
  l = speech_landing_time(onset, beat, onset, b0, onset + 100 * ms, NULL);
  CHECK(l.due == want, "a quick word shouldn't land sooner");
  // Decided after that beat: the next one, not now.
  l = speech_landing_time(onset, beat, onset, b0, want, NULL);
  CHECK(l.due == want + beat && l.beat == b0 + k + 1,
        "a late decision should land on the next beat");
  l = speech_landing_time(onset, beat, onset, b0, want + beat + 1, NULL);
  CHECK(l.due == want + 2 * beat, "or the one after that");
  // No pedals: `after` on, and nothing earlier.
  l = speech_landing_time(onset, beat, 0, 0, onset + 400 * ms, NULL);
  CHECK(l.due == onset + after && l.earliest == l.due,
        "without pedals it should land at its time, nothing taking it early");

  // A call whose time is 1.45 beats after beat 100 -- nearest 101, but
  // well toward 102: borderline.
  const double ahead = SPEECH_BEATS_AFTER_ONSET;
  uint64_t early = (uint64_t)((int64_t)onset +
                              (int64_t)((1.45 - ahead) * (double)beat));
  uint64_t heard = early + 300 * ms;
  SpeechRecent recent = {0};
  speech_recent_add(&recent, 94, false);
  speech_recent_add(&recent, 98, false);  // 102 is a whole number of chords on
  l = speech_landing_time(early, beat, onset, b0, heard, &recent);
  CHECK(l.beat == 102 && l.due == onset + 2 * beat && l.borderline,
        "a borderline call should land a whole number of chords on");
  l = speech_landing_time(early, beat, onset, b0, heard, NULL);
  CHECK(l.beat == 101 && !l.borderline, "without changes before, its time");
  // Changes in step with the nearer beat: that one.
  SpeechRecent nearer = {0};
  speech_recent_add(&nearer, 93, false);
  speech_recent_add(&nearer, 97, false);
  l = speech_landing_time(early, beat, onset, b0, heard, &nearer);
  CHECK(l.beat == 101, "in step with the nearer beat, that one");
  // A change or two out of step are taken as mistakes; SPEECH_SHIFT_AFTER
  // in a row, in step with each other, as a dropped beat.
  SpeechRecent stray = {0};
  speech_recent_add(&stray, 84, false);
  speech_recent_add(&stray, 88, false);
  for (int i = 1; i < SPEECH_SHIFT_AFTER; i++) {
    speech_recent_add(&stray, 88 + 4 * i - 3, false);  // odd: out of step
  }
  l = speech_landing_time(early, beat, onset, b0, heard, &stray);
  CHECK(l.beat == 102, "fewer than SPEECH_SHIFT_AFTER strays shouldn't move it");
  speech_recent_add(&stray, 88 + 4 * SPEECH_SHIFT_AFTER - 3, false);
  l = speech_landing_time(early, beat, onset, b0, heard, &stray);
  CHECK(l.beat == 101, "SPEECH_SHIFT_AFTER in a row should move it");
  // Borderline changes don't count unless asked, nor ones too long ago.
  SpeechRecent unsure = {0};
  speech_recent_add(&unsure, 98, true);
  l = speech_landing_time(early, beat, onset, b0, heard, &unsure);
  CHECK(l.beat == (SPEECH_BORDERLINE_VOTES ? 102 : 101),
        "a borderline change counts only if SPEECH_BORDERLINE_VOTES");
  SpeechRecent old = {0};
  speech_recent_add(&old, 102 - 4 * (SPEECH_MEMORY_BEATS / 4 + 1), false);
  l = speech_landing_time(early, beat, onset, b0, heard, &old);
  CHECK(l.beat == 101, "a change past SPEECH_MEMORY_BEATS shouldn't count");
  // A call whose time is right on a beat goes by its time, whatever came
  // before.
  uint64_t on_beat = (uint64_t)((int64_t)onset +
                                (int64_t)((2.0 - ahead) * (double)beat));
  l = speech_landing_time(on_beat, beat, onset, b0, on_beat + 300 * ms,
                          &nearer);
  CHECK(l.beat == 102 && !l.borderline,
        "a call right on a beat should go by its time alone");
  // And never a beat that's gone by.
  l = speech_landing_time(early, beat, onset, b0, onset + beat + 1, &nearer);
  CHECK(l.beat == 102 && l.borderline,
        "nor a beat that's gone by, and that's no evidence either");
}

// The chord each spoken number gives.
static void test_nashville_chords() {
  // The chords: the major key on the root, whatever the arrows say.
  full_reset();
  root_note = to_root(26);  // D
  fifth_note = to_root(root_note + 7);
  nashville_picks_chord(4);
  CHECK(active_note() == root_note, "a number did something with F3 off");
  press("F3");
  musical_mode = MODE_MINOR;
  struct { int number, note, type; } want[] = {
    {1, 26, CHORD_MAJOR}, {2, 28, CHORD_MINOR}, {3, 30, CHORD_MINOR},
    {4, 31, CHORD_MAJOR}, {5, 33, CHORD_MAJOR}, {6, 35, CHORD_MINOR},
    {7, 25, CHORD_DIM},
  };
  for (int i = 0; i < 7; i++) {
    nashville_picks_chord(want[i].number);
    CHECK(active_note() == to_root(want[i].note) &&
          active_chord() == to_root(want[i].note) &&
          chord_type == want[i].type,
          "%d should be note %d type %d, got %d type %d", want[i].number,
          to_root(want[i].note), want[i].type, active_note(), chord_type);
  }
  nashville_picks_chord(8);
  nashville_picks_chord(0);
  CHECK(active_note() == to_root(25), "out-of-range numbers did something");

  press("esc");
}

// ---------------------------------------------------------------------------
// Builds and drops
// ---------------------------------------------------------------------------

#define MAX_TAPPED 1024
static struct { int action, note, velocity, channel; } tapped[MAX_TAPPED];
static int n_tapped;

static void tap_midi(int action, int note, int velocity, int channel) {
  if (n_tapped >= MAX_TAPPED) return;
  tapped[n_tapped].action = action;
  tapped[n_tapped].note = note;
  tapped[n_tapped].velocity = velocity;
  tapped[n_tapped].channel = channel;
  n_tapped++;
}

// How many of this were sent; -1 for any note.
static int count_tapped(int action, int note, int channel) {
  int n = 0;
  for (int i = 0; i < n_tapped; i++) {
    if (tapped[i].action == action &&
        (channel == -1 || tapped[i].channel == channel) &&
        (note < 0 || tapped[i].note == note)) {
      n++;
    }
  }
  return n;
}

// VEL is VOICE LEAD on the drones: the notes a chord shares with the last are
// held, and the rest move the shortest way.
// Notes sent on a drone's voice channels, where a voice-led drone plays.
static int count_voices(int action, int note, int endpoint) {
  int n = 0;
  for (int k = 0; k < VOICE_CHANNELS_PER_DRONE; k++) {
    n += count_tapped(action, note, voice_channel_base(endpoint) + k);
  }
  return n;
}

// VEL is VOICE LEAD on the drones: the notes a chord shares with the last are
// held, and the rest move the shortest way, each voice on a channel of its
// own.
static void test_voice_lead() {
  full_reset();
  midi_tap = tap_midi;
  CHECK(strcmp(key_current_label(key_for_cap("del")), "VOICE\nLEAD") == 0,
        "delete should be VOICE LEAD");
  select_ep("O");
  CHECK(key_current_label(key_for_cap(".")) == NULL,
        ". should be dead on a drone, which has no velocity to follow");

  press("del");
  CHECK(voice_lead_on && lit("del") && !lit("."), "delete didn't turn it on");
  press("F5");  // the feet choose the chord
  n_tapped = 0;
  press("O");
  CHECK(led_notes[ENDPOINT_DRONE_CHORD][0] == 26 &&
        led_notes[ENDPOINT_DRONE_CHORD][1] == 33,
        "D should come in as it would without voice leading");
  CHECK(count_voices(MIDI_ON, -1, ENDPOINT_DRONE_CHORD) == 2 &&
        count_tapped(MIDI_ON, -1, ENDPOINT_DRONE_CHORD) == 0,
        "a voice-led drone's notes should be on its voice channels");

  // To the IV: the D is common, and the A steps down to the G.  On the drone
  // they sound three octaves up -- two for a chord, one for an organ.
  n_tapped = 0;
  handle_feet(MIDI_ON, MIDI_PEDAL_4, 100);
  CHECK(chord_note == 31, "pedal 4 should be the IV");
  CHECK(count_tapped(MIDI_CC, 123, ENDPOINT_DRONE_CHORD) == 0,
        "voice leading shouldn't stop every note");
  CHECK(count_voices(MIDI_OFF, 26 + 36, ENDPOINT_DRONE_CHORD) == 0 &&
        count_voices(MIDI_ON, 26 + 36, ENDPOINT_DRONE_CHORD) == 0,
        "the common D should be held, not struck again");
  CHECK(count_voices(MIDI_OFF, 33 + 36, ENDPOINT_DRONE_CHORD) == 1 &&
        count_voices(MIDI_ON, 31 + 36, ENDPOINT_DRONE_CHORD) == 1,
        "the A should have stepped down to the G");
  CHECK(count_tapped(MIDI_ON, 31 + 36, voice_channel_base(ENDPOINT_DRONE_CHORD)
                     + 1) == 1, "the G should take the A's channel");

  // Without it, the whole chord is struck afresh.
  press("del");
  n_tapped = 0;
  handle_feet(MIDI_ON, MIDI_PEDAL_3, 100);
  CHECK(count_tapped(MIDI_CC, 123, ENDPOINT_DRONE_CHORD) >= 1,
        "without voice leading the chord should be let go of");
  press("del");

  // A spoken number: the voice-led drone starts gliding the moment it's
  // heard, arriving on the beat it's due, and when the chord is made there
  // it already has it.
  press("F3");
  CHECK(speech_chooses_notes, "F3 should have speech choosing");
  nashville_picks_chord(1);
  // Struck afresh, so its voices are in a known order.
  drone_endpoint_off(ENDPOINT_DRONE_CHORD);
  update_bass(/*force_refresh=*/true);
  CHECK(led_notes[ENDPOINT_DRONE_CHORD][0] == 26 &&
        led_notes[ENDPOINT_DRONE_CHORD][1] == 33, "the I should be D and A");
  // Heard ahead of its beat: nothing moves until the half beat before it,
  // and then the glide ends on the beat, as the chord is made.
  n_tapped = 0;
  uint64_t beat_due = now() + 60 * NS_PER_SEC / 116;
  nashville_leads(5, beat_due);
  advance_lead_schedule();
  CHECK(led_notes[ENDPOINT_DRONE_CHORD][0] == 26 &&
        led_glide_end[ENDPOINT_DRONE_CHORD][0] == 0 &&
        led_scheduled_number == 5,
        "the glide shouldn't start until half a beat before the chord");
  update_bass(/*force_refresh=*/true);
  CHECK(led_notes[ENDPOINT_DRONE_CHORD][0] == 26 &&
        count_voices(MIDI_ON, -1, ENDPOINT_DRONE_CHORD) == 0,
        "until the glide starts the drone is on the old chord");
  led_scheduled_start = now();  // as if its time had come
  advance_lead_schedule();
  CHECK(led_notes[ENDPOINT_DRONE_CHORD][0] == 28 &&
        led_glide_end[ENDPOINT_DRONE_CHORD][0] == beat_due &&
        led_scheduled_number == 0,
        "the glide should end on the chord's beat");
  nashville_picks_chord(5);
  CHECK(count_voices(MIDI_ON, -1, ENDPOINT_DRONE_CHORD) == 0 &&
        led_pending_number == 0, "the chord made there, nothing struck");
  nashville_picks_chord(1);
  drone_endpoint_off(ENDPOINT_DRONE_CHORD);
  update_bass(/*force_refresh=*/true);

  // Glides over half a beat, at 116 BPM with no pedals going, when there's
  // no beat to wait for.
  n_tapped = 0;
  uint64_t heard = now();
  nashville_leads(5, 0);  // from the I's D and A, the D glides up to the E
  uint64_t glide_ns = (60 * NS_PER_SEC / 116) / 2;
  CHECK(chord_note == 26, "hearing it shouldn't make the chord yet");
  CHECK(count_voices(MIDI_ON, -1, ENDPOINT_DRONE_CHORD) == 0 &&
        count_voices(MIDI_OFF, -1, ENDPOINT_DRONE_CHORD) == 0,
        "gliding voices shouldn't be struck again");
  uint64_t end = led_glide_end[ENDPOINT_DRONE_CHORD][0];
  CHECK(led_notes[ENDPOINT_DRONE_CHORD][0] == 28 &&
        led_notes[ENDPOINT_DRONE_CHORD][1] == 33 &&
        end >= heard + glide_ns && end < now() + glide_ns + 1000000 &&
        led_glide_end[ENDPOINT_DRONE_CHORD][1] == 0,
        "the D should be gliding to the E over half a beat, the A staying");

  // Something striking the drones again mid-glide -- a breath, Pulse --
  // mustn't pull it back to the old chord.
  update_bass(/*force_refresh=*/true);
  CHECK(led_notes[ENDPOINT_DRONE_CHORD][0] == 28 &&
        led_glide_end[ENDPOINT_DRONE_CHORD][0] == end &&
        count_voices(MIDI_ON, -1, ENDPOINT_DRONE_CHORD) == 0,
        "a refresh mid-glide pulled the drone back");

  // The chord made on its beat, mid-glide: nothing struck, and it glides on.
  nashville_picks_chord(5);
  CHECK(chord_note == 33 && led_pending_number == 0,
        "the V should be made on the beat");
  CHECK(count_voices(MIDI_ON, -1, ENDPOINT_DRONE_CHORD) == 0 &&
        count_voices(MIDI_OFF, -1, ENDPOINT_DRONE_CHORD) == 0 &&
        led_glide_end[ENDPOINT_DRONE_CHORD][0] == end,
        "the drone, on its way, shouldn't be struck again");

  // Made with no warning -- no beat to wait for -- it glides all the same.
  nashville_picks_chord(4);  // the IV: E to D, A to G
  CHECK(led_notes[ENDPOINT_DRONE_CHORD][0] == 26 &&
        led_notes[ENDPOINT_DRONE_CHORD][1] == 31 &&
        led_glide_end[ENDPOINT_DRONE_CHORD][0] > now() &&
        led_glide_end[ENDPOINT_DRONE_CHORD][1] > now() &&
        count_voices(MIDI_ON, -1, ENDPOINT_DRONE_CHORD) == 0,
        "a chord made at once should glide too");

  // And the glide gets there.
  led_glide_end[ENDPOINT_DRONE_CHORD][0] = now() + 20 * 1000000ULL;
  led_glide_end[ENDPOINT_DRONE_CHORD][1] = now() + 20 * 1000000ULL;
  advance_glides();
  double early = led_bend[ENDPOINT_DRONE_CHORD][1];
  while (now() < led_glide_end[ENDPOINT_DRONE_CHORD][1] + 1000000) {
    advance_glides();
    usleep(1000);
  }
  advance_glides();
  CHECK(early > -2 && led_bend[ENDPOINT_DRONE_CHORD][1] == -2 &&
        led_glide_end[ENDPOINT_DRONE_CHORD][1] == 0,
        "the A should end two semitones down, at the G: %.2f",
        led_bend[ENDPOINT_DRONE_CHORD][1]);
  midi_tap = NULL;
  full_reset();
}

// Dc on, then VOICE LEAD, then number recognition: the first number glides,
// not just the ones after it.  And it's every drone or none.
static void test_voice_lead_first_number() {
  full_reset();
  midi_tap = tap_midi;
  press("O");                 // the drone chord, sounding, not voice-led
  CHECK(current_note[ENDPOINT_DRONE_CHORD] != -1, "Dc should be sounding");
  n_tapped = 0;
  press("del");               // VOICE LEAD
  CHECK(count_voices(MIDI_ON, -1, ENDPOINT_DRONE_CHORD) == 2 &&
        led_notes[ENDPOINT_DRONE_CHORD][0] != -1,
        "switching VOICE LEAD on should move the chord to the voice channels");
  CHECK(led_notes[ENDPOINT_DRONE_CHORD_2][0] == -1,
        "a drone that's off has nothing to move");
  press("F3");
  n_tapped = 0;
  nashville_leads(4, 0);
  CHECK(count_voices(MIDI_ON, -1, ENDPOINT_DRONE_CHORD) == 0 &&
        (led_glide_end[ENDPOINT_DRONE_CHORD][0] > now() ||
         led_glide_end[ENDPOINT_DRONE_CHORD][1] > now()),
        "the first number should glide");

  // And off again, it's back on its own channel.
  n_tapped = 0;
  press("del");
  CHECK(count_tapped(MIDI_ON, -1, ENDPOINT_DRONE_CHORD) == 2 &&
        led_notes[ENDPOINT_DRONE_CHORD][0] == -1,
        "switching VOICE LEAD off should put the chord back on Dc's channel");
  midi_tap = NULL;
  full_reset();
}

// A voice-led drone's voice channels have to sound like the drone: its
// program, its volume, its fade.  A real synth, since the rest of the tests
// don't have one.
static void test_voice_channels_reach_the_synth() {
  if (access("FluidR3_GM.sf2", R_OK) != 0) {
    printf("no soundfont here, skipping the voice channel check\n");
    return;
  }
  fl_settings = new_fluid_settings();
  fluid_settings_setint(fl_settings, "synth.midi-channels", 48);
  fluid_settings_setstr(fl_settings, "synth.midi-bank-select", "gm");
  fl_synth = new_fluid_synth(fl_settings);
  fl_sfont_id = fluid_synth_sfload(fl_synth, "FluidR3_GM.sf2", 1);
  if (fl_sfont_id == FLUID_FAILED) return;

  full_reset();
  select_ep("O");
  press("C");  // Halo Pad
  press("del");
  press("-");
  int base = voice_channel_base(ENDPOINT_DRONE_CHORD);
  int sfont, bank, program, drone_program, volume, drone_volume;
  fluid_synth_get_program(fl_synth, ENDPOINT_DRONE_CHORD, &sfont, &bank,
                          &drone_program);
  fluid_synth_get_cc(fl_synth, ENDPOINT_DRONE_CHORD, CC_07, &drone_volume);
  for (int k = 0; k < VOICE_CHANNELS_PER_DRONE; k++) {
    fluid_synth_get_program(fl_synth, base + k, &sfont, &bank, &program);
    fluid_synth_get_cc(fl_synth, base + k, CC_07, &volume);
    CHECK(program == drone_program && drone_program == 94,
          "voice channel %d is on program %d, not the drone's %d", base + k,
          program, drone_program);
    CHECK(volume == drone_volume,
          "voice channel %d is at volume %d, not the drone's %d", base + k,
          volume, drone_volume);
  }

  // And it's heard.
  press("O");
  static float left[4800], right[4800];
  fluid_synth_write_float(fl_synth, 4800, left, 0, 1, right, 0, 1);
  double sum = 0;
  for (int i = 0; i < 4800; i++) sum += left[i] * left[i];
  CHECK(sqrt(sum / 4800) > 1e-4, "a voice-led drone made no sound");

  full_reset();
  delete_fluid_synth(fl_synth);
  delete_fluid_settings(fl_settings);
  fl_synth = NULL;
  fl_settings = NULL;
}

// A drone's II and Q are its trance gate.
static MusicState heard_music;
static void record_music(const MusicState* m) { heard_music = *m; }

static void test_trance_gate() {
  full_reset();
  music_hook = record_music;
  select_ep("O");
  publish_music();
  CHECK(heard_music.trance_gate[ENDPOINT_DRONE_CHORD] == TRANCE_GATE_NONE,
        "no gate to start with");
  press("P");
  publish_music();
  CHECK(heard_music.trance_gate[ENDPOINT_DRONE_CHORD] == TRANCE_GATE_8THS,
        "II should gate in 8ths");
  press("[");
  publish_music();
  CHECK(heard_music.trance_gate[ENDPOINT_DRONE_CHORD] ==
        TRANCE_GATE_SYNCOPATED, "II and Q should gate 1 . 3 4");
  press("P");
  publish_music();
  CHECK(heard_music.trance_gate[ENDPOINT_DRONE_CHORD] == TRANCE_GATE_16THS,
        "Q should gate in 16ths");
  select_ep("W");
  press("P");
  publish_music();
  CHECK(heard_music.trance_gate[ENDPOINT_FOOTBASS] == TRANCE_GATE_NONE,
        "only the drones gate");
  CHECK(heard_music.bass_note == active_note(), "the bass note wasn't told");

  // Straight: the foot bass's grid, 16ths at 0, 18, 35 and 54 of 72.
  const unsigned char* st = heard_music.gate_steps;
  CHECK(heard_music.n_gate_steps == 4 && st[0] == 0 && st[1] == 18 &&
        st[2] == 35 && st[3] == 54,
        "the straight gate isn't on the bass's grid");
  int ns = heard_music.n_gate_steps;
#define GATE(p, at) trance_gate_open(p, (at) / 72.0, st, ns)
  CHECK(GATE(TRANCE_GATE_8THS, 5) && !GATE(TRANCE_GATE_8THS, 20) &&
        GATE(TRANCE_GATE_8THS, 36) && !GATE(TRANCE_GATE_8THS, 60), "8ths");
  CHECK(!GATE(TRANCE_GATE_8THS, 34.5) && GATE(TRANCE_GATE_8THS, 35.5),
        "the gate should open on the upbeat when the foot bass plays it");
  CHECK(GATE(TRANCE_GATE_16THS, 3) && !GATE(TRANCE_GATE_16THS, 15), "16ths");
  CHECK(GATE(TRANCE_GATE_SYNCOPATED, 5) && !GATE(TRANCE_GATE_SYNCOPATED, 20) &&
        GATE(TRANCE_GATE_SYNCOPATED, 38) && GATE(TRANCE_GATE_SYNCOPATED, 57) &&
        !GATE(TRANCE_GATE_SYNCOPATED, 70), "1 . 3 4");
  CHECK(trance_gate_open(TRANCE_GATE_16THS, -1, st, ns),
        "outside a beat the pad should just hold");

  // In jig time, the three 8ths where the foot bass plays them -- 0, 21 and
  // 45, not an even 0, 24, 48 -- and six 16ths and 1 . 3 4 . 6 on those.
  press("0");
  publish_music();
  CHECK(heard_music.jig, "jig time wasn't told");
  CHECK(heard_music.n_gate_steps == 6 && st[0] == 0 && st[2] == 21 &&
        st[4] == 45, "the jig gate isn't on the bass's grid");
  ns = heard_music.n_gate_steps;
  for (int s = 0; s < N_SUBBEATS; s++) {
    bool bass = s == 0 || preup(s) || upbeat(s);
    bool opens = GATE(TRANCE_GATE_8THS, s + 0.5) &&
                 (s == 0 || !GATE(TRANCE_GATE_8THS, s - 0.5));
    CHECK(bass == opens, "jig 8ths: subbeat %d, %s", s,
          bass ? "the bass plays but the gate doesn't open"
               : "the gate opens where the bass doesn't play");
  }
  const bool JIG_SYNC[6] = {true, false, true, true, false, true};
  for (int step = 0; step < 6; step++) {
    CHECK(GATE(TRANCE_GATE_SYNCOPATED, st[step] + 0.5) == JIG_SYNC[step],
          "jig 1 . 3 4 . 6, step %d", step + 1);
  }
#undef GATE
  press("0");

  // Outside the beat the last pedal started is outside any beat.
  atomic_store(&audio_beat_start_ns, 1000);
  atomic_store(&audio_beat_ns, 500);
  CHECK(fabs(audio_beat_phase(1250) - 0.5) < 1e-9 &&
        audio_beat_phase(1600) < 0 && audio_beat_phase(900) < 0,
        "the gate should only run for the beat the pedal started");
  atomic_store(&audio_beat_start_ns, 0);
  atomic_store(&audio_beat_ns, 0);
  music_hook = NULL;
  full_reset();
}

// The breath voices breathe for the breath controller: what the audio hears
// reaches everything the breath drives, a change at a time, and stopping
// leaves nothing breathing.
static void test_whistle_breath_tick() {
  full_reset();
  breath = 0;
  whistle_breath_sent = -1;
  atomic_store(&whistle_breath_cc, 70);
  whistle_breath_tick();
  CHECK(breath == 70, "the breath is %d, not the breath voice's 70", breath);
  CHECK(flex_breath > 0, "the breath voice didn't reach Flex");
  atomic_store(&whistle_breath_cc, 30);
  whistle_breath_tick();
  CHECK(breath == 30, "the breath didn't follow the breath voice down");
  // A real breath controller in between isn't fought over tick after tick.
  handle_cc(CC_BREATH, 90);
  whistle_breath_tick();
  CHECK(breath == 90, "an unchanged breath voice overrode the controller");
  atomic_store(&whistle_breath_cc, -1);
  whistle_breath_tick();
  CHECK(breath == 0, "the breath should come to rest when it stops");
  whistle_breath_tick();
  CHECK(breath == 0, "and stay there");
}

// The detectors behind them, which answer at once.  Blow Noise breathes
// for noise and not for a tone -- a whistle, or a held vowel.  Whistle Breath
// follows the pitch detector's say-so.
static double blow_for(BreathMic* m, int kind, double level,
                       double seconds) {
  static uint32_t r = 1;
  double out = 0, phase = 0;
  for (int i = 0; i < (int)(48000 * seconds); i++) {
    r ^= r << 13;
    r ^= r >> 17;
    r ^= r << 5;
    double noise = (double)r / 2147483648.0 - 1;
    // A vowel at 150Hz: its first twenty harmonics, falling off 12dB an
    // octave the way a voice's do.
    phase += 150.0 / 48000;
    if (phase >= 1) phase -= 1;
    double vowel = 0;
    for (int h = 1; h <= 20; h++) {
      vowel += sin(2 * M_PI * h * phase) / (h * h);
    }
    double x = kind == 0 ? 0 : kind == 1 ? noise * 1.7 : vowel;
    float in = (float)(x * level);
    out = bm_blow_noise(m, in, 0.003, 0.3);
  }
  return out;
}

static void test_breath_mic() {
  BreathMic m;
  bm_init(&m, 48000);
  blow_for(&m, 0, 0, 0.5);
  int soon = bm_cc(blow_for(&m, 1, 0.1, 0.02));
  CHECK(soon > 40, "Blow Noise only reached %d 20ms into blowing", soon);
  int blown = bm_cc(blow_for(&m, 1, 0.1, 0.5));
  CHECK(bm_cc(blow_for(&m, 1, 0.3, 0.3)) > blown,
        "blowing harder should breathe harder");
  CHECK(bm_cc(blow_for(&m, 0, 0, 1.0)) == 0,
        "stopping should stop the breath");
  int vowel = bm_cc(blow_for(&m, 2, 0.3, 1.0));
  CHECK(vowel == 0, "Blow Noise breathes %d for a held vowel", vowel);

  bm_init(&m, 48000);
  double whistled = 0;
  for (int i = 0; i < 4800; i++) whistled = bm_whistle(&m, true, 0.08, 0.1);
  CHECK(bm_cc(whistled) > 90, "a strong whistle only reached %d",
        bm_cc(whistled));
  for (int i = 0; i < 48000; i++) whistled = bm_whistle(&m, false, 0.08, 0.1);
  CHECK(bm_cc(whistled) == 0, "no whistle, no breath");
}

// With the kit on and playing the downbeat, every kick on the pedal plays
// the kit's kick: one on the beat, which starts a beat, and an extra one
// between, which doesn't fit the tempo and so starts none.
static void play_kick_after(double offset_beats) {
  // Four kicks already, a 116 BPM beat apart, ending offset_beats of a beat
  // before now.
  uint64_t beat = 60 * NS_PER_SEC / 116, t = now();
  for (int i = 0; i < KICK_TIMES_LENGTH; i++) kick_times[i] = 0;
  for (int k = 0; k < 4; k++) {
    kick_times[k] = t - (uint64_t)((k + offset_beats) * beat);
  }
  kick_times_index = 4;
  handle_feet(MIDI_ON, MIDI_DRUM_IN_KICK, 100);
}

static int tapped_velocity(int note, int channel);  // below

// The DTX500's kits play what the pedals hit, as hard as they're hit, and
// nothing else: not the pattern, whatever keys it's on, nor the breath.
static void test_dtx_kits() {
  full_reset();
  midi_tap = tap_midi;
  c->on[ENDPOINT_DRUM] = true;
  c->selected_endpoint = ENDPOINT_DRUM;  // on 61, as it starts
  handle_cc(CC_BREATH, BREATH_FULL);
  static const struct { int pedal, note, channel; } PEDALS[] = {
    {MIDI_DRUM_IN_KICK, MIDI_DRUM_OUT_KICK_2, CHANNEL_KICK},
    {MIDI_DRUM_IN_SNARE, MIDI_DRUM_OUT_RIM, CHANNEL_DRUM},
    {MIDI_DRUM_IN_CRASH, MIDI_DRUM_OUT_RIDE, CHANNEL_DRUM},
    {MIDI_DRUM_IN_HIHAT, MIDI_DRUM_OUT_CLOSED_HIHAT, CHANNEL_DRUM},
  };
  for (int p = 0; p < 4; p++) {
    for (int v = 1; v <= 127; v += 63) {
      dtx_ride_ns = 0;
      n_tapped = 0;
      handle_feet(MIDI_ON, PEDALS[p].pedal, v);
      CHECK(count_tapped(MIDI_ON, -1, CHANNEL_DRUM) +
            count_tapped(MIDI_ON, -1, CHANNEL_KICK) == 1 &&
            tapped_velocity(PEDALS[p].note, PEDALS[p].channel) == v,
            "pedal %d at %d should be its own sound, once, at that", p, v);
    }
  }
  n_tapped = 0;
  play_kick_after(1);
  for (int s = 0; s < N_SUBBEATS; s++) arpeggiate_drum(s, now());
  CHECK(count_tapped(MIDI_ON, -1, CHANNEL_KICK) == 1 &&
        count_tapped(MIDI_ON, -1, CHANNEL_DRUM) == 0,
        "a kick should be a kick, with no hats and no second one");
  CHECK(kit_gain() == 1, "the breath shouldn't turn it up");

  // Pedal 4 cuts pedal 3 off, but not when pedal 3 is what set it off.
  n_tapped = 0;
  handle_feet(MIDI_ON, MIDI_DRUM_IN_CRASH, 127);
  handle_feet(MIDI_ON, MIDI_DRUM_IN_HIHAT, 10);
  CHECK(count_tapped(MIDI_ON, MIDI_DRUM_OUT_CLOSED_HIHAT, CHANNEL_DRUM) == 0,
        "pedal 3's crosstalk shouldn't cut it off");
  handle_feet(MIDI_ON, MIDI_DRUM_IN_HIHAT, 90);
  CHECK(count_tapped(MIDI_ON, MIDI_DRUM_OUT_CLOSED_HIHAT, CHANNEL_DRUM) == 1,
        "a real pedal 4 should play, however soon");

  // The keys that do nothing on them say so; and are back on another kit.
  static const char* DEAD[] = {"J", "K", "L", ";", "'", "P", "[", ",", ".",
                               "M"};
  for (int i = 0; i < 10; i++) {
    CHECK(key_is_dead(key_for_cap(DEAD[i])), "%s should be dead on 61",
          DEAD[i]);
  }
  CHECK(!key_is_dead(key_for_cap("H")) && !key_is_dead(key_for_cap("F2")) &&
        !key_is_dead(key_for_cap("A")), "the Grid Hat, TB and kits shouldn't");
  // On another kit the pattern's are back.  DOWN BEAT's, UP HIGH's,
  // CLIPPED's, SHORTER's and VEL's aren't the drum's at all: the Claps and
  // the Spoons, with their recordings, and three with nothing on them.
  select_drum_kit(KIT_RIM);
  static const char* LIVE[] = {"K", "P", "[", ",", "M"};
  for (int i = 0; i < 5; i++) {
    CHECK(!key_is_dead(key_for_cap(LIVE[i])), "%s should be live on Rim",
          LIVE[i]);
  }
  static const char* KITS_OR_NOTHING[] = {"J", "L", ";", "'", "."};
  for (int i = 0; i < 5; i++) {
    CHECK(key_is_dead(key_for_cap(KITS_OR_NOTHING[i])),
          "%s should be dead on the drum without the recordings",
          KITS_OR_NOTHING[i]);
  }
  feet_samples = true;
  CHECK(!key_is_dead(key_for_cap("J")) && !key_is_dead(key_for_cap("L")) &&
        key_is_dead(key_for_cap(";")) && key_is_dead(key_for_cap("'")) &&
        key_is_dead(key_for_cap(".")),
        "with the recordings J and L should be kits, and the rest still dead");
  CHECK(strcmp(key_current_label(key_for_cap("J")), "Claps") == 0 &&
        strcmp(key_current_label(key_for_cap("L")), "Spoons") == 0,
        "J should be the Claps and L the Spoons");
  feet_samples = false;
  handle_cc(CC_BREATH, 0);
  midi_tap = NULL;
  full_reset();
}

static void test_every_kick_plays() {
  full_reset();
  select_drum_kit(KIT_RIM);
  midi_tap = tap_midi;
  c->on[ENDPOINT_DRUM] = true;
  c->downbeat[ENDPOINT_DRUM] = true;
  int kick = KITS[c->drum_voice].kick;
  int channel = KITS[c->drum_voice].kick_program == NO_PITCHED_KICK
    ? CHANNEL_KICK : CHANNEL_PITCHED_KICK;

  n_tapped = 0;
  play_kick_after(1);
  CHECK(current_beat_ns > 0, "a kick on the beat should keep the tempo");
  CHECK(count_tapped(MIDI_ON, kick, channel) == 1,
        "a kick on the beat played %d kicks", count_tapped(MIDI_ON, kick,
                                                           channel));
  n_tapped = 0;
  play_kick_after(0.5);  // an extra, half way between
  CHECK(count_tapped(MIDI_ON, kick, channel) == 1,
        "an extra kick between beats played %d kicks, not one",
        count_tapped(MIDI_ON, kick, channel));

  // Without DOWNBEAT the kit leaves the kick alone, extra or not.
  c->downbeat[ENDPOINT_DRUM] = false;
  n_tapped = 0;
  play_kick_after(0.5);
  CHECK(count_tapped(MIDI_ON, kick, channel) == 0,
        "without DOWNBEAT the pedal shouldn't play the kit's kick");
  midi_tap = NULL;
  full_reset();
}

// Tambourines sent, with velocity in [lo, hi]; and the loudest.
static int tamb_taps(int lo, int hi) {
  int n = 0;
  for (int i = 0; i < n_tapped; i++) {
    if (tapped[i].action == MIDI_ON && tapped[i].channel == CHANNEL_DRUM &&
        tapped[i].note == MIDI_DRUM_OUT_TAMBOURINE &&
        tapped[i].velocity >= lo && tapped[i].velocity <= hi) {
      n++;
    }
  }
  return n;
}
static int tamb_loudest(void) {
  int loudest = 0;
  for (int i = 0; i < n_tapped; i++) {
    if (tapped[i].note == MIDI_DRUM_OUT_TAMBOURINE &&
        tapped[i].velocity > loudest) {
      loudest = tapped[i].velocity;
    }
  }
  return loudest;
}
// Hats sent, with velocity in [lo, hi]; and the loudest.
static int hat_taps(int lo, int hi) {
  int n = 0;
  for (int i = 0; i < n_tapped; i++) {
    if (tapped[i].action == MIDI_ON && tapped[i].channel == CHANNEL_HAT &&
        tapped[i].note == MIDI_HAT && tapped[i].velocity >= lo &&
        tapped[i].velocity <= hi) {
      n++;
    }
  }
  return n;
}
static int hat_loudest(void) {
  int loudest = 0;
  for (int i = 0; i < n_tapped; i++) {
    if (tapped[i].channel == CHANNEL_HAT && tapped[i].velocity > loudest) {
      loudest = tapped[i].velocity;
    }
  }
  return loudest;
}

// The Grid Hat playing for `ms`, ticked as jammer does.
static void hat_for(int ms) {
  uint64_t until = now() + ms * 1000000ULL;
  while (now() < until) {
    breath_hat_tick();
    usleep(1000);
  }
}

// The jaw harp's voice keys are its own: the three that work kept where they
// were, Charang at its own volume, and the rest empty.
static void test_jawharp_voices() {
  full_reset();
  midi_tap = tap_midi;
  select_ep("Q");
  const char* keep[] = {"S", "V", "B"};
  const int keep_programs[] = {38, 67, 81};
  for (int i = 0; i < 3; i++) {
    press(keep[i]);
    CHECK(c->voices[ENDPOINT_JAWHARP] == keep_programs[i] && lit(keep[i]),
          "%s should still be program %d on the jaw harp", keep[i],
          keep_programs[i]);
  }
  press("A");
  CHECK(c->voices[ENDPOINT_JAWHARP] == 84 && lit("A") && !lit("B") &&
        strcmp(key_current_label(key_for_cap("A")), "Charang") == 0,
        "A should be Charang on the jaw harp");
  // At its own volume, not voices.h's default.
  int volume = -1;
  for (int i = 0; i < n_tapped; i++) {
    if (tapped[i].action == MIDI_CC && tapped[i].note == CC_07 &&
        tapped[i].channel == ENDPOINT_JAWHARP) {
      volume = tapped[i].velocity;
    }
  }
  CHECK(volume == 109, "Charang should be at volume 109, not %d", volume);

  // SynBass 1 sits higher, as if OCT+ had been pressed once, which lifts an
  // E1 (28) an octave and leaves a G1 (31) be.
  press("S");
  CHECK(endpoint_note(28, ENDPOINT_JAWHARP) == 40 &&
        endpoint_note(31, ENDPOINT_JAWHARP) == 31,
        "SynBass 1 should be one OCT+ press up");
  // on top of the key's own presses,
  press("]");
  CHECK(endpoint_note(28, ENDPOINT_JAWHARP) == 40 &&
        endpoint_note(31, ENDPOINT_JAWHARP) == 43,
        "OCT+ on SynBass 1 should make two presses in all");
  press("\\");
  // and CHORD takes each up its own way: SynBass 1 an octave, Saw Lead not
  // at all, and Bari Sax two, as it always has.
  c->chord[ENDPOINT_JAWHARP] = true;
  CHECK(endpoint_note(31, ENDPOINT_JAWHARP) == 31 + 12,
        "CHORD should move SynBass 1 up an octave");
  press("B");
  CHECK(endpoint_note(31, ENDPOINT_JAWHARP) == 31,
        "CHORD shouldn't move Saw Lead up");
  press("V");
  CHECK(endpoint_note(31, ENDPOINT_JAWHARP) == 31 + 24,
        "CHORD should still move Bari Sax up, as it did");
  c->chord[ENDPOINT_JAWHARP] = false;

  // N and M are the Wind's Tuba and Bass Trombone, which is what the numbers
  // have to be; they go down to the jaw harp's lowest note, and a chord is an
  // octave up.
  const char* winds[] = {"N", "M"};
  const char* wind_names[] = {"tuba", "bass_trombone"};
  for (int i = 0; i < 2; i++) {
    press(winds[i]);
    int voice = c->voices[ENDPOINT_JAWHARP];
    CHECK(voice / 128 == WIND_BANK && lit(winds[i]) &&
          strcmp(WIND_VOICES[voice % 128].name, wind_names[i]) == 0 &&
          WIND_VOICES[voice % 128].note_lo <= 24,
          "%s should be the Wind's %s", winds[i], wind_names[i]);
    CHECK(strcmp(key_current_label(key_for_cap(winds[i])),
                 WIND_VOICES[voice % 128].label) == 0,
          "%s should be labelled as the Wind's is", winds[i]);
    CHECK(endpoint_note(24, ENDPOINT_JAWHARP) == 24,
          "the %s should play the jaw harp's own notes", wind_names[i]);
    c->chord[ENDPOINT_JAWHARP] = true;
    CHECK(endpoint_note(24, ENDPOINT_JAWHARP) == 36,
          "CHORD should move the %s up an octave", wind_names[i]);
    c->chord[ENDPOINT_JAWHARP] = false;
  }
  press("X");
  CHECK(c->voices[ENDPOINT_JAWHARP] == VOICE_WIND_TUBA + WIND_BLOWN &&
        lit("X") && !lit("N"), "X should be the Blown Tuba");
  press("C");
  CHECK(c->voices[ENDPOINT_JAWHARP] ==
          VOICE_WIND_BASS_TROMBONE + WIND_BLOWN && lit("C") && !lit("M"),
        "C should be the Blown Bass Trombone");
  press("V");

  // The rest are empty on the jaw harp: they do nothing, and draw dead.
  const char* empty[] = {"D", "F", "G", "H", "Z"};
  for (int i = 0; i < 5; i++) {
    press(empty[i]);
    CHECK(c->voices[ENDPOINT_JAWHARP] == 67 &&
          key_is_dead(key_for_cap(empty[i])),
          "%s should be empty on the jaw harp", empty[i]);
  }

  // Every other endpoint keeps the usual voices.
  select_ep("W");
  press("A");
  CHECK(c->voices[ENDPOINT_FOOTBASS] == 39 &&
        strcmp(key_current_label(key_for_cap("A")), "SynBass\n2") == 0,
        "A should still be SynBass 2 on the foot bass");
  midi_tap = NULL;
  full_reset();
}

// The shakers on the Breath Gate's J and K: the Brushes and the Tamb Shake.
// And the Grid Hat, which was on its L and is now a drum kit's, on H.
static void test_tambourines() {
  full_reset();
  midi_tap = tap_midi;
  breath_hook = record_breath;
  press("`");  // starting with the Brushes on
  const char* caps[] = {"J", "K"};
  const char* labels[] = {"Brushes", "Tamb\nShake"};
  for (int i = 0; i < 2; i++) {
    const Key* k = key_for_cap(caps[i]);
    CHECK(!key_is_dead(k) && strcmp(key_current_label(k), labels[i]) == 0,
          "%s should be %s on the Breath Gate", caps[i], labels[i]);
  }
  CHECK(key_is_dead(key_for_cap("L")), "L should be nothing on the Breath "
        "Gate, the Grid Hat being the drum's now");
  const char* spoken[] = {"press", "brushes"};
  CHECK(strcmp(phrase(spoken, 2, true), "press J") == 0, "'press brushes'");

  // J: brushes.  Blowing stirs them, which is the Mac's own sound (see
  // test_brush_swish) and no notes at all, however hard.
  CHECK(lit("J") && (c->breath_layers & BREATH_LAYER_BRUSHES) &&
        (told_fx & BREATH_FX_BRUSH), "the Brushes should start on");
  handle_cc(CC_BREATH, 20);
  n_tapped = 0;
  for (int w = 0; w < 12; w++) {
    handle_cc(CC_BREATH, w % 2 ? 16 : 30);
    usleep(30000);
  }
  handle_cc(CC_BREATH, 90);
  handle_cc(CC_BREATH, 127);
  handle_cc(CC_BREATH, 60);
  handle_cc(CC_BREATH, 127);
  int notes = 0;
  for (int i = 0; i < n_tapped; i++) notes += tapped[i].action == MIDI_ON;
  CHECK(notes == 0,
        "blowing, however hard, should stir the brushes, not play a note");
  CHECK(tamb_taps(0, 127) == 0, "the brushes shouldn't play the tambourine");
  handle_cc(CC_BREATH, 0);
  press("J");

  // K: the Tamb Shake, the Mac's own (see test_tamb_shake): no notes.
  press("K");
  CHECK(lit("K") && (told_fx & BREATH_FX_TAMB), "K should switch the Tamb "
        "Shake on");
  n_tapped = 0;
  handle_cc(CC_BREATH, 60);
  hat_for(300);
  CHECK(count_tapped(MIDI_ON, -1, CHANNEL_DRUM) == 0 &&
        count_tapped(MIDI_ON, -1, CHANNEL_HAT) == 0,
        "the Tamb Shake shouldn't play any notes");
  press("K");
  CHECK(!(told_fx & BREATH_FX_TAMB), "K again should switch it off");

  // The Grid Hat, the drum's H.  At rest, nothing; blowing, 16ths at 116
  // BPM with no pedals, one every 129ms, soft blowing gently and hard
  // blowing medium; blowing hard, 32nds; three a beat in jig time, and six
  // blowing hard; and it stops with the breath.
  press("`");  // the Breath Gate off: it's the drum's now
  press("L");
  handle_cc(CC_BREATH, 60);
  n_tapped = 0;
  hat_for(300);
  CHECK(hat_taps(0, 127) == 0, "L on the Breath Gate shouldn't play it");
  handle_cc(CC_BREATH, 0);
  select_ep("tab");
  const Key* g = key_for_cap("H");
  CHECK(strcmp(key_current_label(g), "Grid\nHat") == 0,
        "H should be the Grid Hat on the drum");
  const char* spoken_hat[] = {"press", "grid", "hat"};
  CHECK(strcmp(phrase(spoken_hat, 3, true), "press H") == 0,
        "'press grid hat'");
  select_drum_kit(KIT_RIM);
  press("H");
  CHECK(c->drum_grid_hat && lit("H") && c->drum_voice == KIT_RIM,
        "H should switch the Grid Hat on, over the kit");
  handle_cc(CC_BREATH, 0);
  n_tapped = 0;
  hat_for(150);
  CHECK(hat_taps(0, 127) == 0, "a breath at rest shouldn't play it");
  handle_cc(CC_BREATH, 20);
  hat_for(1000);
  int gentle = hat_taps(0, 127), gentle_loudest = hat_loudest();
  CHECK(gentle >= 7 && gentle <= 9, "%d hats in a second of 16ths",
        gentle);
  CHECK(gentle_loudest <= 30, "a gentle breath should play it softly, "
        "not at %d", gentle_loudest);
  n_tapped = 0;
  handle_cc(CC_BREATH, BREATH_FLOOR + 35);  // under where the 32nds come in
  hat_for(1000);
  int medium = hat_taps(0, 127);
  CHECK(medium >= 7 && medium <= 9, "%d hats in a second, blowing medium",
        medium);
  CHECK(hat_loudest() > gentle_loudest + 15, "blowing medium should play it "
        "harder, not at %d", hat_loudest());
  n_tapped = 0;
  handle_cc(CC_BREATH, BREATH_FLOOR + 55);  // the 32nds fading in
  hat_for(1000);
  int fading = hat_taps(0, 127), fading_soft = hat_taps(0, 40);
  CHECK(fading >= 14 && fading <= 17 && fading_soft >= 7,
        "%d hats in a second, %d soft, as the 32nds fade in", fading,
        fading_soft);
  n_tapped = 0;
  handle_cc(CC_BREATH, 104);
  hat_for(1000);
  int hard = hat_taps(0, 127), hard_soft = hat_taps(0, 50);
  CHECK(hard >= 14 && hard <= 17 && hard_soft == 0,
        "%d hats in a second blowing hard, %d of them soft", hard, hard_soft);
  n_tapped = 0;
  jig_time = true;
  hat_for(1000);
  int jig = hat_taps(0, 127);
  CHECK(jig >= 10 && jig <= 13, "%d hats in a second of jig time, hard",
        jig);
  n_tapped = 0;
  handle_cc(CC_BREATH, 20);
  hat_for(1000);
  jig = hat_taps(0, 127);
  CHECK(jig >= 5 && jig <= 7, "%d hats in a second of jig time, gently",
        jig);
  jig_time = false;
  handle_cc(CC_BREATH, 0);
  n_tapped = 0;
  hat_for(300);
  CHECK(hat_taps(0, 127) == 0, "it should stop with the breath");
  // A layer, over whichever kit: picking another leaves it on, and the kit
  // plays as ever under it.
  handle_cc(CC_BREATH, 60);
  press("Z");
  CHECK(c->drum_voice == KIT_DTX_64 && lit("Z") && lit("H"),
        "picking a kit should leave the Grid Hat on");
  n_tapped = 0;
  hat_for(300);
  handle_feet(MIDI_ON, MIDI_DRUM_IN_SNARE, 100);
  CHECK(hat_taps(0, 127) > 0 &&
        count_tapped(MIDI_ON, MIDI_DRUM_OUT_RIM, CHANNEL_DRUM) == 1,
        "the Grid Hat and the kit should play together");
  // H again, or the drum off, stops it.
  press("H");
  CHECK(!c->drum_grid_hat && !lit("H"), "H again should switch it off");
  n_tapped = 0;
  hat_for(300);
  CHECK(hat_taps(0, 127) == 0, "H again should stop it");
  press("H");
  press("tab");
  n_tapped = 0;
  hat_for(300);
  CHECK(hat_taps(0, 127) == 0, "the drum off should stop it");
  handle_cc(CC_BREATH, 0);

  // Away from the Breath Gate, J and K are DOWNBEAT and UPBEAT as ever.
  select_ep("W");
  CHECK(strcmp(key_current_label(key_for_cap("J")), "DOWN\nBEAT") == 0,
        "J should be DOWNBEAT on the foot bass");
  CHECK(strcmp(key_current_label(key_for_cap("L")), "UP\nHIGH") == 0,
        "L should be UP HIGH on the foot bass");
  breath_hook = NULL;
  midi_tap = NULL;
  full_reset();
}

// With the pedals keeping time, the Grid Hat plays where the foot bass
// does, on the beat's 72 subbeats: 16ths blowing gently, with its upbeat a
// subbeat early, and halfway between them too blowing hard -- or in jig time
// its three, and six.  Three beats of it, a kick starting each, `late_ms`
// after the beat before would have ended: which subbeats it played on in the
// last, as a string, and how many hats in all.
static int hat_subbeats(int breath, bool jig, int late_ms, char* out) {
  jig_time = jig;
  handle_cc(CC_BREATH, 0);
  breath_hat_tick();
  handle_cc(CC_BREATH, breath);
  uint64_t beat = 60 * NS_PER_SEC / 116;
  current_beat_ns = beat;
  last_downbeat_ns = now();
  int kicks = 0, from = hat_taps(0, 127), was = n_tapped;
  out[0] = '\0';
  while (true) {
    uint64_t t = now();
    if (t - last_downbeat_ns >= beat + late_ms * 1000000ULL) {
      if (++kicks == 3) break;
      last_downbeat_ns = t;  // a kick: the pedals' grid starts again
      out[0] = '\0';
    }
    breath_hat_tick();
    int subbeat = (int)((now() - last_downbeat_ns) * 72 / beat);
    if (n_tapped != was) {
      sprintf(out + strlen(out), "%s%d", out[0] ? " " : "", subbeat);
    }
    was = n_tapped;
    usleep(500);
  }
  int hats = hat_taps(0, 127) - from;
  handle_cc(CC_BREATH, 0);
  breath_hat_tick();
  current_beat_ns = 0;
  last_downbeat_ns = 0;
  jig_time = false;
  return hats;
}

// Whether `got` is `want`, each subbeat or one after it, for scheduling.
static bool subbeats_match(const char* got, const int* want, int n) {
  const char* p = got;
  for (int i = 0; i < n; i++) {
    char* end;
    long v = strtol(p, &end, 10);
    if (end == p || v < want[i] || v > want[i] + 1) return false;
    p = end;
  }
  while (*p == ' ') p++;
  return *p == '\0';
}

static void test_grid_hat_on_the_pedals() {
  full_reset();
  midi_tap = tap_midi;
  select_ep("tab");
  press("H");
  char got[256];
  hat_subbeats(BREATH_FLOOR + 20, false, 0, got);
  const int straight[] = {0, 18, 35, 54};
  CHECK(subbeats_match(got, straight, 4), "gently, the hat should play the "
        "foot bass's 16ths, 0 18 35 54, beat after beat, not %s", got);
  hat_subbeats(104, false, 0, got);
  const int straight_hard[] = {0, 9, 18, 26, 35, 44, 54, 63};
  CHECK(subbeats_match(got, straight_hard, 8), "hard, the hat should play "
        "0 9 18 26 35 44 54 63, beat after beat, not %s", got);
  hat_subbeats(BREATH_FLOOR + 20, true, 0, got);
  const int jig[] = {0, 21, 45};
  CHECK(subbeats_match(got, jig, 3), "gently in jig time, the hat should "
        "play the foot bass's 0 21 45, beat after beat, not %s", got);
  hat_subbeats(104, true, 0, got);
  const int jig_hard[] = {0, 10, 21, 33, 45, 58};
  CHECK(subbeats_match(got, jig_hard, 6), "hard in jig time, the hat should "
        "play 0 10 21 33 45 58, beat after beat, not %s", got);
  // Kicks a little late: the hat's played the downbeat already, when it was
  // due, and doesn't again.
  int hats = hat_subbeats(BREATH_FLOOR + 20, false, 15, got);
  CHECK(hats >= 11 && hats <= 13, "%d hats in three beats of 16ths with the "
        "kicks late", hats);
  midi_tap = NULL;
  full_reset();
}

// The Feet's steps, as feet_hook hears them.
static struct {
  int kind;
  double hard, level;
  int subbeat;
} feet_heard[64];
static int n_feet_heard;
static uint64_t feet_beat_ns;

// The Feet's own level, under what their steps would otherwise be.
#define FEET_TRIM pow(10, FEET_KITS_TRIM_DB / 20)

static void feet_record(int kind, double hard, double level, bool on_grid) {
  (void)on_grid;
  if (n_feet_heard >= 64) return;
  feet_heard[n_feet_heard].kind = kind;
  feet_heard[n_feet_heard].hard = hard;
  feet_heard[n_feet_heard].level = level;
  feet_heard[n_feet_heard].subbeat =
    (int)((now() - last_downbeat_ns) * 72 / feet_beat_ns);
  n_feet_heard++;
}

// Three beats of the pedals at 116 BPM, `late_ms` late each, with the breath
// at `breath`, ticked as jammer does; the subbeats of the last beat's steps,
// the thump as "T", into `out`, and how many steps there were in all.
static int feet_subbeats(int breath, bool jig, int late_ms, bool pedals,
                         char* out) {
  jig_time = jig;
  handle_cc(CC_BREATH, breath);
  feet_beat_ns = 60 * NS_PER_SEC / 116;
  current_beat_ns = pedals ? feet_beat_ns : 0;
  last_downbeat_ns = now();
  n_feet_heard = 0;
  if (pedals) feet_pedal(MIDI_DRUM_IN_KICK, 100, last_downbeat_ns);
  int kicks = 0, from = 0;
  while (true) {
    uint64_t t = now();
    if (t - last_downbeat_ns >= feet_beat_ns + late_ms * 1000000ULL) {
      if (++kicks == 3) break;
      last_downbeat_ns = t;  // a kick that starts a beat
      from = n_feet_heard;
      if (pedals) feet_pedal(MIDI_DRUM_IN_KICK, 100, t);
    }
    feet_tick();
    usleep(500);
  }
  out[0] = '\0';
  for (int i = from; i < n_feet_heard; i++) {
    if (feet_heard[i].kind == FEET_THUMP) {
      sprintf(out + strlen(out), "%sT", out[0] ? " " : "");
    } else {
      sprintf(out + strlen(out), "%s%d", out[0] ? " " : "",
              feet_heard[i].subbeat);
    }
  }
  handle_cc(CC_BREATH, 0);
  current_beat_ns = 0;
  last_downbeat_ns = 0;
  jig_time = false;
  return n_feet_heard;
}

// Feet: "thump . tap tap" on the pedals, the thump the pedal's own; the gap
// filled and every step harder the harder it's blown; and nothing at all
// without the pedals keeping a beat.
static void test_feet() {
  // The drum's selected to start with, so S is the Feet, with the Mac's sound
  // for them.
  feet_hook = feet_record;
  full_reset();
  press("S");
  CHECK(c->drum_voice == KIT_FEET, "S should pick the Feet from the start");
  CHECK(c->on[ENDPOINT_DRUM] && c->selected_endpoint == ENDPOINT_DRUM &&
        lit("S"), "the drum should be on, the Feet lit on S");
  char got[256];
  feet_subbeats(0, false, 0, true, got);
  CHECK(strncmp(got, "T 3", 3) == 0 && strstr(got, " 5") &&
        strlen(got) <= 8, "at rest the Feet should be thump . tap tap, "
        "T 35 54, not %s", got);
  bool gentle = true;
  for (int i = 0; i < n_feet_heard; i++) {
    if (feet_heard[i].hard > 0.01) gentle = false;
  }
  CHECK(gentle, "at rest every step should be gentle");
  // The last beat's: the thump, the upbeat's bright tap, the predown's dull.
  CHECK(n_feet_heard >= 3 &&
        feet_heard[n_feet_heard - 3].kind == FEET_THUMP &&
        feet_heard[n_feet_heard - 2].kind == FEET_TAP &&
        feet_heard[n_feet_heard - 1].kind == FEET_TAP_SOFT,
        "the Feet should be thump, bright tap, dull tap");
  feet_subbeats(104, false, 0, true, got);
  CHECK(strncmp(got, "T 18", 4) == 0 || strncmp(got, "T 19", 4) == 0,
        "blowing should fill in the gap, T 18 35 54, not %s", got);
  feet_subbeats(0, true, 0, true, got);
  CHECK(strncmp(got, "T 45", 4) == 0 || strncmp(got, "T 46", 4) == 0,
        "in jig time at rest, T 45, not %s", got);
  feet_subbeats(104, true, 0, true, got);
  CHECK(strncmp(got, "T 21", 4) == 0 || strncmp(got, "T 22", 4) == 0,
        "in jig time blowing, T 21 45, not %s", got);
  feet_subbeats(BREATH_FULL, false, 0, true, got);
  bool stomps = n_feet_heard > 0;
  for (int i = 0; i < n_feet_heard; i++) {
    if (feet_heard[i].hard < 0.99 || feet_heard[i].level < 0.99 * FEET_TRIM) {
      stomps = false;
    }
  }
  CHECK(stomps, "blowing all the way every step should be a stomp");
  // Kicks late: one thump each, on the kick, and the grid doesn't play one.
  feet_subbeats(0, false, 40, true, got);
  int thumps = 0;
  for (int i = 0; i < n_feet_heard; i++) {
    thumps += feet_heard[i].kind == FEET_THUMP;
  }
  CHECK(thumps == 3, "%d thumps for three late kicks", thumps);
  // Stopping: the last kicked beat's taps are the last.
  feet_beat_ns = 60 * NS_PER_SEC / 116;
  current_beat_ns = feet_beat_ns;
  last_downbeat_ns = now();
  feet_pedal(MIDI_DRUM_IN_KICK, 100, last_downbeat_ns);
  n_feet_heard = 0;
  uint64_t stopped = now();
  while (now() - stopped < 3 * feet_beat_ns) {
    feet_tick();
    usleep(500);
  }
  CHECK(n_feet_heard == 2, "after the last kick, its two taps and no more, "
        "not %d steps", n_feet_heard);
  current_beat_ns = 0;
  last_downbeat_ns = 0;
  CHECK(feet_subbeats(BREATH_FULL, false, 0, false, got) == 0,
        "without the pedals the Feet should be silent, not %s", got);
  // The hat pedal, since the kick, has the beat's taps: the
  // grid leaves them to it.
  drum_kick_pedal_ns = 1;
  drum_pedal_ns = 2;
  feet_subbeats(0, false, 0, true, got);
  CHECK(strcmp(got, "T") == 0,
        "after another pedal the Feet should leave the taps to it, not %s",
        got);
  drum_pedal_ns = 0;
  press("tab");
  CHECK(feet_subbeats(0, false, 0, true, got) == 0,
        "with the drum off the Feet should be silent");
  // And on another kit: none of the Feet, and that kit's own sounds.
  select_ep("tab");
  press("tab");
  select_drum_kit(KIT_RIM);
  CHECK(feet_subbeats(0, false, 0, true, got) == 0,
        "on the rim kit the Feet should be silent");
  select_ep("tab");
  press("S");
  CHECK(c->drum_voice == KIT_FEET && lit("S"), "S should pick the Feet");
  // Each pedal a step of its own, beat or no beat.
  CHECK(c->on[ENDPOINT_DRUM], "the drum should still be on");
  current_beat_ns = 0;
  const int pedals[4] = {MIDI_DRUM_IN_KICK, MIDI_DRUM_IN_SNARE,
                         MIDI_DRUM_IN_HIHAT, MIDI_DRUM_IN_CRASH};
  const int kinds[4] = {FEET_THUMP, FEET_TAP_LOW, FEET_TAP, FEET_TAP_LOWER};
  // The snare, half of it the Bare Feet's slap, is two.
  for (int p = 0; p < 4; p++) {
    n_feet_heard = 0;
    handle_feet(MIDI_ON, pedals[p], 100);
    CHECK(n_feet_heard == (p == 1 ? 2 : 1) && feet_heard[0].kind == kinds[p] &&
          (p != 1 || feet_heard[1].kind == FEET_BARE_SNARE),
          "pedal %d should be a step of kind %d with no beat, not %d steps",
          p, kinds[p], n_feet_heard);
  }
  n_feet_heard = 0;
  handle_feet(MIDI_ON, MIDI_DRUM_IN_SNARE, 100);
  CHECK(n_feet_heard == 2 &&
        fabs(feet_heard[0].level - FEET_SNARE_OWN * FEET_TRIM) < 1e-9 &&
        fabs(feet_heard[1].level - FEET_SNARE_SLAP * FEET_TRIM) < 1e-9 &&
        fabs(feet_heard[1].hard - BARE_FIRM) < 1e-9,
        "a firm snare should be its tap and the slap, equal to the ear");
  // The Stompy Feet: the same, but the kick on a board.
  press("D");
  CHECK(c->drum_voice == KIT_STOMPY_FEET && lit("D") && !lit("S"),
        "D should pick the Stompy Feet");
  const int stompy_kinds[4] = {FEET_BOARD, FEET_TAP_LOW, FEET_TAP,
                               FEET_TAP_LOWER};
  for (int p = 0; p < 4; p++) {
    n_feet_heard = 0;
    handle_feet(MIDI_ON, pedals[p], 100);
    CHECK(n_feet_heard == (p == 1 ? 2 : 1) &&
          feet_heard[0].kind == stompy_kinds[p],
          "on the Stompy Feet pedal %d should be a step of kind %d",
          p, stompy_kinds[p]);
  }
  // The Bare Feet: each pedal a sound of their own, as hard as it's hit --
  // a firm 100 where the firm recordings were -- and at the drum's level
  // whatever the velocity, the recordings being as loud as they were hit.
  select_drum_kit(KIT_BARE_FEET);
  // Their hihat and ride pedals play each other's.
  const int bare_kinds[4] = {FEET_BARE_KICK, FEET_BARE_SNARE,
                             FEET_BARE_RIDE, FEET_BARE_HIHAT};
  for (int p = 0; p < 4; p++) {
    n_feet_heard = 0;
    handle_feet(MIDI_ON, pedals[p], 100);
    CHECK(n_feet_heard == 1 && feet_heard[0].kind == bare_kinds[p] &&
          fabs(feet_heard[0].hard - BARE_FIRM) < 1e-9 &&
          fabs(feet_heard[0].level - 1) < 1e-9,
          "on the Bare Feet pedal %d should be a step of kind %d, firm "
          "(%d steps, %.2f hard)", p, bare_kinds[p], n_feet_heard,
          n_feet_heard ? feet_heard[0].hard : -1);
  }
  // The Hand Drums: the same, their own sounds, the hihat's on the hat.
  const int hand_kinds[4] = {FEET_HAND_KICK, FEET_HAND_SNARE,
                             FEET_HAND_HIHAT, FEET_HAND_RIDE};
  select_drum_kit(KIT_HAND_DRUMS);
  for (int p = 0; p < 4; p++) {
    n_feet_heard = 0;
    handle_feet(MIDI_ON, pedals[p], 100);
    CHECK(n_feet_heard == 1 &&
          feet_heard[0].kind == hand_kinds[p] &&
          fabs(feet_heard[0].hard - BARE_FIRM) < 1e-9,
          "on the Hand Drums pedal %d should be their step", p);
  }
  select_drum_kit(KIT_BARE_FEET);
  const int bare_vels[3] = {40, 100, 127};
  double bare_hard[3], bare_level[3];
  for (int v = 0; v < 3; v++) {
    n_feet_heard = 0;
    handle_feet(MIDI_ON, MIDI_DRUM_IN_SNARE, bare_vels[v]);
    bare_hard[v] = n_feet_heard ? feet_heard[0].hard : -1;
    bare_level[v] = n_feet_heard ? feet_heard[0].level : -1;
  }
  CHECK(bare_hard[0] > 0.2 && bare_hard[0] < 0.35 &&
        bare_hard[2] > BARE_FIRM + 0.1 && bare_level[0] == 1 &&
        bare_level[2] == 1,
        "the Bare Feet should go by how hard they're hit, not how loud "
        "(%.2f %.2f %.2f hard, %.2f %.2f level)", bare_hard[0],
        bare_hard[1], bare_hard[2], bare_level[0], bare_level[2]);
  // On the grid: the kick, the upbeat the hihat's, and the predown a light
  // kick.  (The pedals just hit mustn't have the beat's steps.)
  drum_pedal_ns = 0;
  feet_subbeats(0, false, 0, true, got);
  CHECK(n_feet_heard >= 3 &&
        feet_heard[n_feet_heard - 3].kind == FEET_BARE_KICK &&
        fabs(feet_heard[n_feet_heard - 3].hard - BARE_FIRM) < 1e-9 &&
        feet_heard[n_feet_heard - 2].kind == FEET_BARE_HIHAT &&
        fabs(feet_heard[n_feet_heard - 2].hard - BARE_FIRM) < 1e-9 &&
        feet_heard[n_feet_heard - 1].kind == FEET_BARE_KICK &&
        fabs(feet_heard[n_feet_heard - 1].hard -
             (BARE_FIRM - BARE_LIGHT)) < 1e-9,
        "the Bare Feet on the grid should be kick, hihat, light kick");
  CHECK(fabs(feet_heard[n_feet_heard - 2].level - BARE_AUTO_HAT) < 1e-9 &&
        fabs(feet_heard[n_feet_heard - 1].level - BARE_AUTO_HAT) < 1e-9,
        "the grid's hat and predown should be 6dB under (%.2f %.2f)",
        feet_heard[n_feet_heard - 2].level,
        feet_heard[n_feet_heard - 1].level);
  // Blowing, with BREATH HARD, harder.
  c->drum_breath_hard = true;
  feet_subbeats(BREATH_FULL, false, 0, true, got);
  CHECK(n_feet_heard >= 1 &&
        fabs(feet_heard[n_feet_heard - 1].hard -
             (BARE_FIRM + BARE_BREATH - BARE_LIGHT)) < 1e-6,
        "blowing should have the Bare Feet land harder (%.2f)",
        n_feet_heard ? feet_heard[n_feet_heard - 1].hard : -1);
  c->drum_breath_hard = false;
  press("S");
  // As hard as it's hit: soft quieter, firm at the grid's level, and
  // hardest louder and harder.
  const int vels[3] = {40, 100, 127};
  double heard_level[3], heard_hard[3];
  for (int v = 0; v < 3; v++) {
    n_feet_heard = 0;
    handle_feet(MIDI_ON, MIDI_DRUM_IN_HIHAT, vels[v]);
    heard_level[v] = n_feet_heard ? feet_heard[0].level / FEET_TRIM : -1;
    heard_hard[v] = n_feet_heard ? feet_heard[0].hard : -1;
  }
  CHECK(heard_level[0] > 0 && heard_level[0] < 0.4 &&
        fabs(heard_level[1] - 1) < 1e-9 && heard_level[2] > 1.2,
        "a pedal's level should follow its velocity (%.2f %.2f %.2f)",
        heard_level[0], heard_level[1], heard_level[2]);
  CHECK(heard_hard[0] == 0 && heard_hard[1] == 0 && heard_hard[2] > 0.3,
        "only the hardest hits should land harder (%.2f %.2f %.2f)",
        heard_hard[0], heard_hard[1], heard_hard[2]);
  // And the grid's taps go by the last four kicks, on average.
  for (int k = 0; k < 4; k++) handle_feet(MIDI_ON, MIDI_DRUM_IN_KICK, 60);
  memset(kick_times, 0, sizeof(kick_times));
  char soft_got[256];
  feet_subbeats(0, false, 0, true, soft_got);  // its kicks at 100: see below
  double tap_level = -1;
  for (int i = 0; i < n_feet_heard; i++) {
    if (feet_heard[i].kind != FEET_THUMP) tap_level = feet_heard[i].level;
  }
  // Four at 60, then feet_subbeats' three at 100: the last four, 60 and
  // three 100s, average 90.
  CHECK(fabs(tap_level - pow(0.9, 1.5) * FEET_TRIM) < 1e-6,
        "the taps should follow the last four kicks (%.3f, not %.3f)",
        tap_level, pow(0.9, 1.5) * FEET_TRIM);
  // The drum's -/+ reach them, as they would a kit's channel volume.
  n_feet_heard = 0;
  feet_pedal(MIDI_DRUM_IN_HIHAT, 100, now());
  press("=");
  feet_pedal(MIDI_DRUM_IN_HIHAT, 100, now());
  press("-");
  press("-");
  feet_pedal(MIDI_DRUM_IN_HIHAT, 100, now());
  press("=");
  CHECK(n_feet_heard == 3 && feet_heard[1].level > feet_heard[0].level &&
        feet_heard[2].level < feet_heard[0].level,
        "+ should make the Feet louder and - quieter");
  press("tab");
  n_feet_heard = 0;
  handle_feet(MIDI_ON, MIDI_DRUM_IN_KICK, 100);
  CHECK(n_feet_heard == 0, "with the drum off, a pedal shouldn't step");
  memset(kick_times, 0, sizeof(kick_times));
  current_beat_ns = 0;
  last_downbeat_ns = 0;
  feet_hook = NULL;
  full_reset();
}

// The last velocity sent for `note` on `channel`, or 0.
static int tapped_velocity(int note, int channel) {
  int v = 0;
  for (int i = 0; i < n_tapped; i++) {
    if (tapped[i].action == MIDI_ON && tapped[i].channel == channel &&
        tapped[i].note == note) {
      v = tapped[i].velocity;
    }
  }
  return v;
}

// fluidsynth's kits, as the Feet: each pedal its own sound, beat or no beat;
// the modifier keys the pattern, starting on "kick . hat hat"; and blowing
// filling in what they leave out and hitting everything harder.
static void test_kits_and_the_breath() {
  full_reset();
  midi_tap = tap_midi;
  CHECK(c->downbeat[ENDPOINT_DRUM] && c->upbeat[ENDPOINT_DRUM] &&
        c->pre_unique[ENDPOINT_DRUM] && !c->doubled[ENDPOINT_DRUM] &&
        !c->upbeat_high[ENDPOINT_DRUM],
        "the drum should start on DOWNBEAT, UPBEAT and PRE UNIQ");
  select_ep("tab");
  select_drum_kit(KIT_RIM);
  const DrumKit* kit = &KITS[KIT_RIM];
  c->vel[ENDPOINT_DRUM] = false;  // it starts on, but first, without

  // Each pedal, with no beat: the kick 2, the rim 1, the hat 4, the ride 3.
  current_beat_ns = 0;
  const int pedals[4] = {MIDI_DRUM_IN_KICK, MIDI_DRUM_IN_SNARE,
                         MIDI_DRUM_IN_HIHAT, MIDI_DRUM_IN_CRASH};
  const int notes[4] = {kit->kick, MIDI_DRUM_OUT_RIM, kit->hihat,
                        MIDI_DRUM_OUT_RIDE};
  const int channels[4] = {CHANNEL_KICK, CHANNEL_DRUM, CHANNEL_DRUM,
                           CHANNEL_DRUM};
  for (int p = 0; p < 4; p++) {
    memset(kick_times, 0, sizeof(kick_times));
    n_tapped = 0;
    handle_feet(MIDI_ON, pedals[p], 100);
    CHECK(count_tapped(MIDI_ON, notes[p], channels[p]) == 1 &&
          count_tapped(MIDI_ON, -1, CHANNEL_DRUM) +
          count_tapped(MIDI_ON, -1, CHANNEL_KICK) == 1,
          "pedal %d should play note %d and nothing else", p, notes[p]);
  }
  // At the kit's levels: the rim and ride pedals at 90 without VEL.
  n_tapped = 0;
  handle_feet(MIDI_ON, MIDI_DRUM_IN_SNARE, 40);
  handle_feet(MIDI_ON, MIDI_DRUM_IN_CRASH, 40);
  CHECK(tapped_velocity(MIDI_DRUM_OUT_RIM, CHANNEL_DRUM) ==
        (int)(90 * kit->rim_vel) &&
        tapped_velocity(MIDI_DRUM_OUT_RIDE, CHANNEL_DRUM) ==
        (int)(90 * kit->ride_vel),
        "without VEL the pedals should be at 90 by the kit's scales");
  // And with VEL, as hard as they're hit.
  c->vel[ENDPOINT_DRUM] = true;
  n_tapped = 0;
  handle_feet(MIDI_ON, MIDI_DRUM_IN_SNARE, 40);
  CHECK(tapped_velocity(MIDI_DRUM_OUT_RIM, CHANNEL_DRUM) ==
        (int)(40 * kit->rim_vel), "with VEL the rim should follow the pedal");
  c->vel[ENDPOINT_DRUM] = false;
  // Harder the harder it's blown.
  handle_cc(CC_BREATH, BREATH_FULL);
  n_tapped = 0;
  handle_feet(MIDI_ON, MIDI_DRUM_IN_SNARE, 100);
  CHECK(tapped_velocity(MIDI_DRUM_OUT_RIM, CHANNEL_DRUM) >
        (int)(90 * kit->rim_vel * 1.3),
        "blowing should have the rim hit harder, not %d",
        tapped_velocity(MIDI_DRUM_OUT_RIM, CHANNEL_DRUM));
  handle_cc(CC_BREATH, 0);
  // Without DOWNBEAT, the kick pedal's the pedal's alone; the rest still
  // play.
  // (Which no key does on the drum any more: J is a kit's.)
  press("J");
  press(".");
  press("L");
  press(";");
  press("'");
  CHECK(c->downbeat[ENDPOINT_DRUM] && !c->vel[ENDPOINT_DRUM] &&
        !c->upbeat_high[ENDPOINT_DRUM] && !c->shortish[ENDPOINT_DRUM] &&
        !c->shorter[ENDPOINT_DRUM] && c->drum_voice == KIT_RIM,
        "DOWN BEAT's, VEL's, UP HIGH's, CLIPPED's and SHORTER's keys "
        "shouldn't change the drum");
  c->downbeat[ENDPOINT_DRUM] = false;
  memset(kick_times, 0, sizeof(kick_times));
  n_tapped = 0;
  handle_feet(MIDI_ON, MIDI_DRUM_IN_KICK, 100);
  handle_feet(MIDI_ON, MIDI_DRUM_IN_HIHAT, 100);
  CHECK(count_tapped(MIDI_ON, -1, CHANNEL_KICK) == 0 &&
        count_tapped(MIDI_ON, kit->hihat, CHANNEL_DRUM) == 1,
        "without DOWNBEAT the kick pedal shouldn't play the kick");
  c->downbeat[ENDPOINT_DRUM] = true;
  // With the drum off, nothing.
  press("tab");
  n_tapped = 0;
  handle_feet(MIDI_ON, MIDI_DRUM_IN_SNARE, 100);
  CHECK(count_tapped(MIDI_ON, -1, CHANNEL_DRUM) == 0,
        "with the drum off a pedal shouldn't play the kit");
  press("tab");

  // The grid: at rest the upbeat's and predown's hats, and no preup's.
  // (A kick after the pedals above, so the beat's the kit's.)
  drum_kick_pedal_ns = now();
  const int subbeats[3] = {preup_subbeat(), upbeat_subbeat(), 3 * 72 / 4};
  int rest[3], blown[3], filled[3];
  for (int i = 0; i < 3; i++) {
    n_tapped = 0;
    arpeggiate_drum(subbeats[i], now());
    rest[i] = tapped_velocity(kit->hihat, CHANNEL_DRUM);
  }
  CHECK(rest[0] == 0 && rest[1] > 0 && rest[2] > 0,
        "at rest the kit should play . hat hat (%d %d %d)", rest[0], rest[1],
        rest[2]);
  // The rim and ride pedals leave the kit's hats be.
  usleep(1000);
  handle_feet(MIDI_ON, MIDI_DRUM_IN_SNARE, 100);
  handle_feet(MIDI_ON, MIDI_DRUM_IN_CRASH, 100);
  n_tapped = 0;
  arpeggiate_drum(upbeat_subbeat(), now());
  CHECK(tapped_velocity(kit->hihat, CHANNEL_DRUM) > 0,
        "the rim and ride pedals shouldn't stop the kit's hats");
  // A hat pedal just after the kit's own hat plays nothing more: it's
  // that hat, a little late.
  n_tapped = 0;
  handle_feet(MIDI_ON, MIDI_DRUM_IN_HIHAT, 100);
  CHECK(count_tapped(MIDI_ON, kit->hihat, CHANNEL_DRUM) == 0,
        "a hat pedal just after the kit's hat shouldn't play another");
  usleep((AUTO_HAT_PEDAL_MS + 5) * 1000);
  // But the hat pedal, any time after the beat's kick, has the rest of the
  // beat's: the kit leaves the hats to it, until the next.
  n_tapped = 0;
  handle_feet(MIDI_ON, MIDI_DRUM_IN_HIHAT, 100);
  CHECK(count_tapped(MIDI_ON, kit->hihat, CHANNEL_DRUM) == 1,
        "a hat pedal well after the kit's hat should play");
  n_tapped = 0;
  arpeggiate_drum(upbeat_subbeat(), now());
  arpeggiate_drum(3 * 72 / 4, now());
  CHECK(tapped_velocity(kit->hihat, CHANNEL_DRUM) == 0,
        "after a hat pedal the kit shouldn't play its own hats");
  usleep(1000);
  drum_kick_pedal_ns = now();
  n_tapped = 0;
  arpeggiate_drum(upbeat_subbeat(), now());
  CHECK(tapped_velocity(kit->hihat, CHANNEL_DRUM) > 0,
        "the next beat's kick should hand the hats back to the kit");
  // Blowing fills the preup in, and hits them all harder.
  handle_cc(CC_BREATH, BREATH_FULL);
  for (int i = 0; i < 3; i++) {
    n_tapped = 0;
    arpeggiate_drum(subbeats[i], now());
    blown[i] = tapped_velocity(kit->hihat, CHANNEL_DRUM);
  }
  CHECK(blown[0] > 0 && blown[1] > rest[1] * 1.3 && blown[2] > rest[2] * 1.3,
        "blowing should fill in the preup and play them all harder "
        "(%d %d %d)", blown[0], blown[1], blown[2]);
  // Half way to full, a little: the fill fades in.
  handle_cc(CC_BREATH, BREATH_FLOOR + 30);
  n_tapped = 0;
  arpeggiate_drum(subbeats[0], now());
  filled[0] = tapped_velocity(kit->hihat, CHANNEL_DRUM);
  CHECK(filled[0] > 0 && filled[0] < blown[0],
        "a middling breath should fill the preup in a little, not %d",
        filled[0]);
  // BREATH FILL, the drum's CHORD, on to start with: off, blowing fills
  // nothing in, but still hits harder.
  const Key* comma = key_for_cap(",");
  CHECK(lit(",") && !key_is_dead(comma) &&
        strcmp(key_current_label(comma), "BREATH\nFILL") == 0,
        "comma should be BREATH FILL on the drum, and start on");
  press(",");
  CHECK(!lit(","), "comma should switch BREATH FILL off");
  handle_cc(CC_BREATH, BREATH_FULL);
  n_tapped = 0;
  arpeggiate_drum(subbeats[0], now());
  CHECK(count_tapped(MIDI_ON, -1, CHANNEL_DRUM) == 0,
        "without BREATH FILL blowing shouldn't fill in the preup");
  n_tapped = 0;
  arpeggiate_drum(subbeats[1], now());
  CHECK(tapped_velocity(kit->hihat, CHANNEL_DRUM) == blown[1],
        "without BREATH FILL blowing should still hit harder");
  press(",");
  // BREATH HARD, on M next to it, on to start with: off, blowing still
  // fills in, but hits no harder.
  const Key* m = key_for_cap("M");
  CHECK(lit("M") && strcmp(key_current_label(m), "BREATH\nHARD") == 0,
        "M should be BREATH HARD on the drum, and start on");
  press("M");
  CHECK(!lit("M") && c->drum_voice == KIT_RIM,
        "M should switch BREATH HARD off, and leave the kit be");
  n_tapped = 0;
  arpeggiate_drum(subbeats[1], now());
  CHECK(tapped_velocity(kit->hihat, CHANNEL_DRUM) == rest[1],
        "without BREATH HARD blowing shouldn't hit harder, not %d",
        tapped_velocity(kit->hihat, CHANNEL_DRUM));
  n_tapped = 0;
  arpeggiate_drum(subbeats[0], now());
  CHECK(tapped_velocity(kit->hihat, CHANNEL_DRUM) > 0 &&
        tapped_velocity(kit->hihat, CHANNEL_DRUM) < blown[0],
        "without BREATH HARD blowing should still fill in, softer");
  n_tapped = 0;
  handle_feet(MIDI_ON, MIDI_DRUM_IN_SNARE, 100);
  CHECK(tapped_velocity(MIDI_DRUM_OUT_RIM, CHANNEL_DRUM) ==
        (int)(90 * kit->rim_vel),
        "without BREATH HARD blowing shouldn't have the pedals hit harder");
  press("M");
  handle_cc(CC_BREATH, 0);
  // The keys set it: UPBEAT off leaves the upbeat for the breath to fill,
  // and DOUBLED puts the preup in without it.
  press("K");
  press("P");
  usleep(1000);
  drum_kick_pedal_ns = now();  // past the snare pedal above
  n_tapped = 0;
  arpeggiate_drum(subbeats[0], now());
  arpeggiate_drum(subbeats[1], now());
  CHECK(count_tapped(MIDI_ON, kit->hihat, CHANNEL_DRUM) == 1 &&
        tapped_velocity(kit->hihat, CHANNEL_DRUM) > 0,
        "DOUBLED on and UPBEAT off should be the preup's hat alone");
  press("K");
  press("P");
  midi_tap = NULL;
  memset(kick_times, 0, sizeof(kick_times));
  current_beat_ns = 0;
  last_downbeat_ns = 0;
  full_reset();

  // The Feet follow the keys too.
  feet_hook = feet_record;
  full_reset();
  select_drum_kit(KIT_FEET);
  char got[256];
  press("K");  // UPBEAT off: at rest, "thump . . tap"
  feet_subbeats(0, false, 0, true, got);
  CHECK(strcmp(got, "T 54") == 0 || strcmp(got, "T 55") == 0,
        "without UPBEAT the Feet at rest should be T 54, not %s", got);
  feet_subbeats(104, false, 0, true, got);
  CHECK(strncmp(got, "T 18", 4) == 0 || strncmp(got, "T 19", 4) == 0,
        "blowing should fill both in, T 18 35 54, not %s", got);
  press(",");  // BREATH FILL off: blowing fills in neither
  feet_subbeats(104, false, 0, true, got);
  CHECK(strcmp(got, "T 54") == 0 || strcmp(got, "T 55") == 0,
        "without BREATH FILL blowing shouldn't fill the Feet in, not %s",
        got);
  press(",");
  press("M");  // BREATH HARD off: blowing fills in, but no stomps
  feet_subbeats(BREATH_FULL, false, 0, true, got);
  bool gentle = n_feet_heard > 0;
  for (int i = 0; i < n_feet_heard; i++) {
    if (feet_heard[i].hard > 0.01) gentle = false;
  }
  CHECK(gentle && (strncmp(got, "T 18", 4) == 0 ||
                   strncmp(got, "T 19", 4) == 0),
        "without BREATH HARD blowing should fill the Feet in gently, not %s",
        got);
  press("M");
  press("K");
  press("P");  // DOUBLED: the preup at rest
  feet_subbeats(0, false, 0, true, got);
  CHECK(strncmp(got, "T 18", 4) == 0 || strncmp(got, "T 19", 4) == 0,
        "with DOUBLED the Feet at rest should be T 18 35 54, not %s", got);
  press("P");
  c->downbeat[ENDPOINT_DRUM] = false;  // DOWNBEAT off: no thump
  feet_subbeats(0, false, 0, true, got);
  CHECK(got[0] != 'T' && !strchr(got, 'T'),
        "without DOWNBEAT the kick shouldn't thump, not %s", got);
  n_feet_heard = 0;
  handle_feet(MIDI_ON, MIDI_DRUM_IN_HIHAT, 100);
  CHECK(n_feet_heard == 1, "without DOWNBEAT the other pedals should step");
  memset(kick_times, 0, sizeof(kick_times));
  current_beat_ns = 0;
  last_downbeat_ns = 0;
  feet_hook = NULL;
  full_reset();
}

// The Feet, the Claps and the Spoons are FEET_KITS_TRIM_DB down, and no other
// kit is: on the channels of whichever layer each is on, and in the Mac's own
// steps, the Stompy Feet's too when the Feet are on with them.
static double trim_told[MAX_VOICES];
static void record_kit_trim(int channel, double db) {
  CHECK(channel % SYNTH_CHANNELS == CHANNEL_DRUM,
        "a kit's trim should be for a drum channel, not %d", channel);
  trim_told[channel / SYNTH_CHANNELS] = db;
}

static void test_kit_trims() {
  feet_hook = feet_record;
  kit_trim_hook = record_kit_trim;
  feet_samples = true;
  full_reset();
  for (int kit = 0; kit < N_KITS; kit++) {
    bool quiet = kit == KIT_FEET || kit == KIT_CLAPS || kit == KIT_SPOONS;
    trim_told[0] = 99;
    select_drum_kit(kit);
    double want = quiet ? FEET_KITS_TRIM_DB :
      kit == KIT_STOMPY_FEET ? FEET_KITS_TRIM_DB + STOMPY_LOUDER_DB : 0;
    CHECK(trim_told[0] == want,
          "kit %d should be trimmed %.0fdB, not %.1f", kit, want,
          trim_told[0]);
  }
  select_drum_kit(KIT_RIM);
  voice_key_adds = true;
  pick_drum_kit(KIT_CLAPS);
  CHECK(trim_told[0] == 0 && trim_told[1] == FEET_KITS_TRIM_DB,
        "the Claps over another kit should be the only one trimmed");
  select_drum_kit(KIT_STOMPY_FEET);
  n_feet_heard = 0;
  handle_feet(MIDI_ON, MIDI_DRUM_IN_KICK, 100);
  double board = FEET_TRIM *
    pow(10, (STOMPY_LOUDER_DB + STOMPY_BOARD_DB) / 20);
  CHECK(n_feet_heard == 1 && fabs(feet_heard[0].level - board) < 1e-9,
        "the Stompy Feet's kick should be at %.3f, not %.3f", board,
        feet_heard[0].level);
  // Without the recordings their other pedals are taps, and all 3dB over.
  feet_samples = false;
  n_feet_heard = 0;
  handle_feet(MIDI_ON, MIDI_DRUM_IN_HIHAT, 100);
  CHECK(n_feet_heard == 1 && fabs(feet_heard[0].level / FEET_TRIM -
                                  pow(10, STOMPY_LOUDER_DB / 20)) < 1e-9,
        "the Stompy Feet's tap should be %.0fdB over the Feet's",
        STOMPY_LOUDER_DB);
  feet_samples = true;
  select_drum_kit(KIT_FEET);
  pick_drum_kit(KIT_STOMPY_FEET);
  voice_key_adds = false;
  n_feet_heard = 0;
  handle_feet(MIDI_ON, MIDI_DRUM_IN_KICK, 100);
  CHECK(n_feet_heard == 2 && feet_heard[0].kind == FEET_THUMP &&
        fabs(feet_heard[0].level - FEET_TRIM) < 1e-9 &&
        feet_heard[1].kind == FEET_BOARD &&
        fabs(feet_heard[1].level - board) < 1e-9,
        "with both on, each kick should be at its own kit's level");
  kit_trim_hook = NULL;
  feet_hook = NULL;
  feet_samples = false;
  full_reset();
}

// With their recordings (FEET_BANK) the Feet's snare, ride and hihat pedals
// are sounds of their own, over the taps rather than in place of them; and
// the Claps and the Spoons are the Feet's pattern, all recordings.
static void test_feet_samples() {
  feet_hook = feet_record;
  full_reset();
  feet_samples = true;
  midi_tap = tap_midi;
  char got[256];

  // The Feet: the thump and the taps are still the Mac's own, and the other
  // pedals notes in the Feet's preset.
  press("S");
  CHECK(kit_bank(KIT_FEET) == FEET_BANK && KITS[KIT_FEET].program == 0 &&
        kit_bank(KIT_STOMPY_FEET) == FEET_BANK &&
        kit_bank(KIT_CLAPS) == FEET_BANK && KITS[KIT_CLAPS].program == 1 &&
        kit_bank(KIT_SPOONS) == FEET_BANK && KITS[KIT_SPOONS].program == 2 &&
        kit_bank(KIT_BARE_FEET) == PERCUSSION_BANK,
        "the Feet, the Claps and the Spoons should be FEET_BANK's 0, 1, 2");
  n_tapped = 0;
  n_feet_heard = 0;
  handle_feet(MIDI_ON, MIDI_DRUM_IN_SNARE, 100);
  handle_feet(MIDI_ON, MIDI_DRUM_IN_CRASH, 100);
  handle_feet(MIDI_ON, MIDI_DRUM_IN_HIHAT, 100);
  CHECK(n_feet_heard == 0, "the Feet's other pedals shouldn't be taps");
  CHECK(abs(tapped_velocity(FEET_NOTE_SNARE, CHANNEL_DRUM) - 100) <=
        FEET_SAMPLE_VARY &&
        abs(tapped_velocity(FEET_NOTE_RIDE, CHANNEL_DRUM) - 100) <=
        FEET_SAMPLE_VARY &&
        abs(tapped_velocity(FEET_NOTE_HIHAT, CHANNEL_DRUM) - 100) <=
        FEET_SAMPLE_VARY && n_tapped == 3,
        "a firm pedal should be its recording at about 100");
  n_tapped = 0;
  handle_feet(MIDI_ON, MIDI_DRUM_IN_SNARE, 50);
  handle_feet(MIDI_ON, MIDI_DRUM_IN_CRASH, 127);
  CHECK(tapped_velocity(FEET_NOTE_SNARE, CHANNEL_DRUM) > 60 &&
        tapped_velocity(FEET_NOTE_SNARE, CHANNEL_DRUM) < 80 &&
        tapped_velocity(FEET_NOTE_RIDE, CHANNEL_DRUM) > 110,
        "softer should be softer and harder harder, not %d and %d",
        tapped_velocity(FEET_NOTE_SNARE, CHANNEL_DRUM),
        tapped_velocity(FEET_NOTE_RIDE, CHANNEL_DRUM));
  n_tapped = 0;
  n_feet_heard = 0;
  handle_feet(MIDI_ON, MIDI_DRUM_IN_KICK, 100);
  CHECK(n_feet_heard == 1 && feet_heard[0].kind == FEET_THUMP &&
        n_tapped == 0, "the Feet's kick should still be the thump alone");
  // The hihat pedal doesn't take the taps over.
  feet_beat_ns = 60 * NS_PER_SEC / 116;
  current_beat_ns = feet_beat_ns;
  last_downbeat_ns = now();
  n_feet_heard = 0;
  feet_pedal(MIDI_DRUM_IN_KICK, 100, last_downbeat_ns);
  drum_kick_pedal_ns = last_downbeat_ns;
  drum_pedal_ns = last_downbeat_ns + 1;  // the hihat pedal, since the kick
  CHECK(pedals_have_the_beat(), "the hihat pedal should have been hit");
  feet_pedal(MIDI_DRUM_IN_HIHAT, 100, last_downbeat_ns + 1);
  while (now() - last_downbeat_ns < feet_beat_ns) {
    feet_tick();
    usleep(500);
  }
  CHECK(n_feet_heard == 3,
        "the Feet should still go thump . tap tap under the hihat pedal, "
        "not %d steps", n_feet_heard);
  current_beat_ns = 0;
  last_downbeat_ns = 0;
  drum_kick_pedal_ns = drum_pedal_ns = 0;
  // The Feet and the Stompy Feet together: a pedal's recording once.
  voice_key_adds = true;
  press("D");
  voice_key_adds = false;
  n_tapped = 0;
  handle_feet(MIDI_ON, MIDI_DRUM_IN_SNARE, 100);
  CHECK(n_tapped == 1, "two Feet should be one snare, not %d", n_tapped);

  // The Claps, on DOWN BEAT's key: the Feet's pattern, every step a note.
  press("J");
  CHECK(c->drum_voice == KIT_CLAPS && lit("J") && !lit("S") &&
        c->downbeat[ENDPOINT_DRUM],
        "J should be the Claps, and leave DOWNBEAT be");
  n_tapped = 0;
  feet_subbeats(0, false, 0, true, got);
  CHECK(got[0] == '\0', "the Claps shouldn't be the Mac's steps: %s", got);
  CHECK(count_tapped(MIDI_ON, FEET_NOTE_KICK, CHANNEL_KICK) == 3 &&
        count_tapped(MIDI_ON, FEET_NOTE_TAP, CHANNEL_DRUM) == 6 &&
        count_tapped(MIDI_ON, FEET_NOTE_FILL, CHANNEL_DRUM) == 0,
        "three beats of the Claps should be three kicks and six taps, not "
        "%d, %d and %d fills",
        count_tapped(MIDI_ON, FEET_NOTE_KICK, CHANNEL_KICK),
        count_tapped(MIDI_ON, FEET_NOTE_TAP, CHANNEL_DRUM),
        count_tapped(MIDI_ON, FEET_NOTE_FILL, CHANNEL_DRUM));
  CHECK(abs(tapped_velocity(FEET_NOTE_KICK, CHANNEL_KICK) - 100) <=
        FEET_SAMPLE_VARY,
        "a firm kick should be the kick at about 100, not %d",
        tapped_velocity(FEET_NOTE_KICK, CHANNEL_KICK));
  // Blowing fills the gap in, with the fill.
  n_tapped = 0;
  feet_subbeats(BREATH_FULL, false, 0, true, got);
  CHECK(count_tapped(MIDI_ON, FEET_NOTE_FILL, CHANNEL_DRUM) == 3,
        "blowing should fill the Claps in, not %d fills",
        count_tapped(MIDI_ON, FEET_NOTE_FILL, CHANNEL_DRUM));
  CHECK(tapped_velocity(FEET_NOTE_KICK, CHANNEL_KICK) > 110,
        "and have them hit harder, not %d",
        tapped_velocity(FEET_NOTE_KICK, CHANNEL_KICK));
  // Its pedals, and no takeover either.
  n_tapped = 0;
  handle_feet(MIDI_ON, MIDI_DRUM_IN_SNARE, 100);
  handle_feet(MIDI_ON, MIDI_DRUM_IN_CRASH, 100);
  handle_feet(MIDI_ON, MIDI_DRUM_IN_HIHAT, 100);
  CHECK(count_tapped(MIDI_ON, FEET_NOTE_SNARE, CHANNEL_DRUM) == 1 &&
        count_tapped(MIDI_ON, FEET_NOTE_RIDE, CHANNEL_DRUM) == 1 &&
        count_tapped(MIDI_ON, FEET_NOTE_HIHAT, CHANNEL_DRUM) == 1 &&
        n_tapped == 3, "the Claps' pedals should each be their own");
  // The Spoons, on UP HIGH's; and the Claps added to them.
  press("L");
  CHECK(c->drum_voice == KIT_SPOONS && lit("L") && !lit("J") &&
        !c->upbeat_high[ENDPOINT_DRUM],
        "L should be the Spoons, and leave UP HIGH be");
  voice_key_adds = true;
  press("J");
  voice_key_adds = false;
  CHECK(lit("L") && lit("J"), "shift J should add the Claps");
  n_tapped = 0;
  handle_feet(MIDI_ON, MIDI_DRUM_IN_KICK, 100);
  CHECK(count_tapped(MIDI_ON, FEET_NOTE_KICK, CHANNEL_KICK) == 1 &&
        count_tapped(MIDI_ON, FEET_NOTE_KICK,
                     layer_channel(CHANNEL_KICK, 1)) == 1,
        "both kits' kicks should play, each on its own channel");

  // Without the recordings the keys do nothing.
  full_reset();
  feet_samples = false;
  press("J");
  press("L");
  CHECK(c->drum_voice == KIT_DTX_61 && c->downbeat[ENDPOINT_DRUM] &&
        !c->upbeat_high[ENDPOINT_DRUM],
        "without the recordings J and L should do nothing on the drum");
  midi_tap = NULL;
  feet_hook = NULL;
  full_reset();
}

// A step through the Feet's sound, rendered: its RMS over half a second;
// how much of it is under 200Hz and over 1kHz; and how much of it is still
// sounding after the first 100ms, against how much there was in them.
static double feet_render(int kind, double hard, double* low, double* high,
                          double* after) {
  static float l[24000], r[24000];
  memset(l, 0, sizeof(l));
  memset(r, 0, sizeof(r));
  atomic_store(&audio_breath_fx, 0);
  atomic_store(&audio_talkbox, 0);
  feet_hit(kind, hard, 1, false);
  // On the drum's side, the right, so that's `l` here.
  for (int b = 0; b < 50; b++) {
    play_breath_sides(r + 480 * b, l + 480 * b, NULL, NULL, 480, 48000);
  }
  double sum = 0, lo = 0, hi = 0, first = 0, rest = 0, lp1 = 0, lp2 = 0;
  double k_lo = 1 - exp(-2 * M_PI * 200 / 48000);
  double k_hi = 1 - exp(-2 * M_PI * 1000 / 48000);
  for (int i = 0; i < 24000; i++) {
    double x = l[i];
    lp1 += (x - lp1) * k_lo;
    lp2 += (x - lp2) * k_hi;
    sum += x * x;
    lo += lp1 * lp1;
    hi += (x - lp2) * (x - lp2);
    if (i < 4800) first += x * x; else rest += x * x;
  }
  *low = sqrt(lo / sum);
  *high = sqrt(hi / sum);
  *after = sqrt(rest / first);
  return sqrt(sum / 24000);
}

// How loud a step is to the ear, dB, over eight of them.
static double feet_heard_loudness(int kind, double hard) {
  static float l[24000], r[24000];
  double sum = 0;
  for (int i = 0; i < 8; i++) {
    memset(l, 0, sizeof(l));
    memset(r, 0, sizeof(r));
    memset(feet_voices, 0, sizeof(feet_voices));
    memset(bare_voices, 0, sizeof(bare_voices));
    feet_hit(kind, hard, 1, false);
    for (int b = 0; b < 50; b++) play_feet(l + 480 * b, r + 480 * b, 480, 48000);
    sum += perceived_loudness(l, 24000, 48000);
  }
  return sum / 8;
}

static void test_feet_sound() {
  double thump_low, thump_high, thump_after, tap_low, tap_high, tap_after;
  double stomp_low, stomp_high, stomp_after;
  double thump = feet_render(FEET_THUMP, 0, &thump_low, &thump_high,
                             &thump_after);
  double tap = feet_render(FEET_TAP, 0, &tap_low, &tap_high, &tap_after);
  double stomp = feet_render(FEET_THUMP, 1, &stomp_low, &stomp_high,
                             &stomp_after);
  CHECK(thump > 1e-3 && tap > 1e-4, "the Feet made nothing (%.4f %.4f)",
        thump, tap);
  // As recorded, a tap has nearly as much low as a thump, but a thump's much
  // less bright for it.
  CHECK(thump_low / thump_high > 2 * (tap_low / tap_high),
        "a thump should be deeper than a tap (%.2f %.2f under 200Hz, "
        "%.2f %.2f over 1kHz)", thump_low, tap_low, thump_high, tap_high);
  CHECK(stomp > 2 * thump && stomp * stomp_low > 2 * thump * thump_low,
        "a stomp should be louder and deeper than a gentle thump "
        "(%.4f %.4f)", stomp, thump);
  // A wooden floor doesn't ring: each step's mostly over within 100ms, with
  // only the room after, as quiet as recorded thumps' (0.09-0.11).
  CHECK(thump_after < 0.15 && tap_after < 0.15 && stomp_after < 0.15,
        "the Feet shouldn't ring on (%.4f %.4f %.4f after 100ms)",
        thump_after, tap_after, stomp_after);
  // The snare's tap lower than the hihat's, and the ride's lower still:
  // less and less bright for how low they go.
  double low_low, low_high, low_after, lower_low, lower_high, lower_after;
  double low = feet_render(FEET_TAP_LOW, 0, &low_low, &low_high, &low_after);
  double lower = feet_render(FEET_TAP_LOWER, 0, &lower_low, &lower_high,
                             &lower_after);
  CHECK(low > 1e-4 && lower > 1e-4 &&
        tap_high / tap_low > low_high / low_low &&
        low_high / low_low > lower_high / lower_low,
        "each tap should be lower than the last (%.2f %.2f %.2f)",
        tap_high / tap_low, low_high / low_low, lower_high / lower_low);
  CHECK(low_after < 0.15 && lower_after < 0.15,
        "the lower taps shouldn't ring on (%.3f %.3f)", low_after,
        lower_after);
  printf("feet: low tap %.1fdB, lower tap %.1fdB RMS\n", 20 * log10(low),
         20 * log10(lower));
  // No two steps quite alike, but only a little different.
  double same[8];
  double lo_same = 1, hi_same = 0;
  for (int k = 0; k < 8; k++) {
    double a, b, c2;
    same[k] = feet_render(FEET_TAP, 0.3, &a, &b, &c2);
    lo_same = fmin(lo_same, same[k]);
    hi_same = fmax(hi_same, same[k]);
  }
  CHECK(hi_same > 1.02 * lo_same && hi_same < 1.6 * lo_same,
        "the same step eight times should vary a little (%.4f to %.4f)",
        lo_same, hi_same);
  // The Stompy Feet's board: deeper than the thump, and as made louder by
  // what STOMPY_BOARD_DB takes off; and it doesn't ring on either -- a short
  // boom, not a drum's.
  for (int h = 0; h < 3; h++) {
    double over = 0;
    for (int i = 0; i < 8; i++) {
      over += (feet_heard_loudness(FEET_BOARD, h / 2.0) -
               feet_heard_loudness(FEET_THUMP, h / 2.0)) / 8;
    }
    printf("feet: the board's %.1fdB over the thump, %.1f hard\n", over,
           h / 2.0);
    CHECK(fabs(over + STOMPY_BOARD_DB) < 1,
          "the board should be %.1fdB over the thump, not %.1f",
          -STOMPY_BOARD_DB, over);
  }
  double board_low, board_high, board_after;
  memset(feet_voices, 0, sizeof(feet_voices));
  double board = feet_render(FEET_BOARD, 0, &board_low, &board_high,
                             &board_after);
  CHECK(board > 1e-3 && board_low > thump_low + 0.1 &&
        board_high < thump_high,
        "the board should be bassier than the thump (%.2f %.2f under 200Hz, "
        "%.2f %.2f over 1kHz)", board_low, thump_low, board_high,
        thump_high);
  CHECK(board_after < 0.15, "the board shouldn't ring on (%.3f)",
        board_after);
  // The Bare Feet: each of them louder the harder, and past the takes too,
  // either way; the kick the deepest; the snare brighter hit firmly than
  // softly; and a firm kick about as loud as the Feet's firm thump.
  const char* bare_names[4] = {"kick", "snare", "hihat", "ride"};
  const double bare_forces[5] = {0.1, 0.3, 0.7, 0.85, 1.2};
  double bare[4][5], bare_low[4][5], bare_high[4][5], bare_after;
  for (int k = 0; k < 4; k++) {
    for (int f = 0; f < 5; f++) {
      bare[k][f] = 0;
      bare_low[k][f] = 0;
      bare_high[k][f] = 0;
      for (int i = 0; i < 8; i++) {
        double lo, hi;
        memset(bare_voices, 0, sizeof(bare_voices));
        bare[k][f] += feet_render(FEET_BARE_KICK + k, bare_forces[f], &lo,
                                  &hi, &bare_after) / 8;
        bare_low[k][f] += lo / 8;
        bare_high[k][f] += hi / 8;
      }
    }
    for (int f = 1; f < 5; f++) {
      CHECK(bare[k][f] > bare[k][f - 1],
            "the Bare Feet's %s should be louder hit harder (%.4f at %.2f, "
            "%.4f at %.2f)", bare_names[k], bare[k][f - 1],
            bare_forces[f - 1], bare[k][f], bare_forces[f]);
    }
  }
  for (int k = 1; k < 4; k++) {
    CHECK(bare_low[0][2] / bare_high[0][2] > 3 * bare_low[k][2] /
          bare_high[k][2],
          "the Bare Feet's kick should be deeper than their %s",
          bare_names[k]);
  }
  CHECK(bare_high[1][2] > 1.3 * bare_high[1][1],
        "a firm bare snare should be brighter than a soft one (%.3f %.3f)",
        bare_high[1][2], bare_high[1][1]);
  // To the ear: RMS makes much of the kick's thud, deep enough that it's
  // heard less.
  double thump_heard = feet_heard_loudness(FEET_THUMP, 0);
  double bare_kick_heard = feet_heard_loudness(FEET_BARE_KICK, BARE_FIRM);
  double bare_snare_heard = feet_heard_loudness(FEET_BARE_SNARE, BARE_FIRM);
  CHECK(fabs(bare_kick_heard - thump_heard) < 2 &&
        fabs(bare_snare_heard - thump_heard) < 2,
        "a firm bare kick and snare should be as loud as a thump (%.1f %.1f "
        "%.1fdB)", bare_kick_heard, bare_snare_heard, thump_heard);
  // The Hand Drums near enough the same: they're as the Bare Feet were.
  double hand_kick_heard = feet_heard_loudness(FEET_HAND_KICK, BARE_FIRM);
  CHECK(fabs(hand_kick_heard - thump_heard) < 3,
        "a firm hand drum kick should be as loud as a thump (%.1f %.1fdB)",
        hand_kick_heard, thump_heard);
  memset(bare_voices, 0, sizeof(bare_voices));
  printf("feet: gentle thump %.1fdB, tap %.1fdB, stomp %.1fdB RMS\n",
         20 * log10(thump), 20 * log10(tap), 20 * log10(stomp));
  memset(feet_voices, 0, sizeof(feet_voices));  // nothing left ringing
}

// The Brushes' stir, rendered: silence with the breath at rest, a soft stir
// blowing gently, and a louder one blowing harder, lifting off once the
// breath stops.  Held at `breath` for `settle` seconds, then measured for
// `seconds`: the loudness, and how far it wavers from 50ms to 50ms, as a
// fraction of it.
static double brush_stir(int breath, double settle, double seconds,
                         double* waver) {
  const double sr = 48000;
  float l[2400], r[2400];
  double windows[200];
  int n = 0;
  double sum = 0;
  atomic_store(&audio_breath_fx, BREATH_FX_BRUSH);
  atomic_store(&audio_breath, breath);
  for (int b = 0; b < (int)(settle * 20); b++) {
    memset(l, 0, sizeof(l));
    memset(r, 0, sizeof(r));
    play_breath_sides(l, r, NULL, NULL, 2400, sr);
  }
  for (; n < (int)(seconds * 20) && n < 200; n++) {
    memset(l, 0, sizeof(l));
    memset(r, 0, sizeof(r));
    play_breath_sides(l, r, NULL, NULL, 2400, sr);
    double w = 0;
    for (int i = 0; i < 2400; i++) w += (double)l[i] * l[i] + r[i] * r[i];
    windows[n] = sqrt(w / 4800);
    sum += w;
  }
  double rms = sqrt(sum / (n * 4800.0));
  if (waver) {
    double most = 0;
    for (int i = 0; i < n; i++) most = fmax(most, fabs(windows[i] - rms));
    *waver = most / rms;
  }
  return rms;
}

static void test_brush_swish() {
  int at_rest = BREATH_FLOOR;
  int gentle = BREATH_FLOOR + (int)(0.2 * (BREATH_FULL - BREATH_FLOOR));
  int hard = BREATH_FLOOR + (int)(0.72 * (BREATH_FULL - BREATH_FLOOR));
  double slow_waver, fast_waver;
  double still = brush_stir(at_rest, 0.5, 0.5, NULL);
  double slow = brush_stir(gentle, 0.5, 2.0, &slow_waver);
  double fast = brush_stir(hard, 0.5, 2.0, &fast_waver);
  double held = brush_stir(BREATH_FULL, 0.5, 1.0, NULL);
  double after = brush_stir(at_rest, 0.5, 0.5, NULL);
  CHECK(slow > 1e-4, "a gentle breath should stir: %.5f", slow);
  CHECK(still < slow * 0.01, "a breath at rest shouldn't stir: %.5f", still);
  CHECK(fast > slow * 1.5, "blowing harder should stir louder: %.5f vs "
        "%.5f", fast, slow);
  CHECK(slow_waver < 0.2 && fast_waver < 0.2,
        "a steady breath should stir steadily, not swell: %.2f, %.2f",
        slow_waver, fast_waver);
  CHECK(held > fast * 0.9, "past the slap it should keep stirring: %.5f",
        held);
  CHECK(after < 0.01 * fast, "it should lift off once the breath stops: "
        "%.5f", after);
  atomic_store(&audio_breath_fx, 0);
  atomic_store(&audio_breath, 0);
}

// The Tamb Shake, rendered off a clock of its own, `seconds` at `breath`
// after `settle`: how loud, and, if `pulse` isn't NULL, how strongly its
// loudness 5ms at a time pulses at 32nds and at six a beat, at 116 BPM.
static uint64_t tamb_clock = 1000000000ULL;
static double tamb_shake(int breath, double settle, double seconds,
                         double* pulse) {
  const double sr = 48000;
  float l[240], r[240];
  double windows[1000];
  int n = 0;
  double sum = 0;
  atomic_store(&audio_breath_fx, BREATH_FX_TAMB);
  atomic_store(&audio_breath, breath);
  for (int b = 0; b < (int)(settle * 200) + (int)(seconds * 200); b++) {
    memset(l, 0, sizeof(l));
    memset(r, 0, sizeof(r));
    audio_block_ns = tamb_clock;
    play_breath_sides(l, r, NULL, NULL, 240, sr);
    tamb_clock += 5000000;
    if (b < (int)(settle * 200) || n >= 1000) continue;
    double w = 0;
    for (int i = 0; i < 240; i++) w += (double)r[i] * r[i];  // the drums'
    windows[n++] = sqrt(w / 240);
    sum += w;
  }
  double rms = sqrt(sum / (n * 240.0));
  for (int k = 0; pulse && k < 2; k++) {
    double hz = 116.0 / 60 * (k ? 6 : 8), re = 0, im = 0;
    for (int i = 0; i < n; i++) {
      re += windows[i] * cos(2 * M_PI * hz * i * 0.005);
      im += windows[i] * sin(2 * M_PI * hz * i * 0.005);
    }
    pulse[k] = sqrt(re * re + im * im) / n;
  }
  return rms;
}

static void test_tamb_shake() {
  int at_rest = BREATH_FLOOR;
  int gentle = BREATH_FLOOR + (int)(0.25 * (BREATH_FULL - BREATH_FLOOR));
  int medium = BREATH_FLOOR + (int)(0.5 * (BREATH_FULL - BREATH_FLOOR));
  int hard = BREATH_FLOOR + (int)(0.9 * (BREATH_FULL - BREATH_FLOOR));
  double straight[2], jig[2];
  double still = tamb_shake(at_rest, 0.3, 0.5, NULL);
  double soft = tamb_shake(gentle, 0.3, 3.0, NULL);
  double mid = tamb_shake(medium, 0.3, 3.0, straight);
  double loud = tamb_shake(hard, 0.3, 3.0, NULL);
  atomic_store(&audio_jig, true);
  tamb_shake(medium, 0.3, 3.0, jig);
  atomic_store(&audio_jig, false);
  double after = tamb_shake(at_rest, 0.5, 0.5, NULL);
  CHECK(soft > 1e-5, "a gentle breath should shake it: %.6f", soft);
  CHECK(still < soft * 0.01, "a breath at rest shouldn't: %.6f", still);
  CHECK(mid > soft * 2 && loud > mid * 2, "blowing harder should shake it "
        "harder: %.6f, %.6f, %.6f", soft, mid, loud);
  CHECK(straight[0] > 2 * straight[1], "it should shake in 32nds: %.6f at "
        "32nds, %.6f at six a beat", straight[0], straight[1]);
  CHECK(jig[1] > 2 * jig[0], "it should shake six a beat in jig time: "
        "%.6f at 32nds, %.6f at six a beat", jig[0], jig[1]);
  CHECK(after < loud * 0.01, "it should stop with the breath: %.6f", after);
  atomic_store(&audio_breath_fx, 0);
  atomic_store(&audio_breath, 0);
}

// The Breath Gate's synthesized voices, rendered off a simulated clock: each
// sounds while you blow and is gone within a moment of stopping.
static double sim_ns = 1e9;
static float build_l[64], build_r[64];

static double render_builds(unsigned fx, int breath, double seconds) {
  const double sr = 48000;
  const int len = 64;
  breath_set(breath, fx);
  double sum = 0;
  long n = 0;
  int blocks = (int)(seconds * sr / len);
  for (int b = 0; b < blocks; b++) {
    audio_block_ns = (uint64_t)sim_ns;
    memset(build_l, 0, sizeof(build_l));
    memset(build_r, 0, sizeof(build_r));
    build_follow_breath(breath_blown(breath));
    play_breath_sides(build_l, build_r, NULL, NULL, len, sr);
    // On the drums' stem, as all the Breath Gate's sounds are.
    for (int i = 0; i < len; i++) {
      if (!isfinite(build_r[i])) return NAN;
      sum += build_r[i] * build_r[i];
      n++;
    }
    sim_ns += len * 1e9 / sr;
  }
  return n ? sqrt(sum / n) : 0;
}

static void test_build_voices() {
  const struct { unsigned fx; const char* name; } VOICES[] = {
    {BREATH_FX_RISER, "riser"},
  };
  for (int v = 0; v < 1; v++) {
    render_builds(VOICES[v].fx, 0, 0.1);
    double on = render_builds(VOICES[v].fx, 80, 0.5);
    CHECK(on > 0.005 && on < 1, "%s: %.4f while blowing", VOICES[v].name, on);
    render_builds(VOICES[v].fx, 0, 0.05);
    double off = render_builds(VOICES[v].fx, 0, 0.1);
    CHECK(off < 1e-4, "%s: %.5f after the breath stopped", VOICES[v].name,
          off);
  }
  render_builds(0, 0, 0.1);
  breath_set(0, 0);
}

// The Breath Gate's own sounds play on one channel, the left, and all on the
// talkbox instead with TB, so nothing should reach it unless asked.
//
// How loud the Breath Gate's own sounds are on the left, the right and the
// talkbox, with `talkbox` the endpoints with TB on.
static void render_sides(unsigned fx, unsigned talkbox, double seconds,
                         double* left, double* right, double* to_talkbox) {
  const double sr = 48000;
  const int len = 64;
  int breath = BREATH_FLOOR + (int)(0.6 * (BREATH_FULL - BREATH_FLOOR));
  breath_set(breath, fx);
  talkbox_set(talkbox);
  float tb_l[64], tb_r[64];
  double l2 = 0, r2 = 0, t2 = 0;
  long n = 0;
  for (int b = 0; b < (int)(seconds * sr / len); b++) {
    audio_block_ns = (uint64_t)sim_ns;
    memset(build_l, 0, sizeof(build_l));
    memset(build_r, 0, sizeof(build_r));
    memset(tb_l, 0, sizeof(tb_l));
    memset(tb_r, 0, sizeof(tb_r));
    build_follow_breath(breath_blown(breath));
    play_breath_sides(build_l, build_r, tb_l, tb_r, len, sr);
    for (int i = 0; i < len; i++) {
      l2 += build_l[i] * build_l[i];
      r2 += build_r[i] * build_r[i];
      t2 += tb_l[i] * tb_l[i] + tb_r[i] * tb_r[i];
      n++;
    }
    sim_ns += len * 1e9 / sr;
  }
  *left = sqrt(l2 / n);
  *right = sqrt(r2 / n);
  *to_talkbox = sqrt(t2 / n);
  talkbox_set(0);
}

// fluidsynth's channels, each to its bus, folded to mono: its stem, or with
// its endpoint's TB on, its side's talkbox bus.  The
// drum's kick, pitched kick and Grid Hat follow the drum, and the brushes
// the Breath Gate.
static void test_channels_follow_tb() {
  static float pairs[2 * SYNTH_CHANNELS][4];
  float* bufs[2 * SYNTH_CHANNELS];
  for (int i = 0; i < 2 * SYNTH_CHANNELS; i++) {
    bufs[i] = pairs[i];
    for (int k = 0; k < 4; k++) pairs[i][k] = i % 2 ? 0.25f : 0.5f;
  }
  const struct { int ch, ep; const char* name; } CHANNELS[] = {
    {ENDPOINT_FLEX, ENDPOINT_FLEX, "flex"},
    {ENDPOINT_FOOTBASS_2, ENDPOINT_FOOTBASS_2, "a foot bass"},
    {ENDPOINT_LOW, ENDPOINT_LOW, "the piano's low notes"},
    {voice_channel_base(ENDPOINT_DRONE_CHORD) + 1, ENDPOINT_DRONE_CHORD,
     "a drone's voice channel"},
    {CHANNEL_DRUM, ENDPOINT_DRUM, "the drum"},
    {CHANNEL_KICK, ENDPOINT_DRUM, "the kick"},
    {CHANNEL_PITCHED_KICK, ENDPOINT_DRUM, "the pitched kick"},
    {CHANNEL_HAT, ENDPOINT_DRUM, "the Grid Hat"},
  };
  // The stems at the global volume, and the talkbox's without it.
  float g = atomic_load(&main_synth_gain);
#define NEAR(x, want) (fabsf((x) - (want)) < 1e-6f)
  for (int i = 0; i < 8; i++) {
    bool right = CHANNELS[i].ep == ENDPOINT_DRUM;
    bool bass = CHANNELS[i].ep == ENDPOINT_FOOTBASS_2 ||
                CHANNELS[i].ep == ENDPOINT_LOW;
    int stem = right ? BUS_DRUMS : bass ? BUS_BASS : BUS_SYNTHS;
    for (int tb = 0; tb < 2; tb++) {
      float b[N_BUSES][4] = {{0}};
      float* buses[N_BUSES];
      for (int k = 0; k < N_BUSES; k++) buses[k] = b[k];
      talkbox_set(tb ? 1u << CHANNELS[i].ep : 0);
      mix_channel(buses, bufs, CHANNELS[i].ch, 4, NULL);
      int to = !tb ? stem : right ? BUS_TALKBOX_RIGHT : BUS_TALKBOX_LEFT;
      bool alone = true;
      for (int k = 0; k < N_BUSES; k++) {
        if (k != to && b[k][3] != 0) alone = false;
      }
      if (!tb) {
        CHECK(NEAR(b[to][3], 0.75f * g) && alone,
              "%s should be on the %s stem, alone", CHANNELS[i].name,
              right ? "drums'" : bass ? "bass's" : "synths'");
      } else {
        CHECK(b[to][3] == 0.75f && alone,
              "with TB, %s should be on the talkbox from the %s, alone",
              CHANNELS[i].name, right ? "right" : "left");
      }
    }
    // Another endpoint's TB leaves it be.
    float b[N_BUSES][4] = {{0}};
    float* buses[N_BUSES];
    for (int k = 0; k < N_BUSES; k++) buses[k] = b[k];
    talkbox_set(~(1u << CHANNELS[i].ep) & ((1u << N_ENDPOINTS) - 1));
    mix_channel(buses, bufs, CHANNELS[i].ch, 4, NULL);
    CHECK(NEAR(b[stem][3], 0.75f * g) && b[BUS_TALKBOX_LEFT][3] == 0 &&
          b[BUS_TALKBOX_RIGHT][3] == 0,
          "others' TB shouldn't move %s", CHANNELS[i].name);
  }
#undef NEAR
  talkbox_set(0);

  // On the Mac TB doesn't pan anything: the talkbox is its own output.
  full_reset();
  midi_tap = tap_midi;
  select_ep("R");
  n_tapped = 0;
  press("F2");
  CHECK(c->talkbox[ENDPOINT_FLEX], "F2 should put flex on the talkbox");
  for (int i = 0; i < n_tapped; i++) {
    CHECK(!(tapped[i].action == MIDI_CC && tapped[i].note == CC_PAN &&
            tapped[i].velocity != 0),
          "TB shouldn't pan flex right on the Mac");
  }
  midi_tap = NULL;
  full_reset();
}

// The Keyboard, on 7: the piano as a piano -- the P-85's grand, each note
// as hard as it's struck -- with E.Piano 2 a key away, the sustain pedal
// its, and a stem of its own.
static bool always(void) { return true; }

static void test_keyboard() {
  full_reset();
  CHECK(!c->on[ENDPOINT_KEYBOARD],
        "sharing an output, the Keyboard should be off after a full reset");
  keyboard_starts_on_hook = always;
  full_reset();
  keyboard_starts_on_hook = NULL;
  midi_tap = tap_midi;
  CHECK(c->on[ENDPOINT_KEYBOARD] && lit("7"),
        "with an output of its own, the Keyboard should be on after a full "
        "reset");
  press("7");
  CHECK(!c->on[ENDPOINT_KEYBOARD] && !lit("7"),
        "7 should switch the Keyboard off");
  press("7");
  CHECK(c->on[ENDPOINT_KEYBOARD] && lit("7"), "7 should switch the Keyboard on");
  CHECK(c->voices[ENDPOINT_KEYBOARD] == VOICE_P85_GPIANO2 &&
        c->vel[ENDPOINT_KEYBOARD],
        "the Keyboard should start on Grand Piano 2, with VEL: voice %d",
        c->voices[ENDPOINT_KEYBOARD]);
  n_tapped = 0;
  handle_piano(MIDI_ON, 72, 33);
  bool heard = false;
  for (int i = 0; i < n_tapped; i++) {
    if (tapped[i].action == MIDI_ON && tapped[i].channel == ENDPOINT_KEYBOARD &&
        tapped[i].note == 72 && tapped[i].velocity == 33) heard = true;
  }
  CHECK(heard, "a piano note should play on the Keyboard as hard as struck");
  handle_piano(MIDI_OFF, 72, 0);
  n_tapped = 0;
  handle_cc(CC_SUSTAIN, 127);
  CHECK(n_tapped == 1 && tapped[0].action == MIDI_CC &&
        tapped[0].note == CC_SUSTAIN && tapped[0].velocity == 127 &&
        tapped[0].channel == ENDPOINT_KEYBOARD,
        "the sustain pedal should be the Keyboard's");
  handle_cc(CC_SUSTAIN, 0);
  strike("7", true);
  press("N");
  CHECK(c->selected_endpoint == ENDPOINT_KEYBOARD &&
        c->voices[ENDPOINT_KEYBOARD] == VOICE_P85_EPIANO2,
        "shift-7 then N should put the Keyboard on E.Piano 2");
  // The voices that don't suit a piano aren't on it: their keys do nothing,
  // and draw dead.
  const char* cut[] = {"A", "S", "D", "G", "Z", "X", "V", "B"};
  for (int i = 0; i < 8; i++) {
    press(cut[i]);
    CHECK(c->voices[ENDPOINT_KEYBOARD] == VOICE_P85_EPIANO2 &&
          key_is_dead(key_for_cap(cut[i])),
          "%s should be empty on the Keyboard", cut[i]);
  }
  // The ones it keeps, with Drawbar and E. Piano turned down.
  const struct { const char* cap; int program, volume; } KEPT[] = {
    {"F", 16, 79}, {"H", 18, 54}, {"C", 4, 79},
    {"M", VOICE_P85_GPIANO2, 86}, {"N", VOICE_P85_EPIANO2, 86},
  };
  for (int i = 0; i < 5; i++) {
    n_tapped = 0;
    press(KEPT[i].cap);
    int volume = -1;
    for (int j = 0; j < n_tapped; j++) {
      if (tapped[j].action == MIDI_CC && tapped[j].note == CC_07 &&
          tapped[j].channel == ENDPOINT_KEYBOARD) {
        volume = tapped[j].velocity;
      }
    }
    CHECK(c->voices[ENDPOINT_KEYBOARD] == KEPT[i].program &&
          lit(KEPT[i].cap) && !key_is_dead(key_for_cap(KEPT[i].cap)) &&
          volume == KEPT[i].volume,
          "%s on the Keyboard should be voice %d at %d, not %d at %d",
          KEPT[i].cap, KEPT[i].program, KEPT[i].volume,
          c->voices[ENDPOINT_KEYBOARD], volume);
  }
  select_ep("U");
  CHECK(!key_is_dead(key_for_cap("A")), "Overlay should still have A");
  strike("7", true);
  press("7");
  n_tapped = 0;
  handle_piano(MIDI_ON, 72, 33);
  CHECK(count_tapped(MIDI_ON, 72, ENDPOINT_KEYBOARD) == 0,
        "switched off, the Keyboard shouldn't play");
  handle_piano(MIDI_OFF, 72, 0);
  CHECK(endpoint_stem(ENDPOINT_KEYBOARD) == BUS_KEYS &&
        stem_output(BUS_KEYS, 2) == 1 && stem_output(BUS_KEYS, 4) == 2 &&
        stem_output(BUS_KEYS, 8) == 4,
        "the Keyboard's stem: the right of two outputs, the mandolin's of "
        "four, its own of more");
  midi_tap = NULL;
  full_reset();
}

// The rig's modes: the drum on in all of them, on the DTX500's 61, which mode
// has the Keyboard on, and which jack is the mandolin's.
static void test_rig_modes() {
  bool (*had_keyboard)(void) = keyboard_starts_on_hook;
  keyboard_starts_on_hook = keys_own_output;
  atomic_store(&vsl_link_active, true);
  for (int mode = RIG_NONE; mode < N_RIG_MODES; mode++) {
    atomic_store(&rig_mode, mode);
    full_reset();
    CHECK(c->on[ENDPOINT_KEYBOARD] == (mode != RIG_F),
          "%s: the Keyboard should start %s", rig()->label,
          mode != RIG_F ? "on" : "off");
    CHECK(c->on[ENDPOINT_DRUM], "%s: the drum should start on",
          rig()->label);
    CHECK(c->drum_voice == KIT_DTX_61,
          "%s: the drum started on kit %d", rig()->label, c->drum_voice);
    CHECK(rig()->mando_input == (mode == RIG_D ? 2 : mode == RIG_G ? -1 : 1),
          "%s: the mandolin's on input %d", rig()->label,
          rig()->mando_input + 1);
    CHECK(vsl_link_no_inputs() == (mode == RIG_G),
          "%s: %s", rig()->label, mode == RIG_G
            ? "the laptop's microphone should be left alone"
            : "there should be a microphone");
    for (int i = 0; mode == RIG_G && i < 8; i++) {
      CHECK(!rig()->ins[i], "%s: the Mac has no input %d", rig()->label,
            i + 1);
    }
    CHECK(mode == RIG_NONE || mode == RIG_G ||
          (strcmp(rig()->ins[rig()->mando_input], "mandolin") == 0 &&
           strcmp(rig()->ins[0], "microphone") == 0),
          "%s: the menu has something else on jammer's inputs", rig()->label);
    CHECK(mode == RIG_NONE || (rig()->label[0] == 'A' + mode - RIG_A &&
                               rig()->label[1] == ':'),
          "%s: the label should start with its letter", rig()->label);
    CHECK(mode == RIG_NONE || vsl_link_is_device(rig()->device),
          "%s: %s isn't an interface VSL Mixer has", rig()->label,
          rig()->device ? rig()->device : "nothing");
  }
  // Moving between modes, with no reset, leaves the drum be.
  for (int on = 0; on < 2; on++) {
    c->on[ENDPOINT_DRUM] = on;
    atomic_store(&rig_mode, RIG_D);
    start_rig_endpoints();
    CHECK(c->on[ENDPOINT_DRUM] == on && c->on[ENDPOINT_KEYBOARD],
          "going to D should switch only the Keyboard on");
    atomic_store(&rig_mode, RIG_F);
    start_rig_endpoints();
    CHECK(c->on[ENDPOINT_DRUM] == on && !c->on[ENDPOINT_KEYBOARD],
          "going from D to F should switch only the Keyboard off");
  }
  CHECK(!vsl_link_is_device(RIG_HEADPHONES),
        "headphones are only VSL Mixer's in G");
  atomic_store(&rig_mode, RIG_G);
  CHECK(!vsl_link_is_device("MacBook Pro Speakers") &&
        !vsl_link_is_device("Scarlett 2i2 USB"),
        "only the 1818, the M4 and, in G, headphones are VSL Mixer's");
  atomic_store(&rig_mode, RIG_NONE);
  atomic_store(&vsl_link_active, false);
  keyboard_starts_on_hook = had_keyboard;
  full_reset();
}

static void test_breath_sounds_follow_tb() {
  const struct { unsigned fx; const char* name; } VOICES[] = {
    {BREATH_FX_GUIRO, "guiro"}, {BREATH_FX_WASHBOARD, "washboard"},
    {BREATH_FX_GUIRA, "guira"}, {BREATH_FX_RISER, "riser"},
    {BREATH_FX_BRUSH, "brushes"}, {BREATH_FX_TAMB, "tamb shake"},
  };
  for (int v = 0; v < 6; v++) {
    // All of it is percussion: the drums', on their stem.
    bool perc = true;
    double l, r, t;
    render_sides(VOICES[v].fx, 0, 0.5, &l, &r, &t);
    if (perc) { double swap = l; l = r; r = swap; }
    CHECK(l > 1e-5 && r == 0 && t == 0,
          "%s should be on the %s stem alone: %.6f, %.6f, %.6f",
          VOICES[v].name, perc ? "drums'" : "synths'", l, r, t);
    render_sides(0, 0, 0.5, &l, &r, &t);  // let it stop
    render_sides(VOICES[v].fx, 1u << ENDPOINT_BREATH, 0.5, &l, &r, &t);
    CHECK(t > 1e-5 && l == 0 && r == 0, "with TB, %s should be on the "
          "talkbox alone: %.6f, %.6f, %.6f", VOICES[v].name, l, r, t);
    // Not the drum's TB, which isn't the Breath Gate's.
    render_sides(0, 0, 0.5, &l, &r, &t);
    render_sides(VOICES[v].fx, 1u << ENDPOINT_DRUM, 0.5, &l, &r, &t);
    CHECK((perc ? r : l) > 1e-5 && t == 0,
          "the drum's TB moved %s: %.6f, %.6f, %.6f", VOICES[v].name, l, r,
          t);
    render_sides(0, 0, 0.5, &l, &r, &t);
  }
  breath_set(0, 0);

  // And TB on the Breath Gate is what says so.
  full_reset();
  talkbox_hook = record_talkbox;
  press("`");
  CHECK(!(told_talkbox & (1u << ENDPOINT_BREATH)),
        "the Breath Gate should start off the talkbox");
  press("F2");
  CHECK(told_talkbox == 1u << ENDPOINT_BREATH,
        "TB should send the Breath Gate, alone, to the talkbox");
  press("F2");
  CHECK(told_talkbox == 0, "TB again should bring it back");
  talkbox_hook = NULL;
  breath_hook = record_breath;
  // And its -/+ are what say how loud they are.
  breath_gain_hook = record_breath_gain;
  press("=");
  CHECK(told_breath_gain > 1, "+ should make the Breath Gate's own louder");
  press("-");
  press("-");
  CHECK(told_breath_gain < 1, "- should make the Breath Gate's own quieter");
  breath_gain_hook = NULL;
  breath_hook = NULL;
  full_reset();
}

// The vocoder: the chord, shaped by the microphone, and nothing when the
// microphone is quiet.
static void test_vocoder() {
  vocoder_prepare(&vocoder, 48000);
  double hz[VOCODER_VOICES], weight[VOCODER_VOICES];
  int n = vocoder_chord(hz, weight);
  CHECK(n >= 2 * VOCODER_OCTAVES, "the vocoder's chord has %d notes", n);

  // Shepard: a higher chord leans on its lower octaves, so where the weight
  // sits in pitch doesn't follow the chord up.
  double centre[2];
  for (int k = 0; k < 2; k++) {
    atomic_store(&audio_chord_root, k == 0 ? 24 : 35);  // C, then B
    int m = vocoder_chord(hz, weight);
    double sum = 0, total = 0;
    for (int i = 0; i < m; i++) {
      sum += weight[i] * log2(hz[i]);
      total += weight[i];
    }
    CHECK(fabs(total - 1) < 1e-9, "the vocoder's weights sum to %f", total);
    centre[k] = sum;
  }
  CHECK(fabs(centre[1] - centre[0]) < 0.15,
        "C to B moved the vocoder's register %.2f octaves",
        centre[1] - centre[0]);
  atomic_store(&audio_chord_root, 26);
  n = vocoder_chord(hz, weight);
  double quiet = 0, loud = 0;
  for (int i = 0; i < 48000; i++) {
    float out = vocoder_process(&vocoder, 0, hz, weight, n, 1);
    if (i > 24000) quiet += out * out;
  }
  // A held note, which shouldn't be taken for the room however long it goes.
  for (int i = 0; i < 48000 * 4; i++) {
    float in = (float)(0.1 * sin(2 * M_PI * 440 * i / 48000.0));
    float out = vocoder_process(&vocoder, in, hz, weight, n, 1);
    CHECK(isfinite(out), "the vocoder blew up");
    if (i > 48000 * 3) loud += out * out;
  }
  CHECK(quiet == 0, "the vocoder made a sound from silence");
  CHECK(sqrt(loud / 48000) > 0.01,
        "the vocoder was too quiet four seconds into a note: %.4f",
        sqrt(loud / 48000));
}

// The drum's defaults and its kit's reach: VEL on, on the right, the Grid
// Hat playing the kit's own hat, or with no kit the Standard set's, and the
// Mac turning the kit up the harder it's blown with BREATH HARD.
static double told_kit_gain = 1;
static void record_kit_gain(double gain) {
  told_kit_gain = gain;
}

static void test_drum_kit_reach() {
  full_reset();
  midi_tap = tap_midi;
  breath_hook = record_breath;
  kit_gain_hook = record_kit_gain;
  update_breath_fx();
  CHECK(c->vel[ENDPOINT_DRUM], "the drum should start with VEL on");
  talkbox_hook = record_talkbox;
  update_breath_fx();
  CHECK(!c->talkbox[ENDPOINT_DRUM] && told_talkbox == 0,
        "the drum, and the Feet, should start off the talkbox");
  CHECK(endpoint_home_right(ENDPOINT_DRUM), "the drum should be on the right");
  select_ep("tab");
  press("F2");
  CHECK(c->talkbox[ENDPOINT_DRUM] && told_talkbox == 1u << ENDPOINT_DRUM &&
        endpoint_home_right(ENDPOINT_DRUM),
        "TB should send the drum to the talkbox, from its own side");
  // And the Feet with it, onto the talkbox's bus for the right.
  {
    static float l[480], r[480], tb_l[480], tb_r[480];
    talkbox_set(told_talkbox);
    memset(feet_voices, 0, sizeof(feet_voices));
    feet_hit(FEET_THUMP, 0.5, 1, false);
    double main_sum = 0, tb_sum = 0;
    for (int b = 0; b < 10; b++) {
      memset(l, 0, sizeof(l));
      memset(r, 0, sizeof(r));
      memset(tb_l, 0, sizeof(tb_l));
      memset(tb_r, 0, sizeof(tb_r));
      play_breath_sides(l, r, tb_l, tb_r, 480, 48000);
      for (int i = 0; i < 480; i++) {
        main_sum += fabsf(l[i]) + fabsf(r[i]) + fabsf(tb_l[i]);
        tb_sum += fabsf(tb_r[i]);
      }
    }
    CHECK(main_sum == 0 && tb_sum > 0,
          "with the drum's TB, the Feet should be on the talkbox: %f, %f",
          main_sum, tb_sum);
    talkbox_set(0);
  }
  press("F2");
  CHECK(!c->talkbox[ENDPOINT_DRUM] && told_talkbox == 0,
        "TB again should bring the drum back");
  talkbox_hook = NULL;

  // The Grid Hat on the kit's hat: the Ride kit's is its ride.
  select_drum_kit(KIT_RIDE);
  press("H");
  handle_cc(CC_BREATH, 60);
  n_tapped = 0;
  hat_for(300);
  int ride = 0, other = 0;
  for (int i = 0; i < n_tapped; i++) {
    if (tapped[i].action != MIDI_ON || tapped[i].channel != CHANNEL_HAT) {
      continue;
    }
    if (tapped[i].note == MIDI_DRUM_OUT_RIDE) ride++; else other++;
  }
  CHECK(ride > 0 && other == 0,
        "the Grid Hat should play the kit's hat (%d ride, %d other)", ride,
        other);
  // Over the Feet and the Stompy Feet, the Feet's hat: a toe's tap.  Over
  // the Bare Feet, theirs.
  feet_hook = feet_record;
  const int hat_kits[3] = {KIT_FEET, KIT_STOMPY_FEET, KIT_BARE_FEET};
  const int hat_kinds[3] = {FEET_TAP, FEET_TAP, FEET_BARE_HIHAT};
  const char* hat_kit_names[3] = {"Feet", "Stompy Feet", "Bare Feet"};
  for (int k = 0; k < 3; k++) {
    select_drum_kit(hat_kits[k]);
    n_tapped = 0;
    n_feet_heard = 0;
    hat_for(300);
    bool taps = n_feet_heard > 0;
    for (int i = 0; i < n_feet_heard; i++) {
      if (feet_heard[i].kind != hat_kinds[k]) taps = false;
    }
    CHECK(taps && hat_taps(0, 127) == 0,
          "over the %s the Grid Hat should be their taps (%d taps, %d hats)",
          hat_kit_names[k], n_feet_heard, hat_taps(0, 127));
  }
  feet_hook = NULL;
  // With no kit, just the Grid Hat, on the Standard set's closed hat, and
  // the pedals silent.
  select_drum_kit(KIT_DTX_61);
  press("A");
  CHECK(c->drum_voice == KIT_NONE, "A on 61 should switch the kit off");
  n_tapped = 0;
  hat_for(300);
  CHECK(hat_taps(0, 127) > 0, "with no kit the Grid Hat should still play");
  handle_feet(MIDI_ON, MIDI_DRUM_IN_KICK, 100);
  handle_feet(MIDI_ON, MIDI_DRUM_IN_SNARE, 100);
  CHECK(count_tapped(MIDI_ON, -1, CHANNEL_DRUM) +
        count_tapped(MIDI_ON, -1, CHANNEL_KICK) == 0,
        "with no kit the pedals should play nothing");
  CHECK(told_kit_gain == 1, "with no kit there's nothing to turn up");

  // BREATH HARD turns the kit up on the Mac, blowing; not without it.
  select_drum_kit(KIT_RIM);
  handle_cc(CC_BREATH, BREATH_FULL);
  CHECK(told_kit_gain > 1.8, "blowing should turn the kit up (%.2f)",
        told_kit_gain);
  press("M");
  CHECK(told_kit_gain == 1, "without BREATH HARD it shouldn't (%.2f)",
        told_kit_gain);
  press("M");
  handle_cc(CC_BREATH, 0);
  CHECK(told_kit_gain == 1, "at rest the kit's as it was (%.2f)",
        told_kit_gain);

  kit_gain_hook = NULL;
  breath_hook = NULL;
  midi_tap = NULL;
  full_reset();
}

// Shift and a voice's key adds it to the ones that are on, each on a layer of
// channels of its own, and takes it off again.
static void test_extra_voices() {
  full_reset();
  CHECK(c->selected_endpoint == ENDPOINT_DRUM && lit("A") &&
        c->drum_voice == KIT_DTX_61 && c->on[ENDPOINT_DRUM],
        "a reset should leave the drum on, selected, and on 61");

  midi_tap = tap_midi;
  int over = layer_channel(ENDPOINT_OVERLAY, 1);
  strike("U", false);
  strike("N", false);
  handle_piano(MIDI_ON, 60, 64);
  n_tapped = 0;
  strike("M", true);
  CHECK(lit("N") && lit("M") && !lit("H"), "both P-85 voices should be lit");
  CHECK(count_tapped(MIDI_CC, 123, -1) == 0,
        "adding a voice shouldn't cut off what's sounding");
  handle_piano(MIDI_ON, 64, 64);
  CHECK(count_tapped(MIDI_ON, 64, ENDPOINT_OVERLAY) == 1 &&
        count_tapped(MIDI_ON, 64, over) == 1, "a note should play in both");
  handle_piano(MIDI_OFF, 64, 0);
  CHECK(count_tapped(MIDI_OFF, 64, ENDPOINT_OVERLAY) == 1 &&
        count_tapped(MIDI_OFF, 64, over) == 1, "and stop in both");
  // VOL is both's.
  n_tapped = 0;
  strike("-", false);
  CHECK(count_tapped(MIDI_CC, CC_07, ENDPOINT_OVERLAY) == 2 &&
        count_tapped(MIDI_CC, CC_07, over) == 2, "VOL should reach both");
  // An organ's an octave up, whatever it's with.
  strike("H", true);
  n_tapped = 0;
  handle_piano(MIDI_ON, 65, 64);
  CHECK(count_tapped(MIDI_ON, 65, ENDPOINT_OVERLAY) == 1 &&
        count_tapped(MIDI_ON, 65, over) == 1 &&
        count_tapped(MIDI_ON, 77, layer_channel(ENDPOINT_OVERLAY, 2)) == 1,
        "Rock Organ should be an octave over the other two");
  // Four at most, and then no more.
  strike("C", true);
  strike("Z", true);
  CHECK(lit("C") && !lit("Z") && lit("N"), "a fifth voice shouldn't go on");
  // Shift again takes one off: an added one, then the first.
  strike("C", true);
  strike("H", true);
  CHECK(lit("N") && lit("M") && !lit("H") && !lit("C"),
        "shift on lit voices should take them off");
  strike("N", true);
  CHECK(c->voices[ENDPOINT_OVERLAY] == VOICE_P85_GPIANO2 && !lit("N") &&
        lit("M"), "taking the first off should leave the other");
  strike("M", true);
  CHECK(lit("M"), "the last voice should stay");
  // Without shift it's that voice alone, and F1 puts back just the first.
  strike("N", true);
  strike("N", false);
  CHECK(lit("N") && !lit("M"), "without shift a voice should replace both");
  strike("M", true);
  strike("F1", false);
  CHECK(lit("H") && !lit("M") && !lit("N"), "F1 should take extras off");
  strike("U", false);  // which F1 switched off
  n_tapped = 0;
  handle_piano(MIDI_ON, 60, 64);
  CHECK(count_tapped(MIDI_ON, 72, -1) == 1, "and leave one voice playing");

  // Acoustic Bass is softer on its high notes, and only it is.
  strike("W", false);
  strike("D", true);
  c->vel[ENDPOINT_FOOTBASS] = false;
  n_tapped = 0;
  arpeggiate_endpoint(ENDPOINT_FOOTBASS, 72 / 2 - 1, now(), false);
  for (int s = 0; s < N_SUBBEATS && !count_tapped(MIDI_ON, -1, -1); s++) {
    if (upbeat(s)) arpeggiate_endpoint(ENDPOINT_FOOTBASS, s, now(), false);
  }
  int plain_vel = -1, acoustic_vel = -1;
  for (int i = 0; i < n_tapped; i++) {
    if (tapped[i].action != MIDI_ON) continue;
    if (tapped[i].channel == ENDPOINT_FOOTBASS) plain_vel = tapped[i].velocity;
    if (tapped[i].channel == layer_channel(ENDPOINT_FOOTBASS, 1)) {
      acoustic_vel = tapped[i].velocity;
    }
  }
  CHECK(plain_vel == 90 && acoustic_vel == 70,
        "high notes should be 90 on SynBass and 70 on Acoustic Bass, not "
        "%d and %d", plain_vel, acoustic_vel);

  // A held note is struck in the new voice at once; voice led too, on that
  // voice's own voice channels.
  strike("O", false);
  n_tapped = 0;
  strike("C", true);
  CHECK(count_tapped(MIDI_ON, -1, ENDPOINT_DRONE_CHORD) > 0 &&
        count_tapped(MIDI_ON, -1, ENDPOINT_DRONE_CHORD) ==
        count_tapped(MIDI_ON, -1, layer_channel(ENDPOINT_DRONE_CHORD, 1)),
        "a drone should strike its chord in both voices");
  n_tapped = 0;
  strike("del", false);
  int led = voice_channel_base(ENDPOINT_DRONE_CHORD);
  CHECK(count_tapped(MIDI_ON, -1, led) == 1 &&
        count_tapped(MIDI_ON, -1, layer_channel(led, 1)) == 1,
        "voice led, both voices should play each note");
  midi_tap = NULL;
  full_reset();
}

// And the drum's kits, a DTX500 kit and the Feet together most of all.
static void test_extra_kits() {
  feet_hook = feet_record;
  full_reset();
  midi_tap = tap_midi;
  strike("S", true);
  CHECK(lit("A") && lit("S") && !lit("D"), "61 and the Feet should both be on");
  CHECK(!key_is_dead(key_for_cap("K")),
        "with the Feet on, the pattern's keys should be live");
  static const int PEDALS[] = {MIDI_DRUM_IN_KICK, MIDI_DRUM_IN_CRASH,
                               MIDI_DRUM_IN_SNARE, MIDI_DRUM_IN_HIHAT};
  for (int p = 0; p < 4; p++) {
    n_tapped = 0;
    n_feet_heard = 0;
    dtx_ride_ns = 0;
    auto_hat_ns = 0;
    handle_feet(MIDI_ON, PEDALS[p], 100);
    CHECK(count_tapped(MIDI_ON, -1, CHANNEL_DRUM) +
          count_tapped(MIDI_ON, -1, CHANNEL_KICK) == 1 && n_feet_heard > 0,
          "pedal %d should play in both kits", PEDALS[p]);
  }
  // A hat pedal just after the Feet's own tap is that tap, but 61 has no
  // pattern for it to be, and plays it.
  n_tapped = 0;
  n_feet_heard = 0;
  auto_hat_ns = now();
  handle_feet(MIDI_ON, MIDI_DRUM_IN_HIHAT, 100);
  CHECK(n_feet_heard == 0 && count_tapped(MIDI_ON, -1, CHANNEL_DRUM) == 1,
        "a late hat should be 61's and not the Feet's");
  auto_hat_ns = 0;

  // A second of the DTX500's, on channels of its own.
  strike("F", true);
  n_tapped = 0;
  handle_feet(MIDI_ON, MIDI_DRUM_IN_KICK, 100);
  CHECK(lit("F") && count_tapped(MIDI_ON, -1, CHANNEL_KICK) == 1 &&
        count_tapped(MIDI_ON, -1, layer_channel(CHANNEL_KICK, 2)) == 1,
        "61 and 62 should both play their kicks");
  // Both Feet: both kicks, and the taps once.
  strike("D", true);
  n_feet_heard = 0;
  handle_feet(MIDI_ON, MIDI_DRUM_IN_KICK, 100);
  CHECK(n_feet_heard == 2 && feet_heard[0].kind != feet_heard[1].kind,
        "both Feet should be a thump and a board");
  n_feet_heard = 0;
  handle_feet(MIDI_ON, MIDI_DRUM_IN_HIHAT, 100);
  CHECK(n_feet_heard == 1, "and one tap");

  // Off again, the first of them too, and the rest carry on.
  strike("D", true);
  strike("F", true);
  strike("A", true);
  CHECK(c->drum_voice == KIT_FEET && lit("S") && !lit("A") && !lit("F") &&
        !lit("D"), "that should leave the Feet");
  strike("A", true);
  strike("A", false);
  CHECK(lit("A") && !lit("S"), "A without shift should be 61 alone");
  strike("A", true);
  CHECK(c->drum_voice == KIT_NONE && !lit("A"), "and with it, nothing");
  strike("S", true);
  CHECK(lit("S") && !lit("A"), "adding to nothing should be just that");
  feet_hook = NULL;
  midi_tap = NULL;
  full_reset();
}

// What an extra voice sounds like, through the real synth and mix: on the
// same stem as the first, as loud as it is alone, and off it with TB.
static double keys_power(int bus, bool* elsewhere) {
  static float store[N_BUSES][SYNTH_CHUNK_FRAMES];
  float* buses[N_BUSES];
  double sum = 0;
  *elsewhere = false;
  for (int block = 0; block < 20; block++) {
    for (int b = 0; b < N_BUSES; b++) buses[b] = store[b];
    memset(store, 0, sizeof(store));
    render_synth_channels(fl_synth, SYNTH_CHUNK_FRAMES, 0, NULL, buses,
                          synth_sample_rate);
    for (int b = 0; b < N_BUSES; b++) {
      for (int i = 0; i < SYNTH_CHUNK_FRAMES; i++) {
        if (b == bus) sum += store[b][i] * store[b][i];
        else if (fabsf(store[b][i]) > 1e-6) *elsewhere = true;
      }
    }
  }
  return sum;
}

// The velocity a piano key struck this hard sounds at on an endpoint, or 0 if
// it doesn't.
static int piano_sounds_at(int endpoint, int note, int struck) {
  n_tapped = 0;
  handle_piano(MIDI_ON, note, struck);
  int velocity = 0;
  for (int i = 0; i < n_tapped; i++) {
    if (tapped[i].action == MIDI_ON && tapped[i].channel == endpoint) {
      velocity = tapped[i].velocity;
    }
  }
  handle_piano(MIDI_OFF, note, 0);
  CHECK(count_tapped(MIDI_OFF, -1, endpoint) == 1,
        "a note off should go through, whether or not the note sounded");
  return velocity;
}

// The same for a foot bass or the arp's downbeat, by the last kick.
static int feet_sound_at(int endpoint, int kick) {
  last_fb_vel = kick;
  n_tapped = 0;
  arpeggiate_endpoint(endpoint, 0, now(), false);
  for (int i = 0; i < n_tapped; i++) {
    if (tapped[i].action == MIDI_ON && tapped[i].channel == endpoint) {
      return tapped[i].velocity;
    }
  }
  return 0;
}

// DIG IN, on 6: the selected endpoint is silent played softly, fades in from
// DIG_IN_FROM and is all there by DIG_IN_FULL.
static void test_dig_in() {
  full_reset();
  midi_tap = tap_midi;
  int was_fb_vel = last_fb_vel;

  CHECK(key_is_dead(key_for_cap("6")), "DIG IN should be dead on the drum");
  strike("Q", true);
  CHECK(key_is_dead(key_for_cap("6")), "DIG IN should be dead on the jaw harp");
  strike("O", true);
  CHECK(key_is_dead(key_for_cap("6")), "DIG IN should be dead on a drone");

  strike("U", false);
  CHECK(!key_is_dead(key_for_cap("6")) && !lit("6"),
        "DIG IN should be live on Overlay, and off");
  CHECK(piano_sounds_at(ENDPOINT_OVERLAY, 60, 20) == 75,
        "without DIG IN a soft note should sound as usual");
  strike("6", false);
  CHECK(lit("6"), "6 should switch DIG IN on");
  CHECK(piano_sounds_at(ENDPOINT_OVERLAY, 60, 1) == 0 &&
        piano_sounds_at(ENDPOINT_OVERLAY, 60, 80) == 0,
        "up to 80 there should be nothing");
  int last = 0;
  for (int v = 81; v <= 96; v++) {
    int at = piano_sounds_at(ENDPOINT_OVERLAY, 60, v);
    CHECK(at > last && at <= 75, "struck at %d it's at %d, after %d", v, at,
          last);
    last = at;
  }
  CHECK(last == 75 && piano_sounds_at(ENDPOINT_OVERLAY, 60, 127) == 75,
        "from 96 up it should be all there");
  CHECK(piano_sounds_at(ENDPOINT_OVERLAY, 60, 88) == 38,
        "halfway should be half the velocity");
  strike(".", false);
  CHECK(piano_sounds_at(ENDPOINT_OVERLAY, 60, 88) == 44 &&
        piano_sounds_at(ENDPOINT_OVERLAY, 60, 110) == 110,
        "with VEL it should be scaled from how hard it's struck");

  // Only the endpoint it's set on.
  strike("Y", false);
  CHECK(!lit("6") && piano_sounds_at(ENDPOINT_HI, 60, 20) == 75,
        "DIG IN on Overlay shouldn't touch Upper");
  strike("R", false);
  strike("6", false);
  CHECK(piano_sounds_at(ENDPOINT_FLEX, 60, 80) == 0 &&
        piano_sounds_at(ENDPOINT_FLEX, 60, 96) == 127,
        "DIG IN should work on Flex");

  // Switched on under a held note, it still lets go of it.
  strike("Y", true);
  handle_piano(MIDI_ON, 60, 20);
  strike("6", false);
  n_tapped = 0;
  handle_piano(MIDI_OFF, 60, 0);
  CHECK(count_tapped(MIDI_OFF, -1, ENDPOINT_HI) == 1,
        "DIG IN shouldn't leave a held note stuck");

  // The foot bass, by the pedals' own range.
  strike("W", false);
  c->shorter[ENDPOINT_FOOTBASS] = false;
  CHECK(feet_sound_at(ENDPOINT_FOOTBASS, 20) == 90,
        "without DIG IN the foot bass should be at 90");
  strike("6", false);
  CHECK(feet_sound_at(ENDPOINT_FOOTBASS, 50) == 0 &&
        c->current_note[ENDPOINT_FOOTBASS] == -1,
        "a soft kick should leave the foot bass silent");
  int half = feet_sound_at(ENDPOINT_FOOTBASS, 55);
  CHECK(half > 0 && half < 90, "a middling kick should be partway, not %d",
        half);
  CHECK(feet_sound_at(ENDPOINT_FOOTBASS, 61) == 90,
        "a firm kick should have all of the foot bass");
  n_tapped = 0;
  feet_sound_at(ENDPOINT_FOOTBASS, 20);
  CHECK(count_tapped(MIDI_OFF, -1, ENDPOINT_FOOTBASS) > 0 &&
        c->current_note[ENDPOINT_FOOTBASS] == -1 &&
        count_tapped(MIDI_ON, -1, ENDPOINT_FOOTBASS) == 0,
        "a soft kick after a firm one should end its note");

  strike("F1", false);
  CHECK(!c->dig_in[ENDPOINT_FOOTBASS], "F1 should switch DIG IN off");
  strike("esc", false);
  CHECK(!c->dig_in[ENDPOINT_OVERLAY], "a reset should switch DIG IN off");
  last_fb_vel = was_fb_vel;
  midi_tap = NULL;
  full_reset();
}

// And that fluidsynth makes a trim that many dB, on a layer's channels and
// only on them.
static void test_kit_trim_in_the_mix() {
  if (access("FluidR3_GM.sf2", R_OK) != 0) {
    printf("no soundfont here, skipping the kits' trim\n");
    return;
  }
  create_synth("FluidR3_GM.sf2");
  full_reset();
  const int plain[] = {CHANNEL_DRUM, CHANNEL_KICK, CHANNEL_HAT};
  for (int layer = 0; layer < 2; layer++) {
    for (int p = 0; p < 3; p++) {
      double power[3];
      bool elsewhere;
      for (int trimmed = 0; trimmed < 3; trimmed++) {
        // As it was, trimmed, and with the other layer trimmed instead.
        int up = trimmed == 2 ? !layer : layer;
        kit_trim_set(layer_channel(CHANNEL_DRUM, up), trimmed ? -7 : 0);
        fluid_synth_noteon(fl_synth, layer_channel(plain[p], layer),
                           MIDI_DRUM_OUT_RIM, 100);
        power[trimmed] = keys_power(BUS_DRUMS, &elsewhere);
        fluid_synth_all_sounds_off(fl_synth, -1);
        keys_power(BUS_DRUMS, &elsewhere);
        kit_trim_set(layer_channel(CHANNEL_DRUM, up), 0);
      }
      double db = 10 * log10(power[1] / power[0]);
      double other = 10 * log10(power[2] / power[0]);
      CHECK(power[0] > 0 && fabs(db + 7) < 0.3 && fabs(other) < 0.3,
            "a 7dB trim on layer %d's channel %d should be -7dB and the "
            "other layer's nothing, not %.2f and %.2f", layer, plain[p], db,
            other);
    }
  }
  stop_synth();
  full_reset();
}

// The last note struck on the jaw harp since n_tapped was reset, and whether
// it was said to be tongued; -1 for none.
static int jaw_struck(int* velocity, bool* tongued) {
  int note = -1;
  bool said = false;
  for (int i = 0; i < n_tapped; i++) {
    if (tapped[i].channel != ENDPOINT_JAWHARP) continue;
    if (tapped[i].action == MIDI_CC && tapped[i].note == CC_TONGUED) {
      said = tapped[i].velocity >= 64;
    }
    if (tapped[i].action == MIDI_ON) {
      note = tapped[i].note;
      *velocity = tapped[i].velocity;
      *tongued = said;
    }
  }
  return note;
}

// The Blown voices: held whatever the breath, slurred or tongued by the keys.
static void test_jawharp_blown() {
  full_reset();
  midi_tap = tap_midi;
  bool was_heard = breath_heard;
  int was_breath = breath;
  breath_heard = false;
  breath = 0;
  select_ep("Q");
  press("X");
  CHECK(endpoint_level(ENDPOINT_JAWHARP) == 0,
        "a Blown voice should be silent before there's been any breath");
  int velocity = 0;
  bool tongued = false;
  n_tapped = 0;
  press("Q");
  CHECK(jaw_struck(&velocity, &tongued) >= 24 && !tongued,
        "its note should be there with no breath");
  n_tapped = 0;
  handle_piano(MIDI_ON, 36, 110);
  CHECK(jaw_struck(&velocity, &tongued) == 24 && velocity == 110 && tongued,
        "a bass key alone should be tongued, as hard as it's struck");
  n_tapped = 0;
  handle_piano(MIDI_ON, 41, 70);
  CHECK(jaw_struck(&velocity, &tongued) == 29 && velocity == 70 && !tongued,
        "and with another down, slurred");
  n_tapped = 0;
  handle_piano(MIDI_OFF, 41, 99);
  CHECK(jaw_struck(&velocity, &tongued) == 24 &&
        velocity == BLOWN_VELOCITY && !tongued,
        "letting go back to one still held should slur too, with no accent");
  n_tapped = 0;
  handle_piano(MIDI_OFF, 36, 0);
  CHECK(current_note[ENDPOINT_JAWHARP] == 24 &&
        count_tapped(MIDI_CC, 123, ENDPOINT_JAWHARP) == 0,
        "letting every key go should leave the note");
  handle_piano(MIDI_ON, 36, 80);
  CHECK(jaw_struck(&velocity, &tongued) == 24 && tongued,
        "the same note again should be tongued");
  handle_piano(MIDI_OFF, 36, 0);
  // The breath, up and back to nothing, only blows it, and everything else
  // still has it.
  n_tapped = 0;
  handle_cc(CC_BREATH, 90);
  CHECK(breath == 90 && count_tapped(MIDI_CC, CC_11, ENDPOINT_JAWHARP) > 0,
        "the breath should blow it, and still be everyone's");
  handle_cc(CC_BREATH, 0);
  CHECK(count_tapped(MIDI_ON, -1, ENDPOINT_JAWHARP) == 0 &&
        count_tapped(MIDI_CC, 123, ENDPOINT_JAWHARP) == 0,
        "the breath shouldn't strike it or let it go");
  // The others are as they were.
  press("N");
  handle_cc(CC_BREATH, 90);
  n_tapped = 0;
  handle_cc(CC_BREATH, 0);
  CHECK(count_tapped(MIDI_CC, 123, ENDPOINT_JAWHARP) > 0,
        "the other Tuba should stop with the breath");
  breath_heard = was_heard;
  breath = was_breath;
  midi_tap = NULL;
  full_reset();
}

// Whether sounding the jaw harp's note `to` after `from` leaves a gap, by
// the quietest 16ms of it, over the loudest.
static double jaw_quietest(int from, int to, bool tongued, int split) {
  static float out[SYNTH_CHUNK_FRAMES * 4];
  int ch = ENDPOINT_JAWHARP;
  send_midi(MIDI_CC, 123, 0, ch);
  for (int i = 0; i < 20; i++) render_wind_channels(out, 1024, 44100);
  psend_midi(MIDI_ON, from, 64, ch);
  for (int i = 0; i < 40; i++) render_wind_channels(out, 1024, 44100);
  memset(out, 0, sizeof(out));
  send_midi(MIDI_CC, CC_TONGUED, tongued ? 127 : 0, ch);
  send_midi(MIDI_CC, 123, 0, ch);
  if (split) render_wind_channels(out, split, 44100);  // a block between
  psend_midi(MIDI_ON, to, 64, ch);
  for (int i = split; i + 64 <= 4096; i += 64) {
    render_wind_channels(out + i, 64, 44100);
  }
  double least = 1e9, most = 0;
  // Frames long enough to have a cycle of C2 in them.
  for (int i = 0; i + 700 <= 4096; i += 50) {
    double sum = 0;
    for (int j = 0; j < 700; j++) sum += out[i + j] * out[i + j];
    least = fmin(least, sum);
    most = fmax(most, sum);
  }
  return sqrt(least / most);
}

// The Wind's instruments on the jaw harp, through the real synth and mix.
static void test_jawharp_winds_in_the_mix() {
  if (access("FluidR3_GM.sf2", R_OK) != 0) {
    printf("no soundfont here, skipping the jaw harp's winds\n");
    return;
  }
  create_synth("FluidR3_GM.sf2");
  full_reset();
  select_ep("Q");
  int bus = endpoint_bus(ENDPOINT_JAWHARP);
  bool elsewhere;
  const char* keys[] = {"N", "M"};
  for (int i = 0; i < 2; i++) {
    strike(keys[i], false);
    send_midi(MIDI_CC, CC_11, 127, ENDPOINT_JAWHARP);
    keys_power(bus, &elsewhere);
    CHECK(keys_power(bus, &elsewhere) < 1e-6, "no note, no sound");
    psend_midi(MIDI_ON, 24, 127, ENDPOINT_JAWHARP);
    CHECK(fluid_synth_get_active_voice_count(fl_synth) == 0,
          "fluidsynth shouldn't play the Wind's notes");
    keys_power(bus, &elsewhere);
    double full = keys_power(bus, &elsewhere);
    CHECK(full > 0 && !elsewhere, "%s should sound, on its stem", keys[i]);
    send_midi(MIDI_CC, CC_11, 40, ENDPOINT_JAWHARP);
    keys_power(bus, &elsewhere);
    double less = keys_power(bus, &elsewhere);
    CHECK(less > 0 && less < full / 4, "less breath should be quieter");
    send_midi(MIDI_CC, CC_11, 0, ENDPOINT_JAWHARP);
    keys_power(bus, &elsewhere);
    CHECK(keys_power(bus, &elsewhere) < full * 1e-6,
          "no breath should be silent");
    send_midi(MIDI_CC, CC_11, 127, ENDPOINT_JAWHARP);
    keys_power(bus, &elsewhere);

    // Struck again at once, it's tongued: the strike before is let go of for
    // a moment, and it's back.
    send_midi(MIDI_CC, 123, 0, ENDPOINT_JAWHARP);
    psend_midi(MIDI_ON, 24, 127, ENDPOINT_JAWHARP);
    CHECK(keys_power(bus, &elsewhere) > full / 2,
          "a note struck again should sound");
    send_midi(MIDI_CC, 123, 0, ENDPOINT_JAWHARP);
    keys_power(bus, &elsewhere);
    CHECK(keys_power(bus, &elsewhere) < full * 1e-6,
          "and let go it should stop");
  }
  // With Bari Sax added it's on a layer of its own, and both sound; and back
  // on Bari Sax alone, fluidsynth has it.
  strike("V", true);
  psend_midi(MIDI_ON, 24, 127, ENDPOINT_JAWHARP);
  CHECK(fluid_synth_get_active_voice_count(fl_synth) > 0 &&
        (atomic_load(&wind_channels[0].notes[0]) & 0xff) == 25,
        "a wind and Bari Sax should both play");
  strike("V", false);
  CHECK(!wind_channel_name(ENDPOINT_JAWHARP), "V should be Bari Sax again");

  // A Blown one: a slur, whether or not a block starts in the middle of it,
  // doesn't stop the tone, and tonguing does.
  strike("X", false);
  CHECK(strcmp(wind_channel_name(ENDPOINT_JAWHARP), "tuba") == 0,
        "X should be the Wind's tuba");
  send_midi(MIDI_CC, CC_11, 90, ENDPOINT_JAWHARP);
  double slur = jaw_quietest(28, 30, false, 0);
  double split = jaw_quietest(28, 30, false, 64);
  double tongue = jaw_quietest(28, 30, true, 0);
  printf("the Blown Tuba at its quietest in a slur: %.2f, across a block "
         "%.2f, tongued %.2f\n", slur, split, tongue);
  CHECK(slur > 1.15 * tongue && fabs(split - slur) < 0.1,
        "a slur should carry on and tonguing should stop it");
  stop_synth();
  // Or a later test's synth, with fewer soundfonts, would look in these.
  fl_p85_sfont_id = fl_p85_gp2_sfont_id = fl_dtx_sfont_id =
    fl_feet_sfont_id = -1;
  full_reset();
}

static void test_extra_voices_in_the_mix() {
  if (access("FluidR3_GM.sf2", R_OK) != 0) {
    printf("no soundfont here, skipping the extra voices' mix\n");
    return;
  }
  create_synth("FluidR3_GM.sf2");
  full_reset();
  c->on[ENDPOINT_KEYBOARD] = true;
  select_ep("7");
  double alone[2], both;
  bool elsewhere;
  // N alone, M alone, then both.
  for (int v = 0; v < 3; v++) {
    strike(v == 0 ? "N" : "M", v == 2);
    if (v == 2) strike("N", true);
    fluid_synth_all_sounds_off(fl_synth, -1);
    keys_power(BUS_KEYS, &elsewhere);  // let it go quiet
    handle_piano(MIDI_ON, 60, 90);
    double power = keys_power(BUS_KEYS, &elsewhere);
    if (v < 2) alone[v] = power; else both = power;
    CHECK(power > 0 && !elsewhere, "the Keyboard should be on the keys' stem");
    if (v == 2) {
      printf("the P-85's two together: %.1fdB over E.Piano 2, %.1fdB over "
             "Grand Piano 2; %d synth voices for a note\n",
             10 * log10(both / alone[0]), 10 * log10(both / alone[1]),
             fluid_synth_get_active_voice_count(fl_synth));
      CHECK(both > alone[0] && both > alone[1],
            "both voices should be louder than either");
    }
    handle_piano(MIDI_OFF, 60, 0);
  }
  stop_synth();
  fl_sfont_id = fl_p85_sfont_id = fl_p85_gp2_sfont_id = fl_dtx_sfont_id = -1;
  fl_feet_sfont_id = -1;
  full_reset();
}

// The Wind: while it's on, the piano's upper keys are its and nobody
// else's, one note at a time, and the breath is its and nobody else's.
static bool wind_was_on;
static int wind_voice_was, wind_note_was, wind_velocity_was, wind_breath_was;
static double wind_gain_was;
static void record_wind(bool on, int voice, int note, int velocity,
                        int breath, double gain) {
  wind_was_on = on;
  wind_voice_was = voice;
  wind_note_was = note;
  wind_velocity_was = velocity;
  wind_breath_was = breath;
  wind_gain_was = gain;
}

// The level, and the fundamental by counting the upward zero crossings,
// of a second of the Wind on `note`, blown this hard, after it's settled.
static double wind_played(int voice, int note, double blown, int velocity,
                          double* hz, double* start_peak) {
  static float buf[44100];
  Wind w = {0};
  wind_render(&w, buf, 22050, 44100, voice, blown, note, velocity);
  if (start_peak) {
    *start_peak = 0;
    for (int i = 0; i < 4410; i++) {
      if (fabsf(buf[i]) > *start_peak) *start_peak = fabsf(buf[i]);
    }
  }
  wind_render(&w, buf, 44100, 44100, voice, blown, note, velocity);
  double sum = 0;
  int crossings = 0;
  // Smoothed, so it's the fundamental's crossings that are counted.
  double low = 0, was = 0;
  for (int i = 0; i < 44100; i++) {
    sum += buf[i] * buf[i];
    low += 0.02 * (buf[i] - low);
    if (was <= 0 && low > 0) crossings++;
    was = low;
  }
  if (hz) *hz = crossings;
  return sqrt(sum / 44100);
}

static int last_breath_hooked;
static void record_wind_breath(int breath, unsigned fx) {
  last_breath_hooked = breath;
}

static void test_wind() {
  full_reset();
  const Key* five = key_for_cap("5");
  CHECK(five && five->lit == LIT_WIND_ON, "5 should be the Wind");
  wind_hook = record_wind;
  breath_hook = record_wind_breath;
  midi_tap = tap_midi;
  strike("U", false);  // Overlay
  strike("7", false);  // and the Keyboard, unless it started on
  if (!c->on[ENDPOINT_KEYBOARD]) strike("7", false);
  handle_piano(MIDI_ON, 60, 64);
  handle_cc(CC_BREATH, 70);
  CHECK(last_breath_hooked == 70, "the breath is everyone's with it off");
  n_tapped = 0;
  strike("5", false);
  CHECK(wind_on && lit("5") && wind_selected &&
        key_is_selected_endpoint(five),
        "5 should switch the Wind on, lit and selected");
  CHECK(wind_was_on && wind_note_was == -1, "the Wind should come on silent");
  CHECK(count_tapped(MIDI_OFF, -1, ENDPOINT_OVERLAY) == 1 &&
        count_tapped(MIDI_OFF, -1, ENDPOINT_KEYBOARD) == 1,
        "a key held as the Wind comes on should stop where it was playing: "
        "%d on Overlay, %d on the Keyboard",
        count_tapped(MIDI_OFF, -1, ENDPOINT_OVERLAY),
        count_tapped(MIDI_OFF, -1, ENDPOINT_KEYBOARD));
  handle_piano(MIDI_OFF, 60, 0);

  // The breath is its, and nobody else's.
  CHECK(last_breath_hooked == 0 && breath == 0 && wind_breath_was == 70,
        "coming on, the Wind should take the breath from the rest");
  handle_cc(CC_BREATH, 90);
  CHECK(last_breath_hooked == 0 && breath == 0 && wind_breath_was == 90,
        "the breath should reach the Wind and nothing else");

  n_tapped = 0;
  handle_piano(MIDI_ON, 62, 80);
  CHECK(wind_note_was == 62 && wind_velocity_was == 80,
        "an upper key should be the Wind's");
  CHECK(count_tapped(MIDI_ON, -1, -1) == 0,
        "and nothing else should play it");
  handle_piano(MIDI_ON, 65, 90);
  CHECK(wind_note_was == 65, "the newest key should sound");
  handle_piano(MIDI_OFF, 65, 0);
  CHECK(wind_note_was == 62 && wind_velocity_was == 80,
        "letting it go should fall back to the one still down");

  // Selected, the voice keys are its voices, and ] \ - = its own.
  CHECK(lit("A") && !lit("S") && wind_voice_was == 0,
        "it should start on the clarinet");
  CHECK(strcmp(key_current_label(key_for_cap("S")), "Flute") == 0,
        "S should say Flute with the Wind selected");
  strike("S", false);
  CHECK(lit("S") && !lit("A") && wind_voice_was == 1 && wind_note_was == 62,
        "S should put it on the flute");
  strike("N", false);
  CHECK(wind_voice_was == 11 && wind_note_was == 62 - 24,
        "the tuba should be two octaves down");
  strike("]", false);
  CHECK(wind_note_was == 62 - 12 && lit("]"), "] should be its octave up");
  strike("\\", false);
  strike("A", false);
  CHECK(wind_note_was == 62, "and \\ back down");
  strike("=", false);
  CHECK(wind_gain_was > 1.2 && lit("="), "= should turn it up");
  strike("-", false);
  CHECK(wind_gain_was == 1, "and - back down");
  CHECK(key_is_dead(key_for_cap("J")), "DOWNBEAT means nothing to the Wind");
  bool downbeat = c->downbeat[c->selected_endpoint];
  strike("J", false);
  CHECK(c->downbeat[c->selected_endpoint] == downbeat,
        "and shouldn't reach the endpoint under it");
  handle_piano(MIDI_OFF, 62, 0);
  CHECK(wind_note_was == -1, "no keys, no note");

  // Selecting something else gives the keys back; shift-5 takes them again
  // without switching it.
  strike("U", true);
  CHECK(!wind_selected && wind_on, "shift-U should take the keys back");
  strike("1", true);
  strike("5", true);
  CHECK(wind_selected && !whistle_selected && wind_on,
        "shift-5 should select the Wind and leave it on");
  strike("opt", true);
  CHECK(!wind_selected && mando_selected, "the mandolin takes them too");
  strike("5", true);
  CHECK(wind_selected && !mando_selected, "and the Wind takes them back");

  // The keys under it are still the bass's, and everyone's who plays them.
  n_tapped = 0;
  handle_piano(MIDI_ON, 40, 64);
  CHECK(wind_note_was == -1, "a bass key isn't the Wind's");
  CHECK(count_tapped(MIDI_ON, -1, ENDPOINT_OVERLAY) == 1,
        "a bass key should still play on Overlay");
  handle_piano(MIDI_OFF, 40, 0);

  handle_piano(MIDI_ON, 62, 80);
  strike("5", false);
  CHECK(!wind_was_on && wind_note_was == -1, "off should stop it");
  CHECK(last_breath_hooked == 90 && breath == 90,
        "and give the breath back, as it is now");
  n_tapped = 0;
  handle_piano(MIDI_ON, 64, 64);
  CHECK(count_tapped(MIDI_ON, -1, ENDPOINT_OVERLAY) == 1,
        "with the Wind off the upper keys are Overlay's again");
  handle_piano(MIDI_OFF, 64, 0);
  handle_piano(MIDI_OFF, 62, 0);
  strike("5", false);
  strike("S", false);
  strike("esc", false);
  CHECK(!wind_on && !wind_selected && wind_voice == 0 && breath == 90,
        "a reset should switch it off and give everything back");
  handle_cc(CC_BREATH, 0);
  midi_tap = NULL;
  wind_hook = NULL;
  breath_hook = NULL;

  // The sound: nothing without breath or without a key, the right pitch,
  // louder and brighter the harder it's blown, and a hard strike an accent.
  double hz;
  CHECK(wind_played(0, 62, 0, 100, NULL, NULL) < 1e-5,
        "no breath should be silence, whatever's held");
  CHECK(wind_played(0, -1, 0.8, 100, NULL, NULL) < 1e-5,
        "no key should be silence");
  double pp = wind_played(0, 62, WIND_PP, 100, &hz, NULL);
  CHECK(fabs(hz - 293.66) < 3, "D4 came out at %.0fHz", hz);
  double mf = wind_played(0, 62, WIND_MF, 100, NULL, NULL);
  double ff = wind_played(0, 62, 1, 100, NULL, NULL);
  CHECK(pp > 1e-3 && mf > 2 * pp && ff > mf,
        "pp %.4f, mf %.4f and ff %.4f should be louder each time", pp, mf,
        ff);
  double soft_peak, hard_peak;
  double soft = wind_played(0, 62, 0.5, 50, NULL, &soft_peak);
  double hard = wind_played(0, 62, 0.5, 127, NULL, &hard_peak);
  CHECK(hard_peak > 1.3 * soft_peak && hard_peak < 3 * soft_peak,
        "a hard strike should start a little harder: %.3f against %.3f",
        hard_peak, soft_peak);
  CHECK(fabs(hard - soft) < 0.1 * soft,
        "and settle to the same: %.4f against %.4f", hard, soft);
  for (int voice = 0; voice < N_WIND_VOICES; voice++) {
    for (int key = 50; key <= 98; key += 12) {
      int note = key + 12 * WIND_VOICES[voice].octave;
      double level = wind_played(voice, note, 1, 100, NULL, NULL);
      CHECK(level > 0.02 && level < 0.5, "%s's %d at ff is %.3f",
            WIND_VOICES[voice].name, note, level);
    }
  }
  full_reset();
}

int main() {
  jml_setup();
  // The whistle's key handling needs its state and its voice table, but no
  // audio: whistle_resolve_voices only reads the presets table, which is
  // compiled in.
  whistle_init_state();
  whistle_resolve_voices();

  test_layout_is_sane();
  test_select_and_toggle();
  test_voices();
  test_modifier_flags();
  test_ignored_flags_are_dead();
  test_octave_and_volume();
  test_musical_mode();
  test_drum_picks_notes_defaults();
  test_globals();
  test_wind();
  test_breath_fx();
  test_whistle_breath_tick();
  test_breath_mic();
  test_breath_gate();
  test_voice_lead();
  test_voice_lead_first_number();
  test_voice_channels_reach_the_synth();
  test_trance_gate();
  test_every_kick_plays();
  test_dtx_kits();
  test_tambourines();
  test_brush_swish();
  test_keyboard();
  test_rig_modes();
  test_breath_sounds_follow_tb();
  test_channels_follow_tb();
  test_grid_hat_on_the_pedals();
  test_drum_kit_reach();
  test_extra_voices();
  test_dig_in();
  test_extra_kits();
  test_kit_trim_in_the_mix();
  test_extra_voices_in_the_mix();
  test_jawharp_winds_in_the_mix();
  test_feet();
  test_kit_trims();
  test_feet_samples();
  test_kits_and_the_breath();
  test_feet_sound();
  test_tamb_shake();
  test_jawharp_voices();
  test_jawharp_blown();
  test_build_voices();
  test_vocoder();
  test_percussion_bank_reaches_the_synth();
  test_p85_voice_keys();
  test_p85_reaches_the_synth();
  test_extra_footbasses();
  test_drones();
  test_whistle();
  test_mandolin();
  test_mandolin_sound();
  test_mandolin_effects();
  test_mandolin_chord_effects();
  test_mandolin_recording();
  test_talkbox_match();
  test_vocoder_holds();
  test_voice_fx();
  test_fx_gate();
  test_whistle_guard();
  test_speech_picks();
  test_speech_commands();
  test_nashville_numbers();
  test_spoken_presses();
  test_nashville_chords();
  test_speech_landing();
  test_speech_same_word();
  test_speech_dictionary();
  test_speech_gate();
  test_numrec_unusual();

  if (failures) {
    printf("\n%d failure(s)\n", failures);
    return 1;
  }
  printf("all keypad tests passed (%d keys in the layout)\n", N_KEYS);
  return 0;
}
