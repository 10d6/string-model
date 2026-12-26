#!/usr/bin/env python3
"""The instrument's EQ (docs/MODEL.md "EQ"): off, or on at its defaults, it
changes nothing; on, the sound is the one without it through the EQ's
curve, as heard by every Output, in Solo and Poly, in the room too, and the
strings play the same notes. Exit 1 on a failure (CI).
python3 tools/eq_check.py [build/stringmodel_render]"""
import sys

import numpy as np

import evalkit
from evalkit import REFERENCE, render

BANDS = [("low", 250, 6, 1.0), ("mid", 1500, -9, 3.0), ("high", 4000, 5, 0.8)]
CURVE = {"eq.on": 1, "eq.hp": 150, "eq.hp.slope": 1, "eq.lp": 9000, "eq.lp.slope": 0,
         **{f"eq.{n}.{k}": v for n, f, g, q in BANDS for k, v in (("freq", f), ("gain", g), ("q", q))}}


def curve(f, sr):
    """The kit's EQ (API.md §8c) as a transfer function: bilinear prototypes."""
    w = np.tan(np.pi * np.minimum(f, sr * 0.4999) / sr)
    h = np.ones(len(f), complex)

    def stage(kind, fc, q, db=0.0):
        s, a = 1j * w / np.tan(np.pi * fc / sr), 10 ** (db / 20)
        k = 1 / (q * np.sqrt(a))
        return {"hp": s * s, "lp": 1, "bell": 1 + k * a * s + s * s}[kind] / (1 + k * s + s * s)

    for q in (0.5411961, 1.30656296):
        h *= stage("hp", 150, q)
    h *= stage("lp", 9000, 0.70710678)
    for _, fc, db, q in BANDS:
        h *= stage("bell", fc, q, db)
    return h


def play(params):
    ev = []
    for t, d, keys in ((0.1, 0.9, (62,)), (0.9, 1.0, (71,)), (2.1, 1.2, (64, 73))):
        for k in keys:
            ev += [{"t": t, "on": k, "vel": 90}, {"t": t + d, "off": k}]
    return render({"patch": REFERENCE, "length": 5, "events": sorted(ev, key=lambda e: e["t"]), "params": {"master": -12, **params}})


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("-")]
    if args:
        evalkit.RENDER = args[0]
    bad = 0
    for name, p in (("Modelled, dry", {"room.mix": 0}), ("Modelled, all room", {"room.mix": 100, "mic.distance": 3}),
                    ("Poly", {"chord.poly": 1}), ("Poly, Light", {"chord.poly": 1, "chord.polyLoad": 1}),
                    ("Library Mic", {"out.mode": 0}), ("Pickup", {"out.mode": 2}), ("cello", {"instrument": 1})):
        sr, x = play(p)
        _, same = play({**p, "eq.on": 1})
        _, y = play({**p, **CURVE})
        n = 2 * len(x)
        want = np.fft.irfft(np.fft.rfft(x, n) * curve(np.fft.rfftfreq(n, 1 / sr), sr), n)[:len(x)]
        err = 10 * np.log10(np.mean((y - want) ** 2) / np.mean(want ** 2) + 1e-20)
        flat = np.abs(same - x).max()
        moved = 10 * np.log10(np.mean((y - x) ** 2) / np.mean(x ** 2) + 1e-20)
        ok = err < -40 and flat < 1e-6 and moved > -20
        bad += not ok
        print(f"{'ok  ' if ok else 'FAIL'}  {name}: {err:.0f} dB from the curve on the sound without it (limit -40); at its defaults {flat:.1e}")
    print("eq check:", "FAILED" if bad else "ok")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
