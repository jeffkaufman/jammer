#!/usr/bin/env python3
"""Build samples/p85-epiano2/p85-epiano2.sf2 from the P-85 E.Piano 2 capture.

usage: python3 p85-sf2.py [--loop-start=0.4] [--max-loop=0.6] [--bank=100] [--low-key=16] [samples_dir [gain_csv [out.sf2]]]
       (defaults: samples/p85-epiano2, its ep2_sweep_E1.csv, and p85-epiano2.sf2 there;
        needs numpy, scipy and soundfile)

Built the way the P-85 itself appears to make the voice (see that folder's
README.md): four velocity layers (1-60, 61-81, 82-112, 113-127), each its own
recording per key with velocity only scaling the level by one curve shared by
every key; each note a recorded attack followed by a short loop under an
exponential fade whose rate follows the key (4.4 dB/s up to E4, ~32 dB/s at C8).
So per key and layer this keeps the first 0.4 s of the capture plus one loop, with
the recorded decay divided out and the SF2 volume envelope putting it back: about
19 MB for all 352 key-layers, against 570 MB of recordings.  Mono: the voice is.

  samples_dir: NNN_<name>_vVVV.flac for VVV in 060 081 112 127 (88 keys each),
               the top velocity of each layer
  --low-key:   the lowest MIDI note that sounds.  The P-85 stops at A0 (21), but
               Jeff's gigging keyboard goes down to E0 (16), so A0's sample is
               stretched down to cover the extra keys -- which is how the P-85
               itself makes A0-A#1, all from one recording.
  gain_csv:    a velocity 1-127 sweep of one key (rms_dbfs per velocity), which
               gives the within-layer gain; it measures the same on every key
"""
import sys, os, glob, math, struct, csv
import numpy as np, soundfile as sf
from scipy.signal import correlate

args = [a for a in sys.argv[1:] if not a.startswith("--")]
opts = dict(a[2:].split("=", 1) for a in sys.argv[1:] if a.startswith("--") and "=" in a)
HERE = os.path.dirname(os.path.abspath(__file__))
D = args[0] if args else os.path.join(HERE, "samples", "p85-epiano2")
GAIN_CSV = args[1] if len(args) > 1 else os.path.join(D, "ep2_sweep_E1.csv")
OUT = args[2] if len(args) > 2 else os.path.join(D, "p85-epiano2.sf2")
LOOP_START = float(opts.get("loop-start", 0.4))   # s after onset; the bark's fast change is over by ~0.25 s
BANK = int(opts.get("bank", 100))
LAYERS = [(1, 60, 60), (61, 81, 81), (82, 112, 112), (113, 127, 127)]   # lo, hi, recorded velocity
RELEASE_S = 1.0
MAX_LOOP_S = float(opts.get("max-loop", 0.6))   # longest loop tried
LOW_KEY = int(opts.get("low-key", 16))          # lowest note that sounds; see --low-key
names = ['C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B']
nm = lambda n: names[n % 12] + str(n // 12 - 1)

# ---------------------------------------------------------------- velocity gain
rms = {int(r['vel']): float(r['rms_dbfs']) for r in csv.DictReader(open(GAIN_CSV))}
def layer_gain_db(v):
    for lo, hi, top in LAYERS:
        if lo <= v <= hi:
            # measured down to velocity 2 (E1 and C4 agree within 0.8 dB there); velocity 1
            # never sounded clearly in either sweep, so continue the slope from 2-3
            if v >= 2: return rms[v] - rms[top]
            return 2 * (rms[2] - rms[top]) - (rms[3] - rms[top])

# ---------------------------------------------------------------- one sample
def make_sample(path, n):
    x, sr = sf.read(path); m = x.mean(1)           # the voice is mono: L == R
    o = int(np.argmax(np.abs(m) > np.abs(m).max() * 0.02))
    o = max(0, o - int(0.0005 * sr))
    y = m[o:]
    # decay rate: straight line through the 50 ms RMS in dB, from 0.3 s to 45 dB under the peak
    H = sr // 20; k = len(y) // H
    e = 10 * np.log10((y[:k * H].reshape(k, H) ** 2).mean(1) + 1e-20)
    i0 = int(0.3 * 20); good = np.nonzero(e > e.max() - 45)[0]
    i1 = max(i0 + 4, good[-1]) if len(good) else i0 + 4
    tt = (np.arange(i0, i1) + 0.5) / 20
    rate = np.polyfit(tt, e[i0:i1], 1)[0]            # dB/s, negative
    t = np.arange(len(y)) / sr
    z = y * 10 ** (-rate * t / 20)                   # flattened: steady level after the attack
    # loop: the integer length L (at least ~half a cycle) where the waveform repeats
    # best, from the correlation at every lag.  (Estimating the period from the
    # fundamental's spectral peak and searching near it missed in the bass, where the
    # 2nd harmonic dominates.)  Shorter loops win unless a longer one is clearly better.
    f0 = 440 * 2 ** ((n - 69) / 12); per = sr / f0
    ls = int(LOOP_START * sr) if n < 100 else int(min(LOOP_START, 0.25) * sr)
    W = int(max(4 * per, 0.03 * sr))
    a = z[ls:ls + W]; maxL = int(min(MAX_LOOP_S * sr, len(z) - ls - W - 1))
    seg = z[ls:ls + maxL + W]
    cc = correlate(seg, a, mode='valid', method='fft')
    en = np.concatenate([[0], np.cumsum(seg ** 2)]); en = en[W:W + len(cc)] - en[:len(cc)]
    cc = cc / np.sqrt(en * (a @ a) + 1e-30)
    lags = np.arange(len(cc)); score = cc - 2e-6 * lags / per
    score[:int(0.6 * per)] = -2
    L = int(np.argmax(score)); c = float(cc[L]); N = round(L / per)
    le = ls + L
    # crossfade the seam: the samples leading up to the loop end blend into those
    # leading up to the loop start, so the jump from le back to ls is continuous
    X = min(L // 2, int(0.005 * sr))
    w = np.linspace(0, 1, X)
    z = z.copy()
    z[le - X:le] = (1 - w) * z[le - X:le] + w * z[ls - X:ls]
    data = z[:le + 16]
    return data, sr, ls, le, rate, c, N, f0

# ---------------------------------------------------------------- build
samples = []
for lo, hi, top in LAYERS:
    files = sorted(glob.glob(os.path.join(D, f"[0-9][0-9][0-9]_*_v{top:03d}.flac")))
    assert len(files) == 88, f"layer v{top}: expected 88 files, found {len(files)}"
    for fn in files:
        n = int(os.path.basename(fn)[:3])
        data, sr, ls, le, rate, c, N, f0 = make_sample(fn, n)
        samples.append(dict(n=n, top=top, lo=lo, hi=hi, data=data, sr=sr, ls=ls, le=le, rate=rate, c=c, N=N))
    worst = min(s['c'] for s in samples if s['top'] == top)
    print(f"layer v{top}: decay {np.median([s['rate'] for s in samples if s['top'] == top]):.1f} dB/s median; "
          f"worst loop correlation {worst:.5f}")
peak = max(np.abs(s['data']).max() for s in samples)
GAIN = 10 ** (-0.5 / 20) / peak
print(f"gain {20 * math.log10(GAIN):+.1f} dB")

def chunk(cid, data):
    pad = b"\0" if len(data) % 2 else b""
    return cid + struct.pack("<I", len(data)) + data + pad
def lst(kind, body): return chunk(b"LIST", kind + body)
def zstr(s, n): return s.encode("ascii")[: n - 1].ljust(n, b"\0")
def istr(t):
    b = t.encode("ascii") + b"\0"; return b + b"\0" * (len(b) % 2)
smpl = bytearray(); sm24 = bytearray(); shdr = []
for s in samples:
    d = np.clip(np.round(s['data'] * GAIN * (1 << 23)), -(1 << 23), (1 << 23) - 1).astype(np.int32)
    start = len(smpl) // 2
    smpl.extend((d >> 8).astype("<i2").tobytes()); sm24.extend((d & 0xFF).astype(np.uint8).tobytes())
    smpl.extend(b"\0" * 92); sm24.extend(b"\0" * 46)
    shdr.append(zstr(f"EP2 {nm(s['n'])} v{s['top']}", 20) +
                struct.pack("<IIIIIBbHH", start, start + len(d), start + s['ls'], start + s['le'], s['sr'], s['n'], 0, 0, 1))
    s['sid'] = len(shdr) - 1

G_ATTEN, G_DECAY, G_SUSTAIN, G_RELEASE, G_KEY, G_VEL, G_SAMPLE, G_MODES, G_INST = 48, 36, 37, 38, 43, 44, 53, 54, 41
def gen(op, val): return struct.pack("<Hh", op, val)
def genr(op, lo, hi): return struct.pack("<HBB", op, lo, hi)
igen = bytearray(); imod = bytearray(); ibag = []
ibag.append((len(igen) // 4, len(imod) // 10))
igen += gen(G_RELEASE, int(round(1200 * math.log2(RELEASE_S)))) + gen(G_SUSTAIN, 1440)
# cancel fluidsynth's default velocity->attenuation (src velocity, concave
# negative unipolar = 0x0502, dest initialAttenuation) and velocity->filter
# (0x0102 x 0x0C02 -> initialFilterFc) modulators with identical ones of amount 0
imod += struct.pack("<HHhHH", 0x0502, G_ATTEN, 0, 0, 0)
imod += struct.pack("<HHhHH", 0x0102, 8, 0, 0x0C02, 0)
VSTEP = 2
lowest = min(s['n'] for s in samples)
for s in samples:
    # fade: the volume envelope's decay phase falls linearly in dB; the time
    # given is for the full 96 dB (fluidsynth's envelope range)
    dec_tc = int(round(1200 * math.log2(96.0 / max(0.5, -s['rate']))))
    for v in range(s['lo'], s['hi'] + 1, VSTEP):
        vh = min(s['hi'], v + VSTEP - 1)
        g = (layer_gain_db(v) + layer_gain_db(vh)) / 2
        ibag.append((len(igen) // 4, len(imod) // 10))
        # the lowest recorded key also plays the keys below it (pitched down from
        # its sample's root key)
        klo = min(s['n'], LOW_KEY) if s['n'] == lowest else s['n']
        igen += genr(G_KEY, klo, s['n']) + genr(G_VEL, v, vh)
        # fluidsynth scales initialAttenuation by 0.4 (EMU8000 compatibility), so
        # write 2.5x the attenuation actually wanted
        igen += gen(G_ATTEN, int(round(-g * 10 / 0.4))) + gen(G_DECAY, dec_tc)
        igen += gen(G_MODES, 1) + gen(G_SAMPLE, s['sid'])
ibag.append((len(igen) // 4, len(imod) // 10))
igen += gen(0, 0); imod += b"\0" * 10
assert len(igen) // 4 < 65536, "too many generators"
inst = zstr("P85 E.Piano 2", 20) + struct.pack("<H", 0) + zstr("EOI", 20) + struct.pack("<H", len(ibag) - 1)
ibag_b = b"".join(struct.pack("<HH", g, m) for g, m in ibag)
phdr = (zstr("P85 E.Piano 2", 20) + struct.pack("<HHHIII", 0, BANK, 0, 0, 0, 0) +
        zstr("EOP", 20) + struct.pack("<HHHIII", 0, 0, 1, 0, 0, 0))
pbag = struct.pack("<HH", 0, 0) + struct.pack("<HH", 1, 0)
pgen = gen(G_INST, 0) + gen(0, 0)
shdr_b = b"".join(shdr) + zstr("EOS", 20) + b"\0" * 26
info = lst(b"INFO", chunk(b"ifil", struct.pack("<HH", 2, 4)) + chunk(b"isng", istr("EMU8000")) +
           chunk(b"INAM", istr("P85 E.Piano 2")) +
           chunk(b"ICMT", istr("Personal capture of a Yamaha P-85's E.Piano 2. Not for redistribution.")))
sdta = lst(b"sdta", chunk(b"smpl", bytes(smpl)) + chunk(b"sm24", bytes(sm24)))
pdta = lst(b"pdta", chunk(b"phdr", phdr) + chunk(b"pbag", pbag) + chunk(b"pmod", b"\0" * 10) + chunk(b"pgen", pgen) +
           chunk(b"inst", inst) + chunk(b"ibag", ibag_b) + chunk(b"imod", bytes(imod)) + chunk(b"igen", bytes(igen)) +
           chunk(b"shdr", shdr_b))
body = b"sfbk" + info + sdta + pdta
with open(OUT, "wb") as f:
    f.write(b"RIFF" + struct.pack("<I", len(body)) + body)
print(f"wrote {OUT}: {len(samples)} samples, {len(ibag) - 2} zones, {os.path.getsize(OUT) / 1e6:.1f} MB")
