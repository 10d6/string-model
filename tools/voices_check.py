#!/usr/bin/env python3
"""A multi's zones by note (highest, lowest, rest; docs/MODEL.md "Voices"):
the Voiced Trio's cello, viola and violin each play the notes that are theirs, a
moved note ends in the voice it left, the sustain pedal holds no note, and when it holds an
arpeggio a moved note leaves the arpeggio too. Each voice alone, the others
muted. Exit 1 on a failure (CI).
python3 tools/voices_check.py [build/stringmodel_render]"""
import json
import os
import sys

import numpy as np

import evalkit
from evalkit import REFERENCE, mtof, render

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
VOICES = {"cello": 1, "viola": 2, "violin": 0}
FLOOR = -50  # dB: quieter is silence, or another string ringing
bad = 0


def voices(events, length, params=None):
    """Each voice's own sound, dry, at the reference settings."""
    ref = json.load(open(REFERENCE))["params"]
    with open(os.path.join(ROOT, "multis/voiced-trio.json")) as f:
        base = json.load(f)
    out = {}
    for k, (name, inst) in enumerate(VOICES.items()):
        m = json.loads(json.dumps(base))
        m["bus"] = {"on": False}
        for i, p in enumerate(m["parts"]):
            p["params"] = {**ref, "bow.legato": 0, "instrument": VOICES[list(VOICES)[i]], "room.mix": 0, "vib.depth": 0, "out.mode": 2,
                           "bow.releaseRing": 0, **p["params"], **(params or {})}
            p["mute"] = i != k
        out[name] = render({"multi": m, "length": length, "transport": {"bpm": 120, "playing": True},
                            "events": sorted(events, key=lambda e: e["t"])})
    return out


def on_note(sr, x, a, b, note):
    """The level of a note's own partials (those no other note tested shares) from a to b, dB."""
    s = x[int(a * sr):int(b * sr)]
    p = np.abs(np.fft.rfft(s * np.hanning(len(s)), 1 << 17)) * 4 / len(s)
    f = np.fft.rfftfreq(1 << 17, 1 / sr)
    return 20 * np.log10(p[np.abs(f - mtof(note)) < 3].max() + 1e-9)


def expect(what, sounds, a, b, yes, no=()):
    """Every note in yes sounds from a to b, and is well above every one in no."""
    global bad
    sr, x = sounds
    y, n = {k: on_note(sr, x, a, b, k) for k in yes}, {k: on_note(sr, x, a, b, k) for k in no}
    top = max(y.values()) if y else FLOOR
    ok = all(v > top - 20 and v > FLOOR for v in y.values()) and all(v < (top - 22 if y else FLOOR) for v in n.values())
    bad += not ok
    print(f"{'ok  ' if ok else 'FAIL'}  {what}: plays {({k: round(v) for k, v in y.items()})}, not {({k: round(v) for k, v in n.items()})}")


def keys(notes, a, b, spread=0.004):
    return [e for i, n in enumerate(notes) for e in ({"t": a + i * spread, "on": n, "vel": 90}, {"t": b + i * spread, "off": n})]


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("-")]
    if args:
        evalkit.RENDER = args[0]
    for mode, p in (("Poly", {}), ("Solo", {"chord.poly": 0}), ("Solo, slurred", {"chord.poly": 0, "bow.legato": 1})):
        v = voices(keys([41, 57, 64], 0.1, 4.5) + keys([70], 1.6, 3.0), 6, p)
        expect(f"{mode}: cello", v["cello"], 0.6, 4.3, [41], [57, 64, 70])
        expect(f"{mode}: viola, the middle note", v["viola"], 0.6, 1.5, [57], [64, 70])
        # (In Solo the one player goes to the newest key; Poly plays them all.)
        expect(f"{mode}: viola, given the old top note", v["viola"], 2.2, 2.9, [57, 64] if mode == "Poly" else [64], [70])
        expect(f"{mode}: violin", v["violin"], 0.6, 1.5, [64], [70])
        expect(f"{mode}: violin, the new top note only", v["violin"], 2.2, 2.9, [70], [64])
        expect(f"{mode}: violin, back", v["violin"], 3.7, 4.4, [64], [70])
    # The instrument has no sustain pedal: every voice stops with its keys.
    v = voices([{"t": 0.05, "cc": 64, "value": 127}] + keys([41, 57, 64], 0.1, 1.6), 4)
    for name, note in (("cello", 41), ("viola", 57), ("violin", 64)):
        expect(f"pedal down: {name}", v[name], 0.6, 1.5, [note])
        expect(f"pedal down, keys up: {name} stops", v[name], 2.8, 3.8, [], [note])
    # The pedal holds an arpeggio's keys, but not one that moved to another
    # voice: with its key still down, or let go before.
    arp = {"arp.on": 1, "arp.rate": 9, "arp.gate": 60}
    pedal = [{"t": 0.05, "cc": 64, "value": 127}, {"t": 4.6, "cc": 64, "value": 0}]
    v = voices(pedal + keys([64], 0.1, 4.0) + keys([70], 1.6, 4.0), 6, arp)
    expect("pedal, arpeggio: a note moved with its key down", v["violin"], 2.4, 3.9, [70], [64])
    v = voices(pedal + keys([64], 0.1, 1.0) + keys([70], 1.6, 4.0), 6, arp)
    expect("pedal, arpeggio: a note moved after its key went up", v["violin"], 2.4, 3.9, [70], [64])
    print("voices check:", "FAILED" if bad else "ok")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
