#!/usr/bin/env python3
"""The radiation curve the synth needs, measured against real recordings.

For each VSCO-2-CE solo violin "Arco Vib" note (CC0) at p and f, render the
same note through the synth's Pickup output (raw bridge force) at a matching
dynamic, measure both harmonic spectra, and take real - synth per harmonic.
That difference is body + radiation + the library's mics and room, with no
assumption about the bridge force's spectrum (unlike the 1/n assumption
behind the library-mic IR, KB §12.7). Per-note gains are removed by aligning
each note on its harmonics between 0.5 and 3 kHz; the result is the median
per 1/6-octave band.

    python3 tools/radiation_target.py <vsco Arco Vib dir> [render] [out.csv|-] [output mode]
    python3 tools/radiation_target.py --iowa ~/data/iowa/cello/wav/arco [render] [out.csv|-] [output mode]

--iowa: the Iowa MIS arco (anechoic, no vibrato): the cello's runs (pp/mf/ff)
or the viola's or bass's (the 2012 single notes, ff only; the pre-2012 runs), each
note found by tools/iowa.py and rendered on its own string (pp as p, ff as f;
mf skipped, as the violin's measure uses p and f only).
--goodsounds: Good-sounds (tools/goodsounds.py; DIR is ~/data/goodsounds, the instrument
after it, e.g. `--goodsounds ~/data/goodsounds cello`): the notes it rates good, close
Neumann, studio, about mf (velocity 80), each on its labelled string where it has one.
--bigcat: the Karoryfer x bigcat cello (CC0; DIR is ~/data/bigcat): its sustained down-bows,
p/mp/mf/f (velocities as attack_sustain.py's), close-miked, no vibrato, cut mid-bow.
name=value: a parameter for every render (e.g. body.fit=1: the violin's Good-sounds body).
--by-string [--json FILE]: each string's own residual per octave band instead of the target
(one value per note, the median per string, a bootstrap error; "rel" = the string less the
strings' mean), for tools/string_colour.py (docs/MODEL.md "String colour"). VSCO files don't
name the string: each note is taken on its first-position string.
"""
import glob, json, os, re, subprocess, sys, tempfile
import numpy as np
from scipy.io import wavfile

# The settings the reference numbers were measured at (evalkit.REFERENCE), not the synth's defaults.
REFERENCE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "tests", "patches", "reference.json")

# name=value: a parameter for every render (e.g. body.fit=1, Body Fit's second body)
cli = {a.split("=", 1)[0]: float(a.split("=", 1)[1]) for a in sys.argv[1:] if "=" in a and not a.startswith("-")}
argv = [a for a in sys.argv[1:] if a not in ("--iowa", "--goodsounds", "--bigcat", "--by-string") and not ("=" in a and not a.startswith("-"))]
by_string = "--by-string" in sys.argv
json_out = None
if "--json" in argv:
    i = argv.index("--json"); json_out = argv[i + 1]; del argv[i:i + 2]
BANDS_OCT = [125, 250, 500, 1000, 2000, 4000, 8000]
iowa = "--iowa" in sys.argv
gs = "--goodsounds" in sys.argv
bigcat = "--bigcat" in sys.argv
src = argv[0]
gs_inst = argv.pop(1) if gs else None
render = argv[1] if len(argv) > 1 else "build/stringmodel_render"
out_csv = argv[2] if len(argv) > 2 and argv[2] != "-" else None
# Optional 4th argument: render through this output mode instead of the
# Pickup (2), e.g. 3 (Modelled) to check what's left after calibration.
mode = int(argv[3]) if len(argv) > 3 else 2
names = {"C": 0, "D": 2, "E": 4, "F": 5, "G": 7, "A": 9, "B": 11}

def harmonics(x, sr, f0, t0, t1):
    seg = x[int(t0 * sr):int(t1 * sr)]
    S = np.abs(np.fft.rfft(seg * np.hanning(len(seg)), 1 << 18))
    f = np.fft.rfftfreq(1 << 18, 1 / sr)
    out = {}
    for n in range(1, 200):
        fn = n * f0
        if fn > 14000: break
        band = (f > fn * 0.975) & (f < fn * 1.025)   # vibrato-wide
        out[n] = 10 * np.log10(np.sum(S[band] ** 2) + 1e-20)  # energy in the band
    return out

def load(path):
    sr, x = wavfile.read(path)
    x = x.astype(float)
    if x.ndim > 1: x = x.mean(axis=1)
    return sr, x / (np.abs(x).max() + 1e-12)

def notes():
    """(note, dynamic p/f, recording, rate, steady from, to, extra params)."""
    if bigcat:
        sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
        import attack_sustain as AS
        import soundfile as sf
        for r in AS.bigcat_refs(src, None, None):
            x, sr = sf.read(r["path"], dtype="float64")
            x = x.mean(axis=1) if x.ndim > 1 else x
            lv = np.convolve(x * x, np.ones(441) / 441, "same")
            on = np.argmax(lv > lv.max() * 10 ** -2.5) / sr
            dur = len(x) / sr
            if dur - on < 1.2: continue
            yield r["midi"], r["dyn"], x / (np.abs(x).max() + 1e-12), sr, on + 0.3, min(dur - 0.1, on + 1.5), {"instrument": 1}
        return
    if gs:
        sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
        import goodsounds as GS
        for n in GS.notes(src, gs_inst, klass=GS.GOOD, mic="neumann"):
            x = GS.load(n)
            on = GS.onset(x) / GS.SR
            dur = len(x) / GS.SR
            if dur - on < 1.2: continue
            extra = {"instrument": {"violin": 0, "cello": 1}[gs_inst]}
            if n["string"] is not None: extra["string.select"] = n["string"] + 1
            yield n["midi"], "mf", x / (np.abs(x).max() + 1e-12), GS.SR, on + 0.3, min(dur - 0.3, on + 1.5), extra
        return
    if iowa:
        sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
        import iowa as iw
        iw_inst = {"cello": 1, "viola": 2, "bass": 3}
        for path in sorted(glob.glob(os.path.join(src, "*.wav"))):
            info = iw.parse(path)
            if not info or info[2] == "mf": continue
            sr, x = iw.load(path)
            for note, s, dyn, t0, t1 in iw.iowa_notes(path):
                if t1 - t0 < 0.8: continue
                # the steady middle (the recording's own peak normalisation is per file)
                yield note, "p" if dyn == "pp" else "f", x, sr, t0 + 0.3, min(t1 - 0.2, t0 + 1.5), \
                    {"instrument": iw_inst.get(info[0], 1), "string.select": s + 1}
        return
    for path in sorted(glob.glob(os.path.join(src, "*.wav"))):
        m = re.search(r"_([A-G])(\d)_([pf])\.wav$", path)
        if not m: continue
        note = 12 * (int(m.group(2)) + 1) + names[m.group(1)]
        if note < 55: continue                     # below the violin's G3
        sr, x = load(path)
        # The steady part: from 0.4 s to 1.6 s, or the middle of shorter notes.
        dur = len(x) / sr
        # The files don't say the string: with --by-string, the first-position one (the
        # highest open string at or below the note), as the synth picks.
        extra = {"string.select": 1 + sum(note >= o for o in (62, 69, 76))} if by_string else {}
        yield note, m.group(3), x, sr, min(0.4, dur * 0.25), min(1.6, dur * 0.75), extra

pf, pd, ps, pn = [], [], [], []
note_id = 0
with tempfile.TemporaryDirectory() as tmp:
    for note, dyn, x, sr, t0, t1, extra in notes():
        f0 = 440 * 2 ** ((note - 69) / 12)
        real = harmonics(x, sr, f0, t0, t1)
        scen = {"patch": REFERENCE, "length": 2.0, "params": {"out.mode": mode, "room.mix": 0, **extra, **cli},
                "events": [{"t": 0, "on": note, "vel": {"p": 45, "mp": 60, "mf": 80, "f": 110}[dyn]}, {"t": 1.8, "off": note}]}
        sp = os.path.join(tmp, "s.json"); wp = os.path.join(tmp, "s.wav")
        json.dump(scen, open(sp, "w"))
        subprocess.run([render, sp, "--out", wp], capture_output=True, check=True)
        sr2, y = load(wp)
        ours = harmonics(y, sr2, f0, 0.5, 1.7)
        ns = [n for n in real if n in ours]
        diff = np.array([real[n] - ours[n] for n in ns]); fr = np.array([n * f0 for n in ns])
        mid = (fr >= 500) & (fr <= 3000)
        if mid.sum() < 2: mid = fr >= 0
        diff -= np.median(diff[mid])
        pf.extend(fr); pd.extend(diff); ps.extend([extra.get("string.select", 0) - 1] * len(fr)); pn.extend([note_id] * len(fr)); note_id += 1
pf = np.array(pf); pd = np.array(pd); ps = np.array(ps); pn = np.array(pn)
if by_string:
    # Each string's colour residual per octave band (real - synth; each note aligned on 0.5-3 kHz):
    # one value per note and band (the median of its harmonics there), then per string the median
    # over its notes and a bootstrap standard error; "rel" is the string less the mean of the
    # strings (its own colour, apart from the body's, which all strings share). --json FILE keeps it.
    strs = sorted(s for s in set(ps.tolist()) if s >= 0)
    rng = np.random.default_rng(1)
    res = {}
    for c in BANDS_OCT:
        lo, hi = c * 2 ** -0.5, c * 2 ** 0.5
        for s in strs:
            vals = [np.median(pd[(pn == k) & (pf >= lo) & (pf < hi)]) for k in sorted(set(pn[ps == s].tolist()))
                    if ((pn == k) & (pf >= lo) & (pf < hi)).sum() >= 1]
            if len(vals) >= 3:
                v = np.array(vals)
                se = np.std([np.median(rng.choice(v, len(v))) for _ in range(400)])
                res.setdefault(c, {})[s] = (float(np.median(v)), float(se), len(v))
    print("  band Hz" + "".join(f"   string {s}: dB (se, notes) rel" for s in strs))
    for c in BANDS_OCT:
        if c not in res: continue
        mean = np.mean([res[c][s][0] for s in res[c]]) if len(res[c]) == len(strs) else np.nan
        line = f"{c:8.0f} "
        for s in strs:
            if s in res[c]:
                m, se, n = res[c][s]
                line += f"   {m:+5.1f} ({se:3.1f},{n:3d}) {m - mean:+5.1f}"
                res[c][s] = (m, se, n, float(m - mean))
            else:
                line += " " * 30
        print(line)
    if json_out:
        json.dump({str(c): {str(s): v for s, v in d.items()} for c, d in res.items()}, open(json_out, "w"), indent=1)
    sys.exit(0)
# From 125 Hz, or ~31 Hz when the notes go that low (the bass).
centres = 1000 * 2 ** (np.arange(-30 if pf.size and pf.min() < 100 else -18, 20) / 6)
rows = []
for c in centres:
    m = (pf >= c * 2 ** (-1 / 12)) & (pf < c * 2 ** (1 / 12))
    if m.sum() >= 4:
        rows.append((c, float(np.median(pd[m])), int(m.sum())))
for c, d, n in rows:
    print("%7.0f Hz  %+6.1f dB  (%d)" % (c, d, n))
if out_csv:
    with open(out_csv, "w") as fp:
        fp.write("freq_hz,target_db\n")
        for c, d, _ in rows: fp.write("%.1f,%.2f\n" % (c, d))
