#!/usr/bin/env python3
"""Attacks from rest against a measured Guettler diagram (docs/HISTORY.md 13.2): the mdw Vienna robot's
cello G string (Lampis, Mayer, Chatziioannou, Zenodo 13374477, CC BY 4.0; JASA Express Lett. 4,
113201, 2024) bowed at beta 0.0786 from rest at a constant acceleration (0.15-3.35 m/s^2) and force
(0.28-4 N), six sessions of ~987 attacks of string model A (D'Addario Prelude, Z 1.09; the synth's
cello G has 1.00), sample 2.

The robot's attacks are summarised in instrument-research data/mdw_guettler/model_A_2.csv (first slip,
periods from it to stable Helmholtz: tools/analysis/mdw_guettler.py, which reproduces the paper's mean
of 10.3 periods for this string: 9.4 here). Each attack is replayed on the model's open G (string_lab
drive, the string as the synth runs it: mdw_window.py's settings): the bow presses at the attack's force
and accelerates from where the robot's bridge force starts to rise, for as long as the recording; its
bridge force goes to 50 kHz with the robot's rest noise added and through the same code.

  python3 tools/mdw_guettler.py [CSV] [--truth] [--bare] [--json a.json]
--truth: also the model's own slips (one per period from its first slip, the final run of such periods),
to check the bridge-force measure on the model."""
import collections
import concurrent.futures as cf
import csv
import json
import os
import sys
import numpy as np
from scipy.signal import resample_poly

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
args = sys.argv[1:]
import mdw_window as mw    # noqa: E402  (the string's settings)
import mdw_attack as ma    # noqa: E402  (string_lab drive)
sys.path.insert(0, os.path.join(HERE, "..", "..", "instrument-research", "tools", "analysis"))
import mdw_guettler as mg  # noqa: E402  (the measure, shared with the robot's summary)

SRC = next((a for a in args if a.endswith(".csv")),
           os.path.join(HERE, "..", "..", "instrument-research", "data", "mdw_guettler", "model_A_2.csv"))
TRUTH = "--truth" in args
JSON = args[args.index("--json") + 1] if "--json" in args else None
BETA, SR, P = 0.0786, 50000, 1 / 98.0


def own_slips(flag, sr, end):
    """The model's own attack: periods from its first slip to the final run of one-slip periods (>= 5)."""
    on = np.flatnonzero(np.diff(flag) > 0) + 1
    off = np.flatnonzero(np.diff(flag) < 0) + 1
    tr, last = [], -1e9
    for o in on:                                  # its chatter within one slip merged
        if (o - last) / sr > 0.08 * P: tr.append(o / sr)
        later = off[off > o]
        last = later[0] if len(later) else o
    tr = np.array([t for t in tr if t < end])
    if len(tr) < 3: return None
    nw = int((end - tr[0]) / P)
    ok = []
    for j in range(nw):
        a = tr[0] + j * P
        inw, prev = tr[(tr >= a) & (tr < a + P)], tr[tr < a]
        ok.append(len(inw) == 1 and len(prev) > 0 and abs((inw[0] - prev[-1]) / P - 1) < 0.07)
    for j in range(1, nw - 1):
        if not ok[j] and ok[j - 1] and ok[j + 1]: ok[j] = True
    if not ok or not ok[-1]: return None
    j = nw - 1
    while j > 0 and ok[j - 1]: j -= 1
    return j if nw - j >= 5 else None


def model(r):
    n = int(round(float(r["length"]) * SR))
    t = np.arange(0, n, 10) / SR                                   # the bow at 5 kHz
    t0 = max(float(r["t0"]) - 0.002, 0.0)
    bow = np.stack([np.full(len(t), float(r["force"])), np.maximum(t - t0, 0) * float(r["accel"])], 1)
    x, sr = ma.drive(bow, BETA)
    b = resample_poly(x[:, 0].astype(float), SR, int(sr))[:n]
    b = b + np.random.default_rng(1).normal(0, float(r["rest_rms"]), len(b))
    s0, k = mg.attack(b, SR)
    return dict(k=k, truth=own_slips(x[:, 2], sr, n / SR) if TRUTH else None)


def main():
    R = list(csv.DictReader(open(SRC)))
    with cf.ThreadPoolExecutor(max_workers=os.cpu_count() or 2) as ex:
        M = list(ex.map(model, R))
    rob = [int(r["periods"]) if r["periods"] else None for r in R]
    mod = [m["k"] for m in M]
    ok = lambda k: k is not None and k <= 20
    cfg = "bare string" if mw.BARE else "as the synth runs the string"
    print(f"{len(R)} attacks of the robot's string ({len({r['session'] for r in R})} sessions); the model's open G {cfg}.")
    print("Share of attacks in stable Helmholtz within 20 periods of the first slip, robot / model; rows acceleration (m/s^2), columns force (N):")
    FB = (0.25, 0.75, 1.25, 1.75, 2.25, 2.75, 3.25, 4.05); AB = (0.1, 0.6, 1.1, 1.6, 2.1, 2.6, 3.4)
    print("  a \\ F    " + "".join(f"{f'{FB[i]:.2f}-{FB[i+1]:.2f}':>13s}" for i in range(len(FB) - 1)))
    table = {}
    for j in range(len(AB) - 1):
        line = f"  {AB[j]:.1f}-{AB[j+1]:.1f}  "
        for i in range(len(FB) - 1):
            sel = [q for q, r in enumerate(R) if FB[i] <= float(r["force"]) < FB[i + 1] and AB[j] <= float(r["accel"]) < AB[j + 1]]
            if not sel:
                line += f"{'-':>13s}"; continue
            a, b = np.mean([ok(rob[q]) for q in sel]), np.mean([ok(mod[q]) for q in sel])
            table[f"{AB[j]}-{AB[j+1]} {FB[i]}-{FB[i+1]}"] = (a, b, len(sel))
            line += f"    {a:4.0%}/{b:4.0%}"
        print(line)
    out = {"table": table}
    for name, K in (("robot", rob), ("model", mod)) + ((("model, its own slips", [m["truth"] for m in M]),) if TRUTH else ()):
        s = [k for k in K if ok(k)]
        out[name] = dict(share=len(s) / len(K), mean=float(np.mean(s)), under10=float(np.mean([k < 10 for k in s])))
        print(f"{name:21s}: successful {len(s) / len(K):4.0%} of the grid; their mean {np.mean(s):4.1f} periods, "
              f"under 10 periods {np.mean([k < 10 for k in s]):4.0%}")
    both = [q for q in range(len(R)) if ok(rob[q]) and ok(mod[q])]
    if both:
        d = np.array([mod[q] - rob[q] for q in both])
        print(f"Both successful: {len(both)} attacks; model - robot {np.median(d):+.0f} periods (median); "
              f"the model faster in {np.mean(d < 0):.0%}, slower in {np.mean(d > 0):.0%}")
    if TRUTH:
        t = [m["truth"] for m in M]
        agree = np.mean([ok(a) == ok(b) for a, b in zip(mod, t)])
        print(f"The measure on the model vs its own slips: successful or not agree {agree:.0%}")
    if JSON:
        json.dump(out, open(JSON, "w"), indent=1)


if __name__ == "__main__":
    main()
