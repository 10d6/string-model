#!/usr/bin/env python3
"""Sul ponticello through the synth.

Default: held notes at Contact Point 0 / 0.5 / 0.85 (the preset) / 1 / -0.85 (tasto), per dynamic (--instrument violin / cello /
viola / bass: four open strings and one note above). Reports, per contact point:
  lvl   level re the same note at contact 0 (dB)
  h1    the 1st partial re the whole tone (dB): multiple slipping weakens it
  dom   the strongest partial (KB §1.2, §11.2: n slips, the n-th partial)
  hnr   harmonic-to-noise ratio, 80 Hz-12 kHz (dB): low = raucous, "crunchy"
  ct    pitch (cents): open strings carry the bow allowance (contactForceOct)

Against recordings, with instrument-research's measures (`measure`, the same maths as
tools/analysis/ponticello_goodsounds.py; sul_ponticello.md §3):
  --poppy       the violin at pp (0.24): contact 0.85 and 1 vs 0, note by note on Poppy Crum's
                pairs (sounding pitches from the CSV), against the recordings' sul pont - normal (§3.2)
  --goodsounds  the cello's open strings at p / mf / f (0.35 / 0.571 / 0.681): contact -0.85 / 0 / 0.85
                as tasto / middle / ponticello, against the Good-sounds cellist (speeds pooled; §3.1)
  --csv DIR     instrument-research's data/articulation_measurements (default: ../instrument-research/...)
  --style S     Ponticello Style for every render (0 ordinario .. 1 glassy, the default)
  --param ID=V  any parameter for every render (repeatable)

Use after changing the contact law (Performer::contactForceOct), the force law or friction.
  python3 tools/ponticello.py [--instrument cello] [--poppy | --goodsounds]   (RENDER=... to pick a build)"""
import collections
import csv
import os
import sys
import numpy as np
from evalkit import REFERENCE, render, pitch, cents, mtof, level_db

HERE = os.path.dirname(os.path.abspath(__file__))
args = sys.argv[1:]
INST = {"violin": 0, "cello": 1, "viola": 2, "bass": 3}
inst = next((INST[a] for a in args if a in INST), 0)   # --instrument NAME (default: the violin)
cello = inst == 1
CSV = os.path.join(HERE, "..", "..", "instrument-research", "data", "articulation_measurements")
if "--csv" in args:
    CSV = args[args.index("--csv") + 1]
STYLE = {"bow.pontStyle": float(args[args.index("--style") + 1])} if "--style" in args else {}
for i, a_ in enumerate(args):          # --param ID=VALUE (repeatable): any parameter, every render
    if a_ == "--param":
        k, v = args[i + 1].split("=")
        STYLE[k] = float(v)
HOLD, GAP = 2.2, 0.4
BAND = (50.0, 10000.0)


def partials(seg, sr, f0):
    S = np.abs(np.fft.rfft(seg * np.hanning(len(seg)))) ** 2
    f = np.fft.rfftfreq(len(seg), 1 / sr)
    band = (f > 80) & (f < 12000)
    harm = np.zeros_like(band)
    for k in range(1, int(12000 / f0) + 1):
        harm |= np.abs(f - k * f0) < max(6, 0.025 * f0)
    amps = [S[np.abs(f - k * f0) < max(6, 0.025 * f0)].sum() for k in range(1, 21)]
    tot = S[band].sum()
    hnr = 10 * np.log10(S[band & harm].sum() / S[band & ~harm].sum())
    return 10 * np.log10(amps[0] / tot), int(np.argmax(amps)) + 1, hnr


def measure(y, sr, f0):
    """instrument-research's measures (ponticello_goodsounds.py `measure`, on an array): the middle
    half of the note above 10% of its peak power; f0 refined from partials 2-6; bands re the total
    50 Hz-10 kHz power; centroid in harmonics; harmonic-to-noise with +-0.12 f0 around each partial."""
    env = np.convolve(y ** 2, np.ones(2048) / 2048, "same")
    on = np.where(env > 0.1 * env.max())[0]
    a, b = on[0], on[-1]
    seg = y[a + (b - a) // 4: b - (b - a) // 4]
    P = np.abs(np.fft.rfft(seg * np.hanning(len(seg)))) ** 2
    fr = np.fft.rfftfreq(len(seg), 1 / sr)
    est = []
    for k in range(2, 7):
        m = (fr > k * f0 * 0.98) & (fr < k * f0 * 1.02)
        est.append(fr[m][np.argmax(P[m])] / k)
    f0 = float(np.median(est))
    band = (fr > BAND[0]) & (fr < BAND[1])
    harm = np.zeros_like(band)
    H = []
    for k in range(1, int(BAND[1] / f0)):
        m = (fr > (k - 0.12) * f0) & (fr < (k + 0.12) * f0)
        harm |= m
        H.append(P[m].sum())
    H = np.array(H)
    tot = P[band].sum()
    db = lambda x: 10 * np.log10(x + 1e-30)
    return dict(level_db=db(tot), h1_re_total_db=db(H[0] / tot), h5_10_re_total_db=db(H[4:10].mean() / tot),
                h15_30_re_total_db=db(H[14:30].mean() / tot) if len(H) > 14 else float("nan"),
                centroid_harmonics=(fr[band] * P[band]).sum() / tot / f0,
                hnr_db=db(P[band & harm].sum() / P[band & ~harm].sum()))


KEYS = (("level_db", "level"), ("h1_re_total_db", "H1"), ("h5_10_re_total_db", "H5-10"),
        ("h15_30_re_total_db", "H15-30"), ("centroid_harmonics", "centroid"), ("hnr_db", "HNR"))


def notes(ns, params, hold=3.0, gap=0.6):
    """Render held notes one after another; returns each note's samples."""
    ev, t = [], 0.0
    for n in ns:
        ev += [{"t": t, "on": n, "vel": 80}, {"t": t + hold, "off": n}]
        t += hold + gap
    base = {"room.mix": 0, "vib.depth": 0, "finger.style": 0, "finger.avoidOpen": 0, "bow.velSens": 0, **STYLE}
    sr, x = render({"patch": REFERENCE, "length": t + 0.5, "params": {**base, **params}, "events": ev})
    return sr, [x[int(i * (hold + gap) * sr):int((i * (hold + gap) + hold) * sr)] for i in range(len(ns))]


def mean_sd(v):
    v = np.array([x for x in v if np.isfinite(x)])
    return (f"{v.mean():+6.2f} ± {v.std():4.2f} (n={len(v)})") if len(v) else "   -"


def poppy():
    rows = list(csv.DictReader(open(os.path.join(CSV, "ponticello_poppy_violin.csv"))))
    by = collections.defaultdict(dict)
    for r in rows:
        by[r["take"]][r["technique"]] = r
    pairs = [(t, d) for t, d in sorted(by.items()) if "norm" in d and "sul_pont" in d]
    ns = [int(round(69 + 12 * np.log2(float(d["norm"]["f0_hz"]) / 440))) for _, d in pairs]
    rec = {k: [float(d["sul_pont"][k]) - float(d["norm"][k]) for _, d in pairs] for k, _ in KEYS}
    print(f"Violin, pp (dynamics 0.24), {len(ns)} of Poppy Crum's pairs (notes {min(ns)}-{max(ns)}): sul pont - normal")
    out = {}
    for c in (0.0, 0.85, 1.0):
        sr, segs = notes(ns, {"instrument": 0, "bow.dynamics": 0.24, "bow.contact": c})
        out[c] = [measure(s, sr, mtof(n)) for s, n in zip(segs, ns)]
    print(f"  {'':9s} {'recordings':>24s} {'synth 0.85':>24s} {'synth 1':>24s}")
    for k, name in KEYS:
        syn = [mean_sd([p[k] - o[k] for p, o in zip(out[c], out[0.0])]) for c in (0.85, 1.0)]
        print(f"  {name:9s} {mean_sd(rec[k]):>24s} {syn[0]:>24s} {syn[1]:>24s}")
    print("  per note (synth 0.85 - 0): " + " ".join(
        f"{n}:{p['h1_re_total_db'] - o['h1_re_total_db']:+.0f}/{p['hnr_db'] - o['hnr_db']:+.0f}"
        for n, p, o in zip(ns, out[0.85], out[0.0])) + "  (H1/HNR dB)")


def goodsounds():
    rows = list(csv.DictReader(open(os.path.join(CSV, "ponticello_goodsounds_cello.csv"))))
    DYN = {"p": 0.35, "mf": 0.571, "f": 0.681}
    POS = {"tasto": -0.85, "middle": 0.0, "ponticello": 0.85}
    OPEN = {"C": 36, "G": 43, "D": 50, "A": 57}
    rec = collections.defaultdict(list)          # (string, dyn, pos) -> rows, speeds pooled
    for r in rows:
        rec[(r["string"], r["dynamics"], r["bridge_position"])].append(r)
    syn = {}
    for d, dv in DYN.items():
        for pos, c in POS.items():
            sr, segs = notes(list(OPEN.values()), {"instrument": 1, "bow.dynamics": dv, "bow.contact": c})
            for (s, n), seg in zip(OPEN.items(), segs):
                syn[(s, d, pos)] = measure(seg, sr, mtof(n))
    for pos in ("ponticello", "tasto"):
        print(f"Cello open strings, {pos} - middle (recordings: one cellist, speeds pooled; synth: contact {POS[pos]:+.2f})")
        print(f"  {'':6s}" + "".join(f"{name:>16s}" for _, name in KEYS))
        for s in "CGDA":
            for d in DYN:
                r = [np.mean([float(x[k]) for x in rec[(s, d, pos)]]) - np.mean([float(x[k]) for x in rec[(s, d, "middle")]]) for k, _ in KEYS]
                y = [syn[(s, d, pos)][k] - syn[(s, d, "middle")][k] for k, _ in KEYS]
                print(f"  {s} {d:3s} " + "".join(f"{a:+7.1f} /{b:+6.1f} " for a, b in zip(r, y)))
        print("  (each cell: recording / synth)")
    for pos in ("ponticello", "tasto"):
        print(f"Means over strings, by dynamic (recording / synth), {pos} - middle:")
        for d in DYN:
            r = [np.mean([np.mean([float(x[k]) for x in rec[(s, d, pos)]]) - np.mean([float(x[k]) for x in rec[(s, d, 'middle')]]) for s in "CGDA"]) for k, _ in KEYS]
            y = [np.mean([syn[(s, d, pos)][k] - syn[(s, d, 'middle')][k] for s in "CGDA"]) for k, _ in KEYS]
            print(f"  {d:3s} " + "  ".join(f"{name} {a:+.1f}/{b:+.1f}" for (_, name), a, b in zip(KEYS, r, y)))


def default():
    NOTES = {0: (55, 62, 69, 76, 83), 1: (36, 43, 50, 57, 64), 2: (48, 55, 62, 69, 76), 3: (28, 33, 38, 43, 50)}[inst]
    CONTACTS = (0.0, 0.5, 0.85, 1.0, -0.85)   # levels re the first (contact 0); -0.85: sul tasto
    for dyn in (0.25, 0.55, 0.85):
        print(f"dynamics {dyn}")
        ref = {}
        for c in CONTACTS:
            ev, t = [], 0.0
            for n in NOTES:
                ev += [{"t": t, "on": n, "vel": 80}, {"t": t + HOLD, "off": n}]
                t += HOLD + GAP
            sr, x = render({"patch": REFERENCE, "length": t + 0.5,
                            "params": {"room.mix": 0, "vib.depth": 0, "finger.style": 0, "finger.avoidOpen": 0,
                                       "bow.dynamics": dyn, "bow.contact": c, "instrument": inst, **STYLE},
                            "events": ev})
            row = []
            for i, n in enumerate(NOTES):
                seg = x[int((i * (HOLD + GAP) + 0.8) * sr):int((i * (HOLD + GAP) + 2.0) * sr)]
                f = pitch(seg, sr, mtof(n), harmonics=(1, 2, 3, 4))
                lvl = level_db(seg)
                ref.setdefault(n, lvl)
                h1, dom, hnr = partials(seg, sr, f)
                row.append(f"{n}: lvl {lvl - ref[n]:+5.1f} h1 {h1:6.1f} dom {dom:2d} hnr {hnr:4.1f} ct {cents(f, mtof(n)):+5.1f}")
            print(f"  contact {c:4.2f}  " + " | ".join(row))


if "--poppy" in args:
    poppy()
elif "--goodsounds" in args:
    goodsounds()
else:
    default()
