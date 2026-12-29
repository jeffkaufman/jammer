#ifndef JML_SPEECHLAND_H
#define JML_SPEECHLAND_H

// The numbers that have been heard and are waiting for their beat, and which
// of the two recognizers' words are the same word.  Plain C with no clock of
// its own, so test-keypad.c can hold it to what speech.h's "Landing" says;
// speech.h does the deciding of when (speechtiming.h) and the applying.
//
// Two recognizers hear every number: the fast one (numrec.h) within a tenth
// of a second of the word, and Apple's a while later, sometimes after the
// fast one's has already landed.  One word is one chord change, so each
// number comes with where it was said -- the onset of the utterance it was
// found in, the same utterance for both -- and two numbers from onsets
// within SL_SAME_WORD_NS are one word, heard twice.  The fast recognizer's
// word stands when they disagree: it knows the voice.
//
// It used to be a count instead: every number the fast path took let it drop
// the next number Apple reported within three seconds, whichever word that
// was.  When Apple never reported the first -- it wrote "for" -- the next
// number Apple alone heard was dropped in its place: a chord change lost, in
// just the quick runs where there's no time to call it again.

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#define SL_MAX_WAITING 16
// Two numbers whose onsets are this close are the same word, heard twice.
#define SL_SAME_WORD_NS 400000000ULL
// How long after the fast recognizer takes a word Apple may still report it.
// Apple writes a word within about a second of its end.
#define SL_TAKEN_NS 3000000000ULL
#define SL_MAX_TAKEN 8

// A number waiting for its time.
typedef struct {
  int number;
  uint64_t onset_ns;
  uint64_t due;       // when it lands
  uint64_t earliest;  // or a pedal beat from here on makes it
  bool fast;          // the fast recognizer's, else Apple's
  bool borderline;    // its beat chosen by the changes before it
  long beat;          // which pedal beat, as speech.h counts them
} SlLanding;

// A word the fast recognizer took, for knowing Apple's report of it.
typedef struct {
  int number;
  uint64_t onset_ns;  // where its utterance began
  uint64_t end_ns;    // and where the word ended
  uint64_t at_ns;     // when it was taken
} SlTaken;

typedef struct {
  SlLanding waiting[SL_MAX_WAITING];
  int n_waiting;
  SlTaken taken[SL_MAX_TAKEN];
  int n_taken;        // all told; a ring
} SlQueue;

static bool sl_same_word(uint64_t a, uint64_t b) {
  return (a > b ? a - b : b - a) < SL_SAME_WORD_NS;
}

// The fast recognizer took `number`, said from `onset_ns` to `end_ns`, at
// `t`.
static void sl_fast_took(SlQueue* q, int number, uint64_t onset_ns,
                         uint64_t end_ns, uint64_t t) {
  q->taken[q->n_taken++ % SL_MAX_TAKEN] =
    (SlTaken){number, onset_ns, end_ns, t};
}

// Whether a number from Apple is a word the fast recognizer already took:
// found in the same utterance, the one that began at `onset_ns`, whatever
// number each made of it.  If Apple says when its word began, `word_ns`,
// then not a word that began after the fast one's had ended: talking that
// carried on after a number is one utterance, and a second number in it is
// a second word.  0 if it doesn't say.  With `onset_known` false -- nothing
// was found said where Apple heard it -- there's only the number to go by:
// the same one, taken lately.
static bool sl_fast_claims(const SlQueue* q, int number, uint64_t onset_ns,
                           bool onset_known, uint64_t word_ns, uint64_t t) {
  int n = q->n_taken < SL_MAX_TAKEN ? q->n_taken : SL_MAX_TAKEN;
  for (int i = 0; i < n; i++) {
    const SlTaken* k = &q->taken[i];
    if (t - k->at_ns > SL_TAKEN_NS) continue;
    if (!onset_known) {
      if (k->number == number) return true;
      continue;
    }
    if (!sl_same_word(k->onset_ns, onset_ns)) continue;
    if (word_ns == 0 || word_ns < k->end_ns) return true;
  }
  return false;
}

typedef enum {
  SL_NEW,           // a new word, now waiting
  SL_ALREADY,       // the other recognizer's word again, the same number
  SL_FAST_STANDS,   // Apple disagreeing with the fast recognizer's word
  SL_REPLACED,      // disagreeing with Apple's word, waiting: this one, at
                    // the time Apple's had been given
} SlAdded;

// A number heard: put it in line, unless it's a word already there.  `w` is
// the landing as the caller worked it out; for SL_REPLACED it's given the
// time already set.  The line must have room (sl_full).
static SlAdded sl_add(SlQueue* q, SlLanding* w) {
  for (int i = 0; i < q->n_waiting; i++) {
    SlLanding* was = &q->waiting[i];
    if (!sl_same_word(was->onset_ns, w->onset_ns)) continue;
    if (was->number == w->number) return SL_ALREADY;
    if (was->fast) return SL_FAST_STANDS;
    was->number = w->number;
    was->fast = w->fast;
    *w = *was;
    return SL_REPLACED;
  }
  q->waiting[q->n_waiting++] = *w;
  return SL_NEW;
}

static bool sl_full(const SlQueue* q) {
  return q->n_waiting == SL_MAX_WAITING;
}

// Take the landing at `i` out of the line.
static SlLanding sl_take(SlQueue* q, int i) {
  SlLanding w = q->waiting[i];
  q->n_waiting--;
  memmove(&q->waiting[i], &q->waiting[i + 1],
          sizeof(SlLanding) * (size_t)(q->n_waiting - i));
  return w;
}

// The first landing whose time has come at `t`: on a pedal beat, once it's
// within reach of it (`earliest`), and otherwise at its own time (`due`).
// False if there's none.
static bool sl_next_ready(SlQueue* q, uint64_t t, bool on_beat,
                          SlLanding* out) {
  for (int i = 0; i < q->n_waiting; i++) {
    if (t >= (on_beat ? q->waiting[i].earliest : q->waiting[i].due)) {
      *out = sl_take(q, i);
      return true;
    }
  }
  return false;
}

#endif
