#!/usr/bin/env python3
"""Per-partial damping of plucked notes: each partial's decay rate after the pluck, as Q
(= pi f tau, tau the amplitude time constant), real against the synth on the same notes.

A plucked string rings freely, so its partials' decay is the string's own damping on the
instrument: the string, the bridge and body, and the finger on stopped notes (KB §2.3:
Valette-Cuesta, 1/Q = 1/Q_air + 1/Q_visco + 1/Q_thermo; a partial's Q depends on its
frequency). Recordings: the Philharmonia pizz-normal notes (--data) and/or VSCO's
(--vsco). For each partial: the STFT magnitude at n f0 (46 ms window, 10 ms hop), a straight
line fitted to its dB level from 30 ms after its peak over its first 25 dB of decay (while
12 dB above the noise floor; at least 40 ms), the slope -> tau -> Q.

    python3 tools/partial_q.py --data ~/data/phil/wav [--vsco <VSCO Pizz dir>] [--render R]
    python3 tools/partial_q.py --instrument cello --iowa ~/data/iowa/cello/wav/pizz [--dyn mf]
    python3 tools/partial_q.py --instrument viola --iowa ~/data/iowa/viola/wav/pizz,~/data/iowa/viola-pre2012/wav/pizz --dyn mf,ff

--iowa: the University of Iowa MIS pizzicato files (one string's run per file, tools/iowa.py),
each note rendered on the same string. --instrument cello|viola: that instrument's notes and open strings (the
cello's with a band below 150 Hz; the bass's with one below 150 Hz, longer windows and
up to 40 partials, as instrument-research's --low).
    python3 tools/partial_q.py --instrument bass --iowa ~/data/iowa/bass/wav/pizz,~/data/iowa/bass-runs/wav/pizz --dyn mf,ff
"""
import argparse, json, os, re, subprocess, sys, tempfile
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import iowa
from evalkit import REFERENCE, INSTRUMENTS, OPEN_STRINGS
from scipy.io import wavfile
from scipy.signal import stft

NAMES = {"C": 0, "D": 2, "E": 4, "F": 5, "G": 7, "A": 9, "B": 11}
BANDS = [(150, 500), (500, 1000), (1000, 2000), (2000, 4000), (4000, 8000)]


def midi(name):
    m = re.match(r"([A-G])(s?)(\d)$", name)
    return 12 * (int(m.group(3)) + 1) + NAMES[m.group(1)] + (1 if m.group(2) else 0)


def load(p):
    sr, x = wavfile.read(p)
    x = x.astype(float)
    if x.ndim > 1:
        x = x.mean(axis=1)
    return sr, x / (np.abs(x).max() + 1e-12)


def partial_qs(x, sr, f0, nmax=16, low=False):
    """[(freq, Q)] for partials 1..nmax that decay cleanly. low (the bass,
    instrument-research's --low): a window of at least four periods, zero-padded,
    so partials ~40 Hz apart are resolved."""
    win = int(max(0.046, 4.0 / f0 if low else 0.0) * sr)
    nfft = 1 << int(np.ceil(np.log2(win * 4))) if low else None
    f, t, Z = stft(x, sr, nperseg=win, noverlap=win - int(0.01 * sr), nfft=nfft)
    A = 20 * np.log10(np.abs(Z) + 1e-12)
    floor = np.percentile(A, 20, axis=1)  # per-bin noise floor
    out = []
    for n in range(1, nmax + 1):
        fn = n * f0
        if fn > 9000:
            break
        b = (f > fn * 0.985) & (f < fn * 1.015)
        if not b.any():
            continue
        k = np.where(b)[0]
        lvl = A[k].max(axis=0)
        fl = floor[k].max()
        p = int(np.argmax(lvl[:int(0.3 / 0.01)]))
        if lvl[p] - fl < 25:
            continue
        # The initial decay only: its first 25 dB from the peak, while 12 dB above the floor
        # (a recording's room tail, or a synth's digital silence, must not set the slope).
        s = p + 3
        e = s
        while e < len(lvl) and lvl[e] > max(fl + 12, lvl[p] - 25):
            e += 1
        if e - s < 4:
            continue
        tt, yy = t[s:e], lvl[s:e]
        slope = np.polyfit(tt, yy, 1)[0]  # dB/s, negative
        if slope >= -0.5:
            continue
        tau = 8.686 / -slope
        out.append((fn, np.pi * fn * tau))
    return out


def render(R, note, sr, extra=None):
    with tempfile.TemporaryDirectory() as tmp:
        sp, wp = os.path.join(tmp, "s.json"), os.path.join(tmp, "s.wav")
        json.dump({"patch": REFERENCE, "length": 3.5, "params": {"artic": 4, "room.mix": 0, "out.width": 0, **(extra or {})},
                   "events": [{"t": 0.1, "on": note, "vel": 90}, {"t": 3.0, "off": note}]}, open(sp, "w"))
        subprocess.run([R, sp, "--out", wp, "--sr", str(sr)], check=True, capture_output=True)
        return load(wp)


def _synth_q(job):
    R, n, sr, extra, low = job
    sr2, y = render(R, n, sr, extra)
    return partial_qs(y, sr2, 440 * 2 ** ((n - 69) / 12), 40 if low else 16, low)


def bands(pairs):
    pairs = np.array(pairs) if pairs else np.zeros((0, 2))
    out = []
    for a, b in BANDS:
        m = (pairs[:, 0] >= a) & (pairs[:, 0] < b) if len(pairs) else np.array([], bool)
        out.append(np.median(pairs[m, 1]) if m.sum() >= 3 else np.nan)
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--data", default="")
    ap.add_argument("--vsco", default="")
    ap.add_argument("--render", default="build/stringmodel_render")
    ap.add_argument("--json", default="")
    ap.add_argument("--iowa", default="")
    ap.add_argument("--dyn", default="mf", help="Iowa dynamics to use, e.g. mf or pp,mf,ff")
    ap.add_argument("--instrument", default="violin")
    ap.add_argument("--param", action="append", default=[], help="id=value for the synth's renders")
    ap.add_argument("--cache", default="", help="save / reuse the recordings' side (JSON)")
    ap.add_argument("--every", type=int, default=1, help="every k-th note only (a quick refit)")
    ap.add_argument("--jobs", type=int, default=os.cpu_count() or 1)
    a = ap.parse_args()
    over = {k: float(v) for k, v in (p.split("=") for p in a.param)}
    cello = a.instrument == "cello"
    low = a.instrument == "bass"
    inst = INSTRUMENTS[a.instrument]
    opens = OPEN_STRINGS[a.instrument][0]
    nlo, nhi = {"cello": (36, 84), "viola": (48, 90), "bass": (24, 72)}.get(a.instrument, (55, 96))
    if cello:
        BANDS.insert(0, (60, 150))
    if low:  # the bass doc's bands (§7.5); its singles are unreliable above ~2 kHz
        BANDS.insert(0, (40, 150))
    recs = []
    if a.data:
        for f in sorted(os.listdir(a.data)):
            m = re.match(r"violin_([A-G]s?\d)_025_([a-z-]+)_pizz-normal\.wav$", f)
            if m:
                recs.append(("phil", m.group(1), os.path.join(a.data, f)))
    if a.vsco:
        for f in sorted(os.listdir(a.vsco)):
            m = re.match(r".*_([A-G]s?\d)(?:_[a-z0-9]+)*\.wav$", f.replace("#", "s"))
            if m:
                recs.append(("vsco", m.group(1), os.path.join(a.vsco, f)))
    for d in (os.path.expanduser(p) for p in a.iowa.split(",") if p):
        for f in sorted(os.listdir(d)):
            info = iowa.parse(f)
            if not info or info[2] not in a.dyn.split(","):
                continue
            for n, st, dyn, t0, t1 in iowa.iowa_notes(os.path.join(d, f)):
                recs.append(("iowa", (n, st, max(0.0, t0 - 0.05), t1), os.path.join(d, f)))
    real, synth = {"open": [], "stopped": []}, {"open": [], "stopped": []}
    per = {}
    # --cache FILE: the recordings' side (notes, partial Qs) saved on the first
    # run and reused, so a refit only renders the synth again.
    cached = json.load(open(a.cache)) if a.cache and os.path.exists(a.cache) else None
    jobs = []
    if cached:
        jobs = [tuple(j) for j in cached]
    else:
        cache = {}
        for src, name, path in recs:
            extra = {"instrument": inst, **over} if inst else dict(over)
            if src == "iowa":
                n, st, t0, t1 = name
                if path not in cache:
                    cache = {path: load(path)}
                sr, x = cache[path]
                x = x[int(t0 * sr):int(t1 * sr)]
                extra["string.select"] = st + 1
                name = f"{n}_s{st}_{t0:.0f}"
            else:
                n = midi(name)
                st = -1
                sr, x = load(path)
            if n < nlo or n > nhi:
                continue
            # Iowa notes know their string: a note an open string's pitch played
            # on the string below is stopped
            kind = "open" if (n == opens[st] if src == "iowa" else n in opens) else "stopped"
            f0 = 440 * 2 ** ((n - 69) / 12)
            r = partial_qs(x, sr, f0, 40 if low else 16, low)
            jobs.append((f"{src}_{name}", n, st, kind, min(sr, 48000), r))
        if a.cache:
            json.dump(jobs, open(a.cache, "w"))
    if a.every > 1:
        jobs = jobs[::a.every]
    args = [(a.render, n, sr, dict({"instrument": inst, **over} if inst else over, **({"string.select": st + 1} if st >= 0 else {})),
             low) for key, n, st, kind, sr, r in jobs]
    from multiprocessing import Pool
    with Pool(a.jobs) as pool:
        synths = pool.map(_synth_q, args)
    for (key, n, st, kind, sr, r), s in zip(jobs, synths):
        real[kind] += [tuple(v) for v in r]
        synth[kind] += s
        per[key] = {"real": r, "synth": s}
    print("median partial Q by frequency band (real / synth):")
    print("               " + "".join(f"{f'{lo}-{hi} Hz':>18s}" for lo, hi in BANDS))
    for kind in ("open", "stopped"):
        rb, sb = bands(real[kind]), bands(synth[kind])
        print(f"  {kind:8s}     " + "".join(f"{r:8.0f} / {s:<7.0f}" for r, s in zip(rb, sb)) +
              f"   ({len(real[kind])} / {len(synth[kind])} partials)")
    if a.json:
        json.dump(per, open(a.json, "w"))


if __name__ == "__main__":
    main()
