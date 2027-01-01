#ifndef JML_VOICES_H
#define JML_VOICES_H

// Per-voice and per-endpoint volume tuning.  Include after jammermidilib.h, which supplies MIDI_MAX and the
// send_midi()/choose_voice() platform API.

// `layer` is which of the endpoint's voices it is, 0 the first.
void select_endpoint_voice(int endpoint, int layer, int voice, int bank,
                           int volume_delta, bool pan) {
  int channel = layer_channel(endpoint, layer);
  send_midi(MIDI_CC, CC_07, 0, channel);

  int volume = 70;
  switch (voice) {

  case 80:
    volume = 62;
    break;
  case 81:
    volume = 90;
    break;
  case 84:
    volume = 68;
    break;
  case 38:
    volume = 87;
    break;
  case 85:
    volume = 80;
    break;
  case 75:
    volume = 87;
    break;
  case 39:
    volume = 86;
    break;
  case 7:
    volume = 98;
    break;
  case 35:
    volume = 107;
    break;
  case 24:
    volume = 102;
    break;
  case 64:
    volume = 87;
    break;
  case 66:
    volume = 82;
    break;
  case 67:
    volume = 92;
    break;
  case 26:
  case 28:
    volume = 112;
    break;
  case 4:
    volume = 122;
    break;
  case 0:
    volume = 100;
    break;
  case 18:
    volume = 65;
    break;
  case 5:
    volume = 90;
    break;
  case 16:
    volume = 110;
    break;
  case 32:
    volume = 115;
    break;
  }

  // The P-85's voices are their own soundfonts (P85_BANK): E.Piano 2,
  // program 0, which the switch above took for FluidR3's Grand Piano, and
  // Grand Piano 2, program 1.  Grand Piano 2 is levelled to Bari Sax at
  // Overlay, like the jaw harp's voices: perceived loudness (loudness.h),
  // C2-C6 at Overlay's velocity 75, within 0.1dB.  E.Piano 2 is 2dB under
  // Bari Sax, by ear: its sharp attacks made it sound louder than it
  // measured.  At 127 they were 2.7dB and 4.7dB over Bari Sax.  FluidR3's
  // E.Piano at Overlay's 107 is about 5dB over Bari Sax, the loudest of the
  // melody voices.
  if (bank == P85_BANK) {
    volume = 97;
  }

  // The drones level their pads themselves; see DRONE_VOICES.  And the jaw
  // harp its own voices, JAWHARP_VOICES.
  if (is_drone(endpoint) && drone_volume(endpoint, voice) >= 0) {
    volume = drone_volume(endpoint, voice);
  }
  if (endpoint == ENDPOINT_JAWHARP &&
      jawharp_volume(bank * 128 + voice) >= 0) {
    volume = jawharp_volume(bank * 128 + voice);
  }

  // The drum: fluidsynth's default channel volume, which is what it played
  // at for years without ever being sent one, and what kitlevels measures
  // its kits at.  -/+ move from there.
  if (endpoint == ENDPOINT_DRUM) {
    volume = 100;
  }
  
  volume += volume_delta;

  if (endpoint == ENDPOINT_FLEX) {
    volume -= 14;
  } else if (is_footbass(endpoint)) {
    volume -= 20;
  } else if (endpoint == ENDPOINT_ARP) {
    volume -= 40;
  } else if (endpoint == ENDPOINT_LOW) {
    volume += 10;
  } else if (endpoint == ENDPOINT_KEYBOARD) {
    // 2dB under where the P-85's voices sit as overlays, by ear, as the
    // piano itself: channel volume is 40dB a decade, so 97 to 86.
    volume -= 11;
    // And these further under the P-85's, by ear.
    if (voice == 16) {
      volume -= 20;  // Drawbar: 4dB, 99 to 79
    } else if (voice == 4) {
      volume -= 32;  // FluidR3's E.Piano: 6dB, 111 to 79
    }
  }


  if (endpoint == ENDPOINT_OVERLAY ||
      endpoint == ENDPOINT_FLEX ||
      endpoint == ENDPOINT_HI ||
      endpoint == ENDPOINT_ARP) {
    if (voice == 39) {
      volume -= 10;
    } else if (voice == 26) {
      volume -= 20;
    } else if (voice == 4) {
      volume -= 15;
    } else if (voice == 64) {
      volume -= 10;
    }
  }

  send_midi(MIDI_CC, CC_07, volume, channel);
  send_midi(MIDI_CC, CC_PAN, pan ? MIDI_MAX : 0, channel);
  send_midi(MIDI_CC, CC_BALANCE, pan ? MIDI_MAX : 0, channel);

  if (endpoint != CHANNEL_DRUM) {
    choose_voice(channel, bank, voice);
  }
}

#endif
