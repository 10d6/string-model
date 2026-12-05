#!/usr/bin/env python3
"""A blind listening test against the Philharmonia notes, as one HTML page (MUSHRA-style).

Its purpose is to check the perceptual distance before it is trusted: tools/perceptual.py's
score (attack, early and the sustain's averaged spectrum) and the sustain fluctuation terms of
tools/earmodel.py (common, diff, rate: docs/EVALUATION.md "Listening test"). If the ratings
agree with a term, that term can stand in for listening while work is in progress.

Each trial is one recorded 1.5 s arco-normal note (an instrument, a note, a dynamic). The
listener hears the recording as the reference, then rates unlabelled versions of it from 0
(nothing like it) to 100 (can't tell it apart), in a random order:

  recording  the reference itself, hidden (a listener who can't find it is guessing)
  anchor     the recording low-passed at 1 kHz (the bass at 400 Hz: at 1 kHz its first test's
             F#1 anchor was rated 89): a known, clearly audible flaw
  modelled   the synth as it is (Output: Modelled)
  pickup     Output: Pickup, the string's force with no body: the averaged spectrum barely
             tells it from Modelled on the violin, viola and bass; the fluctuation terms do
  library    Output: Library Mic: nearest in averaged spectrum, steadiest in the sustain
  vibrato    Modelled with Vibrato Depth 45 ct (default 26): moves as much as the recordings
             do, in the fluctuation terms
  smooth     Modelled with Body Resonance 0: the body's peaks and dips below 1.2 kHz smoothed
             out, its overall shape kept (only the body's sharpness changes)

--versions picks which (default: the first test's four). --select disagree draws, per
instrument, notes where the averaged sustain and diff disagree about whether the Pickup is
further than Modelled, half each way, so the ratings can tell the two apart: every candidate
is rendered and scored first (a few minutes).

Every version is rendered as tools/perceptual.py renders (the dynamic's velocity, Room 20 %,
held as long as the recording's held part), aligned on its onset and level-matched to the
recording over the held part, so loudness isn't a cue. The distances of every version are
written next to the page (<out>.json); tools/listen/analyze.py compares them with the ratings.

    python3 -I tools/listen/make_test.py --out ~/listen/strings.html [--trials violin=4,viola=3,cello=2,bass=3]
        [--seed 1] [--render build/stringmodel_render] [--versions modelled,pickup,smooth] [--select disagree]

THE PAGE HOLDS PHILHARMONIA SAMPLES. They are free to use but must not be shared as samples:
keep the page and its JSON out of the repository and off any public page; send it to the
listener directly.
"""
import argparse
import base64
import json
import os
import random
import re
import subprocess
import sys
import tempfile
from pathlib import Path

import numpy as np
import scipy.signal as sig
import soundfile as sf

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
import earmodel as E  # noqa: E402

SR = 44100
LEAD = 0.2
MAXLEN = 3.0
FADE = 0.05
DATA = {"violin": "~/data/phil/wav", "viola": "~/data/phil-viola/wav",
        "cello": "~/data/phil-cello/wav", "bass": "~/data/phil-bass/wav"}
PREFIX = {"violin": "violin", "viola": "viola", "cello": "cello", "bass": "double-bass"}
INSTRUMENT = {"violin": 0, "cello": 1, "viola": 2, "bass": 3}
# the lowest note each plays; trials come from its first two and a half octaves, where a
# listener hears a single note most surely
LOW = {"violin": 55, "viola": 48, "cello": 36, "bass": 28}
ANCHOR_HZ = {"violin": 1000, "viola": 1000, "cello": 1000, "bass": 400}
VEL = {"pianissimo": 20, "piano": 40, "mezzo-piano": 60, "mezzo-forte": 80, "forte": 100, "fortissimo": 120}
SHORT = {"pianissimo": "pp", "piano": "p", "mezzo-piano": "mp", "mezzo-forte": "mf", "forte": "f", "fortissimo": "ff"}
ALL_VERSIONS = {"modelled": {"out.mode": 3}, "pickup": {"out.mode": 2}, "library": {"out.mode": 0},
                "vibrato": {"out.mode": 3, "vib.depth": 45}, "smooth": {"out.mode": 3, "body.resonance": 0}}
NAMES = {"C": 0, "D": 2, "E": 4, "F": 5, "G": 7, "A": 9, "B": 11}


def midi(name):
    m = re.match(r"([A-G])(s)?(\d)$", name)
    return 12 * (int(m.group(3)) + 1) + NAMES[m.group(1)] + (1 if m.group(2) else 0)


def load(path):
    x, sr = sf.read(path, always_2d=True)
    assert sr == SR, (path, sr)
    return x.mean(axis=1)


def render(tool, inst, note, vel, held, params, tmp):
    sp = os.path.join(tmp, "n.json")
    wp = os.path.join(tmp, "n.wav")
    json.dump({"patch": "init", "length": LEAD + held + 1.2,
               "params": {"instrument": INSTRUMENT[inst], "room.mix": 20, **params},
               "events": [{"t": LEAD, "on": note, "vel": vel}, {"t": LEAD + held, "off": note}]}, open(sp, "w"))
    subprocess.run([tool, sp, "--out", wp, "--sr", str(SR)], check=True, capture_output=True)
    return load(wp)


def clip(x, a, n):
    """n samples from 50 ms before onset a (frames), faded out at the end."""
    s = max(int((a * E.HOP - 0.05) * SR), 0)
    y = np.zeros(n)
    seg = x[s:s + n]
    y[:len(seg)] = seg
    k = int(FADE * SR)
    y[-k:] *= np.linspace(1, 0, k) ** 2
    return y


def mp3(x):
    fd, wav = tempfile.mkstemp(suffix=".wav")
    os.close(fd)
    out = wav[:-4] + ".mp3"
    peak = np.abs(x).max()
    sf.write(wav, x / peak * 0.5 if peak > 0.5 else x, SR, subtype="FLOAT")
    subprocess.run(["ffmpeg", "-nostdin", "-loglevel", "error", "-y", "-i", wav, "-c:a", "libmp3lame", "-b:a", "160k", out], check=True)
    data = Path(out).read_bytes()
    os.unlink(wav)
    os.unlink(out)
    return base64.b64encode(data).decode()


def pool(inst):
    d = Path(os.path.expanduser(DATA[inst]))
    pat = re.compile(rf"{PREFIX[inst]}_([A-G]s?\d)_15_([a-z-]+)_arco-normal\.wav$")
    out = []
    for f in sorted(os.listdir(d)):
        m = pat.match(f)
        if m and m.group(2) in VEL and LOW[inst] <= midi(m.group(1)) < LOW[inst] + 30:
            out.append((m.group(1), m.group(2), str(d / f)))
    return out


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--render", default="build/stringmodel_render")
    p.add_argument("--trials", default="violin=4,viola=3,cello=2,bass=3")
    p.add_argument("--seed", type=int, default=1)
    p.add_argument("--out", required=True)
    p.add_argument("--versions", default="modelled,pickup,library,vibrato")
    p.add_argument("--select", choices=["random", "disagree"], default="random")
    a = p.parse_args()
    out = Path(os.path.expanduser(a.out))
    if Path(__file__).resolve().parent.parent.parent in out.resolve().parents:
        sys.exit("the page holds Philharmonia samples: write it outside the repository")
    rnd = random.Random(a.seed)
    tool = os.path.abspath(a.render)
    versions_wanted = {v: ALL_VERSIONS[v] for v in a.versions.split(",")}
    cases = []
    with tempfile.TemporaryDirectory() as tmp:
        for item in a.trials.split(","):
            inst, n = item.split("=")
            cands = pool(inst)
            rnd.shuffle(cands)
            picked, ways = [], {True: 0, False: 0}
            for c in cands:
                if len(picked) >= int(n):
                    break
                x = load(c[2])
                an = E.analyse(x, SR)
                held = (an.rel - an.on) * E.HOP
                if held < 1.0:                      # a held part long enough to judge a sustain
                    continue
                if a.select == "disagree":
                    d = {v: E.compare(an, E.analyse(render(tool, inst, midi(c[0]), VEL[c[1]], held, ALL_VERSIONS[v], tmp), SR))
                         for v in ("modelled", "pickup")}
                    if "diff" not in d["pickup"] or "diff" not in d["modelled"]:
                        continue
                    sus = d["pickup"]["sustain"] > d["modelled"]["sustain"]
                    dif = d["pickup"]["diff"] > d["modelled"]["diff"]
                    if sus == dif or ways[dif] >= (int(n) + 1) // 2:
                        continue
                    ways[dif] += 1
                    print(f"  {inst} {c[0]} {c[1]}: sustain says Pickup {'further' if sus else 'closer'}, diff "
                          f"{'further' if dif else 'closer'}", flush=True)
                picked.append((inst, *c, x, an))
            cases += picked
    rnd.shuffle(cases)

    trials, manifest = [], []
    with tempfile.TemporaryDirectory() as tmp:
        for i, (inst, note, dyn, path, x, R) in enumerate(cases):
            held = (R.rel - R.on) * E.HOP
            n = int(min(held + 0.6, MAXLEN) * SR)
            ref = clip(x, R.on, n)
            versions = {"recording": ref,
                        "anchor": sig.sosfilt(sig.butter(8, ANCHOR_HZ[inst], fs=SR, output="sos"), ref)}
            for name, params in versions_wanted.items():
                y = render(tool, inst, midi(note), VEL[dyn], held, params, tmp)
                versions[name] = clip(y, E.analyse(y, SR).on, n)
            stim = []
            order = list(versions)
            rnd.shuffle(order)
            Rc = E.analyse(ref, SR)
            for v in order:
                y = versions[v]
                M = E.analyse(y, SR)
                g = np.sqrt(E.held_power(Rc) / max(E.held_power(M), 1e-30))
                y = y * g                                     # the recording's loudness
                d = E.compare(Rc, E.analyse(y, SR), level_match=False)
                d["score"] = round(float(np.mean([d[k] for k in ("attack", "early", "sustain") if k in d])), 2)
                manifest.append({"trial": i, "instrument": inst, "note": note, "dyn": dyn, "version": v, **d})
                stim.append({"version": v, "audio": mp3(y)})
            name = f"{inst} {note.replace('s', '#')} {SHORT[dyn]}"
            trials.append({"name": name, "reference": mp3(ref), "stimuli": stim})
            print(f"trial {i + 1}: {name} (held {held:.2f} s)", flush=True)

    page = (HERE / "page.html").read_text().replace("/*TRIALS*/[]", json.dumps(trials))
    page = page.replace("/*TESTID*/\"\"", json.dumps(f"{out.stem}-seed{a.seed}"))
    page = page.replace("/*CREDIT*/\"\"", json.dumps(
        "Reference notes: Philharmonia Orchestra sound samples. Private: please don't share this page."))
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(page)
    out.with_suffix(".json").write_text(json.dumps(manifest))
    print(f"{out}: {len(trials)} trials, {out.stat().st_size / 1e6:.1f} MB; distances in {out.with_suffix('.json')}")


if __name__ == "__main__":
    main()
