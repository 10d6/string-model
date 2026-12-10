#!/usr/bin/env python3
"""Move a radiation target by the Modelled output's residual against several recordings.

Each residual is radiation_target.py's printout for the Modelled output (mode 3) against one
set of recordings (real − synth per 1/6-octave band, re 0.5-3 kHz). Their mean, smoothed over
an octave, is added to the target below --top (default 1 kHz), faded to nothing over the
half octave under it: the low-mid balance moves, the body's detail and the treble stay.

    python3 tools/radiation_target.py --iowa ~/data/iowa/cello/wav/arco build/stringmodel_render - 3 > iowa.txt
    python3 tools/radiation_target.py --goodsounds ~/data/goodsounds cello build/stringmodel_render - 3 > gs.txt
    python3 tools/shift_target.py data/cello/radiation_target.csv iowa.txt gs.txt [--top 1000]

Rewrites the target in place and prints the shift per half octave; then regenerate the
header (gen_radiation.py) and the calibration (radiation_lab calib).
"""
import re
import sys

import numpy as np

args = [a for a in sys.argv[1:] if not a.startswith("--")]
top = 1000.0
if "--top" in sys.argv:
    top = float(sys.argv[sys.argv.index("--top") + 1])
    args.remove(sys.argv[sys.argv.index("--top") + 1])
target, residuals = args[0], args[1:]


def read(p):
    rows = []
    for line in open(p):
        m = re.match(r"\s*(\d+) Hz\s+([+-][\d.]+) dB\s+\((\d+)\)", line)
        if m:
            rows.append((float(m[1]), float(m[2])))
    return np.array(rows)


def smooth(r, f):
    """An octave-wide triangle around f; below the lowest band, its level."""
    f = max(f, r[:, 0].min())
    w = np.maximum(0, 1 - np.abs(np.log2(r[:, 0] / f)))
    return np.sum(w * r[:, 1]) / np.sum(w)


rs = [read(p) for p in residuals]
t = np.genfromtxt(target, delimiter=",", names=True)
f = t["freq_hz"]
shift = np.array([np.mean([smooth(r, x) for r in rs]) for x in f])
fade = np.clip(np.log2(top / f) / 0.5, 0, 1)  # 1 below top/√2, 0 at top
shift *= fade
with open(target, "w") as fp:
    fp.write("freq_hz,target_db\n")
    for x, d in zip(f, t["target_db"] + shift):
        fp.write("%.1f,%.2f\n" % (x, d))
for c in 100 * 2 ** (np.arange(0, 8) / 2):
    print("%6.0f Hz  %+5.1f dB" % (c, np.interp(np.log(c), np.log(f), shift)))
