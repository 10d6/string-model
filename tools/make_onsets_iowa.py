#!/usr/bin/env python3
"""The viola's recorded onsets from the Iowa MIS violas (free of restrictions; never commit the
recordings): the catch and scratch of a real bow, without its note, as tools/make_onsets.py makes
the cello's from bigcat.

The source is the pre-2012 Iowa viola (anechoic, one cardioid, no vibrato): a chromatic run per
string at pp, mf and ff, one note after another with gaps. Where a note is missing there, the
2012 viola's ff single notes (--single) fill in at ff. For each note:

1. Notes are found by level (10 ms windows above the run's floor + 20 dB, at least 0.6 s, dips
   under 80 ms bridged) and named by their measured pitch (harmonics 1-6 over 0.3-0.7 s, within
   the run's range): tools/iowa.py's pitch tracker loses most notes above C5.
2. Each note, from 50 ms before its onset for 1.25 s, goes through make_onsets.one_x: the
   harmonics heterodyned out, the residual equalised into bridge force re the held note
   (0.4-0.9 s), the tone envelope kept.
3. The bank: notes a minor third apart from C3 (16, C3-A6), each at pp/mf/ff (velocities
   45/80/110, as tools/attack_sustain.py plays the Iowa runs), two takes per note in the two
   "bow" slots (the note and the semitone above it, the synth transposes): the player alternates
   between them as the cello's alternates down and up bows. Each note's takes come from the
   string the performer plays it on (first position: C to F#3, G to C#4, D to G#4, A above),
   else the nearest pitch on it, else another string.
4. Clicks (a 1 ms burst 8 dB over its surrounding 20 ms) are limited to their surroundings.
5. Odd takes (the clip as played, 0-80 ms, 9 dB over the same dynamic's takes within a
   fifth, or a click) are replaced by the nearest good take at the same dynamic (the note's other take first).

    python3 -I tools/make_onsets_iowa.py ~/data/iowa/viola-pre2012/wav/arco model/data/ViolaOnsets.h
            [--single ~/data/iowa/viola/wav/arco] [--wav DIR] [--screen]
"""
import argparse
import os
import sys

import numpy as np
import scipy.ndimage as ndi
import scipy.signal as sig
import soundfile as sf

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import iowa  # noqa: E402
import make_onsets as MO  # noqa: E402

SR = MO.SR
DYNS = ["pp", "mf", "ff"]
DYN_VEL = [45, 80, 110]
OPEN = {"C": 48, "G": 55, "D": 62, "A": 69}
GRID = list(range(48, 94, 3))
PRE_CUT = 0.05  # s of the run kept before a note's onset
CUT = 1.25      # s kept after it


def level(x, win=0.01):
    n = int(win * SR)
    k = len(x) // n
    return 10 * np.log10(np.mean(x[:k * n].reshape(k, n) ** 2, axis=1) + 1e-20)


def pitch_of(seg, lo, hi):
    """The MIDI note in [lo, hi] whose harmonics 1-6 carry the most of seg's spectrum."""
    n = len(seg)
    nfft = 1 << int(np.ceil(np.log2(n * 2)))
    S = np.abs(np.fft.rfft(seg * np.hanning(n), nfft))
    f = np.fft.rfftfreq(nfft, 1 / SR)
    best, bs = None, -1.0
    for m in range(lo, hi + 1):
        f0 = MO.mtof(m)
        s = 0.0
        for k in range(1, 7):
            band = (f > k * f0 * 2 ** (-0.3 / 12)) & (f < k * f0 * 2 ** (0.3 / 12))
            if band.any():
                s += S[band].max() / k ** 0.5
        if s > bs:
            best, bs = m, s
    return best


def run_notes(path):
    """[(midi, string letter, dynamic, clip of the recording)] in one Iowa run or single note."""
    info = iowa.parse(path)
    if not info:
        return []
    _, tech, dyn, sl, lo, hi = info
    x, sr = sf.read(path, dtype="float64")
    assert sr == SR, path
    if x.ndim > 1:
        x = x.mean(axis=1)
    lv = level(x)
    floor = np.percentile(lv, 10)
    act = lv > max(floor + 20, lv.max() - 50)
    # bridge dips under 80 ms
    i = 0
    while i < len(act):
        if not act[i]:
            j = i
            while j < len(act) and not act[j]:
                j += 1
            if 0 < i and j < len(act) and j - i < 8:
                act[i:j] = True
            i = j
        else:
            i += 1
    out, i = [], 0
    while i < len(act):
        if act[i]:
            j = i
            while j < len(act) and act[j]:
                j += 1
            if j - i >= 60:
                on = i * int(0.01 * SR)
                a = max(on - int(PRE_CUT * SR), 0)
                clip = x[a:on + int(CUT * SR)]
                body = x[on + int(0.3 * SR):on + int(0.7 * SR)]
                if len(clip) > int((CUT + PRE_CUT - 0.01) * SR) and len(body) > 0:
                    m = pitch_of(body, lo - 1, hi + 1)
                    out.append((m, sl, dyn, clip))
            i = j
        else:
            i += 1
    if lo == hi:  # a single note per file: the longest found
        out = out[:1]
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("runs")
    ap.add_argument("header")
    ap.add_argument("--single", default="")
    ap.add_argument("--wav", default="")
    ap.add_argument("--screen", action="store_true",
                    help="leave out unsteady takes (tools/take_quality.py on each clip's held part)")
    a = ap.parse_args()
    if a.screen:
        import take_quality as TQ
    pool = {}  # (midi, string, dyn) -> clip of the recording (the first take found)
    for d, tag in [(a.runs, "runs"), (a.single, "2012")]:
        if not d:
            continue
        for f in sorted(os.listdir(d)):
            if not f.endswith(".wav"):
                continue
            found = run_notes(os.path.join(d, f))
            for m, sl, dyn, clip in found:
                if tag == "2012" and any(k[0] == m and k[2] == dyn for k in pool):
                    continue  # the runs' player first
                if a.screen:
                    fl = [f_ for f_ in TQ.flags(TQ.measure(clip, SR, m, PRE_CUT, len(clip) / SR)) if f_ != "short"]
                    if fl:
                        print(f"{f}: {m} {dyn} left out ({', '.join(fl)})", file=sys.stderr)
                        continue
                pool.setdefault((m, sl, dyn), (clip, tag, f))
            print(f"{f}: {len(found)} notes {[n[0] for n in found]}", file=sys.stderr)

    def pick(g, dyn, exclude=()):
        """The take for grid note g: its string first, the nearest pitch, else other strings."""
        s = max((o, k) for k, o in OPEN.items() if o <= g)[1]
        cands = [k for k in pool if k[2] == dyn and k not in exclude]
        on_s = [k for k in cands if k[1] == s and abs(k[0] - g) <= 3]
        use = on_s or cands
        return min(use, key=lambda k: (abs(k[0] - g), k[0] < g, k[1] != s))

    choice = {}
    for g in GRID:
        for dyn in DYNS:
            k0 = pick(g, dyn)
            k1 = pick(g + 1, dyn, exclude=(k0,))
            choice[(g, dyn, 0)], choice[(g, dyn, 1)] = k0, k1
    clips = {}
    for k in sorted(set(choice.values())):
        clip, tag, f = pool[k]
        c = MO.one_x(clip, k[0])
        c["y"], cut = declick(c["y"])
        if cut > 0.5:
            print(f"{k[0]} sul{k[1]} {k[2]}: a click limited by {cut:.1f} dB", file=sys.stderr)
        clips[k] = c
        ratio = 10 * np.log10(np.mean(c["raw"][:int(0.08 * SR)] ** 2) + 1e-20)
        print(f"{k[0]} sul{k[1]} {k[2]} ({tag} {f}): f0 {c['hz']:7.2f} ({1200 * np.log2(c['hz'] / MO.mtof(k[0])):+5.1f} c), "
              f"residual 0-80 ms {ratio:+5.1f} dB re the held note", file=sys.stderr)
        if a.wav:
            os.makedirs(a.wav, exist_ok=True)
            sf.write(os.path.join(a.wav, f"{k[0]}_{k[1]}_{k[2]}.wav"),
                     c["raw"] / max(np.abs(c["raw"]).max(), 1e-9) * 0.5, SR, subtype="PCM_16")
    # judged on the clip as played (equalised into bridge force): a take whose rumble the
    # equalisation lifts can pass at the microphone and come out 19 dB loud (G4 ff, a click)
    lev = {k: 10 * np.log10(np.mean(c["y"][:int(0.08 * MO.OUT_SR)] ** 2) + 1e-20) for k, c in clips.items()}
    # odd: 9 dB over the median of the same dynamic's takes within a fifth (the Iowa player's
    # ff is far scratchier than his mf, so a note's own dynamics are no reference)
    odd = set()
    for (g, d, b), k in choice.items():
        near = {choice[(g2, d, b2)] for g2 in GRID for b2 in (0, 1) if abs(g2 - g) <= 7}
        if lev[k] > np.median([lev[q] for q in near]) + MO.ODD_DB:
            odd.add((g, d, b))
    for slot, k in choice.items():
        y = clips[k]["y"]
        crest = 20 * np.log10(np.abs(y).max() / np.sqrt(np.mean(y[:int(0.1 * MO.OUT_SR)] ** 2)))
        if crest > MO.ODD_CREST:
            odd.add(slot)
            print(f"click in {slot} {k}: crest {crest:.1f} dB", file=sys.stderr)
    use = {}
    for slot in choice:
        g, dyn, b = slot
        if slot in odd:  # the nearest good take at the same dynamic (the other take first)
            cand = sorted((abs(g2 - g) + 0.5 * (b2 == b), g2, b2) for g2 in GRID for b2 in (0, 1)
                          if (g2, dyn, b2) not in odd and (g2, b2) != (g, b))
            use[slot] = choice[(cand[0][1], dyn, cand[0][2])]
            print(f"odd take {slot} {choice[slot]} ({lev[choice[slot]]:+.1f} dB) -> {use[slot]}", file=sys.stderr)
        else:
            use[slot] = choice[slot]
    # each note's two takes at one level (their mean in dB, 0-80 ms as played): they are there for
    # texture; from two recorded notes they differed by up to 9 dB, a louder attack every other note
    gain = {}
    for g in GRID:
        for dyn in DYNS:
            ks = [use[(g, dyn, b)] for b in (0, 1)]
            ls = [lev[k] for k in ks]
            for b, k in enumerate(ks):
                gain[(g, dyn, b)] = 10 ** ((np.mean(ls) - ls[b]) / 20)
    write_header(a.header, clips, use, gain)


CLICK_DB = 8.0  # a 1 ms burst this far over its surrounding 20 ms is a click


def declick(y):
    """Limits 1 ms bursts that stand CLICK_DB over the surrounding 20 ms (the median of the 1 ms
    envelope): the bow's clunks in the Iowa takes (an F#5 ff one clicked on every other note, the
    owner heard). A rough catch keeps its texture; a spike is brought down to its surroundings."""
    n1 = max(int(0.001 * MO.OUT_SR), 1)
    e = np.sqrt(np.convolve(y ** 2, np.ones(n1) / n1, "same")) + 1e-12
    local = ndi.median_filter(e, size=int(0.02 * MO.OUT_SR) + 1, mode="nearest") + 1e-12
    lim = local * 10 ** (CLICK_DB / 20)
    g = np.minimum(1.0, lim / e)
    g = np.convolve(np.pad(g, n1, mode="edge"), np.ones(n1) / n1, "same")[n1:-n1]  # no edges of its own
    loud = e > 0.1 * e.max()
    return y * g, -20 * np.log10(g[loud].min())


IOWA_SOURCE = ["// Generated by tools/make_onsets_iowa.py from the University of Iowa MIS violas",
               "// (theremin.music.uiowa.edu; free of restrictions: the pre-2012 viola's runs, the 2012",
               "// viola's ff single notes where a note is missing). Do not edit."]


def write_header(path, clips, use, gain, grid=None, dyns=None, dyn_vel=None, ns="viola_onsets",
                 source=None):
    """The bank as a header (model/Onsets.h reads it): clips[use[(note, dyn, take)]] * gain."""
    grid, dyns, dyn_vel = grid or GRID, dyns or DYNS, dyn_vel or DYN_VEL
    n = min(len(c["y"]) for c in clips.values())
    lines = (source or IOWA_SOURCE) + [
             "// Each clip: the residual of a bowed note's first 0.2 s (its harmonics removed),",
             "// equalised into bridge force and expressed re the held note's harmonic RMS;",
             f"// mu-law 8-bit at kRate. Order: note, dynamic ({' '.join(dyns)}), take (the note, a semitone up).",
             "#pragma once", "#include <cstdint>", "", f"namespace sm::{ns} {{", "",
             f"constexpr int kRate = {MO.OUT_SR};", f"constexpr int kLen = {n};",
             f"constexpr int kNotes = {len(grid)};", f"constexpr int kDyns = {len(dyns)};", "constexpr int kBows = 2;",
             f"constexpr int kPre = {int(round(MO.PRE * MO.OUT_SR))};  // samples before the recorded onset",
             "constexpr int kMidi[kNotes] = {" + ", ".join(map(str, grid)) + "};",
             "constexpr int kDynVel[kDyns] = {" + ", ".join(map(str, dyn_vel)) + "};  // the velocity each layer stands for",
             f"constexpr int kEnvRate = {MO.ENV_RATE};  // the tone envelope's steps per second",
             f"constexpr int kEnvLen = {int(MO.LEN * MO.ENV_RATE)};", ""]
    scales, hzs, data, envs = [], [], [], []
    for g in grid:
        for dyn in dyns:
            for b in (0, 1):
                c = clips[use[(g, dyn, b)]]
                y = c["y"] * gain[(g, dyn, b)]
                s = float(np.abs(y).max())
                data.append(MO.mulaw(y[:n] / s))
                scales.append(s)
                hzs.append(c["hz"])
                envs.append(c["env"])
    N = "kNotes * kDyns * kBows"
    lines.append("// Peak of each clip (re the held note's RMS) and its recorded pitch (Hz).")
    lines.append(f"constexpr float kScale[{N}] = {{")
    for i in range(0, len(scales), 8):
        lines.append("  " + ", ".join(f"{v:.6e}f" for v in scales[i:i + 8]) + ",")
    lines += ["};", f"constexpr float kHz[{N}] = {{"]
    for i in range(0, len(hzs), 8):
        lines.append("  " + ", ".join(f"{v:.7e}f" for v in hzs[i:i + 8]) + ",")
    lines += ["};", "// The recording's tone envelope re its held RMS (kEnvRate steps).",
              f"constexpr float kEnv[{N} * kEnvLen] = {{"]
    fe = np.concatenate(envs)
    for i in range(0, len(fe), 10):
        lines.append("  " + ", ".join(f"{max(v, 1e-6):.3e}f" for v in fe[i:i + 10]) + ",")
    lines += ["};", f"constexpr int8_t kData[{N} * kLen] = {{"]
    flat = np.concatenate(data)
    for i in range(0, len(flat), 40):
        lines.append(",".join(str(int(v)) for v in flat[i:i + 40]) + ",")
    lines += ["};", "", f"}}  // namespace sm::{ns}"]
    os.makedirs(os.path.dirname(path) or ".", exist_ok=True)
    open(path, "w").write("\n".join(lines) + "\n")
    print(f"wrote {path}: {len(data)} clips x {n} samples ({len(flat) / 1e6:.2f} MB)", file=sys.stderr)


if __name__ == "__main__":
    main()
