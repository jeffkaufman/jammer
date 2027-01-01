#!/usr/bin/env python3
"""Does jammer still sound the way it did?

    python3 test-render.py            # check against test-render.golden
    python3 test-render.py --update   # after a change that's meant to be heard

make test-mac runs the first.  It makes a small recording of the kind VSL
Mixer keeps -- a whistle on input 1, plucked notes on input 2, and twelve
seconds of pedals, breath, piano and keys as MIDI -- renders it through
`jammer-mac --render ... --defaults` (render.h: the live rig on a simulated
clock, with every setting as it starts), and checks three things:

  * rendering it twice gives the same audio, sample for sample, which is what
    makes a render worth comparing at all;
  * so does rendering it with its tracks in parts, as VSL Mixer leaves a long
    recording's (recparts.h);
  * each side's level, in 100ms steps, is within TOLERANCE_DB of
    test-render.golden's.

Levels rather than a checksum of the samples, so that a new fluidsynth or
libm rounding the last bit differently isn't a failure, while a voice that's
gone missing, come out on the other side, or moved by a decibel or a tenth of
a second is.

It plays the drum's Feet with the foot bass and both drones under them, Kick
Duck and a breath sweep, the piano on Overlay, the whistle bass from input 1
and the mandolin, dry, from input 2.  Not the P-85's voices, which aren't in
git, nor the recordings the Feet's other pedals play, which aren't either,
nor speech, which a render replays rather than recognizes.

Only python's standard library, so it runs on a bare Mac.
"""

import array
import hashlib
import math
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import wave

HERE = os.path.dirname(os.path.abspath(__file__))
GOLDEN = os.path.join(HERE, "test-render.golden")
JAMMER = os.path.join(HERE, "jammer-mac")

RATE = 48000
SECONDS = 12
STEP_S = 0.1
TOLERANCE_DB = 1.0
# Quieter than this, on both sides of the comparison, is silence: how far
# below it one or the other is doesn't matter.
FLOOR_DB = -70.0

# macOS virtual keycodes (kVK_*), which is what "Jammer Keys" carries.
VK = {"S": 0x01, "W": 0x0D, "I": 0x22, "O": 0x1F, "U": 0x20, "1": 0x12,
      "4": 0x15, "5": 0x17}
KICK, HIHAT = 38, 51   # MIDI_DRUM_IN_KICK, MIDI_DRUM_IN_HIHAT
CC_BREATH = 2


def write_wav(path, samples):
    with wave.open(path, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes(array.array(
            "h", (int(max(-1, min(1, x)) * 32767) for x in samples)).tobytes())


def write_parts(folder, name, samples, *splits):
    """As VSL Mixer does past 4GB: "X.wav", "X (part 2).wav"..."""
    edges = [0, *splits, len(samples)]
    for i, (start, end) in enumerate(zip(edges, edges[1:])):
        suffix = " (part %d)" % (i + 1) if i else ""
        write_wav(os.path.join(folder, name + suffix + ".wav"),
                  samples[start:end])


def whistle_input():
    """Three whistled notes, 3-9s: sines with a little vibrato, faded."""
    out = [0.0] * (RATE * SECONDS)
    phase = 0.0
    for start, hz in ((3.0, 1175), (5.0, 1319), (7.0, 988)):
        n0, n = int(start * RATE), int(1.5 * RATE)
        for i in range(n):
            t = i / RATE
            env = min(1, t / 0.03, (1.5 - t) / 0.08)
            phase += 2 * math.pi * hz * (1 + 0.004 * math.sin(2 * math.pi * 5 * t)) / RATE
            out[n0 + i] = 0.25 * env * math.sin(phase)
    return out


def mandolin_input():
    """A plucked note on each beat from 1s: a few decaying harmonics."""
    out = [0.0] * (RATE * SECONDS)
    notes = (196.0, 293.7, 440.0, 659.3)
    for k in range(20):
        n0, hz = int((1.0 + 0.5 * k) * RATE), notes[k % 4]
        for i in range(int(0.45 * RATE)):
            t = i / RATE
            out[n0 + i] += 0.2 * math.exp(-6 * t) * sum(
                math.sin(2 * math.pi * hz * h * t) / h for h in (1, 2, 3))
    return out


def varlen(n):
    out = [n & 0x7F]
    while n >> 7:
        n >>= 7
        out.insert(0, 0x80 | (n & 0x7F))
    return bytes(out)


def track(name, events):
    """events: (seconds, bytes).  480 ticks a beat at 120 a minute."""
    data = b"\x00\xff\x03" + varlen(len(name)) + name.encode()
    data += b"\x00\xff\x51\x03" + (500000).to_bytes(3, "big")
    tick = 0
    for at, msg in sorted(events, key=lambda e: e[0]):
        now = round(at * 960)
        data += varlen(now - tick) + msg
        tick = now
    data += b"\x00\xff\x2f\x00"
    return b"MTrk" + struct.pack(">I", len(data)) + data


def write_midi(path):
    def strike(at, key):   # a key struck on the laptop: channel 16
        return [(at, bytes([0x9F, VK[key], 100])),
                (at + 0.05, bytes([0x8F, VK[key], 0]))]

    keys = []
    # The drum's Feet, the foot bass, both drones, the piano on Overlay and
    # the whistle bass on from the start, and Sweep Bass from 8s.  The Feet with S, rather than the DTX500's kit the drum starts
    # on, already on and selected, which isn't in git.
    keys += strike(0.15, "S")
    for i, key in enumerate(("W", "I", "O", "U", "1")):
        keys += strike(0.25 + 0.05 * i, key)
    keys += strike(8.0, "4")

    feet = []
    for k in range(20):        # a kick every beat at 120, a hat on some
        at = 1.0 + 0.5 * k
        feet.append((at, bytes([0x99, KICK, 100 if k % 2 == 0 else 80])))
        if k % 4 == 3:
            feet.append((at + 0.25, bytes([0x99, HIHAT, 90])))

    breath = []
    for i in range(60):        # one long breath from 8s to 11s, up and down
        at = 8.0 + 0.05 * i
        breath.append((at, bytes([0xB0, CC_BREATH,
                                  int(127 * math.sin(math.pi * i / 60))])))
    breath.append((11.0, bytes([0xB0, CC_BREATH, 0])))

    piano = []
    for k, note in enumerate((62, 66, 69, 74, 69, 66)):
        at = 2.0 + 1.5 * k
        piano += [(at, bytes([0x90, note, 90])),
                  (at + 1.2, bytes([0x80, note, 0]))]

    tracks = [track("Jammer Keys", keys), track("mio", feet),
              track("Breath Controller", breath), track("Piano", piano)]
    with open(path, "wb") as f:
        f.write(b"MThd" + struct.pack(">IHHH", 6, 1, len(tracks), 480))
        f.write(b"".join(tracks))


def read_levels(path):
    """dBFS RMS of each STEP_S of a 24-bit mono wav, and its samples' hash."""
    with wave.open(path, "rb") as w:
        assert w.getnchannels() == 1 and w.getsampwidth() == 3, path
        raw = w.readframes(w.getnframes())
        step = int(w.getframerate() * STEP_S)
    levels = []
    for start in range(0, len(raw) - 3 * step + 1, 3 * step):
        total = 0
        for i in range(start, start + 3 * step, 3):
            v = int.from_bytes(raw[i:i + 3], "little", signed=True)
            total += v * v
        rms = math.sqrt(total / step) / (1 << 23)
        levels.append(20 * math.log10(rms) if rms > 0 else -200.0)
    return levels, hashlib.sha256(raw).hexdigest()


def render(folder, out):
    os.makedirs(out, exist_ok=True)
    done = subprocess.run(
        [JAMMER, "--render", folder, "--out", out, "--defaults"],
        # Without the Feet's recordings, which aren't in git either: the hat
        # pedal is then the Feet's own tap.
        env=dict(os.environ, JAMMER_NO_FEET_SAMPLES="1"),
        cwd=HERE, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    if done.returncode != 0:
        print(done.stdout)
        sys.exit("FAIL: jammer-mac --render exited %d" % done.returncode)
    return [read_levels(os.path.join(out, "Jammer %s (render).wav" % side))
            for side in "LR"]


def main():
    update = "--update" in sys.argv[1:]
    if not os.path.exists(JAMMER):
        sys.exit("no jammer-mac here: run `make jammer-mac` first")
    work = tempfile.mkdtemp(prefix="jammer-test-render-")
    try:
        write_wav(os.path.join(work, "09 In 1 (jack).wav"), whistle_input())
        write_wav(os.path.join(work, "10 In 2 (jack).wav"), mandolin_input())
        write_midi(os.path.join(work, "Jammer MIDI.mid"))
        first = render(work, os.path.join(work, "a"))
        second = render(work, os.path.join(work, "b"))
        # Split mid-note, and not on a block's edge.
        parts = os.path.join(work, "parts")
        os.makedirs(parts)
        write_parts(parts, "09 In 1 (jack)", whistle_input(), 170003, 290001)
        write_parts(parts, "10 In 2 (jack)", mandolin_input(), 170003, 290001)
        write_midi(os.path.join(parts, "Jammer MIDI.mid"))
        joined = render(parts, os.path.join(work, "c"))
    finally:
        shutil.rmtree(work, ignore_errors=True)

    failures = 0
    for side, a, b in zip("LR", first, second):
        if a[1] != b[1]:
            print("FAIL: two renders of the same recording differ on the %s"
                  % side)
            failures += 1
    for side, a, c in zip("LR", first, joined):
        if a[1] != c[1]:
            print("FAIL: in parts, the same recording differs on the %s"
                  % side)
            failures += 1
    for side, (levels, _) in zip("LR", first):
        if max(levels) < -50:
            print("FAIL: the render's %s is silent" % side)
            failures += 1

    lines = ["%.1f\t%.1f" % (max(l, -120.0), max(r, -120.0))
             for l, r in zip(first[0][0], first[1][0])]
    if update:
        if failures:
            sys.exit("not updating %s" % os.path.basename(GOLDEN))
        with open(GOLDEN, "w") as f:
            f.write("# Left and right dBFS RMS for each %gs of test-render.py's "
                    "render.\n# Made by `python3 test-render.py --update`.\n"
                    % STEP_S)
            f.write("\n".join(lines) + "\n")
        print("wrote %s: %d steps" % (os.path.basename(GOLDEN), len(lines)))
        return

    if not os.path.exists(GOLDEN):
        sys.exit("no test-render.golden: run test-render.py --update")
    with open(GOLDEN) as f:
        golden = [tuple(float(x) for x in line.split("\t"))
                  for line in f if line.strip() and not line.startswith("#")]
    if len(golden) != len(lines):
        print("FAIL: the render is %d steps long, test-render.golden %d"
              % (len(lines), len(golden)))
        failures += 1
    worst = 0.0
    for i, (want, l, r) in enumerate(zip(golden, first[0][0], first[1][0])):
        for side, was, got in (("L", want[0], l), ("R", want[1], r)):
            if was < FLOOR_DB and got < FLOOR_DB:
                continue
            off = got - max(was, FLOOR_DB) if got >= FLOOR_DB \
                else FLOOR_DB - was
            worst = max(worst, abs(off))
            if abs(off) > TOLERANCE_DB:
                if failures < 12:
                    print("FAIL: %s at %.1fs is %.1fdB, was %.1fdB"
                          % (side, i * STEP_S, got, was))
                failures += 1
    if failures:
        sys.exit("render test failed (%d).  If the change was meant to be "
                 "heard: python3 test-render.py --update" % failures)
    print("render test passed: the same twice and in parts, and within %.1fdB of "
          "test-render.golden (worst %.2fdB)" % (TOLERANCE_DB, worst))


if __name__ == "__main__":
    main()
