"""A held double stop's shared partial: its level over time in L and R separately, the swing (dB
std) and the L-R correlation. Near 1: it fades in both ears at once, a phaser (docs/MODEL.md
"String paths").
usage: python3 -I tools/double_stop_lr.py build/stringmodel_render [param=value ...]"""
import sys, json, subprocess, tempfile, numpy as np, soundfile as sf
R = sys.argv[1]; extra = {k: float(v) for k, v in (a.split("=") for a in sys.argv[2:])}
CASES = [(0, 62, 66, 5), (0, 62, 69, 3), (1, 50, 54, 5), (1, 50, 57, 3), (0, 67, 74, 3)]
for inst, lo, hi, nl in CASES:
    with tempfile.TemporaryDirectory() as t:
        sc = {"patch": "init", "length": 5, "params": {"instrument": inst, "room.mix": 0, "vib.depth": 0, **extra},
              "events": [{"t": 0, "on": lo, "vel": 80}, {"t": 0, "on": hi, "vel": 80}, {"t": 4.8, "off": lo}, {"t": 4.8, "off": hi}]}
        json.dump(sc, open(t + "/s.json", "w")); subprocess.run([R, t + "/s.json", "--out", t + "/s.wav"], check=True, capture_output=True)
        y, sr = sf.read(t + "/s.wav")
    fl = 440 * 2 ** ((lo - 69) / 12); out = []
    for ch in (0, 1):
        co = []
        for t0 in np.arange(1.0, 4.4, 0.05):
            seg = y[int(t0 * sr):int((t0 + 0.2) * sr), ch]
            S = np.abs(np.fft.rfft(seg * np.hanning(len(seg)), 1 << 17)); f = np.fft.rfftfreq(1 << 17, 1 / sr)
            k = np.where((f > nl * fl * 0.995) & (f < nl * fl * 1.005))[0]; co.append(20 * np.log10(S[k].max()))
        out.append(np.array(co))
    d = out[0] - out[1]
    print(f"inst {inst} {lo}-{hi} {nl}x: L std {out[0].std():.2f} R std {out[1].std():.2f} dB, L-R corr {np.corrcoef(*out)[0,1]:.2f}, L-R diff std {d.std():.2f} dB")
