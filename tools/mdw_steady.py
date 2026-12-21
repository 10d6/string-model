#!/usr/bin/env python3
"""The steady Helmholtz string, point for point against the mdw Vienna robot-bowed cello G string
(Lampis, Chatziioannou, Mayer, Zenodo 2025, CC BY 4.0; instrument-research
`data/mdw_bowed_responses/`): pitch (flattening), brightness, noise and level vs bow force, speed
and beta (docs/HISTORY.md Phase 13.1).

Every point the robot held in Helmholtz motion is replayed on the model's open G string as
`mdw_window.py` does (string_lab tone, no body, as the robot's rigid monochord; as the synth runs
it, or --bare), and both bridge forces are measured over a steady 0.4 s window the same way:
  pitch      partials 1-8 on a 16x zero-padded Hann spectrum, each / its number, the median of
             those within 15 cents (instrument-research tools/analysis/mdw_pitch.py: `f0_precise`)
  bands      partial 1, 2-4, 5-10 and 11-30, each re the total 50 Hz-10 kHz (dB); the centroid
             (partials 1-30, in harmonics); harmonic-to-noise (dB)  (mdw_summarise.py `spectral`)
  level      dB (the robot's is uncalibrated: only its changes compare)
Only points both hold in Helmholtz motion, each pitch clean (partials agree within 1 cent), are compared.

Flattening is measured within each sweep (one run, one beta: the robot lowers the force from
~4 N stroke by stroke), as a robust slope (cents per newton, Theil-Sen), since the string's
tuning drifts between sweeps. Brightness, noise and level: slopes per doubling of force within
each sweep, and a joint fit over all points (per doubling of force, bow speed and beta).

  python3 tools/mdw_steady.py [SUMMARY.csv] [--beta-max 0.2] [--bare] [--json out.json]
"""
import collections
import concurrent.futures as cf
import csv
import json
import os
import sys
import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import mdw_window as mw   # noqa: E402  (the same replay, measures and regime test)

args = sys.argv[1:]
JSON = args[args.index("--json") + 1] if "--json" in args else None
SPREAD = 1.0          # cents: the partials' pitches must agree this well (clean Helmholtz)
BANDS = (("H1", 0, 1), ("2-4", 1, 4), ("5-10", 4, 10), ("11-30", 10, 30))
BETA_BANDS = ((0.02, 0.04), (0.04, 0.07), (0.07, 0.10), (0.10, 0.21))


def pitch(seg, sr, f_lo=80.0, f_hi=120.0):
    """mdw_pitch.py's `pitch`, any sample rate; the rough f0 from the strongest bin in f_lo..f_hi."""
    seg = seg - seg.mean()
    n = len(seg) * 16
    S = np.abs(np.fft.rfft(seg * np.hanning(len(seg)), n)) + 1e-30
    L = np.log(S)
    df = sr / n
    lo, hi = int(f_lo / df), int(f_hi / df)
    rough = (lo + int(np.argmax(L[lo:hi]))) * df
    est = []
    for k in range(1, 9):
        lo, hi = int((k * rough * 0.97) / df), int((k * rough * 1.03) / df)
        if hi + 1 >= len(L) or hi <= lo:
            break
        j = lo + int(np.argmax(L[lo:hi]))
        a, b, c = L[j - 1], L[j], L[j + 1]
        d = 0.5 * (a - c) / (a - 2 * b + c) if (a - 2 * b + c) != 0 else 0.0
        est.append((j + d) * df / k)
    est = np.array(est)
    if len(est) < 3:
        return float("nan"), float("nan")
    med = np.median(est)
    keep = est[np.abs(1200 * np.log2(est / med)) < 15]
    if len(keep) < 3:
        return float("nan"), float("nan")
    return float(np.median(keep)), float(np.std(1200 * np.log2(keep / np.median(keep))))


def bands(partials_db):
    P = 10 ** (np.asarray(partials_db) / 10)
    return {name: 10 * np.log10(P[a:b].sum() + 1e-30) for name, a, b in BANDS}


def measures(r, f0, spread):
    m = dict(f0=f0, spread=spread, centroid=r["centroid_harm"], hnr=r["hnr_db"], level=r["level_db"],
             noise=r["level_db"] - r["hnr_db"])      # the noise between the partials (dB, as level)
    m.update(bands(r["partials_db"]))
    return m


def model(p):
    seg, sr = mw.lab_clip(p)
    if np.sqrt(np.mean((seg - seg.mean()) ** 2)) < 1e-6:
        return None
    r = mw.analyse(seg, sr)
    f0, sp = pitch(seg, sr)
    return mw.regime(r), measures(r, f0, sp)


def theil_sen(x, y):
    x, y = np.asarray(x), np.asarray(y)
    i, j = np.triu_indices(len(x), 1)
    dx = x[j] - x[i]
    ok = np.abs(dx) > 1e-9
    return float(np.median((y[j] - y[i])[ok] / dx[ok])) if ok.any() else float("nan")


def bband(b):
    return next(k for k, (lo, hi) in enumerate(BETA_BANDS) if lo <= b < hi)


def speed(vb):
    return min((0.05, 0.1, 0.2), key=lambda v: abs(np.log(vb / v)))


def main():
    pts = []
    for r in csv.DictReader(open(mw.src)):
        if r.get("error") or not r["force"] or not r["f0_precise"] or float(r["force"]) < 0.05 or float(r["beta"]) > mw.bmax:
            continue
        p = {k: float(r[k]) for k in ("beta", "vb", "force", "hnr_db", "periodicity", "centroid_harm", "level_db")}
        p["partials_db"] = [float(r[f"p{n}"]) for n in range(1, 31)]
        if mw.regime(p) != "H":
            continue
        p["run"], p["v"] = r["run"], speed(float(r["vb"]))
        p["mdw"] = measures(p, float(r["f0_precise"]), float(r["f0_spread_cents"]))
        pts.append(p)
    with cf.ThreadPoolExecutor(max_workers=os.cpu_count() or 2) as ex:
        res = list(ex.map(model, pts))
    both = []
    for p, r in zip(pts, res):
        if r and r[0] == "H" and p["mdw"]["spread"] < SPREAD and r[1]["spread"] < SPREAD:
            p["lab"] = r[1]
            both.append(p)
    cfg = "bare: one point, no rosin noise, Thermal" if mw.BARE else "as the synth: Enhanced Thermal, two points, rosin noise"
    print(f"{len(pts)} measured Helmholtz points (beta <= {mw.bmax}); {len(both)} the model also holds in clean Helmholtz "
          f"(both pitches within {SPREAD} cent over partials 1-8). Model: the cello G, string_lab ({cfg}).")
    out = {"points": len(both)}

    # sweeps: one run (bow speed), one beta; the robot steps the force down within each
    sweeps = collections.defaultdict(list)
    for p in both:
        sweeps[(p["run"], round(p["beta"], 3))].append(p)
    sweeps = {k: sorted(g, key=lambda p: p["force"]) for k, g in sweeps.items()
              if len(g) >= 5 and g and max(q["force"] for q in g) / min(q["force"] for q in g) >= 2}

    def table(title, fn, unit, fmt="{:+6.1f}"):
        print(f"\n{title}")
        print(f"  {'beta':11s}" + "".join(f"{f'{v * 100:.0f} cm/s':>22s}" for v in (0.05, 0.1, 0.2)))
        print(f"  {'':11s}" + f"{'robot   model  (n)':>22s}" * 3)
        res = {}
        for bi, (lo, hi) in enumerate(BETA_BANDS):
            line = f"  {lo:.2f}-{hi:.2f}  "
            for v in (0.05, 0.1, 0.2):
                S = [g for (run, b), g in sweeps.items() if bband(b) == bi and g[0]["v"] == v]
                a = [fn(g, "mdw") for g in S]
                m = [fn(g, "lab") for g in S]
                a, m = [x for x in a if x == x], [x for x in m if x == x]
                if len(a) >= 2:
                    ra, rm = float(np.median(a)), float(np.median(m))
                    res[f"{lo:.2f}-{hi:.2f} {v}"] = (ra, rm, len(a))
                    line += f"{fmt.format(ra):>9s}{fmt.format(rm):>8s} ({len(a):2d})"
                else:
                    line += f"{'-':>22s}"
            print(line)
        print(f"  ({unit}; the median over sweeps, n sweeps)")
        return res

    def cents(g, k):
        f = np.array([q[k]["f0"] for q in g])
        return 1200 * np.log2(f / f[0])

    out["sweeps"] = [dict(v=g[0]["v"], vb=float(np.median([q["vb"] for q in g])), beta=b, n=len(g),
                          fmin=g[0]["force"], fmax=g[-1]["force"],
                          robot=theil_sen([q["force"] for q in g], cents(g, "mdw")),
                          model=theil_sen([q["force"] for q in g], cents(g, "lab"))) for (run, b), g in sorted(sweeps.items())]
    out["flattening_c_per_N"] = table("Flattening: pitch slope within each sweep (cents per newton; negative = flatter with force)",
                                      lambda g, k: theil_sen([q["force"] for q in g], cents(g, k)), "cents/N", "{:+6.2f}")
    out["flattening_at_top"] = table("The pitch at each sweep's heaviest common point re its lightest (cents, through the fit)",
                                     lambda g, k: theil_sen([q["force"] for q in g], cents(g, k)) * (g[-1]["force"] - g[0]["force"]),
                                     "cents")
    for key, name in (("centroid", "centroid (harmonics)"), ("H1", "partial 1 re total (dB)"), ("5-10", "partials 5-10 re total (dB)"),
                      ("11-30", "partials 11-30 re total (dB)"), ("hnr", "harmonic-to-noise (dB)"), ("level", "level (dB)")):
        fmt = "{:+6.2f}" if key == "centroid" else "{:+6.1f}"
        out[f"{key}_per_doubling_F"] = table(f"{name}: change per doubling of force within each sweep",
                                             lambda g, k, key=key: theil_sen(np.log2([q['force'] for q in g]), [q[k][key] for q in g]),
                                             "per doubling of force", fmt)

    # absolute values: medians per speed and beta band (the robot's level is uncalibrated: not shown)
    print("\nMedians over all common points (robot / model):")
    print(f"  {'':11s}" + "".join(f"{f'{v * 100:.0f} cm/s':>36s}" for v in (0.05, 0.1, 0.2)))
    print(f"  {'beta':11s}" + f"{'centroid  11-30 dB   HNR dB':>36s}" * 3)
    med = {}
    for bi, (lo, hi) in enumerate(BETA_BANDS):
        line = f"  {lo:.2f}-{hi:.2f}  "
        for v in (0.05, 0.1, 0.2):
            P = [p for p in both if bband(p["beta"]) == bi and p["v"] == v]
            if len(P) < 5:
                line += f"{'-':>36s}"
                continue
            r = {k: [float(np.median([p[s][k] for p in P])) for s in ("mdw", "lab")] for k in ("centroid", "11-30", "hnr")}
            med[f"{lo:.2f}-{hi:.2f} {v}"] = r
            line += f"  {r['centroid'][0]:4.2f}/{r['centroid'][1]:4.2f} {r['11-30'][0]:+5.1f}/{r['11-30'][1]:+5.1f} {r['hnr'][0]:4.1f}/{r['hnr'][1]:4.1f}"
        print(line)
    out["medians"] = med

    # joint fit: each measure against log2 force, log2 speed, log2 beta (beta <= 0.1, the playing range)
    J = [p for p in both if p["beta"] < 0.1]
    X = np.column_stack([np.ones(len(J)), np.log2([p["force"] for p in J]), np.log2([p["vb"] for p in J]),
                         np.log2([p["beta"] for p in J])])
    print(f"\nJoint fit over {len(J)} common points at beta < 0.1 (least squares; per doubling of force / bow speed / beta):")
    print(f"  {'':24s}{'robot':>24s}{'model':>24s}")
    out["joint"] = {}
    for key, name in (("centroid", "centroid (harm)"), ("H1", "partial 1 (dB)"), ("2-4", "partials 2-4 (dB)"),
                      ("5-10", "partials 5-10 (dB)"), ("11-30", "partials 11-30 (dB)"), ("hnr", "HNR (dB)"), ("level", "level (dB)"), ("noise", "noise (dB)")):
        c = {s: np.linalg.lstsq(X, np.array([p[s][key] for p in J]), rcond=None)[0][1:] for s in ("mdw", "lab")}
        out["joint"][key] = {s: [float(x) for x in c[s]] for s in c}
        print(f"  {name:24s}" + "".join(f"{c[s][0]:+7.2f} {c[s][1]:+7.2f} {c[s][2]:+7.2f} " for s in ("mdw", "lab")))
    print("  (columns: force, speed, beta. Helmholtz theory: level +6 dB per doubling of speed, -6 per doubling of beta, 0 for force)")
    if JSON:
        json.dump(out, open(JSON, "w"), indent=1)


if __name__ == "__main__":
    main()
