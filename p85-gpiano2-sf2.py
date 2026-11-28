#!/usr/bin/env python3
"""Build samples/p85-gpiano2/p85-gpiano2.sf2 from the P-85 Grand Piano 2 capture.

usage: python3 p85-gpiano2-sf2.py [--stereo] [--low-key=16] [--out=PATH] [samples_dir]
       (default samples/p85-gpiano2; needs numpy and soundfile)

Reads, from samples_dir:
  NNN_<note>_v127.flac one per key, MIDI 21-108, velocity 127, 44.1 kHz/24-bit
                       stereo: 5 ms before the note, held until it decayed into
                       the noise floor, then 2.3 s after note-off
  filter_per_key.csv   note,vel,fc,q: the P-85's velocity lowpass (fc in Hz,
                       blank = open)
  hold_times.txt       "note hold_ms" per key (where note-off falls in each file)
  gain_correction.csv  note,vel,corr_db at C2, C4 and C6: the P-85's level at each
                       velocity minus 40*log10(v/127) and this soundfont's filter
                       loss (gp2_gain_table.py); interpolated by key between them
  key_level_v60.csv    note,adj_db: what each key still needs at velocity 60 to
                       match its capture (compare_keys.py), applied in
                       proportion to 40*log10(v/127): all of it at 60, none at 127

Grand Piano 2 is built like Grand Piano 1 (see ../p85-gpiano1/): one vel-127
recording per key region, and for softer notes the same recording through a
lowpass whose cutoff is set by velocity, with amplitude roughly ~ velocity^2.
Roughly: measured against SF2's 40*log10(v/127), the P-85 is up to 8 dB louder
at the softest velocities in the bass, and in the treble steeper below ~48 and
at full level from ~96.  So the default velocity->attenuation modulator is
cancelled and each velocity zone gets its own attenuation from that curve plus
gain_correction.csv.  Its lowpass is gentler than Grand Piano
1's: a 2-pole with Q ~0.35-0.5 (no resonance), opening fully only at ~113,
against ~96.  SF2's filter can't go below Q 0.707, so the table is fitted at
0.707 (1.3 dB RMS error over velocities 40-100, against 0.5 dB with Q free).
The cutoff barely tracks the key (C2, C4 and C6 within ~10%), so every key
gets the same velocity->cutoff curve, measured from velocity sweeps of C2, C4
and C6 (gp2_filter_table.py in the analysis scratchpad).

Every key plays its own recording: the P-85 shares samples across neighbouring
keys, but in groups that can't yet be pinned down above C5.  The lowest key
also covers the keys below it, down to --low-key (default E0, 16, for
keyboards that go below A0), pitched down from A0's recording.

Samples are trimmed to start at the note and end where the note has decayed
into the noise or 70 dB under its peak, with a short fade; not looped.

Mono by default, for jammer, which plays each voice to one side: the left
channel per key, scaled to the average power of the two (first second), as
with Grand Piano 1, whose two channels partly cancel when folded together.
--stereo keeps both, panned hard left and right.  Preset: bank 100, program 1
(beside the E.Piano 2 soundfont's program 0).
"""
import csv, glob, math, os, struct, sys
import numpy as np
import soundfile as sf

args = [a for a in sys.argv[1:] if not a.startswith("--")]
opts = dict(a[2:].split("=", 1) if "=" in a else (a[2:], "") for a in sys.argv[1:] if a.startswith("--"))
STEREO = "stereo" in opts
HERE = os.path.dirname(os.path.abspath(__file__))
D = args[0] if args else os.path.join(HERE, "samples", "p85-gpiano2")
OUT = opts.get("out") or os.path.join(D, "p85-gpiano2-stereo.sf2" if STEREO else "p85-gpiano2.sf2")
LOW_KEY = int(opts.get("low-key", 16))
def root_of(n): return n
TUNING = {}
RELEASE_S = 1.2        # vol env release, as Grand Piano 1 (-20 dB in ~0.2 s, quiet by ~1 s)
VEL_STEP = 2           # velocity zone width
TOP_FC_CENTS = 13500   # SF2 maximum: filter fully open

# ------------------------------------------------------------------ velocity gain
CORR = {}
cp = os.path.join(D, "gain_correction.csv")
if os.path.exists(cp):
    for r in csv.DictReader(open(cp)):
        CORR.setdefault(int(r["note"]), {})[int(r["vel"])] = float(r["corr_db"])
CORR_NOTES = sorted(CORR)
KEY60 = {}
kp = os.path.join(D, "key_level_v60.csv")
if os.path.exists(kp):
    KEY60 = {int(r["note"]): float(r["adj_db"]) for r in csv.DictReader(open(kp))}
def gain_db(n, v):
    """Level of key n at velocity v re velocity 127 (dB, <= 0)."""
    base = 40 * math.log10(max(v, 1) / 127)
    g = base
    if CORR_NOTES:
        g += float(np.interp(n, CORR_NOTES, [CORR[k][max(1, min(127, v))] for k in CORR_NOTES]))
    if n in KEY60:
        g += KEY60[n] * base / (40 * math.log10(60 / 127))
    return min(0.0, g)

# ------------------------------------------------------------------ filter table
rows = list(csv.DictReader(open(os.path.join(D, "filter_per_key.csv"))))
fcs = {}   # (note, vel) -> fc Hz (np.inf = open)
qs = {}
for r in rows:
    n, v = int(r["note"]), int(r["vel"])
    f = r["fc"]
    fcs[(n, v)] = np.inf if f in ("", "nan") or float(f) >= 20000 else float(f)
    if r.get("q") not in (None, "", "nan"):
        qs[(n, v)] = float(r["q"])
grid = sorted({v for (_, v) in fcs if v < 127})
notes = sorted({n for (n, _) in fcs})
# Q barely varies (0.85-0.95); use the median, per velocity, across keys.
q_by_vel = {v: float(np.median([qs[(n, v)] for n in notes if (n, v) in qs])) for v in grid if any((n, v) in qs for n in notes)}

def cutoff_cents(n, v):
    """Absolute cents (SF2 initialFilterFc) for key n at velocity v."""
    # Measured points, open ones at the top, plus "open" a step past the top
    # of the grid (Grand Piano 2's filter is open from about 113 up); interpolated
    # in log-frequency, and held at the ends.
    pts = [(g, fcs[(n, g)]) for g in grid if (n, g) in fcs]
    vs = [p[0] for p in pts] + [grid[-1] + 2]
    cs = [TOP_FC_CENTS if f == np.inf else min(TOP_FC_CENTS, 1200 * math.log2(f / 8.176)) for _, f in pts]
    cs.append(TOP_FC_CENTS)
    return int(round(np.interp(v, vs, cs)))

def q_centibels(v):
    """SF2 initialFilterQ: resonance peak height in cB above DC.  A 2-pole
    lowpass with quality factor Q>0.707 peaks at Q^2/sqrt(Q^2-1/4)."""
    vs = sorted(q_by_vel)
    Q = float(np.interp(v, vs, [q_by_vel[x] for x in vs])) if vs else 0.9
    if Q <= 0.7072: return 0
    peak = Q * Q / math.sqrt(Q * Q - 0.25)
    return int(round(200 * math.log10(peak)))

# ------------------------------------------------------------------ samples
holds = dict((int(a), int(b) / 1000) for a, b in (l.split() for l in open(os.path.join(D, "hold_times.txt")) if l.strip()))
files = sorted(glob.glob(os.path.join(D, "[0-9][0-9][0-9]_*_v127.flac")))
assert len(files) == 88, f"expected 88 key files, found {len(files)}"
samples = []   # (note, name, int32 array (frames, 2), rate)
for fn in files:
    n = int(os.path.basename(fn)[:3]); name = os.path.basename(fn)[4:-10]
    x, sr = sf.read(fn, dtype="int32")            # 24-bit in the top bits of int32
    x = x >> 8                                     # -> 24-bit integers
    xf = x.astype(np.float64) / (1 << 23)
    m = xf.mean(1)
    # start: first sample within 0.5 ms before the level first passes 40 dB
    # over the noise of the 5 ms lead-in
    lead = m[: int(0.004 * sr)]
    thr = max(np.sqrt(np.mean(lead ** 2)) * 100, 1e-4)
    start = max(0, int(np.argmax(np.abs(m) > thr)) - int(0.0005 * sr))
    # end: before note-off, where the 50 ms RMS stays under max(noise+6 dB, peak-70 dB)
    off = int((0.005 + holds[n]) * sr)
    H = sr // 20
    k = (off - start) // H
    e = 10 * np.log10((m[start:start + k * H].reshape(k, H) ** 2).mean(1) + 1e-20)
    noise = 10 * np.log10(np.mean(lead ** 2) + 1e-20)
    floor = max(noise + 6, e.max() - 70)
    above = np.nonzero(e > floor)[0]
    end = start + min(k, above[-1] + 2) * H if len(above) else off
    seg = x[start:end].copy()
    if not STEREO:
        first = xf[start:start + sr]
        k_l = math.sqrt(((first ** 2).sum(0).sum() / 2) / (first[:, 0] ** 2).sum())
        seg = np.round(seg[:, :1] * k_l).astype(np.int64)
    fade = min(int(0.1 * sr), len(seg) // 4)
    seg[-fade:] = np.round(seg[-fade:] * (0.5 + 0.5 * np.cos(np.linspace(0, np.pi, fade)))[:, None]).astype(seg.dtype)
    samples.append((n, name, seg, sr))
    print(f"{name:4s} {len(seg) / sr:5.1f} s", end="  " if n % 8 else "\n")
print()

# One gain for every key, so the loudest peaks at -0.5 dBFS (the capture peaks
# at -13 to -21 dBFS).  Uniform, so the keys keep the P-85's own balance.
peak = max(int(np.abs(seg).max()) for _, _, seg, _ in samples) / (1 << 23)
GAIN_DB = -0.5 - 20 * math.log10(peak)
g = 10 ** (GAIN_DB / 20)
samples = [(n, name, np.clip(np.round(seg * g), -(1 << 23), (1 << 23) - 1).astype(np.int32), sr)
           for n, name, seg, sr in samples]
print(f"gain {GAIN_DB:+.1f} dB (capture peak {20 * math.log10(peak):.1f} dBFS)")

# ------------------------------------------------------------------ SF2 writer
def chunk(cid, data):
    pad = b"\0" if len(data) % 2 else b""
    return cid + struct.pack("<I", len(data)) + data + pad
def lst(kind, body): return chunk(b"LIST", kind + body)
def zstr(s, n): return s.encode("ascii")[: n - 1].ljust(n, b"\0")

smpl = bytearray(); sm24 = bytearray(); shdr = []
def add_sample(name, data24, sr, root, stype, link):
    start = len(smpl) // 2
    d = np.asarray(data24, dtype=np.int32)
    smpl.extend((d >> 8).astype("<i2").tobytes()); sm24.extend((d & 0xFF).astype(np.uint8).tobytes())
    end = start + len(d)
    smpl.extend(b"\0" * 92); sm24.extend(b"\0" * 46)       # 46 zero points after each sample
    shdr.append([zstr(name, 20), start, end, start + 8, end - 8, sr, root, 0, link, stype])
    return len(shdr) - 1
used = {root_of(n) for n, _, _, _ in samples}
sids = {}      # root key -> ((sample id, pan), ...)
for n, name, seg, sr in samples:
    if n not in used: continue
    if STEREO:
        li = add_sample(f"P85 {name} L", seg[:, 0], sr, n, 4, 0)
        ri = add_sample(f"P85 {name} R", seg[:, 1], sr, n, 2, li)
        shdr[li][8] = ri
        sids[n] = ((li, -500), (ri, 500))
    else:
        sids[n] = ((add_sample(f"P85 {name}", seg[:, 0], sr, n, 1, 0), 0),)

# generators
G_FC, G_Q, G_PAN, G_RELEASE, G_KEY, G_VEL, G_SAMPLE, G_MODES, G_INST, G_FINE, G_ATTEN = 8, 9, 17, 38, 43, 44, 53, 54, 41, 52, 48
def gen(op, val): return struct.pack("<Hh", op, val)
def genr(op, lo, hi): return struct.pack("<HBB", op, lo, hi)
igen = bytearray(); imod = bytearray(); ibag = []
# global zone: release, and cancel fluidsynth's default velocity->cutoff modulator
# (src1 velocity linear negative unipolar, src2 velocity switch positive unipolar,
# dest initialFilterFc) with an identical one of amount 0
ibag.append((len(igen) // 4, len(imod) // 10))
igen += gen(G_RELEASE, int(round(1200 * math.log2(RELEASE_S))))
imod += struct.pack("<HHhHH", 0x0102, G_FC, 0, 0x0C02, 0)
# and its default velocity->attenuation one (src velocity, concave negative
# unipolar = 0x0502): each zone sets its own attenuation (gain_db)
imod += struct.pack("<HHhHH", 0x0502, G_ATTEN, 0, 0, 0)
lowest = min(s[0] for s in samples)
for n, name, seg, sr in samples:
    chans = sids[root_of(n)]
    # zones VEL_STEP wide, neighbours with the same filter merged (below the
    # grid and once it's open they're all the same), which keeps the generator
    # count under SF2's 65535
    zones = []
    for v in range(0, 128, VEL_STEP):
        hi = min(127, v + VEL_STEP - 1)
        vc = min(127, v + VEL_STEP // 2)         # cutoff at the zone's middle
        fq = (cutoff_cents(n, vc), q_centibels(vc))
        if fq[0] >= TOP_FC_CENTS: fq = (TOP_FC_CENTS, 0)
        # attenuation at the zone's two ends, averaged; fluidsynth scales
        # initialAttenuation by 0.4 (EMU8000 compatibility), so write 2.5x
        att = int(round(-(gain_db(n, v) + gain_db(n, hi)) / 2 * 10 / 0.4))
        fq = fq + (att,)
        if zones and zones[-1][2] == fq: zones[-1][1] = hi
        else: zones.append([v, hi, fq])
    for v, hi, (fc, q, att) in zones:
        for sid, pan in chans:
            ibag.append((len(igen) // 4, len(imod) // 10))
            klo = min(n, LOW_KEY) if n == lowest else n     # A0 also plays the keys below it
            igen += genr(G_KEY, klo, n) + genr(G_VEL, v, hi)
            if fc < TOP_FC_CENTS:
                igen += gen(G_FC, fc) + gen(G_Q, q)
            if att: igen += gen(G_ATTEN, att)
            r = root_of(n)
            if r != n and n in TUNING and r in TUNING:
                igen += gen(G_FINE, int(round(TUNING[n] - TUNING[r])))
            igen += gen(G_PAN, pan) + gen(G_MODES, 0) + gen(G_SAMPLE, sid)
ibag.append((len(igen) // 4, len(imod) // 10))      # terminal
igen += gen(0, 0); imod += b"\0" * 10

inst = zstr("P85 Grand Piano 2", 20) + struct.pack("<H", 0) + zstr("EOI", 20) + struct.pack("<H", len(ibag) - 1)
ibag_b = b"".join(struct.pack("<HH", g, m) for g, m in ibag)
# Bank 100 (jammer's P85_BANK), so it can't shadow FluidR3's bank-0 Grand Piano
# for anything that picks a program without naming the soundfont; program 1,
# beside the E.Piano 2 soundfont's program 0.
PRESET_BANK = 100
PRESET_PROGRAM = 1
phdr = (zstr("P85 Grand Piano 2", 20) + struct.pack("<HHHIII", PRESET_PROGRAM, PRESET_BANK, 0, 0, 0, 0) +
        zstr("EOP", 20) + struct.pack("<HHHIII", 0, 0, 1, 0, 0, 0))
pbag = struct.pack("<HH", 0, 0) + struct.pack("<HH", 1, 0)
pgen = gen(G_INST, 0) + gen(0, 0)
pmod = b"\0" * 10
shdr_b = b"".join(r[0] + struct.pack("<IIIIIBbHH", *r[1:]) for r in shdr) + zstr("EOS", 20) + b"\0" * 26

def istr(t):  # INFO strings: zero-terminated, padded to an even length (the size counts the padding)
    b = t.encode("ascii") + b"\0"
    return b + b"\0" * (len(b) % 2)
info = lst(b"INFO", chunk(b"ifil", struct.pack("<HH", 2, 4)) + chunk(b"isng", istr("EMU8000")) +
           chunk(b"INAM", istr("P85 Grand Piano 2")) +
           chunk(b"ICMT", istr("Personal capture of a Yamaha P-85's Grand Piano 2. Not for redistribution.")))
# fluidsynth ignores sm24 unless its length is even (it compares against half
# the smpl size rounded up to even), so keep the point count even
if len(sm24) % 2:
    smpl.extend(b"\0\0"); sm24.extend(b"\0")
sdta = lst(b"sdta", chunk(b"smpl", bytes(smpl)) + chunk(b"sm24", bytes(sm24)))
pdta = lst(b"pdta", chunk(b"phdr", phdr) + chunk(b"pbag", pbag) + chunk(b"pmod", pmod) + chunk(b"pgen", pgen) +
           chunk(b"inst", inst) + chunk(b"ibag", ibag_b) + chunk(b"imod", bytes(imod)) + chunk(b"igen", bytes(igen)) +
           chunk(b"shdr", shdr_b))
body = b"sfbk" + info + sdta + pdta
with open(OUT, "wb") as f:
    f.write(b"RIFF" + struct.pack("<I", len(body)) + body)
print(f"wrote {OUT}: {len(samples)} keys from {len(used)} samples, {len(ibag) - 2} zones, {os.path.getsize(OUT) / 1e6:.0f} MB")
