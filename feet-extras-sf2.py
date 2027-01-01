#!/usr/bin/env python3
"""Build samples/feet-extras/feet-extras.sf2: an instrument from each of the
sounds I recorded to go with the Feet -- claps, spoons, slaps and taps.

usage: python3 feet-extras-sf2.py [--report] [--audition] [samples_dir]
       (default samples/feet-extras; needs numpy, soundfile and mosqito,
       and for --audition fluidsynth)

Reads session1-2027-01-01.flac: each sound hit a dozen or so times, from soft
to hard and back, in no careful order, through a mic into the M4.  SECTIONS
says where each sound is.  I turned the gain down after the floor punches, so
the ones after are a few dB quieter against the ones before than they were in
the room.

A hit counts if it's on its own -- nothing near as loud within 0.6s, which
leaves out talking and typing -- and didn't clip.  And if it goes with the
rest: I didn't hit each sound quite the same way every time, so a hit whose
spectrum or decay is far from what the others of its series do at that
level is dropped.

A sound's hits are its instrument, softest to hardest whatever order they
were played in: velocity 1 plays the softest hit and 127 the hardest, and each
velocity between the hit that's that far along from one to the other.  No two
velocities much apart are the same hit, so playing isn't one recording over
and over.

How loud each comes out is the same for every instrument, so they're parts to
build a kit from: by Zwicker loudness, ISO 532-1's method for sounds that
change (mosqito's), at its loudest moment.  Velocity 127 is TOP_PHON, stage
volume, and velocity 1 RANGE_PHON under it, evenly between -- 10 phons is
twice as loud -- and each hit is turned up or down to be just that.  So a
dull thud, which needs more level to be as loud as a bright crack, gets it.
Measuring takes a few minutes, and is kept in loudness.json.

Presets are bank 102, programs in SECTIONS' order, on every key at the pitch
recorded.  --audition also renders each one, soft to hard, to audition/.

And the kits jammer's drum plays them as (KITS; its FEET_BANK, common.h), in
bank 103: each a preset with a sound on the note of each of the kit's parts
-- the kick, the grid's tap and the fill blowing adds, and the snare, ride
and hihat pedals.  A part can be two sounds together, the second under the
first: the Spoons' kick is a muted spoon with a floor punch under it, for
some weight on the beat.  The kits are KIT_BOOST_DB louder than the sounds
on their own, which puts a firm hit, velocity 100, about where the Feet's
own taps are; and a sound that would have to be over full scale for that --
a spoon's click is over in a millisecond, and needs a lot of level to be as
loud as a clap -- is at full scale instead, and no louder for being hit
harder, only harder.
"""
import contextlib, io, json, math, os, struct, subprocess, sys, warnings
import numpy as np, soundfile as sf

args = [a for a in sys.argv[1:] if not a.startswith("--")]
REPORT = "--report" in sys.argv
AUDITION = "--audition" in sys.argv
D = args[0] if args else os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                      "samples", "feet-extras")
SRC = os.path.join(D, "session1-2027-01-01.flac")
OUT = os.path.join(D, "feet-extras.sf2")
BANK = 102
# name, and where it is in the recording, in seconds
SECTIONS = [
    ("low claps", 14, 51.5),
    ("fingertip claps", 86, 101.5),
    ("regular claps", 139.5, 169.5),
    ("reso claps", 186.5, 219.3),
    ("taps", 234.5, 245),
    ("wooden spoon a", 293.5, 326),
    ("wooden spoon b", 344.5, 362.5),
    ("spoons muted", 377, 392),
    ("spoons reso", 407, 438.5),
    ("floor punches", 496, 508.7),
    ("floor slaps", 563, 596.5),
    ("cardboard box", 619.5, 634.6),
    ("cabinet taps", 669.5, 685.4),
    ("couch slaps", 711, 727),
]

KIT_BANK = 103
# The notes jammer plays a kit's parts on (jammermidilib.h's FEET_NOTE_*).
KICK, TAP, FILL, SNARE, RIDE, HIHAT = 36, 42, 43, 37, 51, 46
UNDER_DB = -6        # a part's second sound, against being as loud as its first
KIT_BOOST_DB = 12    # the kits, against the sounds on their own
# name, program, {note: sound, or (sound, sound under it)}
KITS = [
    # What the Feet's and the Stompy Feet's other pedals play: their kick
    # and taps are jammer's own.
    ("Feet", 0, {SNARE: "regular claps", RIDE: "cardboard box", HIHAT: "wooden spoon a"}),
    ("Claps", 1, {KICK: "low claps", TAP: "fingertip claps", FILL: "fingertip claps",
                  SNARE: "regular claps", RIDE: "reso claps", HIHAT: "floor slaps"}),
    ("Spoons", 2, {KICK: ("spoons muted", "floor punches"), TAP: "spoons muted",
                   FILL: "spoons reso", SNARE: "spoons reso", RIDE: "floor punches",
                   HIHAT: "cabinet taps"}),
]

SR = 48000
PRE = 96             # kept before the onset, 2ms
EVENT_S = 0.12       # one event is at least this long
ALONE_S = 0.6        # a hit has nothing near as loud this close
ALONE_DB = 25
MEASURE = 9600       # a hit's level is its first 200ms' energy
RISE = 288           # a hit gets from a tenth of its peak to its peak within 6ms
ODD = 3.0            # a hit this far from what the rest of its series do is dropped
KEEP = 0.7           # but never more than this much of a series is
TAIL_DB = -66        # a hit is over this far under its peak
MAX_S = 2.0
RELEASE_S = 8
TOP_PHON = 90        # velocity 127: loudness.h's LOUDNESS_PHON
RANGE_PHON = 40      # and velocity 1 this far under it, a sixteenth as loud: about what I played
REF_SPL = 100        # what rms 1 is taken to be while measuring, dB SPL
GAINS = [-30, -15, 0, 15, 30]   # each hit is measured turned up by these, dB

def db(x): return 20 * math.log10(x + 1e-12)

# ------------------------------------------------------------------ the hits
def read_hits(x, a, b):
    """[(energy dB, peak, samples)] for each hit between a and b seconds"""
    s = x[int(a * SR):int(b * SR)]
    hop = 24; n = len(s) // hop
    env = np.abs(s[:n * hop]).reshape(n, hop).max(1)
    noise = float(np.percentile(env, 20))
    thr = max(noise * 8, 10 ** (-62 / 20))
    ev = []; i = 0                       # (start, peak)
    while i < n:
        if env[i] > thr:
            j = min(n, i + int(EVENT_S * SR / hop))
            ev.append((i * hop, float(np.abs(s[i * hop:j * hop]).max())))
            i = j
        else:
            i += 1
    hits = []
    for k, (p, pk) in enumerate(ev):
        if any(abs(q - p) < ALONE_S * SR and db(qk) > db(pk) - ALONE_DB
               for m, (q, qk) in enumerate(ev) if m != k): continue
        if db(pk) < db(thr) + 12: continue             # lost in the room
        w = s[p:p + int(EVENT_S * SR)]
        top = int(np.argmax(np.abs(w)))
        # Where it gets to a tenth of its peak, in the few ms before: a hard
        # hit has the arm's rush of air on the mic for 20-40ms ahead of it
        back = max(0, top - RISE)
        on = p + back + int(np.argmax(np.abs(w[back:top + 1]) > pk * 0.1))
        louder = [q for q, qk in ev if q > p + EVENT_S * SR and db(qk) > db(pk) - 50]
        end = min(len(s), on + int(MAX_S * SR), louder[0] - 480 if louder else len(s))
        h = s[max(0, on - PRE):end].copy()
        if np.abs(h).max() >= 0.999: continue          # clipped
        e = np.sqrt((h[:len(h) // 480 * 480].reshape(-1, 480) ** 2).mean(1))
        over = np.nonzero(e > max(2 * noise, pk * 10 ** (TAIL_DB / 20)))[0]
        h = h[:min(len(h), (int(over[-1]) + 3) * 480)]
        f = min(1920, len(h) // 4)
        h[-f:] *= 0.5 + 0.5 * np.cos(np.linspace(0, np.pi, f))
        h[:24] *= np.linspace(0, 1, 24)
        energy = 10 * math.log10(float((h[:MEASURE] ** 2).sum()) + 1e-20)
        hits.append((energy, float(np.abs(h).max()), h, a + on / SR))
    return sorted(hits, key=lambda h: h[0])

# ------------------------------------------------------------------ odd ones
BANDS = [(0, 200), (200, 800), (800, 3000), (3000, 8000), (8000, 24000)]
# what a feature can be off by and it not matter: octaves, dB, octaves of time
SLACK = [0.1] + [1.0] * len(BANDS) + [0.15, 0.15]

def features(h):
    """where its spectrum's centre is (log2 Hz), how much of it is in each
    band (dB), and how long half and 90% of its energy take (log2 ms)"""
    w = np.zeros(MEASURE); m = min(MEASURE, len(h)); w[:m] = h[:m]
    P = np.abs(np.fft.rfft(w)) ** 2; f = np.fft.rfftfreq(MEASURE, 1 / SR); tot = P.sum()
    c = np.cumsum(w ** 2) / (w ** 2).sum()
    return ([math.log2((P * f).sum() / tot)] +
            [max(-30, 10 * math.log10(P[(f >= a) & (f < b)].sum() / tot + 1e-9)) for a, b in BANDS] +
            [math.log2((int(np.argmax(c > q)) + 1) / SR * 1000) for q in (0.5, 0.9)])

def oddness(hits):
    """how far each hit is from what the rest do at its level: each feature
    against a smooth curve through it along the series, the curve fitted
    leaning away from whatever's far off it, and the hit's three worst taken
    together"""
    E = np.array([h[0] for h in hits]); F = np.array([features(h[2]) for h in hits])
    Z = np.zeros_like(F)
    for j in range(F.shape[1]):
        wt = np.ones(len(E))
        for _ in range(8):
            res = F[:, j] - np.polyval(np.polyfit(E, F[:, j], 2 if len(E) >= 12 else 1, w=np.sqrt(wt)), E)
            scale = 1.4826 * np.median(np.abs(res)) + SLACK[j]
            wt = np.clip(1 - (res / (4 * scale)) ** 2, 0.01, 1) ** 2
        Z[:, j] = res / scale
    return np.sqrt(np.sort(Z ** 2, axis=1)[:, -3:].mean(1))

def drop_odd(hits):
    """(the hits that go together, the ones that don't): the oddest out, one
    at a time, while any is more than ODD off and most are still left"""
    hits = list(hits); out = []
    while len(hits) - 1 >= max(5, KEEP * (len(hits) + len(out))):
        o = oddness(hits); k = int(np.argmax(o))
        if o[k] < ODD: break
        out.append(hits.pop(k) + (float(o[k]),))
    return hits, out

# ------------------------------------------------------------------ loudness
CACHE = os.path.join(D, "loudness.json")
cache = json.load(open(CACHE)) if os.path.exists(CACHE) else {}

def phons(h):
    """how loud the hit is at its loudest, in phons, turned up by each of
    GAINS"""
    key = "%d %.6f %d" % (len(h), float(np.abs(h).sum()), REF_SPL)
    if key not in cache:
        from mosqito.sq_metrics import loudness_zwtv
        w = np.concatenate([np.zeros(2400), h[:28800], np.zeros(2400)]) * 2e-5 * 10 ** (REF_SPL / 20)
        out = []
        for g in GAINS:
            with warnings.catch_warnings(), contextlib.redirect_stdout(io.StringIO()):
                warnings.simplefilter("ignore")
                n = float(loudness_zwtv(w * 10 ** (g / 20), SR, field_type="free")[0].max())
            out.append(40 + 10 * math.log2(n) if n >= 1 else max(3, 40 * (n + 0.0005) ** 0.35))
        cache[key] = out
    return cache[key]

def gain_for(ph, want):
    """dB to turn a hit up by to be `want` phons"""
    for i in range(len(GAINS) - 1):
        if want <= ph[i + 1] or i == len(GAINS) - 2:
            return GAINS[i] + (want - ph[i]) * (GAINS[i + 1] - GAINS[i]) / (ph[i + 1] - ph[i])

def make_sound(hits):
    """[(hit, gain in dB)] for velocities 0 to 127"""
    ph = [phons(h[2]) for h in hits]
    nat = [p[GAINS.index(0)] for p in ph]
    order = sorted(range(len(hits)), key=lambda i: nat[i])
    lo, hi = nat[order[0]], nat[order[-1]]
    out = []
    for v in range(128):
        along = (max(v, 1) - 1) / 126
        k = min(order, key=lambda i: abs(nat[i] - (lo + (hi - lo) * along)))
        out.append((k, gain_for(ph[k], TOP_PHON - RANGE_PHON * (1 - along))))
    return out

x, sr = sf.read(SRC, always_2d=True)
assert sr == SR
x = x[:, 0] - np.median(x[:, 0])
sounds = []
for name, a, b in SECTIONS:
    hits, odd = drop_odd(read_hits(x, a, b))
    sounds.append((name, hits, make_sound(hits)))
    if REPORT:
        used = sorted(set(k for k, _ in sounds[-1][2][1:]))
        at = sounds[-1][2]
        nat = sorted(phons(h[2])[GAINS.index(0)] for h in hits)
        print("%-16s %2d hits, %4.1f phons from softest to hardest as recorded; turned "
              "%+5.1f dB at 1, %+5.1f at 64, %+5.1f at 127; peak at 127 %5.1f dBFS"
              % (name, len(hits), nat[-1] - nat[0], at[1][1], at[64][1], at[127][1],
                 db(hits[at[127][0]][1]) + at[127][1]))
        print("    at", " ".join("%.1f" % h[3] for h in sorted(hits, key=lambda h: h[3])))
        if odd: print("    dropped as odd:", ", ".join("%.1f (%.1f)" % (h[3], h[4]) for h in odd))

def under(over, below):
    """each of `over`'s hits with one of `below`'s under it, the one as far
    along its own series, UNDER_DB under being as loud"""
    def by_loudness(hits):
        return sorted(hits, key=lambda h: phons(h[2])[GAINS.index(0)])
    over, below = by_loudness(over), by_loudness(below)
    out = []
    for i, h in enumerate(over):
        b = below[round(i * (len(below) - 1) / max(1, len(over) - 1))]
        g = gain_for(phons(b[2]), phons(h[2])[GAINS.index(0)]) + UNDER_DB
        m = np.zeros(max(len(h[2]), len(b[2])))
        m[:len(h[2])] += h[2]
        m[:len(b[2])] += b[2] * 10 ** (g / 20)
        out.append((h[0], float(np.abs(m).max()), m, h[3]))
    return out

by_name = {name: hits for name, hits, _ in sounds}
kits = []
for name, program, parts in KITS:
    kit = {}
    for note, what in parts.items():
        hits = by_name[what] if isinstance(what, str) else under(by_name[what[0]], by_name[what[1]])
        kit[note] = (hits, make_sound(hits))
    kits.append((name, program, kit))

with open(CACHE, "w") as f: json.dump(cache, f)

# Every sample at full scale, with its level put back as attenuation: down
# from the loudest thing any of them does.
top = max(db(hits[k][1]) + g
          for hits, at in [(h, a) for _, h, a in sounds] +
          [part for _, _, kit in kits for part in kit.values()]
          for k, g in at[1:])

if REPORT:
    names = {KICK: "kick", TAP: "tap", FILL: "fill", SNARE: "snare", RIDE: "ride", HIHAT: "hihat"}
    for name, _, kit in kits:
        for note, (hits, at) in kit.items():
            full = [v for v in range(1, 128) if db(hits[at[v][0]][1]) + at[v][1] > top - KIT_BOOST_DB]
            print("%-7s %-6s %s" % (name, names[note], "at full scale from velocity %d, %.1f dB short at 127"
                                    % (full[0], db(hits[at[127][0]][1]) + at[127][1] - top + KIT_BOOST_DB)
                                    if full else "never at full scale"))

# ------------------------------------------------------------------ SF2 writer
def chunk(cid, data): return cid + struct.pack("<I", len(data)) + data + b"\0" * (len(data) % 2)
def lst(kind, body): return chunk(b"LIST", kind + body)
def zstr(s, n): return s.encode("ascii")[:n - 1].ljust(n, b"\0")
def istr(t):
    b = t.encode("ascii") + b"\0"
    return b + b"\0" * (len(b) % 2)
G_RELEASE, G_INST, G_KEY, G_VEL, G_ATTEN, G_SAMPLE, G_MODES, G_SCALE, G_ROOT = \
    38, 41, 43, 44, 48, 53, 54, 56, 58
def gen(op, val): return struct.pack("<Hh", op, val)
def genr(op, lo, hi): return struct.pack("<HBB", op, lo, hi)

smpl = bytearray(); sm24 = bytearray(); shdr = bytearray(); nsamples = 0; sids = {}
def add_sample(name, s, pk):
    global nsamples
    if id(s) in sids: return sids[id(s)]
    sids[id(s)] = nsamples
    d = np.round(s / pk * 0.95 * (1 << 23)).astype(np.int32)
    start = len(smpl) // 2
    smpl.extend((d >> 8).astype("<i2").tobytes()); sm24.extend((d & 0xFF).astype(np.uint8).tobytes())
    smpl.extend(b"\0" * 92); sm24.extend(b"\0" * 46)
    shdr.extend(zstr(name, 20) + struct.pack("<IIIIIBbHH", start, start + len(d), start + 8,
                                             start + len(d) - 8, SR, 60, 0, 0, 1))
    nsamples += 1
    return nsamples - 1

igen = bytearray(); imod = bytearray(); ibag = []; inst = b""; phdr = b""; pbag = b""; pgen = b""
def bag(): ibag.append((len(igen) // 4, len(imod) // 10))
presets = [(name, BANK, i, {None: (hits, at)}) for i, (name, hits, at) in enumerate(sounds)] + \
          [(name + " kit", KIT_BANK, program, kit) for name, program, kit in kits]
for i, (name, bank, program, parts) in enumerate(presets):
    inst += zstr(name, 20) + struct.pack("<H", len(ibag))
    phdr += zstr(name, 20) + struct.pack("<HHHIII", program, bank, i, 0, 0, 0)
    pbag += struct.pack("<HH", i, 0); pgen += gen(G_INST, i)
    bag()
    # Every key the same pitch, and each hit rings out
    igen += gen(G_RELEASE, round(1200 * math.log2(RELEASE_S))) + gen(G_SCALE, 0)
    # Cancel the default velocity -> attenuation and velocity -> filter
    # modulators: each zone says its own level
    imod += struct.pack("<HHhHH", 0x0502, G_ATTEN, 0, 0, 0)
    imod += struct.pack("<HHhHH", 0x0102, 8, 0, 0x0C02, 0)
    for note, (hits, at) in parts.items():
        for v in range(1, 128):
            k, g = at[v]
            sid = add_sample("%s %d" % (name[:16], k), hits[k][2], hits[k][1])
            bag()
            if note is not None: igen += genr(G_KEY, note, note)
            igen += genr(G_VEL, v, v)
            # fluidsynth scales initialAttenuation by 0.4, as the EMU8000 did
            boost = KIT_BOOST_DB if bank == KIT_BANK else 0
            igen += gen(G_ATTEN, round(max(0, top - boost - db(hits[k][1]) - g) * 10 / 0.4))
            igen += gen(G_ROOT, 60) + gen(G_MODES, 0) + gen(G_SAMPLE, sid)
n = len(presets)
inst += zstr("EOI", 20) + struct.pack("<H", len(ibag))
bag(); igen += gen(0, 0); imod += b"\0" * 10
phdr += zstr("EOP", 20) + struct.pack("<HHHIII", 0, 0, n, 0, 0, 0)
pbag += struct.pack("<HH", n, 0); pgen += gen(0, 0)
shdr += zstr("EOS", 20) + b"\0" * 26
if len(sm24) % 2: smpl.extend(b"\0\0"); sm24.extend(b"\0")
info = lst(b"INFO", chunk(b"ifil", struct.pack("<HH", 2, 4)) + chunk(b"isng", istr("EMU8000")) +
           chunk(b"INAM", istr("Feet extras")))
sdta = lst(b"sdta", chunk(b"smpl", bytes(smpl)) + chunk(b"sm24", bytes(sm24)))
pdta = lst(b"pdta", chunk(b"phdr", phdr) + chunk(b"pbag", pbag) + chunk(b"pmod", b"\0" * 10) +
           chunk(b"pgen", pgen) + chunk(b"inst", inst) +
           chunk(b"ibag", b"".join(struct.pack("<HH", *b) for b in ibag)) +
           chunk(b"imod", bytes(imod)) + chunk(b"igen", bytes(igen)) + chunk(b"shdr", bytes(shdr)))
body = b"sfbk" + info + sdta + pdta
with open(OUT, "wb") as f: f.write(b"RIFF" + struct.pack("<I", len(body)) + body)
print("wrote %s: %d sounds, %d kits, %d samples, %.1f MB, with velocity 127's loudest at %.1f dB "
      "under full scale" % (OUT, len(sounds), len(kits), nsamples, os.path.getsize(OUT) / 1e6,
                            -db(0.95)))

# ------------------------------------------------------------------ audition
def varlen(n):
    b = [n & 0x7F]
    while n > 0x7F:
        n >>= 7; b.insert(0, (n & 0x7F) | 0x80)
    return bytes(b)

if AUDITION:
    A = os.path.join(D, "audition"); os.makedirs(A, exist_ok=True)
    for i, (name, _, _) in enumerate(sounds):
        # 120 BPM, 480 ticks a beat: a hit every 0.6s, velocity 3 up to 127
        t = bytes([0, 0xB0, 0, BANK, 0, 0xB0, 32, 0, 0, 0xC0, i])
        for v in range(3, 128, 4):
            t += varlen(0) + bytes([0x90, 60, v]) + varlen(576) + bytes([0x80, 60, 0])
        t += varlen(960) + b"\xFF\x2F\x00"
        mid = os.path.join(A, "sweep.mid")
        with open(mid, "wb") as f:
            f.write(b"MThd" + struct.pack(">IHHH", 6, 0, 1, 480) + b"MTrk" + struct.pack(">I", len(t)) + t)
        wav = os.path.join(A, "%02d-%s.wav" % (i, name.replace(" ", "-")))
        subprocess.run(["fluidsynth", "-ni", "-q", "-g", "1", "-r", str(SR), "-R", "0", "-C", "0",
                        "-F", wav, OUT, mid], check=True, stderr=subprocess.DEVNULL)
        os.remove(mid)
        # and stop when the last hit has died away
        y, _ = sf.read(wav)
        e = np.abs(y).max(1)
        sf.write(wav, y[:min(len(y), int(np.nonzero(e > e.max() * 10 ** (-60 / 20))[0][-1]) + 4800)],
                 SR, "PCM_24")
    print("rendered %d sweeps to %s" % (len(sounds), A))
