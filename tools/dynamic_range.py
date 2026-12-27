#!/usr/bin/env python3
"""Dynamic range per string: held notes at velocities 45 / 80 / 110 (pp / mf /
ff) on each string, against the Iowa MIS runs' pp / mf / ff (one string's
chromatic run per file, tools/iowa.py). Prints pp and mf re ff per string, and
each string's ff re the highest string's, for the synth and the recordings.
Levels: the RMS of each note's steady middle (Iowa: the same notes found in
the runs, by pitch; files read raw, not normalised).

    python3 tools/dynamic_range.py --instrument bass --iowa ~/data/iowa/bass-runs/wav/arco [--offsets 2,4,6] [--cache c.json]

--cache keeps the recordings' levels (finding the notes in the runs takes most of the time).
"""
import argparse, os, sys, json, subprocess, tempfile
import numpy as np
from scipy.io import wavfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import iowa
from evalkit import REFERENCE, INSTRUMENTS, OPEN_STRINGS, read

VEL = {"pp": 45, "mf": 80, "ff": 110}


def raw(path):
    sr, x = wavfile.read(path)
    x = x.astype(float)
    return sr, x.mean(axis=1) if x.ndim > 1 else x


def db(x):
    return 20 * np.log10(np.sqrt(np.mean(x ** 2)) + 1e-12)


def synth_level(R, inst, s, note, vel):
    sc = {"patch": REFERENCE, "length": 3.0, "params": {"instrument": inst, "string.select": s + 1, "room.mix": 0},
          "events": [{"t": 0.1, "on": note, "vel": vel}, {"t": 2.6, "off": note}]}
    with tempfile.TemporaryDirectory() as tmp:
        p, w = os.path.join(tmp, "s.json"), os.path.join(tmp, "s.wav")
        json.dump(sc, open(p, "w"))
        subprocess.run([R, p, "--out", w], check=True, capture_output=True)
        sr, x = read(w)
    return db(x[int(1.0 * sr):int(2.2 * sr)])


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--instrument", default="bass")
    ap.add_argument("--iowa", required=True)
    ap.add_argument("--render", default="build/stringmodel_render")
    ap.add_argument("--offsets", default="2,4,6", help="semitones above each open string (synth)")
    ap.add_argument("--cache", help="json file for the recordings' levels (written if missing)")
    a = ap.parse_args()
    inst = INSTRUMENTS[a.instrument]
    opens, names = OPEN_STRINGS[a.instrument]
    offs = [int(o) for o in a.offsets.split(",")]
    real = {(s, d): [] for s in range(4) for d in VEL}
    d0 = os.path.expanduser(a.iowa)
    cached = a.cache and os.path.exists(a.cache)
    if cached:
        for k, v in json.load(open(a.cache)).items():
            s_, d_ = k.split(":")
            real[(int(s_), d_)] = v
    for f in (sorted(os.listdir(d0)) if not cached else []):
        info = iowa.parse(f)
        if not info or info[2] not in VEL:
            continue
        sr, x = raw(os.path.join(d0, f))
        for n, s, dyn, t0, t1 in iowa.iowa_notes(os.path.join(d0, f)):
            if t1 - t0 < 0.6 or not (opens[s] <= n <= opens[s] + 7):
                continue
            m0, m1 = t0 + 0.3 * (t1 - t0), t0 + 0.7 * (t1 - t0)
            real[(s, dyn)].append(db(x[int(m0 * sr):int(m1 * sr)]))
    if a.cache and not cached:
        json.dump({f"{s_}:{d_}": v for (s_, d_), v in real.items()}, open(a.cache, "w"))
    syn = {(s, d): [synth_level(a.render, inst, s, opens[s] + o, VEL[d]) for o in offs] for s in range(4) for d in VEL}
    med = lambda v: float(np.median(v)) if v else float("nan")
    print("per string, first fifth: pp and mf re ff (synth / recordings, dB), notes counted in the recordings")
    for s in range(4):
        r = {d: med(real[(s, d)]) for d in VEL}
        y = {d: med(syn[(s, d)]) for d in VEL}
        print(f"  {names[s]}  pp {y['pp'] - y['ff']:+5.1f} / {r['pp'] - r['ff']:+5.1f}   mf {y['mf'] - y['ff']:+5.1f} / "
              f"{r['mf'] - r['ff']:+5.1f}   ({len(real[(s, 'pp')])}/{len(real[(s, 'mf')])}/{len(real[(s, 'ff')])})")
    print("string balance at ff, re the highest string (synth / recordings, dB)")
    top_s, top_r = med(syn[(3, "ff")]), med(real[(3, "ff")])
    for s in range(3):
        print(f"  {names[s]}  {med(syn[(s, 'ff')]) - top_s:+5.1f} / {med(real[(s, 'ff')]) - top_r:+5.1f}")


if __name__ == "__main__":
    main()
