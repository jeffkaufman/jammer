#ifndef JML_RECPARTS_H
#define JML_RECPARTS_H

// VSL Mixer's recordings in parts.  A WAV can't pass 4GB, 5.8 hours at 48kHz,
// so a track longer than that goes on in another file: "09 In 1 (jack).wav",
// then "09 In 1 (jack) (part 2).wav" and so on, each starting on the frame
// after the one before's last.

#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

// The path of part `part`, from 1, of the track whose first file is `first`.
// False if there isn't one, which is the end of the track.
static bool rec_part_path(const char* first, int part, char* out, size_t len) {
  size_t stem = strlen(first);
  if (stem < 4 || strcmp(first + stem - 4, ".wav") != 0) return false;
  int n = part == 1
    ? snprintf(out, len, "%s", first)
    : snprintf(out, len, "%.*s (part %d).wav", (int)(stem - 4), first, part);
  return n > 0 && (size_t)n < len && access(out, F_OK) == 0;
}

#endif
