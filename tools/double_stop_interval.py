"""How much a held double stop's interval moves (cents std over 100 ms frames, 1-4.5 s), from
the 2nd-3rd partials of each note; and the shared partial's level std (dB) over time: frozen
(small numbers), the shared partials sit in a fixed comb (docs/MODEL.md "Double stops are tuned
by ear"). usage: python3 -I tools/double_stop_interval.py build/stringmodel_render [param=value ...]"""
import sys, json, subprocess, tempfile, numpy as np, soundfile as sf
import os

# The settings the reference numbers were measured at (evalkit.REFERENCE), not the synth's defaults.
REFERENCE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "tests", "patches", "reference.json")
R = sys.argv[1]
extra = {k: float(v) for k, v in (a.split("=") for a in sys.argv[2:])}
CASES = [(0, 62, 66, (5, 4)), (0, 62, 69, (3, 2)), (1, 50, 54, (5, 4)), (1, 50, 57, (3, 2))]
for inst, lo, hi, (nl, nh) in CASES:
    with tempfile.TemporaryDirectory() as t:
        sc = {"patch": REFERENCE, "length": 5, "params": {"instrument": inst, "room.mix": 0, "vib.depth": 0, **extra},
              "events": [{"t": 0, "on": lo, "vel": 80}, {"t": 0, "on": hi, "vel": 80}, {"t": 4.8, "off": lo}, {"t": 4.8, "off": hi}]}
        json.dump(sc, open(t + "/s.json", "w")); subprocess.run([R, t + "/s.json", "--out", t + "/s.wav"], check=True, capture_output=True)
        y, sr = sf.read(t + "/s.wav"); y = y.mean(1)
    fl, fh = 440 * 2 ** ((lo - 69) / 12), 440 * 2 ** ((hi - 69) / 12)
    iv, co = [], []
    for t0 in np.arange(1.0, 4.4, 0.1):
        seg = y[int(t0 * sr):int((t0 + 0.2) * sr)]
        S = np.abs(np.fft.rfft(seg * np.hanning(len(seg)), 1 << 18)); f = np.fft.rfftfreq(1 << 18, 1 / sr)
        def pk(f0, n):
            b = np.where((f > n * f0 * 0.99) & (f < n * f0 * 1.01))[0]; i = b[np.argmax(S[b])]
            a, bb, c = np.log(S[i - 1]), np.log(S[i]), np.log(S[i + 1]); p = 0.5 * (a - c) / (a - 2 * bb + c)
            return (f[i] + p * (f[1] - f[0])) / n
        a = np.median([pk(fl, n) for n in (2, 3) if n % nl]); b = np.median([pk(fh, n) for n in (2, 3) if n % nh])
        iv.append(1200 * np.log2(b / a))
        k = np.where((f > nl * fl * 0.995) & (f < nl * fl * 1.005))[0]; co.append(10 * np.log10(S[k].max() ** 2))
    print(f"inst {inst} {lo}-{hi}: interval std {np.std(iv):.2f} cents, shared partial {nl}x level std {np.std(co):.2f} dB")
