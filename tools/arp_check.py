#!/usr/bin/env python3
"""The kit's arpeggiator through the instrument (docs/MODEL.md "The arpeggiator"; CI runs it).

The arpeggiator plays its own notes after processEvents, so an instrument fed
from there would hold the chord instead. This listens to each step: is the
note it should play the strongest of the chord's, on every instrument, bowed
and plucked, in Solo and Poly, and the same as those notes played by hand? Then the parts the synth adds: a repeated note
with Gate over 100% isn't cut short, the sustain pedal holds the arpeggio and
lets it go, Latch, and turning the arpeggiator off with keys down.

    python3 tools/arp_check.py [build/stringmodel_render]
    python3 tools/arp_check.py --presets        # each arpeggio patch in tests/patches, step by step
"""
import json
import os
import subprocess
import sys
import tempfile

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from evalkit import REFERENCE, level_db, mtof, read  # noqa: E402

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
ARGS = [a for a in sys.argv[1:] if not a.startswith("--")]
RENDER = os.path.abspath(ARGS[0] if ARGS else os.path.join(ROOT, "build/stringmodel_render"))
PATCHES = os.path.join(ROOT, "tests", "patches")
TMP = tempfile.mkdtemp()
# 120 bpm: seconds per step of arp.rate (6 1/8, 7 1/8T, 9 1/16, 10 1/16T)
STEP = {6: 0.25, 7: 1 / 6, 9: 0.125, 10: 1 / 12}
CHORD = [[67, 71, 74], [48, 55, 64], [60, 67, 76], [40, 47, 56]]
NAMES = ["violin", "cello", "viola", "bass"]
fails = 0


def render(events, length, params=None, patch=REFERENCE, custom=None):
    d = {"patch": patch, "length": length, "transport": {"bpm": 120, "playing": True}, "events": events,
         "params": {"room.mix": 0, **(params or {})}}
    if custom:
        d["custom"] = custom
    f, w = os.path.join(TMP, "s.json"), os.path.join(TMP, "s.wav")
    with open(f, "w") as h:
        json.dump(d, h)
    r = subprocess.run([RENDER, f, "--out", w], capture_output=True, text=True, cwd=ROOT)
    if r.returncode or "ignored" in r.stdout + r.stderr:
        sys.exit(f"render failed: {r.stdout}{r.stderr}")
    sr, x = read(w)
    return sr, (x.mean(axis=1) if x.ndim > 1 else x)


def share(seg, sr, note):
    """How much of the sound lies on this note's harmonics, and on its odd ones."""
    f0, n = mtof(note), len(seg)
    size = 8 * n
    s = np.abs(np.fft.rfft(seg * np.hanning(n), size)) ** 2
    fr = np.arange(len(s)) * sr / size
    near = [s[np.abs(fr - h * f0) < min(2 * sr / n, 0.12 * f0)].sum() for h in range(1, 13)]
    total = s[(fr > 30) & (fr < 14 * f0)].sum() + 1e-20
    return sum(near) / total, sum(near[::2]) / total


def heard(seg, sr, notes):
    """Which of the notes this is: the one whose harmonics hold the most; if
    its odd ones are empty, it's the octave above (whose are all in it)."""
    got = {n: share(seg, sr, n) for n in notes}
    best = max(got, key=lambda n: got[n][0])
    while best + 12 in got and got[best][1] < 0.12 * got[best][0]:
        best += 12
    return best


def own_db(seg, sr, note):
    n = len(seg)
    s = np.abs(np.fft.rfft(seg * np.hanning(n), 8 * n)) ** 2
    fr = np.arange(len(s)) * sr / (8 * n)
    return 10 * np.log10(sum(s[np.abs(fr - h * mtof(note)) < 12].sum() for h in (1, 2, 3)) + 1e-12)


def steps(x, sr, dt, want, chord, gate=1.0, t0=0.0):
    """Share of the steps on their note, and each step's level."""
    ok, lv = 0, []
    for k, notes in enumerate(want):
        a = int((t0 + (k + 0.35) * dt) * sr)
        b = max(int((t0 + (k + min(max(gate, 0.6), 1.0)) * dt) * sr), a + int(0.03 * sr))
        seg = x[a:b]
        ok += heard(seg, sr, chord) in notes
        lv.append(level_db(seg))
    return ok / len(want), np.array(lv)


def check(name, cond, detail=""):
    global fails
    fails += not cond
    print(f"{'ok  ' if cond else 'FAIL'} {name}  {detail}")


def on(notes, t=0.0, vel=96):
    return [{"t": t, "on": n, "vel": vel} for n in notes]


def off(notes, t):
    return [{"t": t, "off": n} for n in notes]


def main():
    base = {"arp.on": 1, "arp.sync": 1, "arp.rate": 6, "vib.depth": 0}
    for i, chord in enumerate(CHORD):
        want = [[chord[k % 3]] for k in range(11)]
        for label, extra in (("bowed", {"arp.gate": 60}), ("plucked", {"arp.gate": 60, "artic": 4}),
                             ("Poly", {"arp.gate": 60, "chord.poly": 1})):
            sr, x = render(on(chord) + off(chord, 2.8), 3, {**base, "instrument": i, **extra})
            r, lv = steps(x, sr, 0.25, want, chord, 0.6)
            check(f"{NAMES[i]}, {label}: every step on its note", r >= 0.9, f"{100 * r:.0f}%, {lv.mean():.1f} dB")

    # The arpeggio is those notes, played: bit for bit what the same keys give,
    # separate and slurred, in Solo, Poly and as a late Player.
    dt = STEP[9]
    for i, chord in enumerate(CHORD):
        same = True
        for gate in (60, 95, 120):
            for extra in ({}, {"chord.poly": 1}, {"player.number": 3, "player.timing": 40}):
                p = {"instrument": i, **extra}
                sr, x = render(on(chord) + off(chord, 1.99), 3, {**p, "arp.on": 1, "arp.sync": 1, "arp.rate": 9, "arp.gate": gate})
                ev = []
                for k in range(16):
                    ev += on([chord[k % 3]], k * dt) + off([chord[k % 3]], (k + gate / 100) * dt)
                ev.sort(key=lambda e: (round(e["t"] * 48000), "on" in e))
                _, y = render(ev, 3, p)
                same = same and np.array_equal(x, y)
        check(f"{NAMES[i]}: an arpeggio is the same notes played by hand, bit for bit", same)

    held = {**base, "arp.rate": 9, "arp.gate": 120}
    sr, x = render(on([67]) + off([67], 2), 2.2, held)
    _, y = render(on([67]) + off([67], 2), 2.2, {**held, "arp.gate": 95})
    a, b = (level_db(v[int(0.3 * sr):int(1.9 * sr)]) for v in (x, y))
    check("one note repeated, Gate 120%: not cut short", a > b - 4, f"{a:.1f} dB, Gate 95% {b:.1f}")

    c = CHORD[0]
    sr, x = render(on(c) + [{"t": 0.5, "cc": 64, "value": 127}] + off(c, 1) + [{"t": 2.5, "cc": 64, "value": 0}], 5, base)
    r, lv = steps(x, sr, 0.25, [[c[k % 3]] for k in range(9)], c, 0.6)
    late = level_db(x[int(4 * sr):])
    check("the sustain pedal holds the arpeggio, and lets it go", r >= 0.9 and late < -45, f"{100 * r:.0f}%, then {late:.0f} dB")

    sr, x = render(on(c) + off(c, 0.5), 3, {**base, "arp.latch": 1})
    r, _ = steps(x, sr, 0.25, [[c[k % 3]] for k in range(11)], c, 0.6)
    check("Latch keeps it going with the keys up", r >= 0.9, f"{100 * r:.0f}%")

    # The sequencer: the key sounds, and its pattern (+12 and rests) over it, in Poly.
    seq = {"sk.seq": {"patterns": [{"steps": 2, "notes": [[1, 12, 1, 110]]}]}}
    sr, x = render(on([62]) + off([62], 2.8), 3, {**base, "arp.on": 2, "arp.gate": 60, "chord.poly": 1}, custom=seq)
    up = [level_db(np.convolve(x[int((k * 0.25 + 0.05) * sr):int((k * 0.25 + 0.2) * sr)], [1.0], "same")) for k in range(1, 11)]
    check("the sequencer plays over its key", min(up) > -45, f"quietest step {min(up):.1f} dB")
    # Its Seq Level: the pattern an octave up quieter, the key as it was.
    lo = {}
    for db in (0, -18):
        _, x = render(on([62]) + off([62], 2.8), 3, {**base, "arp.on": 2, "arp.gate": 60, "chord.poly": 1, "arp.keyLevel": -60, "arp.seqLevel": db}, custom=seq)
        lo[db] = level_db(x[int(0.3 * sr):int(2.7 * sr)])
    check("Seq Level sets its notes' level, and Key Level silences the key", abs(lo[-18] - lo[0] + 18) < 1.5, f"{lo[0]:.1f} dB, at -18 dB {lo[-18]:.1f}")
    print("FAILED" if fails else "all ok")
    return 1 if fails else 0


def presets():
    for f in sorted(os.listdir(PATCHES)):
        name = f[:-5]
        with open(os.path.join(PATCHES, f)) as h:
            p = json.load(h)
        q = p.get("params", {})
        if not q.get("arp.on"):
            continue
        chord = CHORD[int(q.get("instrument", 0))]
        dt = STEP[int(q.get("arp.rate", 9))]
        n = int(3.8 / dt)
        octs = int(q.get("arp.octaves", 1))
        row = lambda r: chord[r % 3] + 12 * (r // 3)  # noqa: E731
        mode = int(q.get("arp.mode", 0))
        m = 3 * octs
        if mode == 7:
            pat = p["custom"]["sk.arp"]["patterns"][int(q.get("arp.pattern", 1)) - 1]
            want = [[] for _ in range(n)]
            for s, r, ln, *_ in pat["notes"]:
                for k in range(s, n, pat["steps"]):
                    for j in range(k, min(n, k + ln)):
                        want[j].append(row(r))
        elif mode == 2:
            want = [[row(min(k % (2 * m - 2), (2 * m - 2) - k % (2 * m - 2)))] for k in range(n)]
        else:
            want = [[row(k % m)] for k in range(n)]
        for vel in (60, 100):
            sr, x = render(on(chord, vel=vel) + off(chord, 4), 6, {"arp.sync": 1}, patch=os.path.join(PATCHES, f))
            # Each step's own note (its first three harmonics) against that
            # note's loudest step: 0 is as even as can be. Sharing partials with
            # ringing strings, a slurred chord's notes can't be told by the most.
            got = {}
            for k, w in enumerate(want):
                if w:
                    seg = x[int((k + 0.3) * dt * sr):int((k + 1) * dt * sr)]
                    got.setdefault(w[0], []).append(own_db(seg, sr, w[0]))
            d = np.concatenate([np.array(v) - max(v) for v in got.values()])
            print(f"{name:28s} vel {vel:3d}: each note re its loudest: mean {d.mean():5.1f}, worst {d.min():5.1f} dB; "
                  f"{level_db(x[:int(4 * sr)]):6.1f} dB, peak {20 * np.log10(np.abs(x).max()):.1f} dBFS")
    return 0


if __name__ == "__main__":
    sys.exit(presets() if "--presets" in sys.argv else main())
