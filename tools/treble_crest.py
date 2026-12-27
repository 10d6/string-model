#!/usr/bin/env python3
"""How click-like the treble is: crest factor (peak over RMS) above 1 kHz,
per 100 ms of a held note's middle, median per note, for the synth and the
Philharmonia bass (measuring only). A slip whose treble arrives as one sharp
click per period has a high crest; a body that rings after each slip spreads
it into a burst (the recordings: 11-13.5 dB). On the bass's lowest notes the
clicks come slowly enough (33-55 Hz) to be heard as a rattle (docs/MODEL.md
"The double bass", after 11.6).

    python3 tools/treble_crest.py --data ~/data/phil-bass/wav [render ...]

Each render (default build/stringmodel_render) plays the notes at velocities
80 and 105 with the bass preset's vibrato (19 cents, 5.2 Hz), Room 0; the
two are averaged.
"""
import argparse, glob, json, os, subprocess, tempfile
import numpy as np
import soundfile as sf
from scipy.signal import butter, sosfiltfilt

# The settings the reference numbers were measured at (evalkit.REFERENCE), not the synth's defaults.
REFERENCE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "tests", "patches", "reference.json")

NAMES = "C Cs D Ds E F Fs G Gs A As B".split()
NOTES = [28, 29, 31, 33, 35, 38, 40, 43, 45, 47, 50, 52, 55, 59, 62]


def crest(y, sr):
    hp = sosfiltfilt(butter(4, 1000, "hp", fs=sr, output="sos"), y)
    B = int(0.1 * sr)
    c = [20 * np.log10(np.abs(hp[k:k + B]).max() / np.sqrt(np.mean(hp[k:k + B] ** 2)))
         for k in range(0, len(hp) - B, B)]
    return float(np.median(c))


def recorded(data, n):
    nm = NAMES[n % 12] + str(n // 12 - 1)
    r = []
    for dyn in ("mezzo-forte", "forte"):
        for f in glob.glob(os.path.join(data, f"double-bass_{nm}_*_{dyn}_arco-normal.wav")):
            y, sr = sf.read(f, always_2d=True)
            y = y.mean(1)[int(0.4 * sr):int(1.2 * sr)]
            if len(y) > 0.5 * sr:
                r.append(crest(y, sr))
    return float(np.median(r)) if r else float("nan")


def synth(render, vel, tmp):
    ev, t = [], 0.2
    for n in NOTES:
        ev += [{"t": t, "on": n, "vel": vel}, {"t": t + 2.0, "off": n}]
        t += 2.6
    scen = os.path.join(tmp, "crest.json")
    wav = os.path.join(tmp, "crest.wav")
    with open(scen, "w") as fh:
        json.dump({"patch": REFERENCE, "length": t + 0.5, "events": ev,
                   "params": {"instrument": 3, "room.mix": 0, "vib.depth": 19, "vib.rate": 5.2}}, fh)
    subprocess.run([render, scen, "--out", wav, "--sr", "48000"], check=True, capture_output=True)
    y, sr = sf.read(wav, always_2d=True)
    y = y.mean(1)
    return np.array([crest(y[int((0.8 + i * 2.6) * sr):int((2.0 + i * 2.6) * sr)], sr) for i in range(len(NOTES))])


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--data", default=os.path.expanduser("~/data/phil-bass/wav"))
    ap.add_argument("renders", nargs="*", default=["build/stringmodel_render"])
    a = ap.parse_args()
    real = np.array([recorded(a.data, n) for n in NOTES])
    print("note          " + " ".join(f"{n:5d}" for n in NOTES))
    print("Philharmonia  " + " ".join(f"{v:5.1f}" for v in real))
    with tempfile.TemporaryDirectory() as tmp:
        for r in a.renders:
            c = (synth(r, 80, tmp) + synth(r, 105, tmp)) / 2
            d = c - real
            print(f"{r[-13:]:13s} " + " ".join(f"{v:5.1f}" for v in c)
                  + f"   synth - real: E string {np.nanmean(d[:4]):+.1f}, above {np.nanmean(d[4:]):+.1f} dB")


if __name__ == "__main__":
    main()
