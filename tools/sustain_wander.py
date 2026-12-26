"""Long-term variety of a held note, vibrato off: Good-sounds notes vs the synth on the same notes.
Per note (from 0.5 s in to 0.3 s before the bow leaves: the level within 6 dB of the note's):
  level    std of the 50 ms level (dB) after removing a quadratic trend
  slow/fast  that level's fluctuation power below 1 Hz vs 1-8 Hz (dB)
  bright   std of partials 4-12 re 1-3 (dB), 100 ms frames, detrended
  partial  median over partials 1-10 of each partial's own std re the note level (dB), 100 ms frames
  pitch    std of the pitch (cents) on 100 ms frames, detrended
usage: python3 -I tools/sustain_wander.py build/stringmodel_render cello [param=value ...]   (needs ~/data/goodsounds)
(docs/MODEL.md "Tone wander"; the Good-sounds notes rated good, close mic, vibrato off in the synth)"""
import sys, os, json, subprocess, tempfile
import numpy as np, soundfile as sf
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import goodsounds as GS

# The settings the reference numbers were measured at (evalkit.REFERENCE), not the synth's defaults.
REFERENCE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "tests", "patches", "reference.json")

INST = {"violin": 0, "cello": 1}


def frames(x, sr, hop):
    h = int(hop * sr)
    return [x[i:i + 2 * h] for i in range(0, len(x) - 2 * h, h)]


def detr(v):
    t = np.arange(len(v))
    return v - np.polyval(np.polyfit(t, v, 2), t)


def measures(x, sr, f0):
    lv = np.array([10 * np.log10(np.mean(f ** 2) + 1e-20) for f in frames(x, sr, 0.025)])
    d = detr(lv)
    P = np.abs(np.fft.rfft(d * np.hanning(len(d)))) ** 2
    fm = np.fft.rfftfreq(len(d), 0.025)
    slowfast = 10 * np.log10(P[(fm > 0.15) & (fm < 1)].sum() / (P[(fm >= 1) & (fm < 8)].sum() + 1e-20))
    H, pitch = [], []
    for f in frames(x, sr, 0.1):
        S = np.abs(np.fft.rfft(f * np.hanning(len(f)), 1 << 15)) ** 2
        fr = np.fft.rfftfreq(1 << 15, 1 / sr)
        hs = []
        for n in range(1, 13):
            b = (fr > n * f0 * 0.97) & (fr < n * f0 * 1.03)
            hs.append(10 * np.log10(S[b].max() + 1e-20))
        H.append(hs)
        k = np.argmax(np.where((fr > f0 * 0.97) & (fr < f0 * 1.03), S, 0) + np.where((fr > 2 * f0 * 0.97) & (fr < 2 * f0 * 1.03), S, 0) * 0)
        # pitch from the 2nd-5th partials' peaks (parabolic), averaged in cents
        cs = []
        for n in range(2, 6):
            b = np.where((fr > n * f0 * 0.97) & (fr < n * f0 * 1.03))[0]
            i = b[np.argmax(S[b])]
            a, bb, c = np.log(S[i - 1] + 1e-30), np.log(S[i] + 1e-30), np.log(S[i + 1] + 1e-30)
            p = 0.5 * (a - c) / (a - 2 * bb + c)
            cs.append(1200 * np.log2((fr[i] + p * (fr[1] - fr[0])) / (n * f0)))
        pitch.append(np.median(cs))
    H = np.array(H)
    tot = 10 * np.log10(np.sum(10 ** (H / 10), axis=1))
    bright = detr(10 * np.log10(np.sum(10 ** (H[:, 3:12] / 10), 1)) - 10 * np.log10(np.sum(10 ** (H[:, 0:3] / 10), 1)))
    part = np.median([np.std(detr(H[:, n] - tot)) for n in range(10)])
    return dict(level=np.std(d), slowfast=slowfast, bright=np.std(bright), partial=part, pitch=np.std(detr(np.array(pitch))))


def rec(inst):
    out = []
    for n in GS.notes(os.path.expanduser("~/data/goodsounds"), inst, klass=GS.GOOD, mic="neumann"):
        x = GS.load(n); on = GS.onset(x) / GS.SR
        h = int(0.025 * GS.SR)
        lv = np.array([10 * np.log10(np.mean(x[i:i + 2 * h] ** 2) + 1e-20) for i in range(0, len(x) - 2 * h, h)])
        pk = np.percentile(lv[int(on / 0.025):], 90)
        end = np.where(lv > pk - 6)[0][-1] * 0.025 - 0.3  # the bow still on, before the release
        if end - on < 2.3: continue
        y = x[int((on + 0.5) * GS.SR):int(end * GS.SR)]
        if len(y) < 1.8 * GS.SR: continue
        out.append((n, measures(y, GS.SR, 440 * 2 ** ((n["midi"] - 69) / 12) * 442 / 440), len(y) / GS.SR))
    return out


def syn(render, inst, recs, extra):
    out = []
    with tempfile.TemporaryDirectory() as t:
        for n, _, L in recs:
            p = {"instrument": INST[inst], "room.mix": 0, "vib.depth": 0, **extra}
            if n["string"] is not None: p["string.select"] = n["string"] + 1
            sc = {"patch": REFERENCE, "length": L + 1.5, "params": p,
                  "events": [{"t": 0, "on": n["midi"], "vel": 80}, {"t": L + 0.9, "off": n["midi"]}]}
            json.dump(sc, open(t + "/s.json", "w"))
            subprocess.run([render, t + "/s.json", "--out", t + "/s.wav"], capture_output=True, check=True)
            y, sr = sf.read(t + "/s.wav"); y = y.mean(1)
            out.append(measures(y[int(0.5 * sr):int((L + 0.5) * sr)], sr, 440 * 2 ** ((n["midi"] - 69) / 12)))
    return out


if __name__ == "__main__":
    render, inst = sys.argv[1], sys.argv[2]
    extra = {k: float(v) for k, v in (a.split("=") for a in sys.argv[3:])}
    R = rec(inst)
    S = syn(render, inst, R, extra)
    keys = ["level", "slowfast", "bright", "partial", "pitch"]
    print(f"{inst}: {len(R)} notes, held {np.median([r[2] for r in R]):.1f} s (median)")
    for k in keys:
        rv = [r[1][k] for r in R]; sv = [s[k] for s in S]
        print(f"  {k:9s} recordings {np.median(rv):6.2f} [{np.percentile(rv,25):5.2f} {np.percentile(rv,75):5.2f}]   synth {np.median(sv):6.2f} [{np.percentile(sv,25):5.2f} {np.percentile(sv,75):5.2f}]")
