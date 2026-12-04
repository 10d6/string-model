#!/usr/bin/env python3
"""Extend a library-mic response below its lowest fitted frequency.

    python3 -I tools/extend_low.py <response.csv> <out.csv> HZ:DB [HZ:DB ...]

body_response.py fits a response only where it sees enough harmonics; on the
double bass that ends near 55 Hz, and export_ir.py continues below at -12
dB/oct, which leaves ~20 dB too much E1 (instrument-research bass doc §7.4).
Each HZ:DB point (HZ below the fitted range) is a level in dB re the smooth
column's 0.1-1 kHz mean; rows are added at 1/24 octave from the lowest point
up to the fitted range, interpolated in log frequency (the fitted range's
first row closes the interpolation). Every H column gets the same values.
"""
import csv
import sys

import numpy as np

src, out = sys.argv[1], sys.argv[2]
pts = sorted((float(a.split(":")[0]), float(a.split(":")[1])) for a in sys.argv[3:])
rows = list(csv.DictReader(open(src)))
cols = rows[0].keys()
hcols = [c for c in cols if c.startswith("H_")]
f = np.array([float(r["freq_hz"]) for r in rows])
smooth = np.array([float(r["H_mono_smooth_1_6oct_db"]) for r in rows])
band = (f >= 100) & (f <= 1000)
mean = float(np.mean(smooth[band]))
assert pts[-1][0] < f[0], "points must lie below the fitted range"
px = [np.log2(p[0]) for p in pts] + [np.log2(f[0])]
py = [mean + p[1] for p in pts] + [smooth[0]]
new = []
x = np.log2(pts[0][0])
while x < np.log2(f[0]) - 1 / 48:
    db = float(np.interp(x, px, py))
    r = {c: "" for c in cols}
    r["freq_hz"] = "%.2f" % 2 ** x
    for c in hcols:
        r[c] = "%.2f" % db
    if "obs_count" in r:
        r["obs_count"] = "0"
    new.append(r)
    x += 1 / 24
with open(out, "w", newline="") as fp:
    w = csv.DictWriter(fp, fieldnames=list(cols))
    w.writeheader()
    w.writerows(new + rows)
print("mean 0.1-1 kHz %.2f dB; added %d rows from %.1f Hz" % (mean, len(new), pts[0][0]), file=sys.stderr)
