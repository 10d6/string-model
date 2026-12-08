#!/usr/bin/env python3
"""Recorded onsets from the Good-sounds dataset (tools/goodsounds.py; never commit the
recordings): the catch and scratch of a real bow, without its note, as tools/make_onsets.py
makes the cello's from bigcat and tools/make_onsets_iowa.py the viola's from Iowa.

The source: the notes Good-sounds rates good ("good-sound", "good-attack"), on the close
microphone (Neumann), played by professional teachers in a studio, steady and deliberate:
each note a separate take, a clean start, no vibrato in most. The violin: Laia's good
notes (unlabelled dynamic, about mf; PLAYERS has why). Only mf is
labelled, so the bank has one dynamic layer; the synth scales a clip by its own note
(model/Onsets.h), and the level per string is fitted with tools/onset_level.py.

For each note (resampled 48 -> 44.1 kHz, the recording's pitch measured, A = 442 Hz):
1. make_onsets.one_x: the harmonics heterodyned out, the residual equalised into bridge
   force re the held note (0.4-0.9 s), the tone envelope kept.
2. The bank: notes a minor third apart over the recordings' range, two takes per note in
   the two "bow" slots (the nearest two takes, from the string the performer plays the
   note on first; a player's own take first), so repeated notes alternate.
3. Clicks limited, odd takes (9 dB over the takes within a fifth, as played) replaced by
   the nearest good one, each note's two takes brought to one level (make_onsets_iowa.py).

    python3 -I tools/make_onsets_gs.py ~/data/goodsounds violin model/data/ViolinOnsets.h [--wav DIR]
"""
import argparse
import os
import sys

import numpy as np
import scipy.signal as sig
import soundfile as sf

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import goodsounds as GS  # noqa: E402
import make_onsets as MO  # noqa: E402
import make_onsets_iowa as MI  # noqa: E402

SR = MO.SR
CUT = 1.25
OPEN = {"violin": [55, 62, 69, 76], "cello": [36, 43, 50, 57]}
GOOD = ["good-sound", "good-attack"]
# whose takes: the violin's Laia (good notes, G3 up, one take each). Raquel's reference notes
# have the same median scratch but vary more (0-40 ms re the note: IQR -14 to -1 dB, Laia's
# -16 to -11) and their pitch is still settling 20-60 ms in (median 17 cents off the held
# note, Laia's 6): one player, one violin, steady starts.
PLAYERS = {"violin": ["laia"], "cello": None}
# where a slot's take may come from: within this many semitones (the synth transposes the clip)
REACH = 2


def load(n):
    x, sr = sf.read(n["path"], dtype="float64")
    if x.ndim > 1:
        x = x.mean(axis=1)
    return sig.resample_poly(x, 147, 160) if sr == 48000 else x


def onset(x, hold=0.1):
    """The first 10 ms window within 25 dB of the peak that stays there for `hold` s, less 4 ms
    (make_onsets.onset without the hold caught a tap or breath before some notes)."""
    L, H = int(0.01 * SR), int(0.002 * SR)
    c = np.concatenate([[0.0], np.cumsum(x * x)])
    idx = np.arange(0, len(x) - L, H)
    lv = 10 * np.log10((c[idx + L] - c[idx]) / L + 1e-20)
    above = lv > lv.max() - 25
    k = int(hold / 0.002)
    run = np.convolve(above.astype(float), np.ones(k), "full")[k - 1:len(above) + k - 1] if len(above) >= k else above
    i = int(np.argmax(run >= k - 0.5))
    return max(i - 2, 0) * H


def trimmed(x):
    """The note from 50 ms before its onset (so make_onsets.onset finds the same place), 1.25 s."""
    on = onset(x)
    return x[max(on - int(0.05 * SR), 0):on + int(CUT * SR)]


def measured_midi(x, m):
    """The note actually played, from 0.3-0.7 s after the onset (labels can be a semitone off)."""
    on = MO.onset(x)
    body = x[on + int(0.3 * SR):on + int(0.7 * SR)]
    return MI.pitch_of(body, m - 1, m + 1) if len(body) > int(0.2 * SR) else m


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("dir")
    ap.add_argument("instrument", choices=sorted(OPEN))
    ap.add_argument("header")
    ap.add_argument("--mic", default="neumann")
    ap.add_argument("--wav", default="")
    a = ap.parse_args()
    MI.SR = SR
    opens = OPEN[a.instrument]
    pool = []  # (midi, string, player, take index, x)
    for i, n in enumerate(GS.notes(a.dir, a.instrument, klass=GOOD, mic=a.mic, players=PLAYERS[a.instrument])):
        x = load(n)
        m = measured_midi(x, n["midi"])
        if m != n["midi"]:
            print(f"{os.path.relpath(n['path'], a.dir)}: labelled {n['midi']}, plays {m}", file=sys.stderr)
        s = n["string"] if n["string"] is not None else max(j for j, o in enumerate(opens) if o <= m)
        clip = trimmed(x)
        if len(clip) < int(1.0 * SR) or MO.onset(clip) > int(0.06 * SR):
            continue
        pool.append((m, s, n["player"], i, clip))
    ms = sorted({p[0] for p in pool})
    lo, hi = min(ms), max(ms)
    grid = list(range(lo, hi + 1, 3))
    print(f"{len(pool)} takes, MIDI {lo}-{hi}; grid {grid}", file=sys.stderr)

    def pick(g, exclude=()):
        s = max(j for j, o in enumerate(opens) if o <= g)
        cand = [p for p in pool if p[3] not in exclude and abs(p[0] - g) <= REACH] or \
               [p for p in pool if p[3] not in exclude]
        return min(cand, key=lambda p: (abs(p[0] - g) > 1, p[1] != s, abs(p[0] - g), p[3]))[3]

    choice = {}
    for g in grid:
        k0 = pick(g)
        k1 = pick(g + 1, exclude=(k0,))
        choice[(g, "mf", 0)], choice[(g, "mf", 1)] = k0, k1
    byk = {p[3]: p for p in pool}
    clips = {}
    for k in sorted(set(choice.values())):
        m, s, pl, _, x = byk[k]
        c = MO.one_x(x, m)
        c["y"], cut = MI.declick(c["y"])
        clips[k] = c
        ratio = 10 * np.log10(np.mean(c["raw"][:int(0.08 * SR)] ** 2) + 1e-20)
        print(f"{m} string {s} {pl} #{k}: f0 {c['hz']:7.2f} ({1200 * np.log2(c['hz'] / MO.mtof(m)):+5.1f} c re 440), "
              f"residual 0-80 ms {ratio:+5.1f} dB re the held note" + (f", click limited {cut:.1f} dB" if cut > 0.5 else ""),
              file=sys.stderr)
        if a.wav:
            os.makedirs(a.wav, exist_ok=True)
            sf.write(os.path.join(a.wav, f"{m}_{s}_{pl}_{k}.wav"),
                     c["raw"] / max(np.abs(c["raw"]).max(), 1e-9) * 0.5, SR, subtype="PCM_16")
    lev = {k: 10 * np.log10(np.mean(c["y"][:int(0.08 * MO.OUT_SR)] ** 2) + 1e-20) for k, c in clips.items()}
    odd = set()
    for (g, d, b), k in choice.items():
        near = {choice[(g2, d, b2)] for g2 in grid for b2 in (0, 1) if abs(g2 - g) <= 7}
        if lev[k] > np.median([lev[q] for q in near]) + MO.ODD_DB:
            odd.add((g, d, b))
    for slot, k in choice.items():
        y = clips[k]["y"]
        if 20 * np.log10(np.abs(y).max() / np.sqrt(np.mean(y[:int(0.1 * MO.OUT_SR)] ** 2))) > MO.ODD_CREST:
            odd.add(slot)
    use = {}
    for slot in choice:
        g, dyn, b = slot
        if slot in odd:
            cand = sorted((abs(g2 - g) + 0.5 * (b2 == b), g2, b2) for g2 in grid for b2 in (0, 1)
                          if (g2, dyn, b2) not in odd and (g2, b2) != (g, b))
            use[slot] = choice[(cand[0][1], dyn, cand[0][2])]
            print(f"odd take {slot} #{choice[slot]} ({lev[choice[slot]]:+.1f} dB) -> #{use[slot]}", file=sys.stderr)
        else:
            use[slot] = choice[slot]
    gain = {}
    for g in grid:
        ks = [use[(g, "mf", b)] for b in (0, 1)]
        ls = [lev[k] for k in ks]
        for b, k in enumerate(ks):
            gain[(g, "mf", b)] = 10 ** ((np.mean(ls) - ls[b]) / 20)
    players = sorted({byk[k][2] for k in set(use.values())})
    src = [f"// Generated by tools/make_onsets_gs.py from the Good-sounds dataset (MTG, Universitat",
           f"// Pompeu Fabra; Zenodo 4588740 / CORA 10.34810/DATA2314, CC BY 4.0): the {a.instrument}",
           f"// notes it rates good, close microphone, players {', '.join(players)}. Do not edit."]
    MI.write_header(a.header, clips, use, gain, grid=grid, dyns=["mf"], dyn_vel=[80],
                    ns=f"{a.instrument}_onsets", source=src)


if __name__ == "__main__":
    main()
