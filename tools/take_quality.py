#!/usr/bin/env python3
"""How steady is each recorded take? Screens the recordings the model is fitted to
(docs/EVALUATION.md "Unsteady takes").

The owner heard Iowa takes drift in pitch, slip, and wander between ponticello and tasto.
Per note, over its held part (0.3 s after the onset until 0.1 s before the release, or
until its level or its treble stays 6 dB under the note's own for 150 ms, or the pitch
leaves it for 50 ms), with make_onsets.track_f0:

  cents   the held pitch re the note's name (median; a wrong label or a wrong note shows
          as |cents| > 60)
  drift   max - min of the pitch smoothed over 250 ms (cents): the pitch walking
  wobble  sd of the pitch around that line (cents): vibrato, or a shaky hand
  glitch  20 ms frames per second whose level falls 6 dB under, or whose 2-8 kHz rises
          8 dB over, the running 250 ms median: slips, catches, crunches
  wander  sd of the treble tilt (2-6 kHz re 0.2-1 kHz, dB), smoothed over 250 ms: the
          sound point or the bow's pressure moving within the note

A take is flagged (and the fitting tools' --screen skips it) when |cents| > 60, drift >
25 cents, glitch > 1 per second or wander > 3 dB. Flagged: the bigcat cello (a curated
sample library) 6 %, the Iowa cello 11 %, violas 9-13 %, basses 16-21 % (mostly drift); the
synth is far steadier than any of them (wander ~0.3 dB).

    python3 tools/take_quality.py --instrument cello --iowa ~/data/iowa/cello/wav/arco --bigcat ~/data/bigcat
    python3 tools/take_quality.py --instrument bass --iowa ~/data/iowa/bass-runs/wav/arco --list

Results are cached next to the recordings (.take_quality.v<VERSION>.json per folder; bump
VERSION when the measure changes).
"""
import argparse
import json
import os
import sys
from multiprocessing import Pool

import numpy as np
import scipy.signal as sig
import soundfile as sf

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import make_onsets as MO  # noqa: E402

SR = MO.SR
VERSION = 2
LIMITS = dict(cents=60.0, drift=25.0, glitch=1.0, wander=3.0)
B_LO = sig.butter(4, [200, 1000], "bp", fs=SR, output="sos")
B_HI = sig.butter(4, [2000, 6000], "bp", fs=SR, output="sos")
B_HF = sig.butter(4, [2000, 8000], "bp", fs=SR, output="sos")
FRAME, HOP = 0.02, 0.01


def _median_filter(v, n):
    v = np.asarray(v, float)
    out = np.empty_like(v)
    for i in range(len(v)):
        out[i] = np.nanmedian(v[max(0, i - n // 2):i + n // 2 + 1])
    return out


def measure(x, sr, midi, on, end):
    """The take's steadiness over its held part; x mono, on/end in s. None if too short."""
    if sr != SR:
        x = sig.resample_poly(x, SR, sr)
    x = x[int(on * SR):int(end * SR)]
    a = int(0.3 * SR)
    y = x[a:max(a, len(x) - int(0.1 * SR))]
    if len(y) < int(0.6 * SR):
        return None
    F, H = int(FRAME * SR), int(HOP * SR)
    db = lambda s: 10 * np.log10(np.mean(s ** 2) + 1e-20)
    # where the note ends: its level or its treble 6 dB under the note's own (the bow coming
    # off: the treble dies first) for 150 ms, or the pitch leaving it for 50 ms (a run's
    # next note can start before this one has faded)
    f_guess = MO.mtof(midi)
    f0 = MO.track_f0(y, f_guess, hop=0.01)[::H]  # per sample -> per frame
    c_all = 1200 * np.log2(np.maximum(np.asarray(f0), 1e-6) / f_guess)
    lo, hi, hf = (sig.sosfiltfilt(b, y) for b in (B_LO, B_HI, B_HF))
    idx = list(range(0, len(y) - F, H))
    lv = np.array([db(y[k:k + F]) for k in idx])
    hv = np.array([db(hf[k:k + F]) for k in idx])
    tilt = np.array([db(hi[k:k + F]) - db(lo[k:k + F]) for k in idx])
    m = min(len(lv), len(c_all))
    lv, hv, tilt, c_all = lv[:m], hv[:m], tilt[:m], c_all[:m]
    head = slice(0, min(m, 50))
    off = np.abs(c_all - np.median(c_all[head])) > 80
    run = np.convolve(off.astype(float), np.ones(5), "same") >= 5
    down = (lv < np.median(lv[head]) - 6) | (hv < np.median(hv[head]) - 6)
    down = np.convolve(down.astype(float), np.ones(15), "full")[14:] >= 15  # for 150 ms from here: not a slip
    ends = np.where(down | run)[0]
    n = int(ends[0]) if len(ends) else m
    if n * HOP < 0.5:
        return None
    lv, hv, tilt = lv[:n], hv[:n], tilt[:n]
    span = 25  # 250 ms
    glitch = np.sum((lv < _median_filter(lv, span) - 6) | (hv > _median_filter(hv, span) + 8)) / (n * HOP)
    c = c_all[:n]
    c = c[np.isfinite(c)]
    if len(c) < 20:
        return None
    cs = _median_filter(c, span)
    return dict(cents=float(np.median(c)), drift=float(np.max(cs) - np.min(cs)),
                wobble=float(np.std(c - cs)), glitch=float(glitch),
                wander=float(np.std(_median_filter(tilt, span))), held=float(n * HOP))


def flags(m):
    if m is None:
        return ["short"]
    out = []
    if abs(m["cents"]) > LIMITS["cents"]:
        out.append("pitch")
    for k in ("drift", "glitch", "wander"):
        if m[k] > LIMITS[k]:
            out.append(k)
    return out


def key(ref):
    return f"{os.path.basename(ref['path'])}|{ref['midi']}|{ref.get('seg', '')}"


def _one(ref):
    x, sr = sf.read(ref["path"], always_2d=True, dtype="float64")
    x = x.mean(axis=1)
    if "seg" in ref:
        on, end = ref["seg"]
    else:
        on = MO.onset(x) / sr
        end = len(x) / sr
    return key(ref), measure(x, sr, ref["midi"], on, end)


def screen(refs, jobs=None):
    """{key(ref): metrics or None} for every ref, cached per folder."""
    out, todo = {}, []
    by_dir = {}
    for r in refs:
        by_dir.setdefault(os.path.dirname(r["path"]), []).append(r)
    for d, rr in by_dir.items():
        cp = os.path.join(d, f".take_quality.v{VERSION}.json")
        cache = json.load(open(cp)) if os.path.exists(cp) else {}
        miss = [r for r in rr if key(r) not in cache]
        if miss:
            with Pool(jobs or min(os.cpu_count() or 2, 4)) as p:
                cache.update(dict(p.map(_one, miss)))
            json.dump(cache, open(cp, "w"))
        out.update({key(r): cache[key(r)] for r in rr})
    return out


def keep(refs, jobs=None):
    """The refs whose takes pass the screen, and the ones that don't (with their flags)."""
    q = screen(refs, jobs)
    good, bad = [], []
    for r in refs:
        f = flags(q[key(r)])
        (bad if f else good).append((r, f) if f else r)
    return good, bad


def main():
    import bow_noise as BN
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--instrument", default="cello", choices=list(BN.INSTRUMENT))
    ap.add_argument("--iowa", default="", help="Iowa arco folders, comma-separated")
    ap.add_argument("--bigcat", default="")
    ap.add_argument("--list", action="store_true", help="list every flagged take")
    a = ap.parse_args()
    BN.set_instrument(a.instrument)
    sources = []
    for d in filter(None, a.iowa.split(",")):
        d = os.path.expanduser(d)
        sources.append((f"iowa {os.path.basename(os.path.dirname(os.path.dirname(d.rstrip('/'))))}", BN.refs_iowa(d)))
    if a.bigcat:
        sources.append(("bigcat", BN.refs_bigcat(os.path.expanduser(a.bigcat))))
    print(f"{'source':22s} {'n':>4s} | {'drift c':>11s} | {'wobble':>6s} | {'glitch/s':>9s} | {'wander dB':>9s} | flagged (pitch/drift/glitch/wander)")
    print(f"{'':22s} {'':4s} | {'med  p90':>11s} | {'med':>6s} | {'med  p90':>9s} | {'med  p90':>9s} |")
    for name, refs in sources:
        q = screen(refs)
        ms = [q[key(r)] for r in refs if q[key(r)]]
        p = lambda k, v: np.percentile([m[k] for m in ms], v)
        fl = [flags(q[key(r)]) for r in refs]
        cnt = {k: sum(k in f for f in fl) for k in ("pitch", "drift", "glitch", "wander")}
        nb = sum(bool(f) for f in fl)
        print(f"{name:22s} {len(refs):4d} | {p('drift', 50):5.1f} {p('drift', 90):5.1f} | {p('wobble', 50):6.1f} | "
              f"{p('glitch', 50):4.1f} {p('glitch', 90):4.1f} | {p('wander', 50):4.1f} {p('wander', 90):4.1f} | "
              f"{nb} ({100 * nb / len(refs):.0f}%): {cnt['pitch']}/{cnt['drift']}/{cnt['glitch']}/{cnt['wander']}")
        if a.list:
            for r, f in zip(refs, fl):
                if f:
                    m = q[key(r)] or {}
                    print(f"    {os.path.basename(r['path'])} {r['midi']} {r['dyn']}: {','.join(f)}  "
                          + " ".join(f"{k} {m[k]:.1f}" for k in ("cents", "drift", "glitch", "wander") if k in m))


if __name__ == "__main__":
    main()
