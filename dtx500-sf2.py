#!/usr/bin/env python3
"""Build samples/dtx500/dtx500.sf2 from recordings of my Yamaha DTX500's kits.

usage: python3 dtx500-sf2.py [--report] [samples_dir]
       (default samples/dtx500; needs numpy and soundfile)

Reads, from samples_dir, each take*.flac, what the DTX500 played as I hit the
pedals, 48kHz mono, and the take*.json beside it, the MIDI it sent as it did:
[frame, message], the frame up to 90ms early since it's the last audio block's.
It sends a program change for each kit switched to, which says which kit a hit
is on.  (take1 starts on kit 61, before any.)

The DTX500 plays a hit at one velocity the same every time.  Between velocities
it mostly just gets louder, but some sounds change too, blending from one
sample into the next.  So a velocity nobody hit is the hits either side of it,
lined up and mixed.  Each sound is:

  its level at every velocity: measured where it was hit, and between and
    beyond those following SF2's 40 log10(v / 127), which it's always near
  its layers: the hardest hit, and a new one as you go down wherever the sound
    has changed by more than CHANGE_DB from the last

A hit counts only if whatever rang before it was SNR_DB down.  One that was cut
short by the next gets the rest of its ring from the sound's longest.

Presets are bank 101 (jammer's DTX_BANK), the program the DTX500's kit number,
each sound on the note jammer plays that pedal's on.
"""
import collections, glob, json, math, os, struct, sys
import numpy as np, soundfile as sf

args = [a for a in sys.argv[1:] if not a.startswith("--")]
REPORT = "--report" in sys.argv
D = args[0] if args else os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                      "samples", "dtx500")
OUT = os.path.join(D, "dtx500.sf2")
BANK = 101
KITS = [61, 62, 63, 64, 65, 66, 68, 69, 70]
# What each pedal sends -> the note jammer has that pedal play (kit_pedal).
KICK, SNARE, RIDE, HIHAT = 38, 46, 59, 51
NOTE_OUT = {KICK: 36, SNARE: 37, HIHAT: 42, RIDE: 51}
# 62's kick is 61's, so it was only recorded in full there.
SAME_AS = {(62, KICK): (61, KICK)}
# 62's closed hihat is 65's, a little quieter, and I only have soft hits of 65's.
SOFTER_FROM = {(62, HIHAT): (65, HIHAT)}
# The hihat's pedal cuts off the other cymbal, but on 68, where that's a kick.
NO_CHOKE = {68}

SR = 48000
PRE = 48             # kept before the onset, 1ms
SNR_DB = 40
CHANGE_DB = -24
MIN_LAYER = 3        # velocities a layer covers, at least
NOISE_DB = -84       # rms: a hit is lost in the recording's noise below this
MATCH = 9600         # judge the sound on its first 200ms
TAIL_DB = -72        # a ring is over this far under its peak
RELEASE_S = 8        # the same pedal again rings over the last hit

def db(x): return 20 * math.log10(x + 1e-12)

# ------------------------------------------------------------------ the hits
def onset(x, p, q):
    w = x[max(0, p - 2400):min(q + 2400, p + 9600)]
    bg = np.abs(x[max(0, p - 3400):max(1, p - 2400)]).max()
    return max(0, p - 2400) + int(np.argmax(np.abs(w) > max(np.abs(w).max() * .03, 4 * bg)))

def lowpass(x):
    """without what's over 20kHz, where the DTX500 leaves something at full
    velocity that no one can hear but that counts towards a hit's level"""
    X = np.fft.rfft(x)
    f = np.fft.rfftfreq(len(x), 1 / SR)
    return np.fft.irfft(X * np.clip((21000 - f) / 1000, 0, 1), len(x))

def read_hits():
    hits = collections.defaultdict(list)
    for fn in sorted(glob.glob(os.path.join(D, "take*.flac"))):
        x, sr = sf.read(fn)
        assert sr == SR
        x = lowpass(x - np.median(x))
        kit = 61 if "take1" in fn else None
        ev = []
        for p, m in json.load(open(fn[:-5] + ".json")):
            if m["type"] == "program_change" and m["channel"] == 9: kit = m["program"] + 1
            elif m["type"] == "note_on" and m["velocity"]: ev.append((kit, m["note"], m["velocity"], p))
        on = [onset(x, p, ev[i + 1][3] if i + 1 < len(ev) else len(x))
              for i, (_, _, _, p) in enumerate(ev)]
        for i, (k, n, v, p) in enumerate(ev):
            # Another pedal at the same moment: this one's no use, unless the
            # other's only been set off by it, barely
            near = [ev[j] for j in range(max(0, i - 2), min(len(ev), i + 3))
                    if j != i and abs(ev[j][3] - p) < 4800 and ev[j][1] != n]
            if any(o[2] > v / 10 for o in near): continue
            nxt = [on[j] for j in range(i + 1, len(ev)) if ev[j] not in near]
            end = nxt[0] - 240 if nxt else len(x)
            s = x[on[i] - 2 * PRE:end]
            if len(s) < MATCH: continue
            before = x[max(0, on[i] - 1500):on[i] - 120]
            pk = np.abs(s).max()
            if db(pk) - db(np.sqrt((before ** 2).mean())) < SNR_DB: continue
            if audible(s) < 4800: continue           # too soft to hear much of
            hits[k, n].append((v, s))
    return hits

# ------------------------------------------------------------------ lining up
def shift(s, d):
    """s, d samples later (d needn't be whole)"""
    n = len(s) + 512
    f = np.fft.rfftfreq(n)
    return np.fft.irfft(np.fft.rfft(s, n) * np.exp(-2j * np.pi * f * d), n)[:len(s)]

def lag(s, r):
    """how much later s has to be to line up with r"""
    m = min(len(s), len(r), MATCH); U = 16; n = 2 * m
    X = np.fft.rfft(r[:m], n) * np.conj(np.fft.rfft(s[:m], n))
    c = np.fft.irfft(X, n * U); w = 200 * U
    return (int(np.argmax(np.concatenate([c[-w:], c[:w]]))) - w) / U

def rms(s): return math.sqrt((s[:MATCH] ** 2).sum() / MATCH)

def differ(a, b):
    """how far apart two sounds are, whatever their levels, dB"""
    m = min(len(a), len(b), MATCH); a, b = a[:m], b[:m]
    r = a @ b / math.sqrt((a @ a) * (b @ b))
    return 10 * math.log10(max(1 - r * r, 1e-9)) if r > 0 else 0

def envelope(s, w=480):
    k = len(s) // w
    return np.sqrt((s[:k * w].reshape(k, w) ** 2).mean(1))

def audible(s):
    """how much of s is over the recording's noise, or loud enough to matter"""
    e = envelope(s)
    k = np.nonzero(e > max(10 ** (NOISE_DB / 20), np.abs(s).max() * 10 ** (TAIL_DB / 20)))[0]
    return min(len(s), (int(k[-1]) + 2) * 480) if len(k) else len(s)

def finish_ring(s, longest):
    """the rest of the ring of a hit cut short, by the next or by the noise,
    from the sound's longest"""
    b = audible(s); a = b - 2400
    if a < 2 * PRE or b >= len(longest): return s[:b]
    x, y = s[a:b], longest[a:b]
    g = x @ y / (y @ y + 1e-20)
    if g * math.sqrt((y @ y) / (x @ x)) < 0.7:   # not the same ring: match level
        g = math.sqrt((x @ x) / (y @ y + 1e-20))
    w = np.linspace(0, 1, b - a)
    out = longest * g
    out[:a] = s[:a]
    out[a:b] = (1 - w) * x + w * out[a:b]
    return out

def make_sound(hits):
    """(level in dB at each velocity, [(lowest velocity, sample at unit rms)])"""
    hits = sorted(hits, key=lambda h: (h[0], len(h[1])))
    best = {v: s for v, s in hits}                 # the longest at each
    vs = sorted(best)
    # Lined up each with the next harder, since far apart they may not match
    for v, above in list(zip(vs[:-1], vs[1:]))[::-1]:
        best[v] = shift(best[v], lag(best[v], best[above]))
    lev = {v: db(rms(best[v])) for v in vs}
    off = [lev[v] - 40 * math.log10(v / 127) for v in vs]
    level = [float(np.interp(v, vs, off)) + 40 * math.log10(max(v, 1) / 127)
             for v in range(128)]
    # The one whose ring is heard furthest down
    def ring(s):
        s = s[:audible(s)]
        return db(envelope(s[-2400:], 2400)[0]) - db(np.abs(s).max())
    longest = best[min(vs, key=lambda v: (round(max(ring(best[v]), TAIL_DB) / 3), -v))]
    longest = longest[:audible(longest)]
    unit = {}
    for v in vs:
        s = finish_ring(best[v], longest)
        unit[v] = s / rms(s)
    def sound_at(v):
        if v <= vs[0]: return unit[vs[0]]
        if v >= vs[-1]: return unit[vs[-1]]
        hi = next(u for u in vs if u >= v)
        if hi == v: return unit[v]
        lo = max(u for u in vs if u < v)
        a, b = unit[lo], unit[hi]; n = max(len(a), len(b)); w = (v - lo) / (hi - lo)
        s = np.pad(a, (0, n - len(a))) * (1 - w) + np.pad(b, (0, n - len(b))) * w
        return s / rms(s)
    layers = []; cur = None
    for v in range(127, 0, -1):
        s = sound_at(v)
        if cur is None or (differ(s, cur) > CHANGE_DB and layers[-1][1] - v >= MIN_LAYER):
            cur = s; layers.append([v, v, s])
        layers[-1][0] = v
    return level, [(lo, s) for lo, _, s in layers], vs, best

def trim(s):
    e = envelope(s); pk = np.abs(s).max()
    k = np.nonzero(e > pk * 10 ** (TAIL_DB / 20))[0]
    s = s[PRE:min(len(s), (k[-1] + 3) * 480)].copy()   # the last of it fades
    n = min(2400, len(s) // 4)
    s[-n:] *= 0.5 + 0.5 * np.cos(np.linspace(0, np.pi, n))
    s[:24] *= np.linspace(0, 1, 24)
    return s

hits = read_hits()
for a, b in SOFTER_FROM.items():
    # What's softer than any of a's own, at the level that has them agree at
    # its softest, which both were hit at
    v0, own = min(hits[a], key=lambda h: h[0])
    g = rms(own) / rms(next(s for v, s in hits[b] if v == v0))
    hits[a] += [(v, s * g) for v, s in hits[b] if v < v0]
sounds = {}
for kit in KITS:
    for n in NOTE_OUT:
        if (kit, n) in SAME_AS: continue
        level, layers, vs, best = make_sound(hits[kit, n])
        sounds[kit, n] = (level, [(v, trim(s)) for v, s in layers])
        if REPORT:
            print(kit, n, "hit at", *vs, "| layers from", *[v for v, _ in layers],
                  "| longest %.1fs" % max(len(s) / SR for _, s in layers))
if REPORT:
    for a, b in SAME_AS.items():
        for v, s in hits[a]:
            lvl, layers = sounds[b]
            l = next(l for lo, l in layers if lo <= v)
            d = shift(s[PRE:], lag(s[PRE:], l))
            print(a, "v%d" % v, "against", b, ": sound differs %.0f dB, level %+.1f dB"
                  % (differ(d, l), db(rms(s)) - lvl[v]))
for a, b in SAME_AS.items(): sounds[a] = sounds[b]

# Every sample at full scale, with its level put back as attenuation: down from
# the loudest thing any kit does.
top = max(lvl[v] + db(np.abs(s).max()) for lvl, ls in sounds.values()
          for i, (lo, s) in enumerate(ls)
          for v in range(lo, 128 if i == 0 else ls[i - 1][0]))

# ------------------------------------------------------------------ SF2 writer
def chunk(cid, data): return cid + struct.pack("<I", len(data)) + data + b"\0" * (len(data) % 2)
def lst(kind, body): return chunk(b"LIST", kind + body)
def zstr(s, n): return s.encode("ascii")[:n - 1].ljust(n, b"\0")
def istr(t):
    b = t.encode("ascii") + b"\0"
    return b + b"\0" * (len(b) % 2)
G_RELEASE, G_INST, G_KEY, G_VEL, G_ATTEN, G_SAMPLE, G_MODES, G_CLASS, G_ROOT = \
    38, 41, 43, 44, 48, 53, 54, 57, 58
def gen(op, val): return struct.pack("<Hh", op, val)
def genr(op, lo, hi): return struct.pack("<HBB", op, lo, hi)

smpl = bytearray(); sm24 = bytearray(); shdr = bytearray(); sids = {}
def add_sample(name, s):
    if id(s) in sids: return sids[id(s)]
    pk = np.abs(s).max()
    d = np.round(s / pk * 0.95 * (1 << 23)).astype(np.int32)
    start = len(smpl) // 2
    smpl.extend((d >> 8).astype("<i2").tobytes()); sm24.extend((d & 0xFF).astype(np.uint8).tobytes())
    smpl.extend(b"\0" * 92); sm24.extend(b"\0" * 46)
    shdr.extend(zstr(name, 20) + struct.pack("<IIIIIBbHH", start, start + len(d), start + 8,
                                             start + len(d) - 8, SR, 60, 0, 0, 1))
    sids[id(s)] = (len(sids), db(pk))
    return sids[id(s)]

igen = bytearray(); imod = bytearray(); ibag = []; inst = b""; phdr = b""; pbag = b""; pgen = b""
def bag(): ibag.append((len(igen) // 4, len(imod) // 10))
for i, kit in enumerate(KITS):
    inst += zstr("DTX500 %d" % kit, 20) + struct.pack("<H", len(ibag))
    phdr += zstr("DTX500 %d" % kit, 20) + struct.pack("<HHHIII", kit, BANK, i, 0, 0, 0)
    pbag += struct.pack("<HH", i, 0); pgen += gen(G_INST, i)
    bag()
    igen += gen(G_RELEASE, round(1200 * math.log2(RELEASE_S)))
    # Cancel the default velocity -> attenuation and velocity -> filter
    # modulators: each zone says its own level
    imod += struct.pack("<HHhHH", 0x0502, G_ATTEN, 0, 0, 0)
    imod += struct.pack("<HHhHH", 0x0102, 8, 0, 0x0C02, 0)
    for n, out in NOTE_OUT.items():
        level, layers = sounds[kit, n]
        hi = 127
        for lo, s in layers:
            sid, pk = add_sample("%d %d from %d" % (kit, out, lo), s)
            for v in range(lo, hi + 1):
                bag()
                igen += genr(G_KEY, out, out) + genr(G_VEL, v, v)
                # fluidsynth scales initialAttenuation by 0.4, as the EMU8000 did
                igen += gen(G_ATTEN, round((top - level[v] - pk) * 10 / 0.4))
                if kit not in NO_CHOKE and n in (HIHAT, RIDE): igen += gen(G_CLASS, 1)
                igen += gen(G_ROOT, out) + gen(G_MODES, 0) + gen(G_SAMPLE, sid)
            hi = lo - 1
inst += zstr("EOI", 20) + struct.pack("<H", len(ibag))
bag(); igen += gen(0, 0); imod += b"\0" * 10
assert len(igen) // 4 < 65536, "too many generators"
phdr += zstr("EOP", 20) + struct.pack("<HHHIII", 0, 0, len(KITS), 0, 0, 0)
pbag += struct.pack("<HH", len(KITS), 0); pgen += gen(0, 0)
shdr += zstr("EOS", 20) + b"\0" * 26
if len(sm24) % 2: smpl.extend(b"\0\0"); sm24.extend(b"\0")
info = lst(b"INFO", chunk(b"ifil", struct.pack("<HH", 2, 4)) + chunk(b"isng", istr("EMU8000")) +
           chunk(b"INAM", istr("DTX500 kits")) +
           chunk(b"ICMT", istr("Personal capture of a Yamaha DTX500's kits. Not for redistribution.")))
sdta = lst(b"sdta", chunk(b"smpl", bytes(smpl)) + chunk(b"sm24", bytes(sm24)))
pdta = lst(b"pdta", chunk(b"phdr", phdr) + chunk(b"pbag", pbag) + chunk(b"pmod", b"\0" * 10) +
           chunk(b"pgen", pgen) + chunk(b"inst", inst) +
           chunk(b"ibag", b"".join(struct.pack("<HH", *b) for b in ibag)) +
           chunk(b"imod", bytes(imod)) + chunk(b"igen", bytes(igen)) + chunk(b"shdr", bytes(shdr)))
body = b"sfbk" + info + sdta + pdta
with open(OUT, "wb") as f: f.write(b"RIFF" + struct.pack("<I", len(body)) + body)
print("wrote %s: %d samples, %d zones, %.1f MB; loudest was %.1f dBFS as recorded"
      % (OUT, len(sids), len(ibag) - 1, os.path.getsize(OUT) / 1e6, top))
