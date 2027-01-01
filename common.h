#ifndef JML_COMMON_H
#define JML_COMMON_H

void die(char *errmsg) {
  printf("%s\n",errmsg);
  exit(-1);
}

void select_endpoint_voice(int endpoint, int layer, int voice, int bank,
                           int volume_delta, bool pan);

#define CHANNEL_DRUM 9

// SoundFont keeps the percussion sets in bank 128, above the 127 melodic
// banks.  It's a real bank number here even though it's too big to send as a
// 7-bit MIDI bank-select value.
#define PERCUSSION_BANK 128

// The Yamaha P-85's E.Piano 2, captured from Jeff's own keyboard: a soundfont
// of its own, samples/p85-epiano2/p85-epiano2.sf2 (built by p85-sf2.py from
// the recordings beside it; gitignored, and never bundled into Jammer.app,
// since Yamaha allows copies of its sounds for personal use only).  Voices
// are bank * 128 + program, so it's a bank no FluidR3 voice uses -- and the
// soundfont keeps its one preset there too, so it can't shadow FluidR3's
// Grand Piano.  Without the soundfont it falls back to FluidR3's E.Piano.
// It's the N voice key.
//
// Its Grand Piano 2 likewise, samples/p85-gpiano2/p85-gpiano2.sf2 (built by
// p85-gpiano2-sf2.py, with the P-121's Piano variation 1 below B2 spliced in by
// gp2-hybrid-sf2.py), program 1 in the same bank, falling back to FluidR3's
// Grand Piano.  The M voice key.
#define P85_BANK 100
#define VOICE_P85_EPIANO2 (P85_BANK * 128)
#define VOICE_P85_GPIANO2 (P85_BANK * 128 + 1)
#define P85_FALLBACK_PROGRAM 4
#define P85_GP2_FALLBACK_PROGRAM 0

// My Yamaha DTX500's kits, captured from it: samples/dtx500/dtx500.sf2 (built
// by dtx500-sf2.py; as private as the P-85's), each kit's program its number on
// the DTX500.  Without it, FluidR3's Standard set.
#define DTX_BANK 101

// My own recordings of claps, spoons and slaps, as kits for the drum:
// samples/feet-extras/feet-extras.sf2 (built by feet-extras-sf2.py), each
// kit a program -- 0 what the Feet's and the Stompy Feet's snare, ride and
// hihat pedals play, 1 the Claps and 2 the Spoons.  Without it the Feet's
// pedals are the Mac's own taps, as they were, and the Claps and the Spoons
// aren't on their keys.
#define FEET_BANK 103

// The Wind's instruments as voices, for the jaw harp (windchannel.h): each
// one's program is its place in WIND_VOICES (wind-voices.h).  Not a
// soundfont's: the Mac makes their sound.
#define WIND_BANK 104
#define VOICE_WIND_BASS_TROMBONE (WIND_BANK * 128 + 10)
#define VOICE_WIND_TUBA (WIND_BANK * 128 + 11)
// And this many on, the same ones blown as the Wind itself is, rather than
// struck as the jaw harp's other voices are.
#define WIND_BLOWN 64
#define VOICE_BLOWN_BASS_TROMBONE (VOICE_WIND_BASS_TROMBONE + WIND_BLOWN)
#define VOICE_BLOWN_TUBA (VOICE_WIND_TUBA + WIND_BLOWN)
static inline bool is_blown_wind(int voice) {
  return voice / 128 == WIND_BANK && voice % 128 >= WIND_BLOWN;
}

// A kit can take its kick from a melodic program played low instead of from a
// percussion sample.  That can't share the drum channel, which is busy being
// a percussion set, so it gets one of the channels above the endpoints.  It
// isn't an endpoint: nothing selects it or switches it on, it just sounds
// when the kit it belongs to plays a kick.
//
// Moved up out of the way when the extra foot basses arrived and took the two
// channels above the drum, one of which was this one.  Any channel above the
// endpoints will do; 15 is the last one and leaves the most room to grow
// into.
//
// And moved again, to 32, which the Breath Gate's brushes had left free,
// when the Keyboard took 15 to be an endpoint.
#define CHANNEL_PITCHED_KICK 32

// The kick from a percussion set, on a channel of its own: so that Kick Duck
// (macapi.h) could leave it out of what it ducked, while there was one.  Mirrors the drum channel's
// program and controllers, so it sounds the same.  Past the sixteen channels
// the endpoints use, so the synth has thirty-two
// (start_synth).
#define CHANNEL_KICK 16

// The drum's Grid Hat: a percussion channel set to whichever percussion set
// the drum's kit is from (select_drum_kit), for that kit's hat -- the 808's
// until then.  Past the voice channels (below).  (32 was the Breath Gate's
// brushes, a fluidsynth Brush kit, before the brushes became the Mac's own
// stir; it's free.)
#define CHANNEL_HAT 33

#define HAT_KIT 25              // FluidR3's TR-808 set
#define MIDI_HAT 42             // its closed hat

// The breath controller's range, as the Mac's breath effects read it: below
// BREATH_FLOOR is the controller at rest, and BREATH_FULL is as far as it
// goes.  The Breath Gate opens BREATH_GATE_OPEN of the way between them and
// shuts below BREATH_GATE_SHUT, the gap so a breath hovering at the edge
// doesn't chatter.  Shared because jammermidilib.h restrikes the Breath
// Gate's chord where macapi.h opens its gate.
#define BREATH_FLOOR 4
#define BREATH_FULL 110
#define BREATH_GATE_OPEN 0.12
#define BREATH_GATE_SHUT 0.06


// The breath as 0-1, from the controller at rest to as far as it goes.
static inline double breath_blown(int breath) {
  double x = (double)(breath - BREATH_FLOOR) / (BREATH_FULL - BREATH_FLOOR);
  return x < 0 ? 0 : x > 1 ? 1 : x;
}

// What the breath controller is shaping or playing, one bit each: the
// sweep (the Mac's 4), and the Breath Gate's percussion voices
// when it's on and playing one.  jammermidilib.h works out which are on; the
// Mac's audio (macapi.h) does them.
enum {
  BREATH_FX_SWEEP_BASS = 1 << 0,
  // 1 << 1 was Sweep Treble's, which DIG IN's key replaced.
  // 1 << 2 was Sweep Peak's, which the Keyboard's key replaced.
  BREATH_FX_GUIRO = 1 << 3,
  BREATH_FX_WASHBOARD = 1 << 4,
  BREATH_FX_GUIRA = 1 << 5,
  // The Breath Gate's build-and-drop voice (macapi.h): a noise riser.
  // (1 << 7 was the Wobble's, a saw bass, until the Breath Gate became
  // percussion only.)
  BREATH_FX_RISER = 1 << 6,
  // The Brushes' stir: brushes circling on a snare head, faster the harder
  // you blow.
  BREATH_FX_BRUSH = 1 << 8,
  // The Tamb Shake: a tambourine jiggled in the hand, on the beat's grid,
  // harder the harder you blow.
  BREATH_FX_TAMB = 1 << 9,
};

// The trance gate's patterns on a drone, from its DOUB and PRE UNIQ flags:
// 8ths, 16ths, and the syncopated 1 . 3 4 of the two together -- or in jig
// time, a beat's three 8ths, its six 16ths, and 1 . 3 4 . 6.  The Mac's
// audio chops the drone's channel to them (macapi.h).
enum {
  TRANCE_GATE_NONE,
  TRANCE_GATE_8THS,
  TRANCE_GATE_16THS,
  TRANCE_GATE_SYNCOPATED,
};

/* endpoints */
#define ENDPOINT_JAWHARP 0
#define ENDPOINT_DRONE_BASS 1
#define ENDPOINT_DRONE_CHORD 2
// drone endpoints end
#define ENDPOINT_FOOTBASS 3
#define ENDPOINT_ARP 4
#define ENDPOINT_FLEX 5
#define ENDPOINT_LOW 6
#define ENDPOINT_HI 7
#define ENDPOINT_OVERLAY 8
// can't change this, because fluidsynth does percussion on channel 10 (which
// we call 9)
#define ENDPOINT_DRUM CHANNEL_DRUM
// Two more foot basses, above the drum because that one can't move.  Same
// bass line as ENDPOINT_FOOTBASS and the same handling everywhere -- what
// differs is the rhythmic treatment each one is cleared to, so several can
// run at once and land on different beats.  See clear_footbass_2 and
// clear_footbass_3.  Nothing about channel 10 or 11 is special: only 9 is,
// because that's where GM keeps percussion.
#define ENDPOINT_FOOTBASS_2 10
#define ENDPOINT_FOOTBASS_3 11
// A second drone bass and drone chord, so two pads can be layered.  They are
// drones in every way the originals are -- see is_drone -- and start out
// cleared the same way.
#define ENDPOINT_DRONE_BASS_2 12
#define ENDPOINT_DRONE_CHORD_2 13
// The Breath Gate: percussion the breath plays, the Mac's own sound
// (macapi.h), any of its voices together.  Nothing plays on its channel;
// it had a pad once, a drone chord that sounded only while you blew, and
// is a drone still to everything that asks (is_drone).
#define ENDPOINT_BREATH 14
// The Keyboard: the piano itself, every note as it's played and as hard,
// on the P-85's Grand Piano 2 or E.Piano 2, for when the keyboard at hand
// isn't one whose own sound is wanted.  A stem of its own (the Mac's
// BUS_KEYS), and the piano's sustain pedal is its.
#define ENDPOINT_KEYBOARD 15
#define N_ENDPOINTS (ENDPOINT_KEYBOARD+1)

// Voice channels: three spare channels for each drone, past the kick's, so a
// voice-led drone (jammermidilib.h's voice_lead) can play each of its notes on
// a channel of its own and bend it on its own -- a pitch bend is a channel's,
// not a note's.  They mirror their drone's program and controllers
// (macapi.h's send_midi, choose_voice) and are mixed as their drone is.
#define VOICE_CHANNELS_PER_DRONE 3
#define VOICE_BEND_RANGE 12  // semitones each way

// The first of a drone's voice channels, or -1 if it isn't a drone.
static inline int voice_channel_base(int endpoint) {
  switch (endpoint) {
  case ENDPOINT_DRONE_BASS:    return 17;
  case ENDPOINT_DRONE_CHORD:   return 20;
  case ENDPOINT_DRONE_BASS_2:  return 23;
  case ENDPOINT_DRONE_CHORD_2: return 26;
  case ENDPOINT_BREATH:        return 29;
  }
  return -1;
}

// How many MIDI channels the synth mixes apart, each to its own pair: the
// endpoints', the kicks', the voice channels and the Grid Hat's.
#define SYNTH_CHANNELS 34

// Shift and a voice's key adds it to the ones the endpoint's playing, up to
// this many together.  The first plays on the endpoint's own channel and each
// more on a layer of channels above, SYNTH_CHANNELS further up: fluidsynth
// takes a channel's audio group modulo how many there are, so a layer's
// channel is mixed into the same pair as the one it's over, and whatever's
// done to that -- its stem, the talkbox, the trance gate -- is done
// to both.  They follow its controllers too, but for the volume, which is the
// voice's (macapi.h's send_midi).
#define MAX_VOICES 4
static inline int layer_channel(int channel, int layer) {
  return channel + layer * SYNTH_CHANNELS;
}

// The side of the main output an endpoint plays on: the drum on the right,
// and everything else the left.  TB (F2) sends one to the talkbox, an output
// of its own (macapi.h), instead.
static inline bool endpoint_home_right(int endpoint) {
  return endpoint == ENDPOINT_DRUM;
}

// The drum's Feet kit's steps (jammermidilib.h's feet_tick and
// feet_pedal): the heel and the whole foot, the kick's; a toe's bright tap,
// the hihat's and the upbeat's; a duller one, the predown's and blowing's
// fill; and a lower tap, the snare's, and a lower one still, the ride's.
// And the Stompy Feet's kick, in place of the thump: a heel on a stomp
// board, EQ'd bassy.  And the Bare Feet's, in place of all of them: bare
// feet on a wooden floor, the kick's, the snare's, the hihat's and the
// ride's, each as hard as `hard` says rather than as the Feet's stomp; and
// the Hand Drums', the same four, in the same order.  The Mac makes their
// sound (macapi.h).
enum { FEET_THUMP, FEET_TAP, FEET_TAP_SOFT, FEET_TAP_LOW, FEET_TAP_LOWER,
       FEET_BOARD, FEET_BARE_KICK, FEET_BARE_SNARE, FEET_BARE_HIHAT,
       FEET_BARE_RIDE, FEET_HAND_KICK, FEET_HAND_SNARE, FEET_HAND_HIHAT,
       FEET_HAND_RIDE, N_FEET_KINDS };
// Each of the Bare Feet's and the Hand Drums' four, from its kick.
enum { BARE_KICK, BARE_SNARE, BARE_HIHAT, BARE_RIDE };

// What the Mac's own sounds need to know about the music, from
// jammermidilib.h's music_hook every tick: the whistle's vocoder plays the
// chord, and the trance gate and the Breath Gate's Tamb Shake keep to the
// beat.
typedef struct {
  int bass_note;     // MIDI note, 24-35
  int chord_root;    // MIDI note, 24-35
  int chord_third;   // semitones over the root, or 0 if nobody has said
  int chord_fifth;   // semitones over the root
  // The beat the last pedal hit started, on now()'s clock, and how long it
  // is; 0 if there's no tempo.  A beat is a pedal hit.
  uint64_t beat_start_ns;
  uint64_t beat_ns;
  unsigned char trance_gate[N_ENDPOINTS];  // TRANCE_GATE_*
  bool jig;  // each beat in three rather than two
  // Where the trance gate's 16ths start, in 72nds of a beat: four, or six
  // in jig time.
  unsigned char gate_steps[6];
  int n_gate_steps;
} MusicState;

/* midi values */
#define MIDI_OFF 0x80
#define MIDI_ON 0x90
#define MIDI_CC 0xb0
#define MIDI_PITCH_BEND 0xe0

#define CC_BANK_SELECT 0x00
#define CC_MOD 0x01
#define CC_BREATH 0x02
#define CC_07 0x07
#define CC_BALANCE 0x08
#define CC_PAN 0x0a
#define CC_SUSTAIN 0x40
#define CC_11 0x0b
// Not a standard one, and nothing to fluidsynth: whether a blown wind's next
// notes (windchannel.h) are tongued, 127, or slurred, 0.
#define CC_TONGUED 0x14

#endif
