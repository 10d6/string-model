"""Beating in held double stops (and multis): the level of the band around the partials the two
notes share, its modulation depth (dB, 10th-90th percentile of a 20 ms envelope over 1-4 s) and
regularity (share of that envelope's fluctuation power in its strongest 0.5 Hz bin).
usage: python3 -I tools/double_stop_beats.py build/stringmodel_render [param=value ...]
(docs/MODEL.md "Double stops are tuned by ear")"""
import os, sys, json, subprocess, tempfile
import numpy as np, soundfile as sf
from scipy.signal import butter, sosfiltfilt

# The settings the reference numbers were measured at (evalkit.REFERENCE), not the synth's defaults.
REFERENCE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "tests", "patches", "reference.json")

CASES = [  # instrument, low, high, coinciding partials (n_low, n_high), name
    (0, 62, 69, (3, 2), "violin fifth D4-A4"),
    (0, 62, 66, (5, 4), "violin third D4-F#4"),
    (0, 64, 72, (8, 5), "violin minor sixth E4-C5"),
    (1, 48, 55, (3, 2), "cello fifth C3-G3"),
    (1, 50, 57, (3, 2), "cello fifth D3-A3"),
    (1, 50, 54, (5, 4), "cello third D3-F#3"),
]


def run(render, inst, lo, hi, extra):
    with tempfile.TemporaryDirectory() as t:
        sc = {"patch": REFERENCE, "length": 5.0, "params": {"instrument": inst, "room.mix": 0, **extra},
              "events": [{"t": 0, "on": lo, "vel": 80}, {"t": 0, "on": hi, "vel": 80},
                         {"t": 4.6, "off": lo}, {"t": 4.6, "off": hi}]}
        json.dump(sc, open(t + "/s.json", "w"))
        subprocess.run([render, t + "/s.json", "--out", t + "/s.wav"], capture_output=True, check=True)
        y, sr = sf.read(t + "/s.wav")
    return y.mean(1), sr


def beat(y, sr, f):
    b = sosfiltfilt(butter(4, [f * 0.985, f * 1.015], "bp", fs=sr, output="sos"), y)
    h = int(0.02 * sr)
    seg = b[int(1.0 * sr):int(4.2 * sr)]
    env = np.array([10 * np.log10(np.mean(seg[i:i + h] ** 2) + 1e-20) for i in range(0, len(seg) - h, h // 2)])
    depth = np.percentile(env, 90) - np.percentile(env, 10)
    e = env - env.mean()
    P = np.abs(np.fft.rfft(e * np.hanning(len(e)))) ** 2
    fm = np.fft.rfftfreq(len(e), 0.01)
    k = (fm > 0.2) & (fm < 20)
    i = np.argmax(np.where(k, P, 0))
    reg = P[max(i - 1, 0):i + 2].sum() / P[k].sum()
    return depth, reg, fm[i]


if __name__ == "__main__":
    render = sys.argv[1]
    extra = {k: float(v) for k, v in (a.split("=") for a in sys.argv[2:])}
    print("%-26s %10s %11s %9s" % ("", "depth dB", "regularity", "rate Hz"))
    for inst, lo, hi, (nl, nh), name in CASES:
        y, sr = run(render, inst, lo, hi, extra)
        f = nl * 440 * 2 ** ((lo - 69) / 12)
        d, r, fr = beat(y, sr, f)
        print("%-26s %10.1f %11.2f %9.2f" % (name, d, r, fr))
