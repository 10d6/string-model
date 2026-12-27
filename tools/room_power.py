#!/usr/bin/env python3
"""Each Space's wet/direct power ratio at Room 100% (Modelled output, the
reference mic distance), for the distance trim (src/Synth.cpp kRoomPower).
The wet part is the render at 100% minus the render at 0%: the instrument
is deterministic and the room doesn't feed back into it.
    python3 tools/room_power.py [render] [--instrument cello|viola]

--bus: the shared room (a multi's bus, API.md §5b) at its defaults (its
level -6 dB) against
the voice's own room at its default (Room 20%), per Space: the correction
that makes them as wet as each other (src/Synth.cpp kBusTrimDb). The bus
is levelled and damped a little differently from String Model's own reverb
(its weighting frequency and damping), so it's measured, not assumed.
    python3 tools/room_power.py [render] --bus [--instrument cello|viola]
"""
import json, os, subprocess, sys, tempfile
import numpy as np
from scipy.io import wavfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from evalkit import REFERENCE, instrument_arg, INSTRUMENTS
inst, rest = instrument_arg(sys.argv[1:])
args = [a for a in rest if a != "--bus"]
bus = "--bus" in rest
render = args[0] if args else "build/stringmodel_render"
spaces = ["Room", "Chamber", "Hall", "Cathedral", "Plate"]
# A phrase across the range, mf, with rests (the tails count); the cello's
# an octave and a fifth lower, the viola's a fifth (the same places on
# their strings), the bass's two octaves and a third (its open E for the
# violin's G; the bass's strings are a fourth apart, so the phrase sits a
# little higher on them).
ev, t = [], 0.0
down = {"violin": 0, "cello": 19, "viola": 7, "bass": 27}[inst]
for n, d in [(55, .6), (62, .6), (69, .6), (76, .6), (81, 1.2), (74, .6), (67, .6), (60, 1.2)]:
    ev += [{"t": round(t, 3), "on": n - down, "vel": 80}, {"t": round(t + d * 0.9, 3), "off": n - down}]
    t += d


def run(space, mix, tmp, shared=None):
    sp, wp = os.path.join(tmp, "s.json"), os.path.join(tmp, "s.wav")
    sc = {"length": t + 6, "params": {"room.space": space, "room.mix": mix, "instrument": INSTRUMENTS[inst]}, "events": ev}
    if shared is None:
        sc["patch"] = REFERENCE
    else:
        # One voice playing into the shared room at its defaults (or with it
        # off, for the dry render), its own room at mix 0.
        m = {"format": "sk.multi", "version": 1, "synth": "string-model", "name": "bus",
             "parts": [{"patch": json.load(open(REFERENCE))}], "zones": [{"part": 0, "key": [0, 127]}]}
        if shared:
            m["bus"] = {"on": True, "space": spaces[space]}
        sc["multi"] = m
        sc["params"]["room.mix"] = 0
    json.dump(sc, open(sp, "w"))
    subprocess.run([render, sp, "--out", wp], check=True, capture_output=True)
    sr, x = wavfile.read(wp)
    return x.astype(float)


with tempfile.TemporaryDirectory() as tmp:
    dry = run(0, 0, tmp)
    pd = np.mean(dry ** 2)
    out = []
    if bus:
        busDry = run(0, 0, tmp, shared=False)
        for i, name in enumerate(spaces):
            own = np.mean((run(i, 20, tmp) - dry) ** 2)
            shared = np.mean((run(i, 0, tmp, shared=True) - busDry) ** 2)
            db = 10 * np.log10(own / shared)
            out.append(db)
            print(f"{name:10s} own room 20% / shared room at its default: {db:+.2f} dB")
        print("kBusTrimDb = {" + ", ".join(f"{d:.2f}f" for d in out) + "}")
    else:
        for i, name in enumerate(spaces):
            wet = run(i, 100, tmp) - dry
            w = np.mean(wet ** 2) / pd
            out.append(w)
            print(f"{name:10s} W = {w:.3f}  ({10 * np.log10(w):+.1f} dB)")
        print("kRoomPower = {" + ", ".join(f"{w:.3f}f" for w in out) + "}")
