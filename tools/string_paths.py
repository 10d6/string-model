"""Does a partial's way to the two mics depend on the string that plays it? For each note, every
partial's transfer from one mic to the other, H = <X2 X1*> / <|X1|^2> over the held tone, and
for pairs of partials from different notes within 0.4% in frequency: how far apart their
transfers are (level dB, phase rad), for pairs on the same string vs on different strings.
With one way to the body (the synth's single bridge force) the two groups match; an excess on
different strings is how much the strings' own ways differ (docs/MODEL.md "Double stops").

  python3 -I tools/string_paths.py ~/data/goodsounds cello [--synth build/stringmodel_render]

The recordings: Good-sounds, close (Neumann) and side (AKG) mics of one performance; the synth:
its L and R for the same notes (default mic)."""
import argparse, json, os, subprocess, sys, tempfile
import numpy as np, soundfile as sf

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import goodsounds as gs

BANDS = [(150, 400), (400, 800), (800, 1600), (1600, 3200), (3200, 6000)]
REL = 0.004  # pairs within this relative frequency
LO = 0.0  # ... and at least this far apart (to match the two groups' offsets)


def partials(x1, x2, sr, f0):
    """[(f, H, coherence, level dB)] of the partials of a held tone, two channels."""
    a = gs.onset(x1) if sr == gs.SR else 0
    n1 = len(x1)
    lv = np.convolve(x1 * x1, np.ones(int(0.05 * sr)) / int(0.05 * sr), "same")
    pk = lv[a:].max()
    held = np.where(lv > pk * 10 ** (-0.6))[0]
    s, e = max(held[0], a) + int(0.3 * sr), held[-1] - int(0.2 * sr)
    if e - s < int(0.5 * sr):
        return []
    N = 8192 if f0 < 150 else 4096
    w = np.hanning(N)
    S11 = S22 = S21 = 0
    for t in range(s, e - N, N // 4):
        X1, X2 = np.fft.rfft(x1[t:t + N] * w), np.fft.rfft(x2[t:t + N] * w)
        S11 = S11 + np.abs(X1) ** 2; S22 = S22 + np.abs(X2) ** 2; S21 = S21 + X2 * np.conj(X1)
    f = np.fft.rfftfreq(N, 1 / sr)
    out = []
    for k in range(1, 60):
        fk = k * f0
        if fk > 6000:
            break
        b = np.where(np.abs(f - fk) < 0.03 * fk + 2 * sr / N)[0]
        if len(b) == 0:
            continue
        i = b[np.argmax(S11[b])]
        # sum the peak's main lobe
        j = slice(max(i - 2, 0), i + 3)
        s11, s22, s21 = S11[j].sum(), S22[j].sum(), S21[j].sum()
        coh = np.abs(s21) ** 2 / (s11 * s22 + 1e-30)
        fr = (f[j] * S11[j]).sum() / S11[j].sum()
        out.append((fr, s21 / s11, coh, 10 * np.log10(s11 + 1e-30)))
    # keep partials within 40 dB of the strongest
    if out:
        top = max(o[3] for o in out)
        out = [o for o in out if o[3] > top - 40]
    return out


def f0_of(x, sr, guess):
    N = 1 << 16
    seg = x[len(x) // 4: len(x) // 4 + N]
    S = np.abs(np.fft.rfft(seg * np.hanning(len(seg)), N)); f = np.fft.rfftfreq(N, 1 / sr)
    best, bf = -1, guess
    for c in guess * 2 ** (np.linspace(-60, 60, 121) / 1200):
        v = sum(np.interp(k * c, f, S) for k in range(1, 8))
        if v > best:
            best, bf = v, c
    return bf


def recorded(d, inst):
    ns = [n for n in gs.notes(d, inst) if n["klass"] in gs.GOOD and n["string"] is not None]
    by = {}
    for n in ns:
        by.setdefault((n["pack"], os.path.basename(n["path"])), {})[n["mic"]] = n
    for v in by.values():
        if "neumann" in v and "akg" in v:
            n = v["neumann"]
            x1, sr = sf.read(n["path"]); x2, _ = sf.read(v["akg"]["path"])
            if x1.ndim > 1: x1 = x1.mean(1)
            if x2.ndim > 1: x2 = x2.mean(1)
            m = min(len(x1), len(x2))
            guess = gs.A_REF * 2 ** ((n["midi"] - 69) / 12)
            yield n["midi"], n["string"], x1[:m], x2[:m], sr, f0_of(x1[:m], sr, guess)


def synth(render, inst, notes, extra):
    idx = {"violin": 0, "cello": 1}[inst]
    for midi, string in notes:
        with tempfile.TemporaryDirectory() as t:
            sc = {"patch": "init", "length": 4, "params": {"instrument": idx, "room.mix": 0, **extra},
                  "events": [{"t": 0, "on": midi, "vel": 70}, {"t": 3.5, "off": midi}]}
            json.dump(sc, open(t + "/s.json", "w"))
            subprocess.run([render, t + "/s.json", "--out", t + "/s.wav"], check=True, capture_output=True)
            y, sr = sf.read(t + "/s.wav")
        yield midi, string, y[:, 0], y[:, 1], sr, f0_of(y[:, 0], sr, 440 * 2 ** ((midi - 69) / 12))


def compare(rows, label):
    P = []
    for midi, s, x1, x2, sr, f0 in rows:
        for fr, H, coh, lv in partials(x1, x2, sr, f0):
            if coh > 0.8:
                P.append((fr, H, s, midi))
    P.sort()
    res = {}
    for i in range(len(P)):
        for j in range(i + 1, len(P)):
            if P[j][0] > P[i][0] * (1 + REL):
                break
            if P[i][3] == P[j][3] or P[j][0] < P[i][0] * (1 + LO):
                continue
            r = P[j][1] / P[i][1]
            dd, dp = abs(20 * np.log10(abs(r))), abs(np.angle(r))
            fm = (P[i][0] + P[j][0]) / 2
            same = P[i][2] == P[j][2]
            for bi, (lo, hi) in enumerate(BANDS):
                if lo <= fm < hi:
                    res.setdefault((bi, same), []).append((dd, dp))
    print(f"{label}: {len(P)} partials")
    print("  band Hz      same string: n  |dB|  |rad|     other strings: n  |dB|  |rad|")
    out = {}
    for bi, (lo, hi) in enumerate(BANDS):
        a, b = np.array(res.get((bi, True), [(np.nan, np.nan)])), np.array(res.get((bi, False), [(np.nan, np.nan)]))
        ma, mb = np.median(a, 0), np.median(b, 0)
        out[bi] = (ma, mb, len(a), len(b))
        print(f"  {lo:4d}-{hi:<5d}  {len(a):14d} {ma[0]:5.2f} {ma[1]:5.2f}  {len(b):17d} {mb[0]:5.2f} {mb[1]:5.2f}")
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("data"); ap.add_argument("instrument", choices=["violin", "cello"])
    ap.add_argument("--synth"); ap.add_argument("params", nargs="*")
    ap.add_argument("--band", default="0,0.004", help="relative frequency offsets of the pairs: lo,hi")
    a = ap.parse_args()
    global LO, REL
    LO, REL = map(float, a.band.split(","))
    rows = list(recorded(a.data, a.instrument))
    compare(rows, f"recordings ({a.instrument}, close vs side mic)")
    if a.synth:
        extra = {k: float(v) for k, v in (p.split("=") for p in a.params)}
        compare(list(synth(a.synth, a.instrument, [(r[0], r[1]) for r in rows], extra)), "synth (L vs R)")


if __name__ == "__main__":
    main()
