#!/usr/bin/env python3
"""Measure wind instruments for wind.h, from recordings of them.

usage: python3 wind-tables.py [recordings_dir [out.h]]

The Wind (wind.h) plays tables rather than samples: how strong each harmonic
of each note is at pp, mf and ff, so that the breath can move through every
dynamic between and below them, the way it does on the instrument, instead
of fading one recording up and down.  This makes the tables, wind-voices.h,
which is checked in.

The recordings are the University of Iowa Musical Instrument Samples (the
pre-2012 ones: one microphone, an anechoic chamber, and one gain for the
whole of an instrument, so pp really is that much quieter than ff):

  https://theremin.music.uiowa.edu/MIS.html

which "may be downloaded and used for any projects, without restrictions".
Without them it fetches them, 530MB, into samples/iowa-mis, a directory for
each instrument.  Where an instrument was recorded with and without vibrato
it's the ones without: wind.h adds its own.

Each file is a chromatic scale at one dynamic.  For each note: the frames
where it's steady, the median strength of each harmonic over those, each
harmonic's phase against the fundamental's, and how much noise there is
between the harmonics, which is the player's air.  Then, since each note is
one take and some are odd ones -- a pp that barely spoke, an ff quieter than
its mf -- the levels are smoothed along the scale, a note whose level was far
off takes its neighbours' spectrum, and the rest are smoothed a little with
theirs.  A note that's missing at a dynamic, and some scales are missing
altogether, is made from the nearest that isn't; the tenor trombone has no ff
at all, and gets one by carrying on from pp past mf.

Needs numpy and soundfile.
"""

import glob, os, re, sys, urllib.request, urllib.parse
import numpy as np, soundfile as sf

HERE = os.path.dirname(os.path.abspath(__file__))
SITE = "https://theremin.music.uiowa.edu/"
DYNAMICS = ["pp", "mf", "ff"]

# The Wind's voices, in the order of the voice keys, A to H and Z to M: the
# name in the code, the key's label, Iowa's page and so the directory, how
# many octaves the keys are moved to put its range under the hand, and how
# much vibrato it's played with, 1 a flute's.
VOICES = [
    ("clarinet", "Clari\\nnet", "Bbclarinet", 0, 0),
    ("flute", "Flute", "flute", 0, 1),
    ("alto_sax", "Alto\\nSax", "altosaxophone", 0, 0.7),
    ("soprano_sax", "Sop\\nSax", "sopranosaxophone", 0, 0.7),
    ("trumpet", "Trum\\npet", "Bbtrumpet", 0, 0.5),
    ("oboe", "Oboe", "oboe", 0, 0.6),
    ("bass_clarinet", "Bass\\nClar", "bassclarinet", -1, 0),
    ("bassoon", "Bas\\nsoon", "bassoon", -1, 0.4),
    ("horn", "Horn", "Frenchhorn", 0, 0),
    ("trombone", "Trom\\nbone", "tenortrombone", -1, 0.3),
    ("bass_trombone", "Bass\\nTromb", "basstrombone", -1, 0),
    ("tuba", "Tuba", "tuba", -2, 0),
    ("alto_flute", "Alto\\nFlute", "altoflute", 0, 1),
]

N_HARMONICS = 64
TOP_HZ = 14000

# How much of an instrument's own rise in loudness up its range to take out.
# A clarinet's top is 15dB louder than its bottom, blown alike; on a stage
# that's the player's to even out, and here it's half done for them.
REGISTER_EVEN = 0.5
# The loudest note at ff, in dBFS rms, before wind.h's own level: every
# instrument's, so that a tuba is as loud as a trumpet.
PEAK_DB = -12.0
# Nothing is kept from further than this under its note's level.
FLOOR_DB = 70.0
# The most air there can be: this far under the tone, or for a flute, which
# is half air, this far.
AIR_UNDER_DB = 33.0
FLUTE_AIR_UNDER_DB = 26.0
# The air is looked for in these bands; under them it's the room's.
AIR_BANDS = [(707, 1414), (1414, 2828), (2828, 5657), (5657, 11314)]


def fetch(page, directory):
    """An instrument's recordings, from the links on its page."""
    if glob.glob(os.path.join(directory, "*.aiff")):
        return
    os.makedirs(directory, exist_ok=True)
    def get(url):
        req = urllib.request.Request(urllib.parse.quote(url, safe=":/"),
                                     headers={"User-Agent": "Mozilla/5.0"})
        with urllib.request.urlopen(req) as r:
            return r.read()
    if page == "Bbclarinet":
        html = get(SITE + "MISBbclarinet.html").decode("latin-1")
    else:
        html = get(SITE + "MIS%s.html" % page).decode("latin-1")
    for rel in re.findall(r'href="(sound files[^"]*\.aiff?)"', html):
        name = os.path.basename(rel).replace(" ", "")
        if "ambient" in name or re.search(r"\.vib\.", name, re.I):
            continue
        print("fetching", name, file=sys.stderr)
        with open(os.path.join(directory, name), "wb") as f:
            f.write(get(SITE + rel))


NAMES = {"C": 0, "D": 2, "E": 4, "F": 5, "G": 7, "A": 9, "B": 11}


def note_number(name):
    return 12 * (int(name[-1]) + 1) + NAMES[name[0]] - (len(name) == 3)


def scale_of(path):
    """(dynamic, lowest note, highest) from a file's name, or None."""
    parts = os.path.basename(path).split(".")
    dyn = [p for p in parts if p in DYNAMICS]
    m = re.fullmatch(r"([A-G]b?\d)([A-G]b?\d)?", parts[-2])
    if not dyn or not m:
        return None
    lo = note_number(m.group(1))
    hi = note_number(m.group(2)) if m.group(2) else lo
    if hi < lo:
        hi += 12  # BassClarinet.pp.Db2C2 is Db2 to C3
    return DYNAMICS.index(dyn[0]), lo, hi


def peak(X, f, tol, sr, n):
    """The spectrum's peak near f: (frequency, amplitude, bin)."""
    lo = int(f * (1 - tol) * n / sr)
    hi = int(np.ceil(f * (1 + tol) * n / sr)) + 1
    k = lo + int(np.argmax(np.abs(X[lo:hi])))
    if not 0 < k < len(X) - 1:
        return k * sr / n, abs(X[k]), k
    al, be, ga = (np.log(abs(X[i]) + 1e-12) for i in (k - 1, k, k + 1))
    den = al - 2 * be + ga
    p = 0.5 * (al - ga) / den if den < 0 else 0.0
    p = max(-0.5, min(0.5, p))
    return (k + p) * sr / n, float(np.exp(be - 0.25 * (al - ga) * p)), k


def hz(note):
    return 440 * 2 ** ((note - 69) / 12)


def spectrum(piece, n):
    # The window's middle at time zero, so a peak's phase is the partial's
    # there.
    win = np.hanning(n)
    return np.fft.rfft(np.fft.fftshift(piece * win)) * 2 / win.sum()


def window(note):
    # Long enough to tell a low note's harmonics apart.
    return 8192 if hz(note) > 110 else 16384 if hz(note) > 55 else 32768


def which_note(X, sr, n, lo, hi):
    """The note in lo..hi a frame is of: the one whose harmonics hold the
    most of it."""
    X = np.abs(X)
    best = (0, None)
    for note in range(lo, hi + 1):
        total = sum(peak(X, k * hz(note), 0.025, sr, n)[1] ** 2
                    for k in range(1, 9) if k * hz(note) < sr / 2 - 500)
        if total > best[0]:
            best = (total, note)
    return best[1]


def measure(spectra, sr, n, note):
    """A note, from the spectra of the frames it's in: (dB of each
    harmonic, each's phase against the fundamental's, the air's level in
    each of AIR_BANDS), over the steady ones."""
    win = np.hanning(n)
    nominal = hz(note)
    frames = []
    for X in spectra:
        best = (0, nominal)
        for h in (1, 2, 3):
            f, amp, _ = peak(X, nominal * h, 0.04, sr, n)
            if amp > best[0]:
                best = (amp, f / h)
        f0 = min(max(best[1], nominal * 0.95), nominal * 1.05)
        amps = np.zeros(N_HARMONICS)
        phases = np.zeros(N_HARMONICS)
        for k in range(1, N_HARMONICS + 1):
            if k * f0 > min(TOP_HZ, sr / 2 - 200):
                break
            _, amps[k - 1], b = peak(X, k * f0, min(0.02, 0.3 / k), sr, n)
            phases[k - 1] = np.angle(X[b])
        # The air: what's between the harmonics, as the variance of white
        # noise with that much there.
        f = np.arange(len(X)) * sr / n
        off = np.abs(f / f0 - np.round(f / f0)) * f0
        between = off > max(5 * sr / n, 0.3 * f0 if f0 < 16 * sr / n else 0)
        power = np.abs(X) ** 2 * win.sum() ** 2 / (4 * (win ** 2).sum())
        air = []
        for lo, hi in AIR_BANDS:
            sel = between & (f >= lo) & (f < hi)
            air.append(np.median(power[sel]) / np.log(2) if sel.sum() > 3
                       else np.nan)
        frames.append((amps, phases, air))
    level = np.array([10 * np.log10(np.sum(a ** 2) + 1e-20)
                      for a, _, _ in frames])
    steady = np.abs(level - np.percentile(level, 75)) < 2.5
    amps = np.array([a for a, _, _ in frames])[steady]
    phases = np.array([p for _, p, _ in frames])[steady]
    air = np.array([a for _, _, a in frames])[steady]
    # Each harmonic's phase with the fundamental's taken out: what's left
    # when the fundamental is at phase 0, which is the wave's shape.
    k = np.arange(1, N_HARMONICS + 1)
    rel = phases - k * phases[:, :1]
    rel = np.angle(np.mean(np.exp(1j * rel), axis=0))
    return (20 * np.log10(np.median(amps, axis=0) + 1e-12), rel,
            10 * np.log10(np.nanmedian(air, axis=0) + 1e-20))


def smooth_levels(level):
    """Along the scale: a median of five, then a mean of three."""
    n = len(level)
    med = np.array([np.median(level[max(0, i - 2):i + 3]) for i in range(n)])
    return np.array([np.mean(med[max(0, i - 1):i + 2]) for i in range(n)])


def measure_voice(directory):
    """Every note of an instrument: {(dynamic, note): measure()'s, and its
    level}.  The scales aren't cut into notes -- some are played with no
    gap to cut at, and under a quiet one the room is nearly as loud as the
    gaps -- but heard a frame at a time: each frame is of whichever of the
    scale's notes it sounds most like, and a note is its frames."""
    found = {}
    for path in sorted(glob.glob(os.path.join(directory, "*.aiff"))):
        scale = scale_of(path)
        if not scale:
            continue
        d, lo, hi = scale
        x, sr = sf.read(path)
        if x.ndim > 1:
            x = x.mean(axis=1)
        n = window(lo)
        starts = range(0, len(x) - n, n // 4)
        rms = np.array([np.sqrt(np.mean(x[a:a + n] ** 2)) for a in starts])
        by_note = {}
        for a, level in zip(starts, rms):
            if level < rms.max() * 10 ** (-28 / 20) or level < 1e-4:
                continue
            X = spectrum(x[a:a + n], n)
            # A scale that covers an octave and a note has its first and
            # last, which are the same but for the octave, told apart by
            # which half they're in.
            note = which_note(X, sr, n, lo, min(hi, lo + 11))
            if note == lo and hi == lo + 12 and a > len(x) / 2:
                note = hi
            by_note.setdefault(note, []).append(X)
        for note, spectra in by_note.items():
            if len(spectra) < 6:
                continue  # the frames between two notes, heard as a third
            m = measure(spectra, sr, n, note)
            level = 10 * np.log10(np.sum(10 ** (m[0] / 10)))
            if (d, note) not in found or level > found[(d, note)][3]:
                found[(d, note)] = m + (level,)
    return found


def build_voice(found, air_under):
    """(lowest note, dB[3][notes][harmonics] against full scale, phase,
    air dB at each dynamic, air Hz)."""
    notes = sorted(set(n for _, n in found))
    lo, hi = notes[0], notes[-1]
    # The top note or two are often at one dynamic only: stop where two are.
    while sum((d, hi) in found for d in range(3)) < 2 and hi > lo:
        hi -= 1
    n_notes = hi - lo + 1
    have = np.zeros((3, n_notes), bool)
    harm = np.full((3, n_notes, N_HARMONICS), -240.0)
    phase = np.zeros((n_notes, N_HARMONICS))
    air = np.full((3, n_notes, len(AIR_BANDS)), np.nan)
    for (d, note), (db, rel, a, _) in found.items():
        if not lo <= note <= hi:
            continue
        have[d, note - lo] = True
        harm[d, note - lo] = db
        air[d, note - lo] = a
        if d == 1 or not have[1, note - lo]:
            phase[note - lo] = rel
    raw = 10 * np.log10(np.sum(10 ** (harm / 10), axis=2) / 2)

    # What's missing, from the nearest note that has that dynamic: its
    # spectrum, and its level against a dynamic they both have.
    for d in range(3):
        for i in range(n_notes):
            if have[d, i] or not have[d].any():
                continue
            j = min(np.flatnonzero(have[d]), key=lambda j: abs(j - i))
            both = [e for e in range(3) if have[e, i] and have[e, j]]
            shift = raw[both[0], i] - raw[both[0], j] if both else 0
            harm[d, i] = harm[d, j] + shift
            raw[d, i] = raw[d, j] + shift
    for d in range(3):
        if have[d].any():
            continue
        # No ff: as far past mf as a third of the way mf is from pp.
        assert d == 2, "an instrument with no %s" % DYNAMICS[d]
        harm[2] = harm[1] + np.clip((harm[1] - harm[0]) / 3, 0, 8)
        raw[2] = 10 * np.log10(np.sum(10 ** (harm[2] / 10), axis=1) / 2)

    # Levels: smoothed along the scale, in order, and the range evened.
    level = np.array([smooth_levels(raw[d]) for d in range(3)])
    level[0] = np.minimum(level[0], level[1] - 6)
    level[2] = np.maximum(level[2], level[1] + 1.5)
    trend = smooth_levels(smooth_levels(level[2]))
    level -= REGISTER_EVEN * (trend - trend.mean())
    gain = PEAK_DB - level.max()
    level += gain

    # Spectra: each against its own level; an odd take's from its
    # neighbours; and all smoothed a little along the scale.
    shape = harm - raw[:, :, None]
    odd = np.abs(raw - np.array([smooth_levels(raw[d]) for d in range(3)])) > 6
    for d in range(3):
        for i in range(n_notes):
            near = [j for j in (i - 1, i + 1)
                    if 0 <= j < n_notes and not odd[d, j]]
            if odd[d, i] and near:
                shape[d, i] = np.mean([shape[d, j] for j in near], axis=0)
    smoothed = shape.copy()
    for i in range(n_notes):
        a, b = max(0, i - 1), min(n_notes - 1, i + 1)
        smoothed[:, i] = 0.25 * shape[:, a] + 0.5 * shape[:, i] + \
            0.25 * shape[:, b]
    shape = smoothed
    out = shape + level[:, :, None]
    # A harmonic louder for less breath is the take, not the instrument.
    out[1] = np.maximum(out[1], out[0])
    out[2] = np.maximum(out[2], out[1] - 3)
    # Nothing from far under the note, or from past the top of what was
    # measured.
    for i in range(n_notes):
        for d in range(3):
            out[d, i][out[d, i] < level[d, i] - FLOOR_DB] = -240
        for k in range(N_HARMONICS):
            if (k + 1) * hz(lo + i) * 1.03 > TOP_HZ:
                out[:, i, k] = -240

    # The air: its strongest band, at each dynamic, as far under the tone
    # as it's found to be, at the tone's level here.
    with np.errstate(all="ignore"):
        import warnings
        with warnings.catch_warnings():
            warnings.simplefilter("ignore")
            under = np.nanmax(air, axis=2) - raw
    air_db = [float(np.nanmedian(under[d][have[d]]) + np.median(level[d]))
              if have[d].any() else np.nan for d in range(3)]
    if np.isnan(air_db[2]):
        air_db[2] = air_db[1] + (air_db[1] - air_db[0]) / 3
    # Between the harmonics of a note that isn't quite steady there's some
    # of the note too, so no more air than this is believed.
    air_db = [min(a, float(np.median(level[d])) - air_under)
              for d, a in enumerate(air_db)]
    band = int(np.round(np.nanmedian(np.nanargmax(
        air[1][have[1]], axis=1))))
    air_hz = float(np.sqrt(AIR_BANDS[band][0] * AIR_BANDS[band][1]))
    return lo, out, phase, air_db, air_hz, level


def rows(f, values):
    """A row of a table, without the zeros it ends in."""
    values = list(values)
    while len(values) > 1 and values[-1] == 0:
        values.pop()
    f.write("  {%s},\n" % ",".join("%d" % v for v in values))


def main():
    base = sys.argv[1] if len(sys.argv) > 1 else os.path.join(
        HERE, "samples", "iowa-mis")
    out = sys.argv[2] if len(sys.argv) > 2 else os.path.join(
        HERE, "wind-voices.h")
    built = []
    for name, label, page, octave, vibrato in VOICES:
        directory = os.path.join(
            base, "BbClarinet" if page == "Bbclarinet" else page)
        fetch(page, directory)
        lo, db, phase, air_db, air_hz, level = build_voice(
            measure_voice(directory),
            FLUTE_AIR_UNDER_DB if "flute" in name else AIR_UNDER_DB)
        built.append((name, label, octave, vibrato, lo, db, phase, air_db,
                      air_hz))
        print("%-14s %d-%d  ff %s  air %s at %.0fHz" % (
            name, lo, lo + db.shape[1] - 1,
            " ".join("%.0f" % v for v in level[2][::6]),
            " ".join("%.0f" % v for v in air_db), air_hz))

    with open(out, "w") as f:
        f.write("""\
// Made by wind-tables.py from the University of Iowa Musical Instrument
// Samples: don't edit.
//
// The Wind's voices (wind.h).  For each, each harmonic of each note at pp,
// mf and ff, in dB over -127dBFS -- so 127 is a sine at full scale, and 0,
// which is also what a row that stops early ends in, is silence -- and each
// harmonic's phase against the fundamental's, in 256ths of a turn.

#ifndef JML_WIND_VOICES_H
#define JML_WIND_VOICES_H

#include <stdint.h>

#define WIND_HARMONICS %d

typedef struct {
  const char* name;
  const char* label;     // on its key
  int note_lo, notes;    // the notes it has, from this MIDI note up
  int octave;            // how far the keys are moved, to suit its range
  float vibrato;         // how much it's played with: 1 is a flute's
  float air_db[3];       // its air at pp, mf and ff: white noise this strong
  float air_hz;          // around here
  const uint8_t (*db)[3][WIND_HARMONICS];
  const uint8_t (*phase)[WIND_HARMONICS];
} WindVoice;

""" % N_HARMONICS)
        for name, label, octave, vibrato, lo, db, phase, _, _ in built:
            n = db.shape[1]
            f.write("static const uint8_t WIND_DB_%s[%d][3][WIND_HARMONICS]"
                    " = {\n" % (name.upper(), n))
            for i in range(n):
                f.write(" {  // %d\n" % (lo + i))
                for d in range(3):
                    rows(f, np.clip(np.round(db[d, i]) + 127, 0, 127))
                f.write(" },\n")
            f.write("};\nstatic const uint8_t WIND_PHASE_%s[%d]"
                    "[WIND_HARMONICS] = {\n" % (name.upper(), n))
            for i in range(n):
                used = np.any(db[:, i] > -200, axis=0)
                rows(f, np.where(used, np.round(
                    phase[i] / (2 * np.pi) * 256).astype(int) % 256, 0))
            f.write("};\n\n")
        f.write("static const WindVoice WIND_VOICES[] = {\n")
        for name, label, octave, vibrato, lo, db, _, air_db, air_hz in built:
            f.write('  {"%s", "%s", %d, %d, %d, %.2ff, {%.1ff, %.1ff, %.1ff},'
                    ' %.1ff,\n   WIND_DB_%s, WIND_PHASE_%s},\n' % (
                        name, label, lo, db.shape[1], octave, vibrato,
                        air_db[0], air_db[1], air_db[2], air_hz,
                        name.upper(), name.upper()))
        f.write("};\n#define N_WIND_VOICES %d\n\n#endif\n" % len(built))
    print("wrote", out)


if __name__ == "__main__":
    main()
