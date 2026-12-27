#!/usr/bin/env python3
"""Bow Tilt (bow.tilt, Phase 12.5): what flat (0) and tilted (1) hair do to the
held tone against the default (0.5), per contact and dynamic.

For each note: the partials' power in groups 6-10 / 11-20 / 21-35 / 36-50 re
partials 1-5 (dB, ±0.12 f0 around each), over 1.2-2.8 s of a 3 s note; the
table gives the median over the notes of (tilt - default). The research
(instrument-research sul_ponticello.md §1.3, SP5): near the bridge, flat -> 45°
raised partials 6 up by 1 dB, rising to more than 5 dB at the 50th.

  python3 tools/bow_tilt.py [--instrument violin|cello|viola|bass]   (~1 min)
"""
import sys
import numpy as np
from evalkit import REFERENCE, render, mtof, instrument_arg

NOTES = {"violin": (0, [55, 62, 69, 76, 83, 64, 71]), "cello": (1, [36, 43, 50, 57, 64, 47, 54]),
         "viola": (2, [48, 55, 62, 69, 76, 59, 66]), "bass": (3, [28, 33, 38, 43, 50, 36, 41])}
GROUPS = ((6, 10), (11, 20), (21, 35), (36, 50))
HOLD, GAP = 3.0, 0.6


def groups(seg, sr, f0):
    S = np.abs(np.fft.rfft(seg * np.hanning(len(seg)))) ** 2
    f = np.fft.rfftfreq(len(seg), 1 / sr)
    p = np.array([S[np.abs(f - k * f0) < 0.12 * f0].sum() + 1e-20 for k in range(1, 51)])
    p[np.arange(1, 51) * f0 > 16000] = np.nan
    ref = 10 * np.log10(np.nansum(p[:5]))
    return [10 * np.log10(np.nansum(p[a - 1:b])) - ref if np.isfinite(p[a - 1]) else np.nan for a, b in GROUPS]


def run(inst, params, dyn):
    i, ns = NOTES[inst]
    ev, t = [], 0.0
    for n in ns:
        ev += [{"t": t, "on": n, "vel": 80}, {"t": t + HOLD, "off": n}]
        t += HOLD + GAP
    base = {"instrument": i, "room.mix": 0, "vib.depth": 0, "finger.style": 0, "finger.avoidOpen": 0,
            "bow.velSens": 0, "bow.dynamics": dyn}
    sr, x = render({"patch": REFERENCE, "length": t + 0.5, "params": {**base, **params}, "events": ev})
    x = x if x.ndim == 1 else x.mean(1)
    return np.array([groups(x[int((k * (HOLD + GAP) + 1.2) * sr):int((k * (HOLD + GAP) + 2.8) * sr)], sr, mtof(n))
                     for k, n in enumerate(ns)])


def main():
    inst, _ = instrument_arg(sys.argv[1:])
    print(f"{inst}: partials re 1-5, tilt - default (dB, median over {len(NOTES[inst][1])} notes)")
    print(f"  {'':22s} " + "  ".join(f"{a:>2d}-{b:<2d}" for a, b in GROUPS))
    for dyn in (0.35, 0.7):
        for label, cp in (("middle", {"bow.contact": 0}),
                          ("Ordinario 0.85", {"bow.contact": 0.85, "bow.pontStyle": 0}),
                          ("Glassy 0.85", {"bow.contact": 0.85})):
            r = {t: run(inst, {**cp, "bow.tilt": t}, dyn) for t in (0, 0.5, 1)}
            for t, name in ((0, "flat"), (1, "tilted")):
                d = np.nanmedian(r[t] - r[0.5], 0)
                print(f"  {dyn:.2f} {label:14s} {name:6s} " + "  ".join(f"{v:+5.1f}" for v in d))


if __name__ == "__main__":
    main()
