#!/usr/bin/env python3
"""Period doubling in the attack, and the held tone's regularity, per string and dynamic,
against the Iowa runs (docs/EVALUATION.md "Period doubling and slip regularity").

A string that slips twice per period in a repeating long-short pattern, or irregularly, puts
energy halfway between the harmonics ((n + 1/2) f0). On a low note that is heard as a flutter
at f0/2 (20 Hz on the bass E: the "15-25 Hz roughness" of the bass before the per-string Rosin
Noise). The recordings keep it 20-40 dB under the harmonics from the first 0.1 s; a model
whose attack takes 0.3-0.5 s to reach Helmholtz motion shows ~0 dB there. Per note:

  hh_attack  half-harmonic energy re the harmonics (dB) in the worse of the windows
             0.1-0.35 s and 0.3-0.55 s after the onset
  hh_held    the same 0.8-1.3 s after the onset (or the last 0.5 s of a shorter note)
  ap_held    aperiodicity of the held part (attack_sustain.aperiodicity, dB): slip jitter
             and noise between the harmonics

The synth plays each recorded note on the recording's string, at its dynamic's velocity
(attack_sustain.IOWA_VEL), dry and without vibrato.

    python3 tools/attack_doubling.py --instrument bass --iowa ~/data/iowa/bass-runs/wav/arco [--json a.json]
    python3 tools/attack_doubling.py --instrument cello --iowa ~/data/iowa/cello/wav/arco --strings 0,1
    python3 tools/attack_doubling.py --compare a.json b.json      # two builds

The notes found in each Iowa folder are cached there (.attack_doubling_refs.json).
"""
import argparse, json, os, sys, tempfile
from multiprocessing import Pool
import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import attack_sustain as AS  # noqa: E402

SR = AS.SR
STRING_NAMES = {"violin": "GDAE", "viola": "CGDA", "cello": "CGDA", "bass": "EADG"}


def half_harmonics(seg, f0, fmax=2000.0):
    """Energy at (n + 1/2) f0 re the energy at n f0 (dB), each summed over +-6 % of f0."""
    n = len(seg)
    X = np.abs(np.fft.rfft(seg * np.hanning(n))) ** 2
    df = SR / n

    def at(f):
        return X[max(int((f - 0.06 * f0) / df), 1):int((f + 0.06 * f0) / df) + 1].sum()

    top = int(fmax / f0)
    h = sum(at(k * f0) for k in range(1, top))
    s = sum(at((k + 0.5) * f0) for k in range(0, top - 1))
    return float(10 * np.log10(s / h + 1e-30))


def features(x, f0):
    on, rel = AS.marks(x)
    if rel - on < 0.6:
        return None
    w = lambda a, b: x[int((on + a) * SR):int((on + b) * SR)]
    att = max(half_harmonics(w(0.1, 0.35), f0), half_harmonics(w(0.3, 0.55), f0))
    a, b = (0.8, 1.3) if rel - on >= 1.35 else (rel - on - 0.55, rel - on - 0.05)
    held = w(a, b)
    return dict(hh_attack=att, hh_held=half_harmonics(held, f0), ap_held=AS.aperiodicity(held, f0))


def one(job):
    ref, tool, instrument, params, tmp = job
    x = AS.load(ref["path"])[int(ref["seg"][0] * SR):int(ref["seg"][1] * SR)]
    f0 = AS.mtof(ref["midi"])
    r = features(x, f0)
    if r is None:
        return ref, None, None
    on, rel = AS.marks(x)
    y = AS.render(tool, instrument, params, ref, max(rel - on, 1.4), SR, tmp)
    return ref, r, features(y, f0)


def table(rows, instrument):
    names = STRING_NAMES[instrument]
    print(f"{'string':6s} {'dyn':3s} {'n':>3s} | {'hh attack rec/syn':>18s} | {'hh held rec/syn':>16s} | {'aperiodicity rec/syn':>20s}")
    for s in sorted({r["string"] for r in rows}):
        for dyn in ("pp", "mf", "ff"):
            rr = [r for r in rows if r["string"] == s and r["dyn"] == dyn]
            if not rr:
                continue
            m = lambda src, k: np.nanmedian([np.nan if r[src][k] is None else r[src][k] for r in rr])
            print(f"{names[s]:6s} {dyn:3s} {len(rr):3d} | {m('rec', 'hh_attack'):8.1f} {m('syn', 'hh_attack'):8.1f} | "
                  f"{m('rec', 'hh_held'):7.1f} {m('syn', 'hh_held'):7.1f} | {m('rec', 'ap_held'):9.1f} {m('syn', 'ap_held'):9.1f}")
    bad = [r for r in rows if r["syn"]["hh_attack"] > -15]
    print(f"notes whose attack is period-doubled (synth half-harmonics above -15 dB): {len(bad)} of {len(rows)}"
          + (": " + " ".join(f"{r['midi']}{r['dyn']}" for r in bad) if bad else ""))


def compare(a, b, instrument):
    A = {(r["midi"], r["dyn"], r["string"]): r for r in json.load(open(a))["rows"]}
    B = {(r["midi"], r["dyn"], r["string"]): r for r in json.load(open(b))["rows"]}
    names = STRING_NAMES[instrument]
    keys = sorted(set(A) & set(B))
    print(f"{'string':6s} {'dyn':3s} | hh attack  a -> b (rec) | hh held  a -> b | aperiodicity  a -> b (rec)")
    for s in sorted({k[2] for k in keys}):
        for dyn in ("pp", "mf", "ff"):
            kk = [k for k in keys if k[2] == s and k[1] == dyn]
            if not kk:
                continue
            m = lambda D, src, f: np.nanmedian([np.nan if D[k][src][f] is None else D[k][src][f] for k in kk])
            print(f"{names[s]:6s} {dyn:3s} | {m(A, 'syn', 'hh_attack'):6.1f} -> {m(B, 'syn', 'hh_attack'):6.1f} ({m(A, 'rec', 'hh_attack'):6.1f}) | "
                  f"{m(A, 'syn', 'hh_held'):6.1f} -> {m(B, 'syn', 'hh_held'):6.1f} | "
                  f"{m(A, 'syn', 'ap_held'):6.1f} -> {m(B, 'syn', 'ap_held'):6.1f} ({m(A, 'rec', 'ap_held'):6.1f})")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--instrument", default="bass", choices=list(STRING_NAMES))
    ap.add_argument("--iowa", help="Iowa run folders (comma-separated)")
    ap.add_argument("--render", default="build/stringmodel_render")
    ap.add_argument("--strings", default="0,1", help="strings to test, lowest = 0 (default: the two lowest)")
    ap.add_argument("--span", type=int, default=7, help="semitones above each open string (default 7: a fifth)")
    ap.add_argument("--dyn", default="pp,mf,ff")
    ap.add_argument("--param", action="append", default=[], help="k=v synth parameter, repeatable")
    ap.add_argument("--json")
    ap.add_argument("--compare", nargs=2, metavar=("A", "B"))
    a = ap.parse_args()
    if a.compare:
        compare(*a.compare, a.instrument)
        return
    strings = [int(s) for s in a.strings.split(",")]
    from evalkit import OPEN_STRINGS
    opens = OPEN_STRINGS[a.instrument][0]
    refs = []
    for d in a.iowa.split(","):
        d = os.path.expanduser(d)
        cache = os.path.join(d, ".attack_doubling_refs.json")  # finding the notes in the runs takes minutes
        if os.path.exists(cache):
            refs += json.load(open(cache))
        else:
            rr = AS.iowa_refs(d, None)
            json.dump(rr, open(cache, "w"))
            refs += rr
    refs = [r for r in refs if r["string"] in strings and r["dyn"] in a.dyn.split(",")
            and 0 <= r["midi"] - opens[r["string"]] <= a.span]
    params = {k: float(v) for k, v in (p.split("=") for p in a.param)}
    tmp = tempfile.mkdtemp()
    with Pool(min(os.cpu_count() or 2, 4)) as pool:
        out = pool.map(one, [(r, a.render, a.instrument, params, tmp) for r in refs])
    rows = [dict(midi=r["midi"], dyn=r["dyn"], string=r["string"], rec=mr, syn=ms) for r, mr, ms in out if mr and ms]
    table(rows, a.instrument)
    if a.json:
        json.dump({"instrument": a.instrument, "rows": rows}, open(a.json, "w"))


if __name__ == "__main__":
    main()
