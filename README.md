# The code behind my live stage setup

This isn't really intended for other people to use directly, because it's very
tied to my specific equipment and the kind of music I'm playing.  But it may
still be useful if you want to build something similar.

It's also available ready-built:
[Jammer-1.1.zip](https://www.jefftk.com/Jammer-1.1.zip), signed and notarized,
for Apple Silicon Macs on macOS 26 or later.

It's a Mac app with a GUI: fluidsynth is linked in directly, MIDI comes in
over CoreMIDI, and the Mac's own keyboard is the keypad.  All the musical
logic is in `jammermidilib.h`.

It looks for these MIDI devices, by name:

* the foot pedals: a Yamaha DTX 500 used as a pedal brain, as `mio` or `DTX`,
  for its MIDI only: the drums' sound is jammer's
* a TE-Control `Breath Controller`
* the piano: `Piano`, `Roland` or `USB MIDI Interface`, or failing those,
  any device it doesn't recognize

## Building

```
$ brew install fluid-synth
$ make soundfont    # pulls FluidR3_GM.sf2 out of the Debian package (~148MB)
$ make run-mac
```

It needs [whistle-synth](../whistle-synth) checked out beside it, for the
whistle bass.  The P-85 voices, `Jammer.app`, the tests and the rest are under
[Development](#development).

## Using it

The window draws the computer keyboard, lit up to show current state.  Each
key carries its letter in the corner, the abbreviation from the paper tab on
the physical keyboard in the middle, and what it actually does underneath:

* **QWERTY row** (green) turns endpoints on and off.  Hold shift to pick which
  endpoint the modifier keys act on instead of toggling it; the selected one
  gets a yellow outline whether or not it's switched on.
* **Letter keys** (orange) pick the voice for the selected endpoint — or the
  drum sound, when the drum endpoint is selected, or a pad, when a drone is.
  The drones, the Breath Gate, the jaw harp, the whistle and the mandolin
  each have a list of their own: see their sections.  Hold shift to add a
  voice to the ones that are on instead of replacing them: see [Several voices
  at once](#several-voices-at-once).
* **Modifier keys** (purple) are the per-endpoint flags: downbeat, upbeat,
  chord, octave, and so on.  They light up for whichever endpoint is selected,
  so switching endpoints switches what's lit.  On the drum, and on the drones,
  some of them mean something else: see [The drum](#the-drum) and [The drones'
  pads](#the-drones-pads).
* **Function row and arrows** (teal) are whole-rig settings and the musical
  mode.
* **`1`** (pink) is the whistle bass, which is its own synthesis engine rather
  than a fluidsynth channel -- see [The whistle bass](#the-whistle-bass).
* **`5`** (pink) is the Wind, a wind instrument the breath controller blows,
  and like the whistle its own synthesis -- see [The Wind](#the-wind).
* **Left `option`** (pink, `M`) is the mandolin, on the audio device's second
  input -- see [The mandolin](#the-mandolin).

Click the key signature at the top left to play in another key.  You can click
keyboard keys with the mouse too, shift-clicking for shift.

It starts with the drum on and selected, on the DTX500's kit 61, and `esc` goes
back to that.

Cmd-Q does nothing, since `Q` is the jaw harp and right beside it: quit from
the menu, or close the window.  A key held down is one strike.

### Several voices at once

Shift and a voice's key adds that voice to the selected endpoint, up to four
together, all lit: shift-`7`, `N`, shift-`M` is the Keyboard on both of the
P-85's voices.  Shift and a lit one takes it off again, but for the last, and
any voice's key without shift goes back to that one alone.  Everything about
the endpoint -- its flags, octave, `-`/`=`, TB -- is all its voices'.  Each
plays at the level it has on its own, so two are a little louder than one.

It works on every endpoint fluidsynth plays, the drones and the jaw harp
included, and on the drum's kits: `S` with shift puts the Feet over 61.  There
the pattern's keys and the breath work the Feet, and 61 still plays just what
the pedals hit; the Grid Hat plays the first kit's hat.  The Breath Gate's and
the mandolin's voices are each on and off by themselves already, with or
without shift.  The whistle isn't fluidsynth's and plays one voice at a time,
so there shift does nothing more.

In code, each added voice is on a layer of MIDI channels of its own over the
endpoints' (`MAX_VOICES` in `common.h`).

### The keys

Each key's paper tab, and what it does.  Shift with a green key selects that
endpoint instead of switching it.

| key | tab | |
|---|---|---|
| `esc` | FR | reset everything |
| `F1` | ER | clear the selected endpoint |
| `F2` | TB | the selected endpoint out of the [talkbox](#the-talkbox); with the whistle selected, which input its effects hear |
| `F3` | NR | number recognition: a spoken number chooses the chord ([Speech recognition](#speech-recognition)) |
| `F4` | P | Pulse on the selected endpoint: the breath's upbeat pulse, automated |
| `F5` | DS | Drum Some: pedals 1, 3 and 4 choose the chord |
| `F6` | AL | Air Lock |
| `F7` | AF | Follow Air |
| `F8` | SR | speech recognition: spoken commands |
| `F9` | DCN | Drum Chooses: every pedal chooses a note, with the foot bass set up to play them |
| `F10` | AADD | any pedal can start a beat |
| `` ` `` | BG | [the Breath Gate](#the-breath-gate) |
| `1` | WH | [the whistle bass](#the-whistle-bass) |
| `2` `3` | FB2 FB3 | Bounce Bass and Skip Bass, [the extra foot basses](#the-extra-foot-basses) |
| `4` | SB | [Sweep Bass](#sweep-bass), the breath sweep |
| `5` | W | [the Wind](#the-wind): a wind instrument on the piano's upper keys, blown |
| `6` | DI | [Dig In](#dig-in): the selected endpoint only when you play hard |
| `7` | K | [the Keyboard](#the-keyboard): the piano's own sound |
| `8` `9` | Db2 Dc2 | Pad Bass and Pad Chord, a second pair of [drones](#the-drones-pads) |
| `0` | J/R | jig time |
| `-` `=` | - + | the selected endpoint's volume |
| `delete` | | VOICE LEAD, for [the drones](#the-drones-pads) |
| `tab` | d | [the drum](#the-drum) |
| `Q` | JH | the jaw harp |
| `W` | FB | the foot bass |
| `E` | ARP | the arpeggiator |
| `R` | FX | Flex |
| `T` `Y` | L H | Low and Upper: the keyboard's two halves |
| `U` | Ov | Overlay |
| `I` `O` | Db Dc | Drone Bass and Drone Chord |
| `P` | II | doubled |
| `[` | Q | pre uniq |
| `]` `\` | ↑ ↓ | octave up and down |
| `A`-`H`, `Z`-`M` | | the selected endpoint's voice: SynBass 2, SynBass 1, Acoustic Bass, Drawbar, Fretless, Rock Organ; Pan Flute, Vox Lead, E. Piano, Bari Sax, Saw Lead, and [the P-85's](#the-p-85s-voices) E.Piano 2 and Grand Piano 2 |
| `J` `K` `L` | DB UB UH | downbeat, upbeat, up high |
| `;` `'` | S SS | clipped, shorter |
| `,` `.` | C V | chord, vel |
| `/` | f | fade out, or back in |
| left `option` | M | [the mandolin](#the-mandolin) |
| arrows | | the mode: `↑` major, `←` mixolydian, `↓` minor, `→` freygish |

### Before a gig

Everything worth checking is on the rows under the keyboard:

* **The MIDI row**: a dot and the last message from each of the pedals, the
  breath controller and the piano.  Tap each; one that shows `--` isn't
  connected.
* **The audio row**: where the sound is going and how loud, and the mandolin:
  whether it's on, its voices, `in -NNdB` for setting its gate, and "no input
  2" on a device without one.  It says so, here, when something's wrong with
  the output: `NO AUDIO Ns` in red while nothing is asking for audio (jammer
  reopens the device after 1, 2, 4... seconds of that), `no Scarlett` when
  the interface asked for isn't there and it's playing out of the system
  default, and `reopened N×` if it has had to bring the output back since
  launch.  A device at another sample rate than jammer started at says to
  restart jammer.
* **The whistle row**: the microphone, the level it's hearing, the note it's
  finding, its added latency, and `reopened N×` likewise.  Whistle at it: a
  strong whistle reads 0.03-0.3 ([Getting the level
  right](#getting-the-level-right)).
* **The speech row**, with `F3` or `F8` on: what it's hearing, the gate, and
  what's keeping it from hearing you if anything is.  "numbers only" means
  Apple's recognizer isn't available -- not authorized, or its service is
  down -- and only your own number recognizer is listening, which is enough
  for calling chords but not for "press ...".

The levels that depend on the room are in the menus and remembered: Audio
Output for the global volume, the drums', the mandolin's and the
talkbox's; Whistle for the microphone's gate and full-blow level; Vocal FX
for the effects' gates; Speech Recognition for its gate.

## The instruments

### The drum

`tab` is the drum: with it on, the pedals play a kit, and while they keep a
beat the modifier keys set a pattern around them.

**The modifier keys.** The kit's kick is the kick pedal's: every kick,
including extra ones between beats, which don't fit the tempo and so start no
beat of their own.  And every pedal plays as hard as it's hit.  So downbeat and
vel, which the drum would always have on, and up high, clipped and shorter,
which it never would, aren't modifiers while the drum's selected: their keys
are for kits, below -- `J` the Claps, `L` the Spoons, and `;`, `'` and `.` with
nothing on them yet.  Upbeat, doubled and pre uniq put the kit's hat, or the
Feet's toe, on the upbeat, the preup and the predown.
Chord, which the drum has no use for, is breath fill there: whether blowing
fills out the kit; and `M` next to it, which has no kit on it, is breath hard,
in purple: whether blowing has everything hit harder.  The drum starts on 61,
which has no pattern, but for a kit that does it starts with upbeat, pre uniq,
breath fill and breath hard: "kick . hat hat", the breath filling it out and
hitting it harder.  And on the drums' [stem](#audio-output), with TB off --
its kits, the Feet and the Grid Hat all go where the drum does.  Hit the hat pedal (4) any time after the
kick, and the rest of that beat's in-between steps -- the hats, or the Feet's
taps, whether the keys put them in or the breath fills them -- are left to it,
until the next kick: the kick alone gets "kick . hat hat", and the hat pedal
can take over from it and hand it back a beat at a time.  The rim and ride
pedals leave them be: one that lands between the beats, fitting no tempo, is a
hit between them, and the beat the kick's keeping carries on.  A hat pedal
within 80ms after the pattern's own hat or tap is taken for that one, a little
late: it takes over the rest of the beat, but plays nothing more.  Not on the
Feet, the Stompy Feet, the Claps or the Spoons, though, with [their
recordings](#the-feets-recordings): there the hihat pedal's a sound of its own
like the other two, played over the taps, which carry on under it.

**The drum's kits**: with the drum selected, `S` is the Feet and `D` the Stompy
Feet, `J` the Claps and `L` the Spoons, the other nine voice keys are [the
DTX500's kits](#the-dtx500s-kits), and
`H` switches the Grid Hat on and off over whichever of them is on.  The lit
kit's key again switches the kit off altogether, leaving the pedals and the
pattern silent and the Grid Hat, if it's on, on its own.  Shift and a kit's key
[adds it](#several-voices-at-once) to the one that's on.  The DTX500's 61 is
the kit it starts on, and `tab` switches the drum off and on.  Rim, the Bare
Feet, the Hand Drums, the 808s and the Rooms, below, are still there but not on
a key: `handle_keypad` and `keylayout.h` are where to put one back. Every kit
but the DTX500's plays the same way: each drum pedal is a sound of its own
whenever it's hit, beat or no beat, and while the pedals keep a beat the
modifier keys set the pattern -- which the breath fills out.  Blowing fills in
the steps the keys leave out, of the preup, upbeat and predown, from about 15%
of the breath to as loud as the rest by half, so from the start "kick . hat
hat" fills in to "kick hat hat hat" -- with breath fill (`,`) on, as it starts;
and has everything hit harder the harder you blow, as hard as it goes by 90% --
with breath hard (`M`) on, as it starts. Either can be off without the other.
On fluidsynth's kits, Rim, the 808s and the Rooms, the pedals are the kit's
kick on 2 (with downbeat), its side stick on 1, its closed hat on 4 and its
ride on 3, each levelled against the Standard set by `kitlevels` as the rest of
the kit is, at 90, or as hard as they're hit with vel; and blowing all the way
plays everything a third again as hard, and on the Mac turns the kit up by as
much as 6dB besides, since a kick's velocity is already near the top.

<a name="the-dtx500s-kits"></a>**The DTX500's kits**: the ones I use on the
DTX500, sampled from it, so its sound doesn't need plugging in, only its MIDI,
and it can stay on whatever kit it's on:

| Key | Kit | |
|---|---|---|
| `A` | 61 | kick, rim, closed hat, open hat |
| `F` | 62 | 61's kick with a snare, and hats of its own |
| `G` | 63 | electronic |
| `Z` | 64 | Latin |
| `X` | 65 | like 61, with other sounds |
| `C` | 66 | electronic |
| `V` | 68 | bassy, with a second kick on pedal 3 |
| `B` | 69 | 80s |
| `N` | 70 | 80s |

They play as the DTX500 does: what the pedals hit, as hard as they're hit, and
nothing else.  The pattern's keys, vel and the breath's do nothing on them, and
are drawn dead; the Grid Hat still goes over them.  Pedal 4 cuts pedal 3 off,
as a closing hat does an open one, on all but 68.  They're in a soundfont of
their own, which isn't in git: see [On a new computer](#on-a-new-computer-the-dtx500s-kits).
Without it they're all FluidR3's Standard set.

**Grid Hat**, in blue, since it isn't a kit like the others but a layer, over
whichever kit is on, or over a drum synth the pedals play: the kit's own hat on
the beat's 16ths, or three a beat in jig time, at 116 BPM without the pedals --
with the pedals going, just where the foot bass plays, its upbeat a subbeat
early and in jig time its lilt -- every other one a little softer, from barely
there just past the gate to as hard as it goes at about 80% of the breath; and
blowing on past about a third, more hats fade in halfway between, up to the
softer ones' level at about 95%, until blowing hard it's 32nds, or six a beat
in jig time.  Only the hat, whatever the kit under it: the pedals and the
modifier keys leave it be.  It's the kit's hat, from the kit's own percussion
set, so it blends with it -- over the Feet and the Stompy Feet, their hat, the
toe's tap the hihat pedal plays, and over the Bare Feet and the Hand Drums
theirs; with no kit, the Standard set's closed hat -- on a channel of its own
that's panned with the drum.

**Feet**: French Canadian foot percussion, leather shoes on a well-sprung
wooden floor. Each drum pedal is a sound of its own whenever it's hit, beat or
no beat.  The kick (2) is a thump.  The other three are for playing over the
taps, and are [recordings](#the-feets-recordings): the snare (1) a hand clap,
the ride (3) a cardboard box, hit, and the hihat (4) a wooden spoon.
(Without the recordings they're steps, as they were: the hihat a tap,
which takes the grid's taps over as it does a kit's hats, the snare a lower
tap, half of it the Bare Feet's slap, and the ride a lower one still.)
As hard as the pedal's hit: a firm hit, velocity 100, as loud as the
grid's steps, a softer one quieter, and one harder louder and landing harder
too, towards a stomp.  The grid's taps follow the kick the same way, going by
the last four kicks' velocity on average. And while the pedals keep a beat, the
grid fills in: from the start, without a breath, a gentle "thump . tap tap",
the pedal's step on the beat, and toe taps on the foot bass's upbeat and
predown, leaning as the Grid Hat does (in jig time "thump . tap"), and only
within the beat the last kick started, so the last kick's taps are the last.
Blowing fills in the gap, the preup, and has every step hit harder, louder and
deeper, until by 90% they're stomps.  The Mac's own sound, modelled on
recordings of real feet: a wooden floor doesn't ring at a pitch, and a step is
a few hits a few milliseconds apart, each a burst of noise in three broad bands
-- the leather's click, the boards' body, and the floor's low answer swelling
just after -- with a quiet room tail.  The thump is the heel landing and the
ball of the foot slapping down 16ms later; the upbeat's tap one sharp, bright
click; the predown's, and the fill, duller, a few small hits with hardly any
click.  Stomps come down flatter, the hits closer together, and heavier in the
low.  No two steps are quite alike, as a player's aren't: each a little harder
or softer, brighter or duller, longer or shorter, and a step on the grid up to
5ms behind it; a pedal's comes when it's hit.  Up high, clipped, shorter and
vel are for fluidsynth's kits; the Feet leave them be.

**Stompy Feet**: the Feet, taps and all, but the kick's heel comes down on a
stomp board -- a hardwood top on a hollow box -- miked and EQ'd towards a bass
drum: the box's short boom around 85Hz, a low shelf up under 110Hz, its honk
taken out around 450Hz and the rumble under 45Hz cut.  Every part of it is
3dB louder than the Feet's, the kick to the ear (`STOMPY_LOUDER_DB` in
`jammermidilib.h`), and the kick's deeper.

**Claps** and **Spoons**: the Feet's pattern, played the same way -- the kick
pedal's on the beat, taps on the upbeat and the predown, blowing filling in
the preup and having everything land harder, and the other three pedals over
it all -- but hands, or a pair of metal spoons, and every part a
[recording](#the-feets-recordings):

| | Claps | Spoons |
|---|---|---|
| kick (2) | low claps | muted spoons, with a floor punch under them |
| taps | fingertip claps | muted spoons |
| the breath's fill | fingertip claps | resonant spoons |
| snare (1) | regular claps | resonant spoons |
| ride (3) | resonant claps | floor punches |
| hihat (4) | floor slaps | cabinet taps |

The predown's tap is softer than the upbeat's.  The Grid Hat over them is
their tap.

The Feet, the Claps and the Spoons are all 7dB quieter than they were made, and
every other kit but the Stompy Feet, which go by the Feet, 7dB louder, by ear,
so those three are 14dB under the rest (`FEET_KITS_TRIM_DB` in
`jammermidilib.h`, and `DRUM_LEVEL` in `macapi.h` for all of them). Only the
level: a pedal hit as hard still plays the same recording. Where the kits are
compared here, it's as they were made, before that.

<a name="the-feets-recordings"></a>**The Feet's recordings**: claps, spoons,
slaps and taps I recorded, each hit a dozen or so times from soft to hard.
`feet-extras-sf2.py` makes them a soundfont: each sound's hits in order of how
hard, whatever order I played them in, less the few that didn't go with the
rest of their series; velocity 1 the softest hit and 127 the hardest, each
velocity the hit that far along, so harder is another recording and not only
louder; and each turned up or down to be as loud as every other sound at that
velocity, by Zwicker loudness -- ISO 532-1's method for sounds that change, at
the hit's loudest moment -- 40 phons from velocity 1 to 127.  A firm hit is
about as loud as the Feet's own tap, and no two hits are quite alike: each is
a few velocities harder or softer than it was played, which is another
recording.  A spoon's click is over in a millisecond, and would have to be over
full scale to be as loud as a clap hit hard: past about velocity 100 the spoons
get harder but no louder.  The soundfont isn't in git: see [On a new
computer](#on-a-new-computer-the-feets-recordings).  Without it the Feet's
pedals are their old taps and `J` and `L` do nothing.

**Bare Feet**: barefoot on a wooden floor, fitted to recordings of it, each
sound played eight times: the kick (2, with downbeat) a heel, and softly a
light kick; the snare (1) the flat of the foot slapped down; the ride (3) a
lighter slap; and the hihat (4) a slap with more floor and less brightness (the
other way around from the other kits).  The grid's hats and the Grid Hat are
the lighter slap.  On the grid, the upbeat's the hihat's and the preup and
predown light kicks.  Each is a slap of skin -- a burst of noise over in a
millisecond or two, through five bands from 500Hz to 8kHz -- and the floor's
answer to the foot's push: noise as loud as the push and the room after it,
through broad bands from 40 to 250Hz, and the push itself, a thud; they differ
in how much of each and how quickly.  The floor has no pitch, as the recordings
don't.  Where the Feet go by how loud and how near a stomp, the Bare Feet go by
how hard the foot comes down, all of it: the recordings were each sound played
softly and firmly, and the snare harder still, and a pedal's velocity picks
where between them -- 40 about the soft ones, 100 the firm ones, 127 past them
-- the sound following along from one take to the next in loudness, brightness,
sharpness and how many contacts the foot makes, and carrying on the same way
past the softest and hardest.  Blowing, with breath hard, has them land harder
again.  A firm kick and a firm snare are as loud as the Feet's firm thump, and
the hihat and ride as loud as each other, 4dB under them; the hats no pedal
plays, the grid's upbeat and the Grid Hat, 6dB under the hihat pedal's, and the
grid's predown (pre uniq) 6dB under too.  No two alike, as the recordings
aren't.

**Hand Drums**: what the Bare Feet first were, played the same way, but the
floor rung at its modes -- 62, 83, 125 and 153Hz, and 50Hz that a heel's weight
pulls the lowest down to -- the same few pitches every hit, which sounds more
like hand drums than feet.

### The extra foot basses

`2` and `3` are the foot bass again with a fixed set of flags already applied,
so that two or three of them can run at once and land on different beats
rather than being retyped between tunes:

| | `2` | `3` |
|---|---|---|
| downbeat | on | **off** |
| upbeat / up high | on | on |
| clipped (`S`) | — | **on** |
| shorter (`SS`) | **on** | **on** |
| doubled (`II`) | **on** | **on** |
| voice | SynBass 2 (39) | **SynBass 1 (38)** |

Bold is where they differ from the foot bass on `W`.  Both short flags at once
on `3` is a real setting rather than a redundant one: `maybe_end_notes` halves
the threshold for one and quarters it for the other, so the pair is an eighth.

They are ordinary endpoints in every other way -- toggled, shift-selected,
and modified like any other -- and they take channels 10 and 11.  That pushed
`CHANNEL_PITCHED_KICK` up to 15, since it was sitting on 10 (and since to
32, when the Keyboard took 15).  `is_footbass()`
is what the places that treat the foot bass specially now ask, rather than
naming the one endpoint: the octave arithmetic, the note-ending rule, the
arpeggiation and the volume trim all apply to the three of them.

Their pseudo-notes are `s`-`v`, because `2` and `3` have meant "select the
foot bass" and "select the arp" since the beginning.  The `2` and `3` keys
carry the new ones instead.

### The drones' pads

`8` and `9` are Pad Bass and Pad Chord: a second drone bass and drone chord,
over the first pair on `I` and `O`, for layering two pads.  They start on
Warm Pad, where the first pair start on Rock Organ.

With any of the four drones selected (`I`, `O`, `8`, `9`) the voice keys pick
from their own list instead of the usual voices: Rock Organ, which the drones
have always been, and the pads picked out with `make pads && ./pads`.

| | | | | | |
|---|---|---|---|---|---|
| `A` Church Organ | `S` Synth Strings 1 | `D` Synth Voice | `F` Synth Brass 1 | `G` Synth Brass 2 | `H` Rock Organ |
| `Z` Warm Pad | `X` Polysynth | `C` Halo Pad | `V` Sweep Pad | | |

`B`, `N` and `M` do nothing then.  The Breath Gate has no pads: its home row
is its own voices, and the row below does nothing.  The list is
`DRONE_VOICES` in `jammermidilib.h`, and `handle_keypad` does the picking.

Every pad on the list is levelled to Rock Organ as the drones used to play it,
by perceived loudness -- and the chord drones 2dB above that, since they'd been
a little quiet -- with its own channel volume for the bass drones and for the
chord drones.  The drones strike harder than they did (velocity 115 and 40, up
from 70 and 30) so the quieter pads can get there.  `./pads --levels` works
those volumes out and `./pads --check` (part of `make test-mac`) fails if they
drift.

**VOICE LEAD** (`delete`) is for all the drones at once, so none of them jump
while the rest glide.  With it on, each new chord moves each voice to the
nearest note of the new chord, in whichever octave that is, and holds the notes
the two chords share rather than striking them again -- the way a pianist moves
between chords, rather than every voice jumping in parallel.  A pull back
towards the drones' usual octave stops a long run of chords from wandering off,
and the same chord again is struck again, as it would be without it.
`voice_lead` in `jammermidilib.h`.

When number recognition (`F3`) hears a new chord, voice-led drones glide
into it: each voice that moves glides from its note to the new chord's over
the half beat before the chord lands, so it arrives just as the chord is
made (`nashville_leads`).  The common tones stay where they are.  Once
it's gliding it's the drone's chord: Pulse
striking the drones again doesn't pull it back.  For that, each of a
voice-led drone's notes plays on a channel of its own -- three spare channels
per drone, 17 to 31, which follow the drone's program, volume and fade and
are gated and ducked with it -- and glides by bending that channel.  A move
further than an octave, or any chord change that isn't a spoken number, is
struck again rather than glided.  Switching VOICE LEAD on or off strikes the
sounding drones' chords again, onto or off their voice channels, so the very
first change after has voices to glide.

`DOUB` (`P`) and `PRE UNIQ` (`[`), which the drones had no use for, are their
**trance gate**: the pad is chopped on the beat's grid, in 8ths with `P`, 16ths
with `[`, and the syncopated 1 . 3 4 with both -- or in jig time (`0`), where a
beat is three 8ths, those three, six 16ths, and 1 . 3 4 . 6. The grid is the
foot bass's, not an even one: the gate opens where the foot bass plays, the
upbeat a hair early, and in jig time the 8ths at 0, 21 and 45 of the beat's 72
subbeats rather than 0, 24 and 48, the lilt of a jig.  Only inside the beat the
last pedal hit started -- once the feet stop, the pad just holds.  It's on the
audio, per channel (`apply_trance_gates` in `macapi.h`).

`8` and `9` are cleared exactly like `I` and `O`, and `is_drone()` is what
the places that treat the drones specially ask.  Like the extra foot basses
their pseudo-notes aren't mnemonic: they're `w`-`z`.

### The Breath Gate

`` ` `` (green) is the Breath Gate: percussion that the breath plays, and
nothing else.  It opens a little way into the breath and shuts a little below
that, so a breath at the edge doesn't chatter.  It starts as the Brushes
alone: switch it on and blow to stir them.  With it selected the home row, in
blue, is its voices: percussion on `S D F` played by moving the breath rather
than by how hard it is, so holding it steady is silence, and the Noise Riser
on `G` (see [Builds and drops](#builds-and-drops)).  `J` and `K`, DOWNBEAT
and UPBEAT elsewhere but nothing here, are shakers: the Brushes on `J` and
the Tamb Shake on `K`.  The voices are layers: each key switches one on or
off, and any of them can play together.  The row below does nothing.

Blowing stirs the brushes round the head without letting up, the jazz
drummer's stirring the soup, faster and louder the harder you blow, and
nothing else: no slap or tap.  Blowing jiggles the tambourine in the hand, on
the beat's grid -- 32nds, or six a beat in jig time, at 116 BPM without the
pedals -- its jingles just touching each other at each turn of the hand just
past the gate, and clashing harder, more of them, and rattling on between,
until at 90% it's a rough, hard shake.  The brushes' stir and the tambourine
are the Mac's own sound: the stir noise through the head's swish and the
bristles' hiss, steady for a steady breath, and brighter and grittier the
faster it goes; the tambourine a dozen jingles each shaking on its own,
thrown against its pair a moment after the hand turns, its own moment,
bouncing back, and rattling between, each noise through two bands of its own
around 5kHz and 11kHz, as the soundfont's tambourine is.

It used to have a pad under all that, a drone chord that sounded only while
you blew, picked from the row below, and a Wobble bass on `H`.  Both are
gone: it's percussion only, all of it on the drums' stem.  It's still one of
the drones to the keys that select and clear it, with a channel nothing
plays on.

* **Guira** (S): a wire brush over a punched metal cylinder, each ridge a
  "tsch".
* **Guiro** (D): every fortieth of the breath's range it moves is one click, so
  slow is a ratchet and fast a zip.
* **Washboard** (F): the same over finer ridges, with a thimble on metal.

It's all its own sound, not fluidsynth's, so Sweep Bass leaves it
alone.

### Dig In

`6` has the selected endpoint sound only when you play hard, for an overlay
that comes in as you dig in.  A note struck at 80 or softer doesn't sound; from
there it fades in, and from 96 up it's as it would be without Dig In: at the
endpoint's usual fixed velocity, or as hard as it's struck with vel.  It's the
velocity that's scaled, so halfway is about 12dB down on most voices, and the
P-85's are mellower there too.  Each note goes by its own strike, so in a chord
only the harder notes come through, and a held note stays as it came in.

It's for the endpoints the piano plays -- Low, Upper, Overlay, the Keyboard and
Flex -- and for the foot basses and the arp, which go by the last kick, or with
Drum Chooses the last pedal.  The pedals top out at about 80, so they're
stretched to the piano's range first: silent up to about 50 on the pedal, and
full from about 60.  On the rest the key is drawn dead.  `F1` and `esc` switch
it off.  The two points are `DIG_IN_FROM` and `DIG_IN_FULL` in
`jammermidilib.h`.

### Sweep Bass

`4` (purple, like Pulse) is Sweep Bass, the breath sweep: a filter on
everything fluidsynth plays, but the Keyboard, that follows the breath
controller, and leaves it as it was when you aren't blowing.  It takes more and
more of the bass out the harder you blow (a high-pass from 10Hz up to 1.2kHz),
and lets it back in as you stop.  Not the whistle, which isn't fluidsynth's.
(There were two more, Sweep Treble on `6` and Sweep Peak on `7`, until Dig In
and the Keyboard wanted the keys.)

(Kick Duck, on `5`, ducked everything on each kick; it's gone, and the key
is [the Wind](#the-wind)'s.)

### Builds and drops

Prototypes for technocontra: ways into and out of a big moment that are all
played live.  None of them keeps going more than a beat past what you're
doing: the breath voices stop within a few milliseconds of the breath, and
the rest only ever fill the beat the last pedal hit started.

**The Breath Gate's voices.**  With `` ` `` selected, blue layers that can be
on together (see [The Breath Gate](#the-breath-gate)):

| key | voice | |
|---|---|---|
| `J` | Brushes | a jazz kit's brushes: blowing stirs them round the head without letting up, from a slow, soft stir just past the gate to a quick scrub at about three quarters of the breath, louder and brighter as it speeds up, and gone when you stop: only the stir, no slap or tap |
| `K` | Tamb Shake | a tambourine jiggled in the hand for as long as you blow: 32nds on the beat's grid, or six a beat in jig time, at 116 BPM without the pedals, the stroke out a little harder than the stroke back; from the jingles just touching just past the gate to a rough, hard shake at about 90% of the breath, rattling on between the turns of the hand.  The Mac's own sound |
| `G` | Noise Riser | noise through a band that rises from 300Hz to 12kHz as you blow harder |

With no pedals the grid is 116 BPM, from the start of the breath; with them
it's theirs, and carries on at their tempo if they stop while you're still
blowing.  The Noise Riser is the Mac's own sound (`builds.h`), summed in
after Sweep Bass, on the drums' stem with the rest of the
Breath Gate's percussion.

**Trance gate and voice leading** are on the drones: see [The drones'
pads](#the-drones-pads).

**The Vocoder**, on the whistle's `J`, plays the drones' chord with whatever
goes into the whistle's microphone: saws on the root, third (once the feet or a
voice have picked the chord, so it's known) and fifth, with noise in the top
bands for consonants, through 16 bands.  Each note is played in six octaves at
once under a fixed bell over pitch centred on 180Hz, like a Shepard tone: a
higher chord leans on its lower octaves, so changing chord changes the notes
but not the register.  A gate that settles on the room's noise floor -- the
quietest the microphone has been in the last 20 seconds -- keeps the band in
the microphone from droning the chord, without taking a long held note for the
room.  The level goes as the square root of the input, so it sits against the
foot bass at about +2 to +12dB across a 10x range of input, and it has its own
level, apart from the whistle's (`vocoder_gain`). It's a layer
rather than a voice: `J` switches it on and off over whichever whistle voice is
playing, and the two sound together -- or, over a breath voice, the vocoder
sounds while the breath voice breathes.  The lit voice key again, while the
vocoder's on, silences the voice and leaves the vocoder alone; any voice key
brings one back.  Switching the vocoder off after that leaves nothing playing,
and the status row says `silent`, until a voice key brings a voice back.

**Vocal effects** beside the Vocoder are on the row keys next to it,
`J K L ; '`, which the whistle has no other use for while it's selected.
Like the Vocoder they're layers over the whistle's voice, and any of them can
be on at once, side by side -- the Vocoder with Voice Bass under it, say:
each key switches its own on and off, each
fades in and out on its own, and the lit voice key again leaves them on their
own.  The Vocal FX menu checks each one that's on, and None switches them all
off.  They're in `voicefx.h`.

| Key | Effect | |
|---|---|---|
| `J` | Vocoder | the chord, played by the voice (above) |
| `K` | Robot | ring modulated with the chord: its root, with its third (once it's known) and fifth beside it, so it changes colour with the chord as well as pitch |
| `L` | Voice Bass | a bass an octave under the voice, following its pitch and nothing else: a sub where the voice sings, with the voice itself shifted down the octave on top |
| `;` | Saw Bass | the same pitch, an octave under, as two detuned saws through a resonant lowpass that opens from 120Hz to 2.5kHz as the voice gets louder: a growling, talking bass |
| `'` | Wah Bass | a saw through a lowpass that follows how bright the voice is, rather than how loud, so vowels and consonants wah it |

Voice Bass finds the voice's pitch itself -- YIN, 70-700Hz, every 5ms, on the
input taken down to 12kHz -- since the whistle's detector only covers a
whistle's range.  The sub is a sine with a little of its octave, so it still
carries on a PA that can't reproduce the fundamental, gliding after the voice
over 8ms and following its level.  The voice goes down the octave through a
two-grain shifter whose grains are three of its periods long.  Where there's
no pitch, a consonant or a breath, the sub holds the last for 60ms and then
fades, while the shifted voice carries on.

They share the Vocoder's gate, so the band in the microphone doesn't reach the
PA through them, its level and the whistle's volume keys, and a gain
that meets the microphone halfway, as it does.  They're all on the
**synths' stem** ([Audio output](#audio-output)), whichever voice the
whistle is on.  `make voicefx-levels && ./voicefx-levels` plays the
kept number clips through each and says how loud each came out against the
Vocoder, by perceived loudness; they're levelled to within 1dB of it.

**`F2`**, while the whistle's selected, picks which input the Vocoder and the
effects hear: `FX MIC 1`, the whistle's own, or `FX MIC 2`, the audio
device's second input, so a vocal mic there can go through them while the
whistle mic stays on the bass.  The whistle, the breath voices and speech
recognition always listen to input 1.  It's dead on a device with one input.

**Whistled notes don't go through them**, while they share input 1 with the
whistle and the whistle is playing something -- a voice, or Whistle Breath; not
with it off, or its voice silenced under the effects, when there's no whistling
to keep out.  While the whistle's pitch detector is sure it's hearing a whistle
-- it's committed to a note, or its confidence is over 0.8, which comes a
median 4ms into a note where committing takes 13-22ms -- the effects' input
fades out within a millisecond, and stays out 80ms after, for the note's tail.
The effects hear their input 5ms late, so that's mostly down before a note's
first sound reaches them -- always, so the guard coming and going doesn't jump
them.  On whistle-synth's recordings, none of the whistling gets through; on
the kept number clips, 98% of the voice does.  On input 2 there's no guard:
singing there while you whistle on input 1 is left alone.

**The Vocal FX menu** has all of this apart from the whistle: which effect is
on (or None), which input it hears, the effects' volume, and a **gate** of
their own, from -70 to -10dBFS peak, which nothing quieter opens.  That's on
top of the gate that settles on the room: with a band that never stops, the
room is the band, and the room gate never shuts it out.  The whistle row
shows the effects' input as `fx -NNdB` while one is on; set the gate a little
above what it reads between phrases.  It starts at -54dB, where the gate was
fixed before, and is remembered.

### The jaw harp's voices

The jaw harp (`Q`) has voices of its own, since it plays down at C1-B1, struck
again each beat with PULSE, where most of the usual ones are slow to start or
mud: Charang `A`, SynBass 1 `S`, Bari Sax `V`, Saw Lead `B`, Tuba `N` and Bass
Trombone `M`, and Blown ones of those two, `X` and `C`, with the rest of the
voice keys empty.  SynBass 1 and Saw Lead sit higher, as if OCT+ had
been pressed once, on top of any presses of your own, and CHORD takes each up
its own way: two octaves, as everywhere else, for Charang and Bari Sax; one
for SynBass 1, the Tuba and the Bass Trombone; none for Saw Lead.  Charang,
the Tuba and the Bass Trombone are levelled to Bari Sax, by perceived loudness
where they play (`JAWHARP_VOICES` in `jammermidilib.h`).

The Tuba and the Bass Trombone are [the Wind](#the-wind)'s, the two of its
instruments that go down to C1 (the next lowest, the bassoon and the horn,
stop at A#1).  They're blown as they are there, brighter as well as louder the
harder you blow, or by PULSE's swell, and each strike is tongued.  It's the
jaw harp's breath that blows them, though, so as with its other voices
there's none while the Wind itself is on (`windchannel.h`).

The Blown Tuba `X` and Blown Bass Trombone `C` are the same two played more as
the Wind is, and as loud as they are there.  Where the others are struck once
there's enough breath and let go when it stops, on these the note is there all
along and the breath alone sounds it, from nothing up.  A new note is slurred,
unless it's a bass key struck with no other down: that's tongued, the same note
again too, and how hard it's struck is how quickly it speaks and whether it's
an accent.  Letting the key go doesn't stop it, since the note is the jaw
harp's, and the breath is still there for everything else that uses it.

### The Keyboard

`7` is the Keyboard, `K`: the piano's own sound, played by jammer rather
than by the keyboard, so it's the same piano whatever keyboard a gig
supplies.  Every note the piano plays, as hard as it's struck (VEL is on
from the start), on the P-85's Grand Piano 2; shift-`7` and `N` puts it on
E.Piano 2, and `M` back ([the P-85's voices](#the-p-85s-voices)).  It's 2dB
under where those voices sit on the other endpoints, and the piano's sustain
pedal is its.  The other voices it has are Drawbar `F`, Rock Organ `H` and
E. Piano `C`, with Drawbar 4dB and E. Piano 6dB lower than the usual levels
would put them; the rest of the voice keys are empty.

It's an endpoint like the others -- toggled, shift-selected, `-`/`=` for
its volume -- but with a stem of its own, the keys' ([Audio
output](#audio-output)), and Sweep Bass doesn't touch it.  After a reset it's on only where that stem has an output to itself,
which means playing into VSL Mixer, in any mode but F: sharing an output it
would be doubling a keyboard that's playing its own sound out of its own
jacks.

### The P-85's voices

`N` and `M` are two voices captured from my Yamaha P-85, on any endpoint (they
replaced Bass Lead and Tubular Bells).  `N` is its E.Piano 2, a Rhodes-like
voice, captured key by key for its bark.  The P-85 builds it from four velocity
layers, each its own recording -- 1-60 nearly a sine, 61-81 a little brighter,
82-112 the growl, 113-127 the full bark -- switching abruptly between them,
with velocity otherwise only scaling the level, by one curve on every key.  The
bark is strongest from A2 to A#4; below C2 the top two layers sound alike.
Each note is a recorded attack and then a short loop under an exponential fade,
4.4dB/s up to E4 and faster above (about 32dB/s at C8), the same in every
layer.  The soundfont does the same thing -- per key and layer, the first 0.4s
of the capture and one loop, with the SF2 volume envelope doing the fade -- and
matches a velocity sweep of C4 to within about 0.4dB per harmonic.  So turn on
VEL (`.`) for it, or every note plays at 75, in the second layer, and never
barks.  `M` is its Grand Piano 2 from B2 up: one recording per group of keys,
and for softer notes the same recording through a gentle lowpass that opens
with velocity (fully from ~113), with a velocity curve that differs by key; the
soundfont matches the P-85 within about 0.4dB in level and 1.3dB in tone
(1/3-octave bands).  Below B2 it's my Yamaha P-121's Piano variation 1, which
plays the same recordings as Grand Piano 2 from B2 to G6 but its own in the
bass, which I preferred 20 times out of 20 in a blind test.  It joins at B2
with variation 1's own balance between bass and middle, on Grand Piano 2's
velocity curve (`gp2-hybrid-sf2.py`).  Both are at CC7 97 (`voices.h`): Grand
Piano 2 levelled to Bari Sax by perceived loudness at Overlay's velocity, and
E.Piano 2 2dB under that, by ear, for its sharp attacks; FluidR3's E.Piano on
`C` is about 5dB louder than Bari Sax.  Both are mono, for jammer's
one-side-per-voice panning.  They're their own soundfonts, bank 100 programs 0
and 1: `samples/p85-epiano2/p85-epiano2.sf2` (20MB, built by `p85-sf2.py` from
352 recordings, 570MB; needs numpy, scipy and soundfile) and
`samples/p85-gpiano2/p85-gpiano2.sf2` (125MB, built by `gp2-hybrid-sf2.py` from
Grand Piano 2's soundfont -- itself built by `p85-gpiano2-sf2.py` from 176
recordings, 420MB; needs numpy and soundfile -- and the P-121 variation 1
soundfont).  The P-85 stops at A0, but both go down to E0, for keyboards that
do: A0's sample stretched down (`--low-key` sets the lowest).  MIDI to a P-85
ignores its panel buttons: E.Piano 2 is bank LSB 122, program 4 (0-based),
Grand Piano 2 LSB 112, program 0, and with nothing sent it plays Grand Piano 1.
`samples/` is gitignored and never goes into Jammer.app: Yamaha's manual allows
copies of its sounds for personal use only.  Jammer looks for them beside
FluidR3, then in `~/code/jammer`, or at `$JAMMER_P85_SOUNDFONT` and
`$JAMMER_P85_GP2_SOUNDFONT`; without them `N` plays FluidR3's E.Piano and `M`
its Grand Piano.

### The Wind

`5` (pink) is the Wind: a wind instrument, played the way one is.  While
it's on, the piano's keys from D3 up are its fingers and nothing else's --
Flex, Upper, Overlay and the Keyboard don't hear them -- and the breath
controller is its breath and nothing else's: Flex, the jaw harp, Sweep Bass,
the Breath Gate, the drum's breath fill and breath hard, and the mandolin's
Breath FX are all told nobody's blowing, until it's off again.  The keys
under D3 go on choosing the bass, and playing whatever plays them.

* **The breath** is how loud it is, and how bright, all the way: no breath,
  no sound, whatever's held.  The tone starts just above nothing, is at pp a
  sixth of the way up, at mf a bit past half and at ff with all of it
  (`WIND_SPEAK`, `WIND_PP` and `WIND_MF` in `wind.h`).
* **One note at a time**: the newest key down.  Let it go with another still
  held and it falls back to that one, so a trill is one finger held and one
  moving.
* **A key struck with another held is slurred**: the pitch moves, the tone
  doesn't stop.  **A key struck from nothing is tongued**, the harder the
  strike the quicker, and letting every key go stops the note as a tongue
  does, breath or no breath.  So a phrase can be
  articulated with the fingers, the breath, or both.
* **A hard strike is an accent**: from a bit over a medium strike up, the
  note starts louder and brighter than its breath, up to 2dB and most of
  half a dynamic, for a twentieth of a second (`WIND_ACCENT_*`).  And it
  starts sharp and settles, from a softer strike up than that: as much as
  40 cents, gone in a few hundredths of a second (`WIND_BLIP_*`).
* **A soft strike speaks slowly**, and starts dark: the softest takes most
  of a tenth of a second where the hardest takes three thousandths
  (`WIND_ATTACK_*`).

Shift-`5` selects it, as toggling it does, and then:

| key | voice | |
|---|---|---|
| `A` | Clarinet | where it starts |
| `S` | Flute | with vibrato |
| `D` | Alto Sax | with some |
| `F` | Soprano Sax | with some |
| `G` | Trumpet | with a little |
| `H` | Oboe | with some |
| `Z` | Bass Clarinet | an octave down |
| `X` | Bassoon | an octave down, a little vibrato |
| `C` | Horn | |
| `V` | Trombone | an octave down, a little vibrato |
| `B` | Bass Trombone | an octave down |
| `N` | Tuba | two octaves down |
| `M` | Alto Flute | with vibrato |

`]` and `\` are its octave, on top of the voice's own, which is there to put
the instrument's range under the keys; `-` and `=` its volume, 2dB a step.
Past the ends of an instrument's range it carries on with the spectrum of
its last note, which is a bigger or smaller one of it more than a higher or
lower note.  Vibrato comes in once a note has been held a quarter of a
second, as a player's does, and there's less of it on a quiet note.

The voices are as loud as the clarinet, on average: `make windlevels &&
./windlevels` measures them and says what would make them so, and
`WIND_VOICE_LEVEL` in `wind.h` is where that goes.  Each has one gain, so it
keeps its own balance of loud and soft and of high and low.  But the tuba and
the bass trombone get far louder from mf to ff than a clarinet does, so the
top of theirs is cut off: all of the breath is a third of the way from mf to
ff, and they never get to their brassiest.

It's on the synths' stem, as a source of its own, Wind, with a trim.

**How it's made.**  Not samples, and not a model of a bore and a reed, but
the instrument measured: `wind-tables.py` takes the University of Iowa's
[Musical Instrument Samples](https://theremin.music.uiowa.edu/MIS.html), each
instrument in an anechoic chamber, every note at pp, mf and ff, and finds
how strong each harmonic of each is, and `wind.h` plays those harmonics, each
as strong as the table says for the breath as it is right now -- between the
three dynamics, and from pp on down to nothing.  So a crescendo is what it is
on the instrument, the harmonics coming in one after another, rather than
one recording turned up.  On top of that `wind.h` has what moves: tonguing,
accents and slurs, vibrato, the pitch's and the harmonics'
small wander, and going a little sharp when it's quiet.  The tables,
`wind-voices.h`, are checked in; `python3 wind-tables.py` makes them again,
fetching the recordings (530MB, into `samples/iowa-mis`) if they aren't
there; they're also kept in my Google Drive, in
`electronic-instruments/iowa-mis-winds`.  It needs numpy and soundfile.
Iowa's recordings "may be downloaded
and used for any projects, without restrictions", so unlike the rest of
`samples/` what's made from them can be in git and in Jammer.app.

Another instrument is another table: recordings of anything else -- each
note, held steady, quiet, medium and loud, at one gain -- would do as well.

### The whistle bass

`1` is a whistle-controlled bass synth: whistle into the microphone and it
plays the note you whistled, an octave or three down, through one of ten
voices.  The engine is [whistle-synth](../whistle-synth)'s -- `pitch.c`,
`synth.c` and `engine.c` compiled unchanged from that repo, which makes jammer
the third front end onto them after its own command-line build and its Mac
app.  `make` expects it at `../whistle-synth`; set `WHISTLE_DIR` if it's
somewhere else.

It's an instrument on the keyboard but **not an endpoint**: endpoints are
fluidsynth MIDI channels and this one makes its own sound, so `jammermidilib.h`
doesn't know about it.

* `1` switches it on and off.  Shift-`1` selects it, the same way shift over an
  endpoint's key selects that endpoint.
* **While it's selected** the voice keys pick its ten voices -- Bass,
  Octaveless, Reese, 808, FM, Sub FM, Square, Drawbar, High Drawbar, Accordion
  on `A S D F G H` and `Z X C V`, or the breath voices on `N` and `M` (see
  [Breathing into the microphone](#breathing-into-the-microphone)), or **Pass
  Through** on `B`: the microphone itself, 6dB under the whistle's level so
  it's less likely to feed back; `J K L ; '` layer the Vocoder or one of the
  effects beside it over whichever it is (see [Builds and
  drops](#builds-and-drops)); and `]`/`\` and `-`/`=` move its octave and its
  volume.  The per-endpoint flags go dark, because the endpoint they'd act on
  isn't what's on screen.  Shift over any endpoint's key hands the keys back.
* The voices are looked up **by name** in whistle-synth's presets table at
  startup, not by index: presets there have come and gone, and an index that
  shifted would put a different instrument under every key.

The status row under the audio row shows whether it's running, what it's
listening to, the level the detector is hearing while you play, and the note
it's currently finding.  A dot fills while the gate is open, so you can see it
trigger without listening for it.

### The mandolin

Left `option` is the mandolin: whatever comes into the audio device's second
input, played out of the **right** side of the main output, which it shares
with the drum, or with `TB` on -- `F2` while it's selected -- out of the
talkbox (see "The talkbox" below).  It's on from the start; left
`option` switches it off and on, and shift-left `option` selects it, the way
`1` and shift-`1` do the whistle.  Right `option` does nothing.  Like the
whistle it isn't an endpoint (`mandolin.h`).

While it's selected its voices are on the keys, each on and off by itself,
any of them at once, and the mandolin plays under all of them but the Tuner:

| key | voice | |
|---|---|---|
| `Z` | Tuner | mutes it, all of it, and puts a tuning guide over the top of the keyboard: the note, a needle from -50 to +50 cents, and which of G D A E it is |
| `X` | Boost | about 6dB louder, the mandolin and everything on it |
| `J` | Vocoder | the whistle's, played by the mandolin, 9dB hotter than it comes in |
| `A` | Bass | the whistle's Bass voice, following the mandolin down to 190Hz, just under its G, and two octaves under it, so the low G is a bass's G1; the mandolin goes into it 15dB hotter than it comes in |
| `S` | Synth | a synth pedal: jammer's chord -- its root from C2 up and one and two octaves above, and its fifth, never its third -- in pairs of detuned saws through a resonant lowpass, played by the mandolin: as loud as it's played, the filter from 200Hz to 5kHz over the 40dB above the gate, so each strum is a stab.  Only as much as what's played is pitched -- the same test as Shimmer's -- so chops and scratches leave it silent.  The chord the feet or a voice chose, so it's in tune whatever you voice |
| `D` | Drone | sympathetic strings: one on every note from C3 to B5, each a delay a period long fed back through a gentle lowpass, but only those on the chord's root and fifth -- never its third -- are fed and ring, for about four seconds, so what you play in the chord rings on after it; the rest die in a fifth of a second.  A chord change damps the old chord's strings and lets the new one's ring, in tune from the start |
| `F` | Shimmer | a reverb whose tail climbs an octave each time round, fed only what's pitched -- how periodic the last 20ms has been -- so scratches stay dry; switched off, it rings on |
| `C` | Breath FX | a setting rather than a sound: the breath controller (or the whistle's breath voices) brings the effects in.  At rest there are none, just the plain mandolin, dry; as you blow they come in, up to 300% at full.  The voices go from silent; The Resonator crossfades in from what goes into it, all of the way by a third of the breath and louder after that.  Drive it pushes instead: from a light edge at rest to a fuzz at full, about as loud all the way.  The tremolos it deepens, from none at rest to all of it by a third of the breath.  It follows the breath over about 40ms, so the controller's steps, and its flicker near rest, glide rather than crackle.  The Bass it switches instead: no breath, no bass, and any breath at all, all of it.  And the Leslie it spins, below |

And effects on the mandolin itself rather than voices beside it, on the rest
of the bottom row and on `H`, one after the other in a pedalboard's
order, each crossfaded in and out:

| key | effect | |
|---|---|---|
| `V` | Drive | an overdrive, a Tube Screamer's shape: the lows kept out, the mids pushed hard into a soft clip that's a little uneven, and a lowpass after for the fizz, 6dB over the mandolin.  Set for an electric mandolin into an interface's instrument input, around -20dB peak.  With Breath FX the breath sets how hard it's pushed |
| `H` | Resonator | the mandolin through a string on each note of the chord from C3 to B3, whose harmonics cover the rest, ringing for most of a second, with only a little of the mandolin straight: a metallic halo that follows the changes |
| `,` | Harm Trem | a harmonic tremolo, a brownface Fender's: the lows and highs swelling in turn, once a beat, the lows on it, split at the chord's root between 350 and 700Hz |
| `.` | Tremolo | the level, twice a beat, three times in jig time, full on each 8th and down to a sixth between |
| `N` | Leslie | a Leslie at fast: horn and drum split at 800Hz, spinning at 6.8 and 5.9 times a second, each swinging in pitch and level.  With Breath FX the breath is its motor: at rest it turns at chorale, about 0.8 and 0.7 times a second, and blowing pushes it towards fast, the harder the faster.  The rotors have their inertia: the light horn spins up in about a second and down in a little more, and the heavy drum takes four or five seconds to get up to speed and longer to coast down, so it's only fully fast once you've blown hard for a while |

They're at about the mandolin's own level (Shimmer 4dB under), from
`make test-mac`'s synthesized strums; by ear is still to do.

The two tremolos keep a beat of their own, at the pedals' tempo,
leaning into step with the pedals' beat while they keep it -- never more
than a quarter faster or slower, so a tremolo never jumps -- and going on at
the last tempo when they stop, 116 BPM before there's been one.

The voices -- Vocoder, Bass, Synth, Drone and Shimmer -- go to the
synths' stem, since the mandolin itself is still heard under them on its
own.  The chain is the mandolin itself -- Drive, Resonator, Harm Trem,
Tremolo, Leslie, in that order -- so it stays on the mandolin's stem with
it.  Every output goes through a limiter that holds it under -1dBFS -- down
at once on a peak and back up over 80ms -- so Drive, Boost or the volume
turned up never clip, with whatever else is on that output.

The copied ones are instances of their own, so the whistle's can run at the
same time on input 1.  They have a gate of their own, **Mandolin gate** in the
Vocal FX menu, under the whistle effects' one and working the same way, from
-70 to -10dBFS peak and remembered.  It's only for the three that make
something out of nothing: the Bass, whose pitch tracker would play the room
as notes, and goes through it ahead of its own detector and its 15dB; the
Vocoder, which brings a quiet input up, and whose gate is moved up by its
9dB, so it goes by the mandolin as it comes in too; and the Synth, which
would play the chord from the room.  The rest pass what
comes in, and quiet in is quiet out.  The audio row shows the
mandolin's input as `in -NNdB`; set the gate a little above what it reads
between tunes.  The
audio row also says whether it's on, which voices are, where they're going,
and "no input 2" on a device without one.

**Mandolin > Record Mandolin** records the second input as it comes in,
before any of this is done to it, until it's chosen again: 32-bit float mono
WAVs at the rig's rate, as the number clips are, in `~/Library/Application
Support/com.jefftk.jammer/mandolin/`, named for when they started.  **Show
Recordings in Finder** opens that folder.  The audio row shows `● rec` and
how long while it's going.  They're for trying the effects against real
playing rather than `make test-mac`'s synthesized strums.

### Breathing into the microphone

The whistle's `N` and `M` turn the microphone into a **breath
controller**, so everything the breath drives --
Flex, the jawharp, Sweep Bass on `4`, the Breath Gate and its builds --
follows what the microphone hears.  Nothing reaches the audience but what the
breath shapes.  The whistle has to be on (`1`) for them to breathe; switching
it off, or to another voice, lets the breath come to rest.  A real breath
controller plugged in alongside still works, the two taking turns.

* **Whistle Breath** (`N`) is how loud you're whistling, counted only while the
  whistle's pitch detector hears a whistle -- a note inside the whistle's
  range, above its gate.  Talking is far below that range, so calling chord
  numbers doesn't breathe.  It has its own **Whistle Breath gate** and **full
  level** in the Whistle menu, apart from the bass's: a breath wants to start
  on the quietest whistle and leave room above it to whistle harder, where the
  bass wants a strict gate and a full level it reaches easily.  They start at 8
  (6x the room) and 5 (0.220).
* **Blow Noise** (`M`) is a layer rather than a voice: `M` switches it on and
  off over whichever whistle voice is playing, so a whistled bass line goes on
  while you blow, and the status row adds `+blow`.  (Over Whistle Breath, which
  is silent, Whistle Breath has the breath controller, there being only one.)
  It's how hard you're blowing into the microphone, counted as far as what
  comes in is broad noise: its energy spread evenly across six octaves from
  250Hz to 8kHz.  A whistle or a vowel doesn't count, but an "f", "th" or "s",
  or the breath before a word, does: they're short blows.

Blow Noise answers at once, with nothing waiting to be sure it's a breath,
and has its own **Blow gate** and **Blow full level** in the Whistle menu: the
level where breath starts, 0.0028 to begin with, and the level where it's
full, 0.110.  The status row's level is the microphone's own while it's on:
set the gate a little above what it shows while you're quiet, and the full
level a bit above what it shows when you blow hard.  Breath goes evenly in dB
between the two, and the status row shows the breath being sent.

So calling a chord breathes a little.  `make breathmic-eval &&
./breathmic-eval` runs both over synthetic noise and over the spoken number
clips the speech recognizer has kept, and says how much breath each found.  On
the 151 single numbers so far, at the default knobs: Whistle Breath never
opened the Breath Gate; Blow Noise opened it on nearly all of them, for about
460ms, peaking at 67 of 127 on average.  A higher Blow gate trades sensitivity
for less of that.  Pass it `.wav` or whistle-synth's `.f32`
recordings to try others.  The detectors are in `breathmic.h`.

### The Whistle menu

**Which input.**  Left to itself it takes the Scarlett, not the system
default, for the same reason the output side doesn't follow it on the way
out: the system default on a laptop is the built-in microphone, which
is a foot from the speakers and pointed at them.  Matched the same way
`resolve_audio_device` matches an output -- an exact name or any substring, so
"Scarlett" finds "Scarlett 2i2 USB" -- and `$JAMMER_WHISTLE_INPUT` names a
different one.  Picking a device from the menu pins it for good; **Automatic**
at the top of the menu goes back to taking whatever the rig has today, which
is also what happens if the device you pinned isn't plugged in.  With no
Scarlett, an AudioBox 1818VSL will do; and while the output is playing into
VSL Mixer (below) the 1818 comes first, so its inputs 1 and 2 are what the
whistle and the mandolin hear.

Everything else here describes the microphone and the room rather than the
tune, so none of it is on a key: the gate (how many times the
room noise a note has to be -- the same number on any microphone -- from
4.7x at 9 to 37.7x at 0, 2dB a step; five steps stricter than whistle-synth's
own knob, whose 0 is 5 here, since that ran out on a loud stage), the
full-blow level (set it a bit above the level the status row shows while you
whistle hard), and the range of notes to believe.  Plus "Raw input", which
passes the microphone straight through for checking that it's live at all.

The whistle's level is **separate from the global volume**, deliberately:
it's a second synthesis engine, and the balance between it and fluidsynth is
something set once (`whistle_gain`) and then left alone while the global knob
moves everything fluidsynth plays.  `-`/`=` are the per-instrument trim on
top of it, the same way the endpoint volume keys sit on top of the global
slider.

That trim starts at the **top** of the engine's 0-9 knob rather than the
middle, which is the opposite of what whistle-synth's own app does.  There the
knob is the master and you turn it up; here the whistle has to sit against
fluidsynth, and that app's default of 5 is `0.198` -- 14dB down before it
reaches the mix, which is audibly buried under the rest of the rig.  There's
nothing above the top to default to either: the engine clips at ±1 *after* its
own volume, so step 9 is its full scale, and the only way to be louder than
that is the slider, which would be clipping to do it.

#### Getting the level right

The control that sets the whistle's level is **not** its volume knob -- it's
the full-blow level in the Whistle menu.  The voice spends the player's breath
on loudness and brightness, so a full-blow level set above what the microphone
actually delivers leaves it permanently dark and quiet however far up the
volume goes.  `./whistlelevels` measures it, by perceived loudness, against
the foot bass as `jml_setup` leaves it:

| input peak | step 0 | step 2 | step 5 | step 9 |
|---|---|---|---|---|
| 0.300 | +3.9 | +3.9 | +3.5 | −7.1 |
| 0.100 | +3.9 | +3.0 | −4.9 | −16.0 |
| 0.030 | −0.8 | −6.2 | −14.6 | −25.4 |
| 0.010 | −9.5 | −15.1 | −23.2 | −33.4 |

dB relative to the foot bass; 0 is matched.  Two things fall out of it:

* **The engine has plenty of level** -- it beats the foot bass by about 4dB --
  but only if the input reaches it.  Every 10dB of input lost costs very
  nearly 10dB of output, and no volume control gets it back.
* **The input level is the thing to fix first.**  The status row shows what
  the detector is hearing while you play, peak-held for a second and a half so
  you can whistle at it and then go and type the number in.  A strong whistle
  into a working input reads somewhere around 0.03-0.3.  If it reads 0.001,
  that's a microphone or an input-gain problem and nothing in here will
  rescue it.

The default full-blow step is **2**, not whistle-synth's own 5: that app's 5
is 0.22, a vocal mic at the lip, and against fluidsynth it costs 8dB even with
a good microphone.  The bottom of the knob isn't free either -- full-blow is
what the voice's dynamics are measured against, so setting it under what you
actually deliver leaves you permanently maxed out with nothing left to play
with.  It's a per-rig number: set it just above what the status row shows
while you whistle hard.

#### How it gets out

There's no second audio device and no second output stream.  fluidsynth
already hands jammer a render callback; the whistle is summed into those same
buffers after fluidsynth has filled them, so it comes out of whatever the
Audio Output menu picked.  The microphone is one AUHAL input unit of its own,
reaching the output thread through a lock-free ring -- which is only tolerable
because of how the engine is built: the synth free-runs and never reads the
input, so a resynced sample perturbs the pitch detector for one analysis
window and never reaches the output directly.

#### Latency

The whistle adds, on top of whatever fluidsynth's output is already doing, the
microphone's own block plus what the ring holds between the two threads.  The
status row shows it as `+N.Nms`, and the console prints the breakdown at
startup.

Three things set it, and the third was by far the biggest:

* **The microphone's block size**, which the device picks unless asked.  512
  frames on the Mac's built-in microphone, which is 10.7ms before the detector
  has even seen the sound.  Jammer asks for 64.
* **The ring** between the microphone's thread and fluidsynth's, which has to
  hold at least one output block (the consumer takes a whole one at once) plus
  one input block.
* **fluidsynth's output block**, which is what makes the ring big.  Its
  CoreAudio driver never asks for a block size, so its client inherits the
  device's -- and a 512-frame default costs 10.7ms on the way out *and* forces
  the ring to hold another 10.7ms on the way in.  So jammer sets the output
  device to 64 frames before fluidsynth opens it.

Setting `audio.period-size` instead does not work: the driver opens happily
and then never asks for a sample.  That was already written down here, and it
was re-measured rather than taken on trust -- it is still true.  Going in
through the device is the way that works.

Measured on a Scarlett 2i2 at 48kHz, whistle-added latency:

| | input block | ring | added |
|---|---|---|---|
| before | 512 | 1024 | 32.0ms |
| microphone asked for 64 | 64 | 576 | 13.3ms |
| output device asked for 64 too | 64 | 128 | **4.0ms** |

Plus 4.0ms of detection lag, which is the analysis window rather than
buffering -- the synth free-runs, so that is how late it hears about a pitch
change, not something held up on the way through.  It moves with the note
range: reaching further down costs a longer window.

Because a small block is exactly the setting `macapi.h` warns can leave a
device open but silent, jammer checks that audio is actually flowing after the
synth starts, and puts the device's block size back and reopens if it isn't.
`$JAMMER_OUTPUT_BUFFER` overrides the 64, and `0` leaves the device alone.
Both devices are restored on the way out.

**The microphone picks the sample rate.**  The detector works out how fast the
signal is wiggling in samples, so it has to agree with the rest of the rig:
hand it 48kHz audio while it believes it's at 44.1kHz and every note comes out
a semitone and a half sharp, and resampling would be latency on the one path
where latency is the whole point.  So jammer reads the microphone's rate at
startup and runs fluidsynth at that -- which means the ordinary case changes
no device settings at all.  Switching to a microphone that runs at a different
rate asks that device to change; if it won't, the whistle doesn't start and
the status row says which rate it wanted.  (Note that this is a change for the
rest of the rig too: fluidsynth used to always run at its own default of
44100.)

### Speech recognition

There are two keys, which can be on in any combination: `F3`, number
recognition, is for choosing the chord by calling numbers, and `F8`, speech
recognition, is for spoken commands.  It's the same recognizers listening
either way -- the keys only say which of what they hear gets acted on -- so
with just `F8` on, a number said to the room does nothing.  Both listen on the
whistle's microphone, which has to be set up, though the whistle bass doesn't
have to be on.

`F3` is Drum Some (`F5`) with your voice choosing the chord instead of pedals
1, 3 and 4, which go back to only keeping time.  So it's one of the three ways
of choosing the chord, with `F5` and `F9`: switching one on switches the
others off.  `F8` stays as it was.

Say a Nashville number, one to seven, and the chord goes to that degree of the
major key on the root -- 1 I, 2 ii, 3 iii, 4 IV, 5 V, 6 vi, 7 vii° -- whatever
the arrow keys say.  Only the words and digits count, not "to" or "for", so
talking to the room doesn't change chords.  It's Apple's on-device speech
recognition (`speech.h`); the first time it starts, macOS asks permission.  So
that a bare `jammer-mac` can ask, `Info.plist` is linked into it, which also
means running it from a terminal now shares `Jammer.app`'s saved settings.

With `F8` on, any button can be pressed by saying "press" and then its name:
"press foot bass", "press drum some", "press octave up".  "select" instead of
"press" is shift-click, for the buttons where that means something.  "change
key to B" and "change mode to minor" do what the key picker and the arrow
keys do; only the natural keys, with no sharps or flats.  Without the
lead-in words a name does nothing, so talking to the room is safe.  These
happen the moment they're heard; only numbers wait for the beat.  A lead-in
followed by no name it knows -- a name misheard -- is dropped along with
everything after it, so "press bass one" for a misheard "SynBass 1" can't
turn into a change to the I.

A button's name is what's written on it right now, so the voice keys answer to
the drum kits, the drones' pads or the whistle's voices when those are showing
("press warm pad" with a drone selected).  Labels that are abbreviations,
symbols, or cut short to fit also answer to spelled-out names -- "volume up",
"octave down", "clear endpoint", "electric piano", "speech recognition" (F8),
"number recognition" (F3),
"drum chooses notes" (F9), "frequency modulator", and "synth bass 1" or
"bass 1" for SynBass 1, since the recognizer doesn't know "synbass" and
drops it -- listed in
`SPOKEN_ALIASES` in `keypad.h`.  Spaces and number words don't matter: "room
two" is Room 2.

No button's name is the start of another's, in any selection state, and a
test holds that: a name that's the start of a longer one has to wait to see
if it's going to grow, and saying the longer one with a pause in the middle
would press the shorter.  Keys and modes don't wait either: the modes'
names are all different from the start, and a key is always one word -- only
the natural keys, no sharps or flats -- so "change key to E" is E at once
rather than maybe the start of "ef".

The recognizer is given a dictionary of every phrase it should expect, so that
"press foot bass" beats "press foot base" and "arpeggiator" beats "or
educator".  `speechphrases` prints the phrases from the jammer's own tables, so
renaming a button renames it for the recognizer too; `speechmodel.swift`
(Swift, since that's the only way Apple offers) turns them into training data,
`speech-model.bin`, with pronunciations for the unusual words from
`SW_PRONUNCIATIONS` in `speechwords.h`; and at startup it's compiled into a
custom language model on the Mac that runs it, once per version of the data.
Since macOS 27.2 the speech service will only do that for a process in the App
Sandbox, which jammer isn't, so the compiling is done by `speechcompile`, a
small sandboxed helper beside the executable (`speechcompile.swift`): the
training data goes into its container,
`~/Library/Containers/com.jefftk.jammer.speechcompile`, and the compiled model
is read back from there.  `make run-mac` and `make app` build both.  The same
phrases go to the recognizer as hint words too.  On top of that, once "press"
or "change key to" has been said, sound-alikes count -- "base" for "bass",
"for" for 4 -- though never for a bare number.  The speech row shows the words
it's hearing, and flags it while the dictionary is still loading or couldn't be
loaded.

Speaking is played, not just said.  Only what's loud enough to be said right
into the microphone reaches the recognizer -- the gate, set from the Speech
Recognition menu and shown as a white tick on the speech row's meter, which
brightens while it's open.  It starts strict, at -20dBFS peak, so a caller
across the room doesn't count.  And a number lands on the
pedal beat nearest 1.7 beats after you *start* saying it, whichever
recognizer heard it: a word started anywhere from 2.2 to 1.2 beats before a
beat lands on it, however long the word took or the recognizer did.  So
call "four" a beat and a half or so before the change.  Not one beat on,
because a number and the moment it takes to be sure of it run about
450-650ms, the better part of a beat at dance tempos.  The nearest beat
rather than exactly so many beats on because nobody starts a word to the
millisecond: landing exactly two beats after each put most changes between
beats, a couple of hundred milliseconds off the band.

Even so, calls spread over a whole beat, so one whose time falls near the
halfway point between two beats could mean either -- and there the music
decides.  Chords last a multiple of two beats (four or eight, mostly, and
runs of two-beat ones), and a tune doesn't gain or lose beats, so jammer
counts pedal beats and learns where in the bar changes have been falling
from the calls that were clear, over the last 128 beats; a borderline call
goes where they've been going.  The more calls have agreed, the more it
trusts that: with none, every call goes by its time; after eight, all but
the ones right on a beat follow the bar.  One or two changes out of step
are taken as mistakes, three in a row as a beat dropped, and it starts
over whenever the pedals stop.  Over five recordings that took the calls
landing on the beat meant from 125 of 163 to 148; most of the rest were
started less than a beat ahead, which nothing can land on time.  Keep the
word short, though: a drawn-out "fooour" may not be heard in time, and if
the beat's gone by it's the next one, never the moment it's heard.  Without
the pedals it's 1.7 beats of 116 BPM after the onset.  On the beat itself:
each pedal hit is a beat, and once the landing is within a quarter beat the
next pedal makes the change inside the beat, just before its notes, since
arriving a few milliseconds after it would only be heard on the next note;
a pedal that hasn't come by the landing's time finds the change already
made.  The speech row shows a change that's
waiting with "…", and jammer's output logs the timing of each: when the word
was heard and landed, against its onset.

Numbers also have a faster way in than Apple's recognizer: `numrec.h`, which
knows only one to seven, in your voice, and hears them 40-180ms after the
word ends -- as soon as it can be sure the word is over, which for "six",
with its "k", is longer than for "two".  What it hears lands as above, from
the onset its detector found.  Apple's recognizer hearing the
same word a moment later is ignored: the same word, by where it was said,
so a second number called straight after still counts.  It needs nothing of
Apple's, so if speech recognition isn't authorized, or Apple's service
stops mid-set, numbers go on working and the speech row says "numbers
only".  Anything it isn't sure of it leaves
to Apple, whose word lands from the same onset: the detector's utterances
are kept for that, taken or not.  It only takes a whole word that follows a
moment of quiet, so "press room two" doesn't count.  Where a word starts
and ends is where it rises out of the room's sound and falls back: with the
band playing, the mandolin and drums reach the microphone too, so anything
less than 20dB above the room's quietest, or 20dB below the word's
loudest, is taken as the room.  A word too
long to be a number (1.2 seconds) is left to Apple, still with its own
onset; Apple's words are only ever set against something said in the last
two seconds.

It learns your voice from recordings: Speech Recognition > Record Number
Samples... shows one word at a time in a big window for about four minutes
-- the numbers, then words it should learn to ignore, then talking, then
quiet -- and saves the raw microphone and the prompts' timings to
`~/Library/Application Support/com.jefftk.jammer/numbers/` (`numtrain.h`).
Every recording there is learned at startup and after each new one; more
sessions, and ones made with the band playing, make it better.  `make
numrec-eval && ./numrec-eval` says how well it does on them.  Jammer's output
says how many numbers it has learned.

And `make liveval && ./liveval` says how well calling numbers works in a
set: point it at VSL Mixer recordings made with jammer linked, and it plays
each one's microphone (input 1) back through the fast recognizer and the
landing rule, as jammer would have heard it, against that recording's own
pedal beats, and says which beat each call lands on.  Tell it which beats
you meant the changes for, counting pedal beats from 0 -- every eighth from
beat 12, or a list -- and it scores each call on time, early or late:

    ./liveval "~/Music/VSL Mixer/2026-11-07 20.04.13=8/12" \
        "~/Music/VSL Mixer/2026-11-07 21.05.10=20,28,32,36"

Without that, each is set against where it landed live.  It learns the
model the way jammer does, and takes the detector's parameters
(`noise_db=15`) and the landing rule's (`lead=1.75`, `conf=4`,
`chord=4`, `bar=0`...) on the command line, so a change can be tried on every
recording before it's tried on stage; `-v` lists every call.  Apple's
recognizer isn't simulated, so a call the fast one left is just reported.
The top of `liveval.c` has the rest.  The easiest recordings to score are
ones where the changes come on a schedule -- every eight beats, say --
with an instrument playing the chords on an input of its own.

It also learns from playing.  Whenever Apple's recognizer and the fast one
disagree about whether something you said was a number, the audio is kept,
labeled with what Apple heard, in `numbers/heard/` (`numheard.h`), and
learned from at every startup along with the recordings.  Apple is usually
right but not always; each clip's `.tsv` says what both recognizers made of
it.  The ones where the fast one took a number and Apple didn't agree aren't
learned until you've said who was right -- so far it's been Apple that was
wrong -- with Speech Recognition > Review Number Clips..., which plays each
and asks what you said.  Nor are the ones where Apple wrote more than the
one number, "6 4" or "one no", which may be two words or neither.  The kept
clips are held to 2GB, oldest going first.

And everything said while it's listening is kept, for working on it later:
every utterance the fast one judged, agreed on or not, goes to
`numbers/live/` with a `.tsv` of what each recognizer made of it and where
the detector put the word -- laid out like the kept clips, so `numrec-eval`
can be pointed at it, but never learned from.  Held to 4GB.  Jammer's output
is kept too, in `~/Library/Logs/Jammer/`, one file per launch with every
line stamped with the time of day, to line up with these and with VSL Mixer
recordings; held to 500MB.

The review then goes on to anything especially unusual that nobody has
listened to yet, from the recordings as well as the kept clips: a word that
sounds clearly more like a different word than like any other recording of
its own -- a "four" said to the "five" prompt, a cough learned as "three".
Or a number that isn't cut as a word is: twice the usual length, too short
to be one, a long quiet inside it, or far from every other recording of
that word.  Those are often the right word with a strum or part of another
word attached, and are better deleted than confirmed.  They're found while
you go through the rest, and each plays on its own, with what it was learned
as and what it sounds like or what's odd about it.  What you say it was
is learned from then on (for a word in a recording, as a `# review` line in
that recording's `.tsv`); Delete stops it being learned at all.  Either way
it isn't asked about again.  `./numrec-eval --unusual` lists them all.

From `F3`, `F5` hands the choice back to the feet, and `F9` or `esc` end it;
`esc` leaves `F8` alone, since commands aren't musical state.
The words are `speechwords.h` and the chords `nashville_picks_chord`.

## Audio output

The Audio Output menu lists the CoreAudio devices and carries a global volume
slider on top of the per-voice levels in `voices.h`.  It's for the main
output only: the talkbox's device is heard only through the microphone, so
the slider leaves what's sent there alone.  It's remembered across launches.

That's the only volume in the menus.  There used to be more -- the right
channel's, the mandolin's, the drum's, the whistle's and the vocal effects'
-- each set once by ear.  Where they were left is now what the rig starts
from (`DRUMS_STEM_LEVEL` and `DRUM_LEVEL` in `macapi.h`, `MANDO_GAIN` in
`mandolin.h`, `whistle_gain` and `vocoder_gain` in `whistle.h`), and from
there it's the sources' trims, below, and VSL Mixer's faders.

**The stems.**  Everything is mixed onto one of five mono stems, by what a
sound person would want a fader for (`endpoint_stem` in `macapi.h`):

| Stem | What's on it |
|---|---|
| Bass | the foot basses, Low, and the whistle's home-row voices |
| Synths | every other fluidsynth endpoint, the drones included; the whistle's other voices and the vocal effects; the mandolin's voices |
| Mandolin | the mandolin and its chain, and the talkbox's return while it's the mandolin's |
| Drums | the drum's kits, the Grid Hat and the Feet, and the Breath Gate's scrapers, Brushes, Tamb Shake and Noise Riser |
| Keys | [the Keyboard](#the-keyboard) |

Into VSL Mixer (below) each is an input of its own.  Otherwise they're put
on the device's outputs (`stem_output`), each output through a limiter:
with five or more, one each in that order; with four, the keys share the
mandolin's; with two -- which is how every device is opened -- the
bass and the synths are on the left and the mandolin, the drums and the keys
on the right, which is what the other musician's monitor wants and how the
rig ran for years.

**What's on a stem.**  A stem is several things: the bass is the foot basses,
Low and the whistle's bass, and the synths are a dozen. Each is a *source*
(`mixsources.h`): the endpoints as themselves, but for the Breath Gate's, which
plays nothing; and the Grid Hat, the Whistle Bass (its home-row voices), the
Whistle (its others), the Vocal FX, the Mandolin, the Mandolin Voices, the
Talkbox's return and the mandolin's, the Breath Percussion and the Feet. And a
group, the Drones: the two drones and the two pads, which keep their own trims
and have the group's over all four. Each has a trim, on top of everything else
that sets its level: 0dB as it comes, down to -20dB or off, up to +10dB.
They're moved from VSL Mixer, [below](#into-vsl-mixer), which has a fader for
each; jammer plays them, whatever its output, and remembers them across
launches. A source sent to the talkbox with TB isn't trimmed on its way there.

A trim is its source's, whatever voice that's on.  Each time one stops moving
the log has a line for it, with the voice it was set on:

    09:58:12.345 trim: Flex -3.5dB on 0-81 Saw Wave

They're for finding a balance by ear, and then making it the one the rig
starts from.  To do that, for each trim that isn't 0 (`defaults read
com.jefftk.jammer sourceTrims`), move it into what sets that source's level
and put the trim back to 0 (VSL Mixer's "All to 0 dB", or `defaults delete
com.jefftk.jammer sourceTrims` with jammer closed):

* the Drones: the same amount into each of the four's;
* an endpoint's voice: its volume in `voices.h`'s `select_endpoint_voice`,
  by the voice in the log line.  That's a CC7 value, which fluidsynth takes
  as about 40 log10(v/127) dB, so 6dB is a factor of 1.41, not 2; one
  already near 127 has no room left, and wants a gain in the mix instead
  (`channel_voice_gain`);
* the drum's kits: `kitlevels.c`'s; the pads: `pads.c`'s;
* the rest: the level in the file that makes the sound (`whistle.h`,
  `voicefx.h`, `mandolin.h`, `talkbox.h`, `builds.h`, `breathperc.h`,
  `feet.h`).

`$JAMMER_AUDIO_DEVICE`
overrides it (exact name or any substring, so "Scarlett" finds "Scarlett 2i2
USB").  Without a choice it follows the system default, which on a laptop is
the built-in speakers.

#### Into VSL Mixer

With an AudioBox 1818VSL or a MOTU M4, the box is a mixer: VSL Mixer
(`~/code/vsl1818/VSLMixer`) does the mixing on the Mac.  Jammer plays its five
stems into channels of VSL Mixer's own, beside its jacks', instead of out of
the box, so each gets the mixer's EQ and compression and can go to any output:
one each for a sound person, and as much of each as a monitor mix wants, from
a phone.  The audio row says "→ VSL Mixer" and the mode.  The microphone side
needs nothing special: jammer listens to the box's inputs itself, as it would
the Scarlett's.  The talkbox keeps its own device.

There, a stem's name opens what it's made of, and the Drones' name there
opens the four of them: a fader for each of its
sources, which is that source's trim ([above](#audio-output)), with a meter
of how loud it is before the trim and the voice it's on.  The trims go over
the link, and jammer keeps them: VSL Mixer's scenes don't.

**The Rig menu** picks the setup, and VSL Mixer loads the routing for it:

| | |
|---|---|
| A | 1818: we run mains and monitors |
| B | 1818: we run our monitors, and the venue runs mains |
| C | 1818: the venue runs everything, and we're there to record |
| D | M4: we run everything; for when the venue's board or the 1818 dies |
| E | M4: the venue runs everything, and the piano is jammer's |
| F | M4: the venue runs everything, and the piano is the keyboard's own |
| G | just the Mac: the venue runs everything; for when no interface works |

Under them the menu lists what goes in and comes out of each jack in the mode
it's in, leaving out the spares.  All of them are in VSL Mixer's README, under
Modes.  The microphone is always in input 1, and the mandolin in 2, except in
G, which has no inputs, and D: there it's in 3, a line input, and turned up
15dB to make up for it (measured on the M4; `RIG_MODES` in `rigmode.h`).  The
drums aren't in any: the DTX is only plugged in as MIDI, and jammer plays their
sound.  The Keyboard starts on in all of them but F.  In B, C, E and F the
venue runs mains but the fiddle still comes to our interface, for our monitors
or to be recorded, so it needs a Y after its pedals, one side to the venue: the
menu says "fiddle (Y to venue)".

G needs a stereo splitter in the Mac's headphone jack, and two cables from it
to the venue's board.  The left is the bass and synths, which only Jeff's
monitor wants, and the right the keyboard and percussion, which Cecilia's
wants too; nothing is on both, so the venue can add them for the mains.
There's no mandolin, talkbox, whistle, vocal effects or spoken numbers: the
Mac's own microphone would hear the band, so it's off unless it's picked from
the Whistle menu.  The Mac's volume counts here, as it doesn't on an
interface, so set it with the sound person and then leave it alone.  In any
other mode headphones are only headphones, and don't go through VSL Mixer.

VSL Mixer has to be running.  If there's anything on its board but a mode as
it loads, jammer asks before replacing it, and the old one is kept there as
the scene "Previous".  Jammer goes by whatever mode VSL Mixer says it's in, so
loading an old scene there brings jammer back with it.  Choosing some other
device from Audio Output leaves VSL Mixer; choosing the mode again goes back.

The two apps share a ring in memory (`vsllink.h`; the same layout is in VSL
Mixer's `Engine/jammer_link.h`).  It carries the stems, the mode, and the
sources with their trims.  Jammer still opens the box for output,
which keeps it on the box's clock so the ring never drifts, but writes
silence there.  VSL Mixer reads a block or two behind: with jammer at 64
frames and the mixer at 32, about 2.7ms on top of jammer's own.

Recording in VSL Mixer with this on keeps what jammer was fed: the box's
real inputs that it hears, every MIDI device, and what's done on the laptop.
That last comes from jammer, as a virtual MIDI source, "Jammer Keys", so it
lands in the same MIDI file as the pedals, in time with the audio:

* a key strike -- typed, clicked or spoken -- is a 50ms note on channel
  16, its note number the key's macOS virtual keycode (`kVK_*`), which
  stays put if the layout changes;
* a shifted strike (select, or add a voice) is the same on channel 15;
* the root note, picked from its menu or spoken, is CC 20 on channel 16,
  the value what `change_key()` got; a spoken mode is CC 21 and a spoken
  chord number CC 22.

Jammer passes over its own source when it looks for MIDI devices.  It also
keeps everything it has logged since launch, and when VSL Mixer starts
recording (it says so on a source of its own, "VSL Mixer", with CC 119) it
sends all of that again, between CC 118 = 127 and CC 118 = 0, so a
recording made partway through a set knows how things were set up.

#### Rendering a recording again

    ./jammer-mac --render "~/Music/VSL Mixer/2026-10-28 21.04.17" \
        [--midi edited.mid] [--out FOLDER]

(or `Jammer.app/Contents/MacOS/jammer --render ...`) plays a recording back
through jammer and writes "Jammer L (render).wav" and "Jammer R
(render).wav", the same length as the recording's tracks and lined up with
them.  Edit "Jammer MIDI.mid" -- move notes, fix a pedal, add a strike --
and pass it with `--midi` for new audio.  Keep the tracks separate and
keep their names: each is taken for the device it's named after, the way
jammer takes devices live.  See `render.h` for how: it's the live rig, the
synth without an audio driver, the whistle without a microphone device,
and a simulated clock, run faster than real time.  A recording long
enough for VSL Mixer to have split its tracks ("... (part 2).wav") is
rendered as one; so does `liveval` read it.  The same input renders
the same audio every time, so edits can be compared.

It won't be exactly what was heard: the drums' random takes come out
differently, speech isn't recognized again (what it did is replayed), the
talkbox's return is whatever the microphone heard at the time, and menu
settings changed during the set aren't logged -- a render uses the saved
settings as they are now.

#### The talkbox

Besides the stems' outputs there's a talkbox, on
a device of its own -- by default the "USB Audio Device", a C-Media card --
the same on both its sides, since a talkbox's driver is one speaker.
Nothing goes to it until **`TB`** (`F2`, "talk box") is on for something:
then that endpoint, or with it selected the mandolin, plays out of the
talkbox instead of on its stem.  An endpoint with `TB` on
carries the tag in its key's corner, as the mandolin's key does.  The trance
gate and Sweep Bass still apply to what's sent.

While anything has `TB` on, what the whistle's microphone, input 1, hears
comes back onto a stem -- the talkbox's tube goes in your mouth, in
front of it -- the mandolin's if the mandolin is one of them, and
otherwise the synths'.  It fades
in and out over 10ms as `TB` comes and goes.

The menu's **Talkbox output** picks the device; **Talkbox send from the
left** and **from the right** set how much of what's sent reaches it -- the
drum's and the mandolin's are "the right", from the two-output fold, and
everything else's "the left" -- so the drum and the mandolin can be matched
to everything else by ear; and **Talkbox return volume** how loud the
microphone comes back.  All remembered.  A talkbox device that's unplugged is taken up again when it
comes back, and one that stops pulling audio is reopened, like the others.

**Match Talkbox to Mandolin...**, under them, sets the mandolin through the
talkbox to come back as loud as it plays without it.  Put the tube in your
mouth, hold it open on "ah", press Start, and play for a few seconds: jammer
turns the mandolin's `TB` on while it listens (and back off after, if it
was off), and the window's title says to keep playing.  While the mandolin
is over its gate it compares the mandolin as it would have played dry with
what the microphone brings back at the return's level, and moves **Talkbox
send from the right** by the difference.  It's the right's send, so what
the left's endpoints send to the talkbox stays as it was; the drum, the
other thing on the right, moves with it.  Picking it again while it listens
cancels.

When what's off is a knob outside jammer, it says which and changes nothing:
input 1 clipping (turn its gain down), the talkbox hardly louder than the
room between strums (turn the talkbox's amp up), or nothing back at all.
If the send would have to go past the slider's top, or so high the
talkbox's device would clip, it goes as far as it can and says how far
short it still is, to turn the talkbox's amp up and match again.  Each
match is logged (`talkbox match:`).  The deciding is `talkboxmatch.h`, and
the measuring is in `talkbox.h`.

Don't set `audio.periods` or `audio.period-size`.  On CoreAudio those make the
driver open successfully and then never request a sample -- no error, no sound
-- and which values break is device-dependent.  `$JAMMER_PERIODS` and
`$JAMMER_PERIOD_SIZE` exist for experimenting; jammer checks that audio is
actually flowing after opening a device and falls back to fluidsynth's own
buffering if it isn't.

## Notes

* A signal that asks jammer to stop -- ctrl-C, `kill`, logging out -- quits
  it the way the menu does, so a mandolin recording is finished and the
  audio devices get their sample rates and block sizes back.
* Keys only register while the jammer window is frontmost.  That's deliberate —
  capturing them system-wide would need Accessibility permission.
* The F-keys work as plain F1-F12 with a single press, no `fn`.  Jammer flips
  the system "use F1, F2 etc. as standard function keys" setting while its
  window is frontmost and puts it straight back when you switch away or quit,
  so brightness and volume keep working everywhere else.  This needs no
  special permission, but it is a system-wide setting with no per-device form,
  so while jammer is frontmost it applies to the built-in keyboard too.
  It restores to whatever the System Settings checkbox says rather than to a
  value remembered at startup, so if jammer is ever killed with `kill -9` --
  the one signal it can't catch -- the next run puts things right when you
  quit it.
* MIDI devices are matched by name (`mio`/`DTX` for
  the foot pedals, `Breath Controller`, and `Piano`/`Roland`/`USB MIDI
  Interface` for the keyboard, falling back to any unrecognized device).
  Plugging something in mid-session re-scans.

## Development

The musical logic is `jammermidilib.h`; `macapi.h` is the synth, the mix and
the audio devices, with the Mac's own sounds in files of their own
(`sweeps.h`, `breathperc.h`, `feet.h`, `builds.h`, `wind.h`);
`jammer-mac.m` is the
window, the menus and the devices' comings and goings; and the whistle, the
mandolin, speech and the rest have a header each, named in their sections
above.

### On a new computer: the P-85 voices

`N` and `M` play captures of my Yamaha P-85's E.Piano 2 and Grand Piano 2
(with my P-121's Piano variation 1 below B2), and none of it is in git:
Yamaha allows copies of its sounds for personal use only, so `samples/` is
gitignored and stays out of `Jammer.app`.  Without them `N` falls back to
FluidR3's E.Piano and `M` to its Grand Piano, and the startup log says
nothing about the P-85; with them the log has
`loaded soundfont .../samples/p85-epiano2/p85-epiano2.sf2` and
`.../samples/p85-gpiano2/p85-gpiano2.sf2`.

The archives are the `electronic-instruments/yamaha-p85-epiano2` and
`yamaha-p85-gpiano2` folders in my Google Drive: the recordings (FLAC),
their measurements and README, and the built soundfonts.  To set up, copy
the soundfonts into place:

```
$ mkdir -p samples/p85-epiano2 samples/p85-gpiano2
$ cp "<Drive>/electronic-instruments/yamaha-p85-epiano2/p85-epiano2.sf2" \
     samples/p85-epiano2/
$ cp "<Drive>/electronic-instruments/yamaha-p85-gpiano2/p85-gpiano2.sf2" \
     samples/p85-gpiano2/
```

That's all jammer needs (20MB and 125MB).  It also finds them via
`$JAMMER_P85_SOUNDFONT` and `$JAMMER_P85_GP2_SOUNDFONT`, and `Jammer.app`
looks in `~/code/jammer/samples/`.

To rebuild one -- after changing its builder, say -- copy that whole folder
(570MB and 420MB) to `samples/p85-epiano2/` or `samples/p85-gpiano2/` and run
`p85-sf2.py` or `p85-gpiano2-sf2.py`, which need numpy and soundfile (and
scipy, for `p85-sf2.py`):

```
$ python3 -m venv /tmp/p85-venv
$ /tmp/p85-venv/bin/pip install numpy scipy soundfile
$ /tmp/p85-venv/bin/python p85-sf2.py           # samples/p85-epiano2/p85-epiano2.sf2
$ /tmp/p85-venv/bin/python p85-gpiano2-sf2.py \
     --out=samples/p85-gpiano2/p85-gpiano2-p85only.sf2
```

and then, for Grand Piano 2, `gp2-hybrid-sf2.py` (numpy only) to splice in
the P-121 below B2:

```
$ /tmp/p85-venv/bin/python gp2-hybrid-sf2.py \
     samples/p85-gpiano2/p85-gpiano2-p85only.sf2 \
     "<Drive>/electronic-instruments/yamaha-p121-piano-var1/soundfont/p121-piano-var1.sf2" \
     samples/p85-gpiano2/p85-gpiano2.sf2
```

The Drive folder has `p85-gpiano2-p85only.sf2` too, to splice again without
rebuilding it.

Copy the result back to the Drive folder so the two stay in step.  The
recordings can't be remade without the P-85 itself: never delete the Drive
copies.  How they were recorded, and what the voices turned out to be made
of, is in each archive's README (also `samples/p85-*/README.md`).

### On a new computer: the DTX500's kits

As with the P-85, Yamaha allows copies of its sounds for personal use only, so
`samples/dtx500/` isn't in git or in `Jammer.app`.  All jammer needs is
`samples/dtx500/dtx500.sf2` (20MB), or `$JAMMER_DTX_SOUNDFONT`; with it the
startup log has `loaded soundfont .../samples/dtx500/dtx500.sf2`.  It's in the
`yamaha-dtx500` folder in my Google Drive, with what it's built from:

```
$ mkdir -p samples/dtx500
$ cp "<Drive>/electronic-instruments/yamaha-dtx500/dtx500.sf2" samples/dtx500/
```

To rebuild it, copy the whole folder's files there instead: `take*.flac`,
the DTX500's output as I played each kit's pedals from soft to hard, and
`take*.json`, the MIDI it sent.

```
$ python3 -m venv /tmp/dtx-venv && /tmp/dtx-venv/bin/pip install numpy soundfile
$ /tmp/dtx-venv/bin/python dtx500-sf2.py --report
```

The DTX500 has no MIDI in, so the pedals have to be played.  To redo a sound,
record another take the same way and put it with the rest: hits that ring over
each other are thrown out, so leave a second or more between them.  How it goes
from hits to a sound at every velocity is at the top of `dtx500-sf2.py`.  Copy
what's new back to the Drive folder, and never delete what's there: remaking it
means playing every pedal again.

### On a new computer: the Feet's recordings

The Feet's other pedals, the Claps and the Spoons play
`samples/feet-extras/feet-extras.sf2` (30MB), or `$JAMMER_FEET_SOUNDFONT`; with
it the startup log has `loaded soundfont
.../samples/feet-extras/feet-extras.sf2`.  They're my own recordings, so unlike
the Yamahas' they could be handed out, but `samples/` isn't in git and
`Jammer.app` doesn't carry them.  It's in the `feet-extras` folder in my Google
Drive, with what it's built from:

```
$ mkdir -p samples/feet-extras
$ cp "<Drive>/electronic-instruments/feet-extras/feet-extras.sf2" \
     samples/feet-extras/
```

To rebuild it, copy `session1-2027-01-01.flac`, the recording, and
`loudness.json`, its hits' loudness, which otherwise takes a few minutes to
measure again:

```
$ python3 -m venv /tmp/feet-venv
$ /tmp/feet-venv/bin/pip install numpy soundfile mosqito matplotlib
$ /tmp/feet-venv/bin/python feet-extras-sf2.py --report --audition
```

`--audition` also renders each sound from soft to hard, to listen to.  Which
sound is on which of a kit's parts is `KITS`, at the top of
`feet-extras-sf2.py`, and where each sound is in the recording `SECTIONS`; the
soundfont also has every sound on its own, as bank 102's programs.  Another
sound is another recording and another line in each.

### On a new computer: settings and number recordings

On its way out jammer backs up what's only on this computer to
`backups/jammer` in my Google Drive (or `$JAMMER_BACKUP_DIR`), if there's a
`backups` folder there: the settings, and the number recordings and logs
under [Speech recognition](#speech-recognition).  Nothing is deleted from the
backup, so a clip the review threw out is still there.  To put them back:

```
$ defaults import com.jefftk.jammer "<Drive>/backups/jammer/settings.plist"
$ cp -R "<Drive>/backups/jammer/numbers" \
     ~/Library/Application\ Support/com.jefftk.jammer/
```

The VSL Mixer recordings `liveval` is scored on are copied by hand, to
`backups/jammer/vsl-recordings`.

### Jammer.app, releases and tests

`make app` instead builds a self-contained `Jammer.app` that carries the
soundfont and its own copies of libfluidsynth and everything under it, so it
runs on a Mac without homebrew.

Only one jammer runs at a time, whichever way it was started: a second one
says so and quits (`only_jammer` in `jammer-mac.m`).  `--render` is exempt.

`make dist` builds on that a `Jammer.zip` to hand out: the app signed with a
Developer ID, notarized and stapled, so it opens on another Mac without
Gatekeeper refusing it.  It needs a Developer ID Application certificate and
the notary service's credentials, once; `dist.sh` says how.  It runs on the
macOS homebrew's libraries were built for and later, on Apple Silicon.  A
release goes up as `Jammer-<version>.zip` (`CFBundleShortVersionString` in
`Info.plist`): `scp Jammer.zip ps:jtk/Jammer-1.1.zip`, which serves it at
https://www.jefftk.com/Jammer-1.1.zip.

`make test-mac` checks the on-screen keyboard against `handle_keypad`: that
every key is bound to something real, that no two keys collide or overlap, and
that the lit state follows the configuration.  For the whistle it also checks
that selecting it actually redirects the shared keys -- and, just as much,
that leaving it puts them back.  It checks the levels of the kits and pads,
and it ends by rendering a short made-up recording through the whole rig
(`test-render.py`, with `--render` below) and comparing each side's level, a
tenth of a second at a time, against `test-render.golden`: after a change
that's meant to be heard, `python3 test-render.py --update`.

`make whistlelevels && ./whistlelevels` measures whether the whistle can
reach the endpoints it plays beside, the way `kitlevels` does for the drum
kits.  See below: the answer turns on the microphone, not on any volume
control.

**Levels are perceived loudness at stage volume** (`loudness.h`): the ISO
226:2003 equal-loudness contour at 90 phon, the ear at a loud PA. Every
levelling tool but the Wind's goes by it -- `kitlevels`, `pads`,
`whistlelevels`, `voicefx-levels`, `audition` -- and `kitlevels` and
`whistlelevels` check it against the standard's own table first. They used to
go by A-weighting, which is the ear at a quiet 40 phon, where bass is heard
much less: 23dB down at 75Hz, against 12dB at stage volume. Levelled that way,
anything mostly bass came out about 10dB louder than it measured. Moving over
moved some levels: the deep kicks (the 808s, Room 2) down 2-4dB and the thin
ones (Synth, Bongos, Blocks) up, most of the pads 1-3dB down, the vocal-effect
basses into line. The kit sounds set by ear (the 808s' hats, the 808 B and
Room 6 kicks) kept the sound the ear gave them, and their offsets in
`kitlevels.c` now say what that measures.

`windlevels` goes by Zwicker loudness instead, ISO 532-1, also in
`loudness.h`: the ear's two dozen bands each compressing what they hear,
where a contour only weights the energy and adds it up.  So it knows that the
same energy spread over more of the ear is louder, which is most of the
difference between a tuba and a trumpet.  It checks itself against the
standard's examples before trusting a number.  What's there is the standard's
method for steady sounds; a drum needs its other one, for sounds that change.
