#!/usr/bin/env python3
"""Attacks from rest, take for take against the mdw Vienna robot-bowed cello G string (Lampis,
Chatziioannou, Mayer, Zenodo 2025, CC BY 4.0): a measured Guettler diagram (docs/HISTORY.md 13.2).

Each robot take starts with the bow resting on the string at its force (~0.85 s), then accelerates
to its speed: in ~0.2 s at beta 0.2, over ~2 s at beta 0.07 (the acceleration falls with beta through
the grid, about in proportion), so each beta has its own range of accelerations.
instrument-research tools/analysis/mdw_attacks.py extracts every take's attack (the bridge and nut
forces at 50 kHz and the bow's force and speed at 5 kHz, from 50 ms before the bow moves to the end
of the authors' steady window) into a store outside the repos (~/data/mdw/attacks_TypeA_sample1.
{jsonl,bin}; the archive is fetched with instrument-research tools/fetch_mdw_cello.py, ~1 h).

The model's open G (string_lab drive, as the synth runs the string: mdw_window.py's settings) is
driven by each take's own measured bow, so robot and model get the same stroke, and its steady
regime is judged in the robot's window (mdw_window.py `regime`, 0.4 s). Both are measured the same
way, the model's forces resampled to 50 kHz with the robot's own rest noise added at each end:
  time to Helmholtz  per one-period window from the moment the bow moves, the best correlation (any
                     phase) with the steady window's last period, at the bridge and at the nut (the
                     lower counts), its median over 5 periods; settled at the start of the final run of
                     windows >= 0.9 reaching the window's end (an isolated miss allowed, at least 10
                     periods). Only takes whose steady state is Helmholtz count.
Both strings settle gradually (the correlation climbs from ~0.5 over tens of periods), so the time
depends on the threshold; robot and model are measured alike, and the same take's two times are
compared. The criterion counts every robot take that is Helmholtz in its window as settled; on the
model, against its own slips (a debounced slip flag: one slip per window), it settles a median 4.5
periods early.

  python3 tools/mdw_attack.py [--store PREFIX] [--beta-max 0.2] [--bare] [--json a.json]
"""
import collections
import concurrent.futures as cf
import csv
import json
import os
import subprocess
import sys
import tempfile
import numpy as np
from scipy.signal import butter, sosfiltfilt, resample_poly

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
args = sys.argv[1:]
import mdw_window as mw   # noqa: E402  (the string's settings, regime test, summary path)
sys.path.insert(0, os.path.join(HERE, "..", "..", "instrument-research", "tools", "analysis"))
from mdw_attacks import load   # noqa: E402

STORE = args[args.index("--store") + 1] if "--store" in args else os.path.expanduser("~/data/mdw/attacks_TypeA_sample1")
JSON = args[args.index("--json") + 1] if "--json" in args else None
SR, F0, PRE = 50000, 98.0, 2500           # the robot's rate; the open G; samples before the bow moves
P = int(round(SR / F0))
THR, MIN_LEN, SMOOTH = 0.9, 10, 5


def final_run(ok, min_len=MIN_LEN):
    ok = list(ok)
    for j in range(1, len(ok) - 1):
        if not ok[j] and ok[j - 1] and ok[j + 1]: ok[j] = True
    if not ok or not ok[-1]: return -1
    j = len(ok) - 1
    while j > 0 and ok[j - 1]: j -= 1
    return j if len(ok) - j >= min_len else -1


SOS = butter(4, 2500 / (SR / 2), output="sos")


def to_helmholtz(xb, xn):
    """Periods from the bow moving until the forces settle into their final waveform (the last period
    of the span: the steady window's); None: never."""
    ys = [sosfiltfilt(SOS, np.asarray(x, float)) for x in (xb, xn)]
    nwin = (len(ys[0]) - PRE) // P
    refs = [y[PRE + (nwin - 1) * P:PRE + nwin * P] for y in ys]
    refs = [r - r.mean() for r in refs]
    ok = []
    for j in range(nwin):
        c = 1.0
        for y, ref in zip(ys, refs):
            w = y[PRE + j * P:PRE + (j + 1) * P]; w = w - w.mean()
            cc = np.fft.irfft(np.fft.rfft(w) * np.conj(np.fft.rfft(ref)), P).max()
            c = min(c, cc / (np.sqrt(np.dot(w, w) * np.dot(ref, ref)) + 1e-30))
        ok.append(c)
    h = SMOOTH // 2
    ok = [np.median(ok[max(0, j - h):j + h + 1]) >= THR for j in range(len(ok))]
    k = final_run(ok)
    return k if k >= 0 else None


def drive(bow, beta):
    """The model's bridge and nut forces and slip flag (96 kHz) for a measured bow (5 kHz pairs)."""
    fd, bf = tempfile.mkstemp(suffix=".f32"); os.close(fd)
    fd, of = tempfile.mkstemp(suffix=".f32"); os.close(fd)
    np.ascontiguousarray(bow, dtype=np.float32).tofile(bf)
    r = subprocess.run([mw.LAB, "drive", "1", "43", f"{beta:.5f}", bf, of, *mw.MODEL], capture_output=True, text=True,
                       check=True, env={**os.environ, "SM_INSTRUMENT": "cello", **mw.SYNTH_ENV})
    sr = float(r.stdout.split()[0])
    x = np.fromfile(of, np.float32).reshape(-1, 3)
    os.unlink(bf); os.unlink(of)
    return x, sr


ARR = None   # the store's reader (load(): memory-mapped), set in main


def one(rec):
    att, bow = ARR(rec, "attack"), ARR(rec, "bow")
    w0, w1 = rec["window"]
    att = att[:w1]
    rob = to_helmholtz(att[:, 0], att[:, 1])
    x, sr = drive(bow, rec["beta"])
    b = resample_poly(x[:, 0].astype(float), SR, int(sr)); nu = resample_poly(x[:, 1].astype(float), SR, int(sr))
    n = min(len(att), len(b))
    att = att[:n]
    # the model's steady regime in the robot's window
    seg = b[w0:min(w1, n)]
    reg = mw.regime(mw.analyse(seg, SR)) if len(seg) > 0.3 * SR and np.std(seg) > 1e-6 else "A"
    a, m = b[:n], nu[:n]
    m = m * (np.std(att[-15000:, 1]) / max(np.std(m[-15000:]), 1e-9))   # the nut's scale doesn't matter: matched
    rng = np.random.default_rng(rec["i"])
    a = a + rng.normal(0, np.std(att[:2000, 0]), n); m = m + rng.normal(0, np.std(att[:2000, 1]), n)
    return dict(run=rec["run"], i=rec["i"], beta=rec["beta"], force=rec["force"], vb=rec["vb"], accel=rec["accel"],
                speed=rec["speed"], robot=rob, model=to_helmholtz(a, m), model_regime=reg)


SPEEDS = {"v1": 0.05, "v2": 0.1, "v3": 0.2}   # the runs' bow speeds, as measured (the record's folder names differ)


def main():
    global ARR
    regime = {(r["run"], int(r["i"])): r["regime"] for r in csv.DictReader(open(mw.src))}
    recs, ARR = load(STORE)
    jobs = [dict(r, speed=SPEEDS.get(r["run"][-2:], round(r["vb"], 2))) for r in recs
            if "attack" in r and r["beta"] <= mw.bmax and r.get("accel") == r.get("accel")]
    with cf.ThreadPoolExecutor(max_workers=os.cpu_count() or 2) as ex:
        res = list(ex.map(one, jobs))
    for r in res:
        r["robot_regime"] = regime.get((r["run"], r["i"]), "?")
    cfg = "bare string" if mw.BARE else "as the synth runs the string"
    print(f"{len(res)} takes (beta <= {mw.bmax}); the model's open G {cfg}, driven by each take's own bow.")
    speeds = sorted({r["speed"] for r in res})
    BB = ((0.02, 0.045), (0.045, 0.07), (0.07, 0.1), (0.1, 0.14), (0.14, 0.21))
    for v in speeds:
        print(f"\n{v * 100:.0f} cm/s: share of takes in Helmholtz, and of those the median periods from the bow moving "
              f"to Helmholtz, robot / model (n takes)")
        fb = ((0.03, 0.3), (0.3, 1.0), (1.0, 2.5), (2.5, 5.0))
        print(f"  {'beta':10s} {'accel m/s2':>11s}" + "".join(f"{f'{lo}-{hi} N':>28s}" for lo, hi in fb))
        for lo_b, hi_b in BB:
            A = [r["accel"] for r in res if r["speed"] == v and lo_b <= r["beta"] < hi_b]
            line = f"  {lo_b:.3f}-{hi_b:.2f} {np.median(A) if A else float('nan'):11.3f}"
            for lo, hi in fb:
                S = [r for r in res if r["speed"] == v and lo_b <= r["beta"] < hi_b and lo <= r["force"] < hi]
                if len(S) < 3:
                    line += f"{'-':>28s}"; continue
                hr = [r["robot"] for r in S if r["robot_regime"] == "H" and r["robot"] is not None]
                hm = [r["model"] for r in S if r["model_regime"] == "H" and r["model"] is not None]
                med = lambda h: f"{np.median(h):3.0f}" if h else "  -"
                line += f"  {len(hr) / len(S):4.0%}/{len(hm) / len(S):4.0%} {med(hr)}/{med(hm)} ({len(S):2d})"
            print(line)
    # where both end in Helmholtz: the same take, robot vs model
    both = [r for r in res if r["robot_regime"] == "H" and r["model_regime"] == "H" and r["robot"] is not None and r["model"] is not None]
    if both:
        d = np.array([r["model"] - r["robot"] for r in both])
        print(f"\nTakes both settle into Helmholtz: {len(both)}; model - robot, periods: median {np.median(d):+.1f}, "
              f"the model slower by > 5 in {np.mean(d > 5):.0%}, faster by > 5 in {np.mean(d < -5):.0%}")
        for v in speeds:
            dv = [r["model"] - r["robot"] for r in both if r["speed"] == v]
            rv = [r["robot"] for r in both if r["speed"] == v]
            mv = [r["model"] for r in both if r["speed"] == v]
            if dv:
                print(f"  {v * 100:.0f} cm/s: robot {np.median(rv):.0f}, model {np.median(mv):.0f} periods (median), "
                      f"model - robot {np.median(dv):+.0f}, n {len(dv)}")
    if JSON:
        json.dump(res, open(JSON, "w"))


if __name__ == "__main__":
    main()
