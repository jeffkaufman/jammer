#!/usr/bin/env python3
"""Build the M voice's soundfont: the P-85's Grand Piano 2 from B2 up, the P-121's Piano variation 1 below it.

usage: python3 gp2-hybrid-sf2.py GP2.sf2 VAR1.sf2 OUT.sf2      (needs numpy)
       GP2.sf2:  p85-gpiano2-sf2.py's output (bank 100 program 1)
       VAR1.sf2: the P-121 Piano variation 1 soundfont from the yamaha-p121-piano-var1 Drive archive
       OUT.sf2:  normally samples/p85-gpiano2/p85-gpiano2.sf2 (bank 100 program 1, so jammer needs no change)

Why: the P-121's variation 1 (bank 108/2/1) plays the same stereo recordings as the P-85's Grand Piano 2 from B2
to G6, but its own recordings below B2.  In a blind test (2026-11-29, A0-A#2 only, levels matched) Jeff
preferred the P-121's bass 20 times out of 20; across the whole keyboard the two voices tied, with variation 1
heard as too bright in the midrange (its velocity filter opens faster).  So: variation 1's zones for keys 46 and
below (A#2, and A0's zone stretched down), Grand Piano 2's for 47 (B2) and up.

The join: at B2 both voices play the identical recording, but Grand Piano 2 plays it louder, by an amount that
depends on velocity (B2_OFFSET_DB, measured by rendering both soundfonts at CC7 127).  Raising variation 1's bass
by that much at each velocity keeps Yamaha's own balance between variation 1's bass and its middle, on Grand
Piano 2's velocity curve, so nothing jumps at the split at any velocity.  Variation 1's bass samples peak at
-5.4dBFS or lower, so they're scaled up by HEADROOM_DB and each zone attenuates back by HEADROOM_DB minus its
offset (SF2 attenuation can't go below 0).  Each half keeps its own instrument, so its own release.
"""
import struct, sys
import numpy as np

SPLIT = 47                # B2: first Grand Piano 2 key
HEADROOM_DB = 5.0
# Grand Piano 2 minus variation 1 at B2, dB, by velocity (first 150ms), smoothed; below 20 held at 20's value.
B2_OFFSET_DB = {20: 4.9, 24: 4.9, 28: 4.9, 32: 5.0, 36: 5.0, 40: 3.5, 44: 3.4, 48: 3.6, 52: 3.9, 56: 4.1, 60: 4.2,
                64: 3.9, 68: 3.5, 72: 3.0, 76: 2.6, 80: 2.4, 84: 2.3, 88: 2.3, 92: 2.3, 96: 2.2, 100: 1.9,
                104: 1.8, 108: 1.9, 112: 2.2, 116: 2.4, 120: 2.4, 124: 2.5, 127: 2.4}
ATTEN_UNITS_PER_DB = 10 / 0.4   # fluidsynth scales initialAttenuation by 0.4; the builders write 2.5x
NAME = "P85 GP2 + P121 bass"
BANK, PROGRAM = 100, 1

FMT = {"phdr": "<20sHHHIII", "pbag": "<HH", "pmod": "<HHhHH", "pgen": "<HH", "inst": "<20sH", "ibag": "<HH",
       "imod": "<HHhHH", "igen": "<HH", "shdr": "<20sIIIIIBbHH"}
G_INST, G_KEY, G_VEL, G_ATTEN, G_SAMPLE = 41, 43, 44, 48, 53
PAD = 46                  # zero samples after each sample, as the builders write

def chunks(b, off, end):
    while off < end:
        cid, n = b[off:off + 4], struct.unpack("<I", b[off + 4:off + 8])[0]
        yield cid, off + 8, n
        off += 8 + n + (n & 1)

def read(path):
    b = open(path, "rb").read()
    out = {"sm24": None}
    for cid, o, n in chunks(b, 12, len(b)):
        kind = b[o:o + 4]
        for c, o2, n2 in chunks(b, o + 4, o + n):
            name = c.decode()
            if kind == b"sdta":
                out[name] = b[o2:o2 + n2]
            elif kind == b"pdta":
                sz = struct.calcsize(FMT[name])
                out[name] = [list(struct.unpack(FMT[name], b[o2 + i:o2 + i + sz])) for i in range(0, n2, sz)]
    assert len(out["inst"]) == 2, f"{path}: expected one instrument"
    return out

def offset_db(v):
    vs = sorted(B2_OFFSET_DB)
    if v <= vs[0]: return B2_OFFSET_DB[vs[0]]
    for a, b in zip(vs, vs[1:]):
        if v <= b: return B2_OFFSET_DB[a] + (B2_OFFSET_DB[b] - B2_OFFSET_DB[a]) * (v - a) / (b - a)
    return B2_OFFSET_DB[vs[-1]]

def zones(sf):
    """The instrument's zones: (gens, mods) lists, the first being the global zone."""
    ib, out = sf["ibag"], []
    for z in range(len(ib) - 1):
        out.append(([list(g) for g in sf["igen"][ib[z][0]:ib[z + 1][0]]], [list(m) for m in sf["imod"][ib[z][1]:ib[z + 1][1]]]))
    return out

gp2_path, v1_path, out_path = sys.argv[1:4]
gp2, v1 = read(gp2_path), read(v1_path)
smpl, sm24, shdr, insts, ibag, igen, imod = bytearray(), bytearray(), [], [], [], [], []

def add_instrument(sf, name, lo, hi, gain_db, zone_atten_db):
    """Copy sf's instrument, keeping zones that reach keys lo..hi (clipped to them) and the samples they use."""
    s16 = np.frombuffer(sf["smpl"], "<i2"); s8 = np.frombuffer(sf["sm24"], np.uint8)
    sid_map = {}
    insts.append([name.encode()[:19].ljust(20, b"\0"), len(ibag)])
    for i, (gens, mods) in enumerate(zones(sf)):
        g = {op: amt for op, amt in gens}
        if i > 0 or G_SAMPLE in g:                       # a regular zone
            klo, khi = g[G_KEY] & 0xFF, g[G_KEY] >> 8
            if khi < lo or klo > hi: continue
            vlo, vhi = g[G_VEL] & 0xFF, g[G_VEL] >> 8
            extra = zone_atten_db((vlo + vhi) / 2)
            for gg in gens:
                if gg[0] == G_KEY: gg[1] = max(klo, lo) | (min(khi, hi) << 8)
            if extra:
                att = round(g.get(G_ATTEN, 0) + extra * ATTEN_UNITS_PER_DB)
                assert att >= 0, (name, klo, vlo, att)
                if G_ATTEN in g:
                    for gg in gens:
                        if gg[0] == G_ATTEN: gg[1] = att
                else:
                    gens.insert(len(gens) - 1, [G_ATTEN, att])   # before sampleID, which stays last
            old = g[G_SAMPLE]
            if old not in sid_map:
                r = sf["shdr"][old]; st, en = r[1], r[2]
                d = (s16[st:en].astype(np.int32) << 8) | s8[st:en]
                d = np.where(d >= 1 << 23, d - (1 << 24), d)
                if gain_db:
                    d = np.round(d * 10 ** (gain_db / 20)).astype(np.int64)
                    assert np.abs(d).max() < 1 << 23, f"{name}: clipping in sample {r[0]}"
                d = d.astype(np.int32)
                new_st = len(smpl) // 2
                smpl.extend((d >> 8).astype("<i2").tobytes()); smpl.extend(b"\0" * (2 * PAD))
                sm24.extend((d & 0xFF).astype(np.uint8).tobytes()); sm24.extend(b"\0" * PAD)
                shdr.append([r[0], new_st, new_st + (en - st), new_st + (r[3] - st), new_st + (r[4] - st)] + list(r[5:]))
                sid_map[old] = len(shdr) - 1
            for gg in gens:
                if gg[0] == G_SAMPLE: gg[1] = sid_map[old]
        ibag.append([len(igen), len(imod)]); igen.extend(gens); imod.extend(mods)
    return len(sid_map)

n1 = add_instrument(v1, "P121 Piano var1 bass", 0, SPLIT - 1, HEADROOM_DB, lambda v: HEADROOM_DB - offset_db(v))
n2 = add_instrument(gp2, "P85 Grand Piano 2", SPLIT, 127, 0, lambda v: 0)
insts.append([b"EOI".ljust(20, b"\0"), len(ibag)]); ibag.append([len(igen), len(imod)])
igen.append([0, 0]); imod.append([0, 0, 0, 0, 0])
shdr.append([b"EOS".ljust(20, b"\0"), 0, 0, 0, 0, 0, 0, 0, 0, 0])
if len(sm24) % 2: smpl.extend(b"\0\0"); sm24.extend(b"\0")    # sm24 must be exactly half of smpl
phdr = [[NAME.encode()[:19].ljust(20, b"\0"), PROGRAM, BANK, 0, 0, 0, 0], [b"EOP".ljust(20, b"\0"), 0, 0, 2, 0, 0, 0]]
pbag = [[0, 0], [2, 0], [4, 0]]
pgen = [[G_KEY, 0 | ((SPLIT - 1) << 8)], [G_INST, 0], [G_KEY, SPLIT | (127 << 8)], [G_INST, 1], [0, 0]]
pmod = [[0, 0, 0, 0, 0]]

def chunk(cid, data): return cid + struct.pack("<I", len(data)) + data + (b"\0" if len(data) % 2 else b"")
def lst(kind, body): return chunk(b"LIST", kind + body)
def istr(t):
    b = t.encode("ascii") + b"\0"; return b + b"\0" * (len(b) % 2)
recs = {"phdr": phdr, "pbag": pbag, "pmod": pmod, "pgen": pgen, "inst": insts, "ibag": ibag, "imod": imod,
        "igen": igen, "shdr": shdr}
pdta = b"".join(chunk(k.encode(), b"".join(struct.pack(FMT[k], *r) for r in recs[k])) for k in FMT)
info = lst(b"INFO", chunk(b"ifil", struct.pack("<HH", 2, 4)) + chunk(b"isng", istr("EMU8000")) +
           chunk(b"INAM", istr(NAME)) +
           chunk(b"ICMT", istr("Personal captures of a Yamaha P-85 (Grand Piano 2, B2 up) and P-121 (Piano "
                               "variation 1, below B2). Not for redistribution.")))
body = b"sfbk" + info + lst(b"sdta", chunk(b"smpl", bytes(smpl)) + chunk(b"sm24", bytes(sm24))) + lst(b"pdta", pdta)
open(out_path, "wb").write(b"RIFF" + struct.pack("<I", len(body)) + body)
print(f"wrote {out_path}: {n1} P-121 bass samples, {n2} Grand Piano 2 samples, {len(ibag) - 3} zones, "
      f"{len(body) / 1e6:.0f}MB")
