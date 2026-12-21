#!/usr/bin/env python3
"""The cello G string's bowing window, point for point against the mdw Vienna robot-bowed
cello G strings (Lampis, Chatziioannou, Mayer, Zenodo 2025, CC BY 4.0; instrument-research
`data/mdw_bowed_responses/`, sul_ponticello.md §3.3).

Every measured point (beta, bow speed, mean bow force) is replayed on the model's open G
string alone (string_lab tone: no body, as the robot's rigid monochord), and both bridge
forces are classified the same way (instrument-research tools/analysis/mdw_summarise.py `spectral`, mdw_regimes.py `regime`):
  H  Helmholtz: periodic (autocorrelation at one period >= 0.9, HNR >= 10 dB), 1st partial strongest
  M  multiple slipping: periodic, a higher partial strongest (the glassy sul ponticello)
  A  aperiodic (raucous, irregular, or no steady tone)
Reports per bow speed: the window's floor (F_min = c / beta^2, the start of the main Helmholtz
block by force: the longest run of H, an isolated other point inside it counted as H), the agreement, and per beta the two regime strings by force.

  python3 tools/mdw_window.py [SUMMARY.csv] [--beta-max 0.08] [--rows] [--bare]
SUMMARY: instrument-research data/mdw_bowed_responses/part1_TypeA_sample1.csv (the default,
next to this repo). The lab's force is the measured mean force; the string is the cello's G
(SM_INSTRUMENT=cello string_lab, string 1, note 43). LAB=... picks a string_lab build."""
import collections
import concurrent.futures as cf
import csv
import os
import subprocess
import sys
import tempfile
import numpy as np
from scipy.io import wavfile

HERE = os.path.dirname(os.path.abspath(__file__))
LAB = os.environ.get("LAB", os.path.join(HERE, "..", "build", "string_lab"))
args = sys.argv[1:]
src = next((a for a in args if a.endswith(".csv")),
           os.path.join(HERE, "..", "..", "instrument-research", "data", "mdw_bowed_responses", "part1_TypeA_sample1.csv"))
bmax = float(args[args.index("--beta-max") + 1]) if "--beta-max" in args else 0.2
# The synth's string (default): Enhanced Thermal friction, the bow's two contact points (6 mm on the
# cello's G: 4 samples at 96 kHz, Instrument::setBowWidth; the first point 80% of the force) and Rosin
# Noise 0.12 (its default; the cello's rosinScale is 1). --bare: one point, no rosin noise, plain
# Thermal (the lab's defaults: what 12.1 measured).
BARE = "--bare" in args
SYNTH_ENV = {} if BARE else {"LAB_WIDTH": os.environ.get("LAB_WIDTH", "4"), "LAB_SHARE": os.environ.get("LAB_SHARE", "0.8"),
                             "LAB_NOISE": os.environ.get("LAB_NOISE", "0.12")}
MODEL = [] if BARE else ["enhanced"]


def analyse(seg, sr, f0_lo=80, f0_hi=120):
    """Bridge-force measures, as instrument-research mdw_summarise.py `spectral` (f0 near the open G)."""
    seg = seg - seg.mean()
    S = np.abs(np.fft.rfft(seg * np.hanning(len(seg)))) ** 2
    f = np.fft.rfftfreq(len(seg), 1 / sr)
    band = (f > 50) & (f < 10000)
    k0 = np.argmax(S * ((f > f0_lo) & (f < f0_hi)))
    lo, hi = max(k0 - 8, 1), k0 + 9
    f0 = (S[lo:hi] * f[lo:hi]).sum() / S[lo:hi].sum()
    harm = np.zeros_like(band)
    amps = []
    for n in range(1, 31):
        m = np.abs(f - n * f0) < 0.12 * f0          # as ponticello_goodsounds.py: a 0.4 s window's main lobe fits
        harm |= m
        amps.append(S[m].sum())
    amps = np.array(amps)
    tot = S[band].sum()
    P = int(round(sr / f0))
    s2 = seg[: (len(seg) // P) * P]
    ac = np.dot(s2[:-P], s2[P:]) / np.sqrt(np.dot(s2[:-P], s2[:-P]) * np.dot(s2[P:], s2[P:]) + 1e-30)
    return dict(partials_db=10 * np.log10(amps / tot + 1e-30),
                hnr_db=10 * np.log10(S[band & harm].sum() / max(S[band & ~harm].sum(), 1e-30)),
                centroid_harm=(amps * np.arange(1, 31)).sum() / amps.sum(), periodicity=ac,
                level_db=10 * np.log10(np.mean(seg ** 2) + 1e-30))


def main_block(s):
    """The start of the main Helmholtz block in a regime string ordered by force: the longest run of
    H, an isolated single other point inside it counted as H. None if no run of 4."""
    t = list(s)
    for j in range(1, len(t) - 1):
        if t[j] != "H" and t[j - 1] == "H" and t[j + 1] == "H":
            t[j] = "H"
    best, start, j = (0, None), None, 0
    while j < len(t):
        if t[j] == "H":
            k = j
            while k < len(t) and t[k] == "H": k += 1
            if k - j > best[0]: best = (k - j, j)
            j = k
        else:
            j += 1
    return best[1] if best[0] >= 4 else None


def regime(r):
    if r["periodicity"] < 0.9 or r["hnr_db"] < 10:
        return "A"
    return "H" if int(np.argmax(r["partials_db"][:10])) == 0 else "M"


SECONDS = float(os.environ.get("LAB_SECONDS", "3.2"))   # the robot's windows start ~2.7 s into the recording


def lab_clip(p):
    """The model's open G at one measured point: a 3.2 s stroke; its bridge force in N (LAB_RAW: not
    normalised, so levels compare between points) over 2.75-3.15 s (0.4 s, as the mdw windows)."""
    fd, wav = tempfile.mkstemp(suffix=".wav")
    os.close(fd)
    subprocess.run([LAB, "tone", "1", "43", f"{p['vb']:.4f}", f"{p['force']:.4f}", f"{p['beta']:.4f}", *MODEL, wav],
                   env={**os.environ, "SM_INSTRUMENT": "cello", "LAB_SECONDS": str(SECONDS), "LAB_RAW": "1", **SYNTH_ENV},
                   capture_output=True, check=True)
    sr, x = wavfile.read(wav)
    os.unlink(wav)
    return x[int((SECONDS - 0.45) * sr):int((SECONDS - 0.05) * sr)].astype(float), sr


def lab(p):
    seg, sr = lab_clip(p)
    if np.sqrt(np.mean((seg - seg.mean()) ** 2)) < 1e-6:     # no steady tone (under a micronewton)
        return dict(partials_db=np.full(30, -300.0), hnr_db=-99, centroid_harm=0, periodicity=0, level_db=-300)
    return analyse(seg, sr)


def floor(points, key):
    """Per beta: the start of the main Helmholtz block (only where the floor was crossed inside the
    grid). Returns [(beta, F_min)]."""
    by = collections.defaultdict(list)
    for p in points:
        by[round(p["beta"], 3)].append(p)
    out = []
    for b, g in sorted(by.items()):
        g.sort(key=lambda p: p["force"])
        s = [p[key] for p in g]
        j = main_block(s)
        if j:                                  # only where the floor was crossed inside the grid
            out.append((b, g[j]["force"]))
    return out


def main():
    pts = []
    for r in csv.DictReader(open(src)):
        if r.get("error") or not r["force"] or float(r["force"]) < 0.05 or float(r["beta"]) > bmax:
            continue
        p = {k: float(r[k]) for k in ("beta", "vb", "force", "hnr_db", "periodicity", "centroid_harm", "level_db")}
        p["partials_db"] = [float(r[f"p{n}"]) for n in range(1, 31)]
        p["mdw"] = regime(p)
        pts.append(p)
    with cf.ThreadPoolExecutor(max_workers=os.cpu_count() or 2) as ex:
        res = list(ex.map(lab, pts))
    for p, r in zip(pts, res):
        p["lab"] = regime(r)
        p["lab_r"] = r
    cfg = "bare: one point, no rosin noise, Thermal" if BARE else "as the synth: Enhanced Thermal, two points, rosin noise"
    print(f"{len(pts)} measured points (beta <= {bmax}), {os.path.basename(src)} vs the model's cello G (string_lab; {cfg})")
    for vb in (0.05, 0.1, 0.2):
        P = [p for p in pts if abs(p["vb"] - vb) < 0.2 * vb]
        if not P:
            continue
        agree = np.mean([p["mdw"] == p["lab"] for p in P])
        cm = collections.Counter((p["mdw"], p["lab"]) for p in P)
        line = f"\nvb {vb:.2f} m/s: {len(P)} points, same regime {agree:.0%}.  measured->model: " + \
               " ".join(f"{a}->{b} {cm[(a, b)]}" for a in "HMA" for b in "HMA")
        print(line)
        for key, name in (("mdw", "measured"), ("lab", "model")):
            fl = floor(P, key)
            if len(fl) >= 3:
                B, F = np.array(fl).T
                c = np.exp(np.median(np.log(F * B ** 2)))
                print(f"  {name:8s} floor at {len(fl)} betas: F_min ~ {c:.5f}/beta^2 -> {c * 900:.2f} N at 1/30, {c * 400:.2f} N at 1/20")
            else:
                print(f"  {name:8s} floor crossed at {len(fl)} betas only")
        Hm = [p for p in P if p["mdw"] == "H"]
        print(f"  measured Helmholtz points the model also holds in Helmholtz: {np.mean([p['lab'] == 'H' for p in Hm]):.0%} of {len(Hm)}")
        if "--rows" in args:
            by = collections.defaultdict(list)
            for p in P:
                by[round(p["beta"], 3)].append(p)
            for b, g in sorted(by.items()):
                g.sort(key=lambda p: p["force"])
                print(f"  beta {b:.3f} F {g[0]['force']:.2f}-{g[-1]['force']:.2f} N  measured {''.join(p['mdw'] for p in g)}")
                print(f"  {'':27s}  model    {''.join(p['lab'] for p in g)}")
    # the glassy points: multiple slipping vs Helmholtz at small beta, in both
    print("\nbeta <= 0.05, multiple slipping re Helmholtz (median; bridge force):")
    for key, rk in (("mdw", None), ("lab", "lab_r")):
        def st(S):
            R = [(p[rk] if rk else p) for p in S]
            pp = np.array([r["partials_db"] for r in R])
            return np.median(pp[:, 0]), np.median([r["centroid_harm"] for r in R]), np.median([r["hnr_db"] for r in R]), np.median([r["level_db"] for r in R])
        M = [p for p in pts if p["beta"] <= 0.05 and p[key] == "M"]
        H = [p for p in pts if p["beta"] <= 0.05 and p[key] == "H"]
        if M and H:
            m, h = st(M), st(H)
            print(f"  {'measured' if key == 'mdw' else 'model':8s} (M {len(M)}, H {len(H)}): H1 {m[0] - h[0]:+.1f} dB, centroid {m[1] - h[1]:+.2f} harm, "
                  f"HNR {m[2] - h[2]:+.1f} dB, level {m[3] - h[3]:+.1f} dB")
        else:
            print(f"  {key}: M {len(M)}, H {len(H)}")


if __name__ == "__main__":
    main()
