"""Notes in the Good-sounds dataset (MTG, Universitat Pompeu Fabra; Zenodo 4588740). The Zenodo
record's licence is ambiguous (CC BY 4.0 / CC BY-NC 4.0); MTG released the cello's notes on
Freesound under CC BY 3.0 (packs "Cello single notes", "... (other cello recordings)", "...
(played badly)"): fit only to notes released there (docs/EVALUATION.md "Good-sounds: the
cello"). Keep the recordings outside the repo.

Single notes, 48 kHz, played by professional players in the UPF/Phonos studio, tuned to
A = 442 Hz, some recorded by two or three microphones at once (the same performance):
"neumann" (close, "cerca"), "akg" (to the side, "costado"), "iphone". Each sound has a class
("good-sound", "good-attack", or "bad-..." for deliberately bad playing), sometimes a dynamic,
the string (1 = the highest: the violin's G3 is on string 4) and, on the cello's open
strings, the bow's speed and contact point.

The layout (as fetched; only the packs you need, see docs/EVALUATION.md "Good-sounds: the cello"):
  DIR/sounds.json, takes.json, packs.json    the metadata, from the Zenodo record
  DIR/good-sounds/sound_files/<pack>/<mic>/NNNN.wav

    python3 tools/goodsounds.py ~/data/goodsounds violin [--klass good-sound] [--mic neumann]
"""
import json
import os
import sys

import numpy as np

NOTE = {"C": 0, "C#": 1, "D": 2, "D#": 3, "E": 4, "F": 5, "F#": 6, "G": 7, "G#": 8, "A": 9, "A#": 10, "B": 11}
A_REF = 442.0  # Hz: the recordings' tuning
# the string a sound names (1 = the highest) as the synth's index (0 = the lowest)
NSTRINGS = 4


SR = 44100  # the tools' rate: load() resamples the 48 kHz recordings to it
GOOD = ["good-sound", "good-attack"]  # the classes rated good


def load(n):
    """A take (a notes() entry) as mono float at SR."""
    import scipy.signal as sig
    import soundfile as sf
    x, sr = sf.read(n["path"], dtype="float64")
    if x.ndim > 1:
        x = x.mean(axis=1)
    return sig.resample_poly(x, 147, 160) if sr == 48000 else x


def onset(x, hold=0.1):
    """The first 10 ms window within 25 dB of the peak that stays there for `hold` s, less
    4 ms (samples at SR): some takes start with a tap or a breath before the note."""
    L, H = int(0.01 * SR), int(0.002 * SR)
    c = np.concatenate([[0.0], np.cumsum(x * x)])
    idx = np.arange(0, len(x) - L, H)
    lv = 10 * np.log10((c[idx + L] - c[idx]) / L + 1e-20)
    above = lv > lv.max() - 25
    k = int(hold / 0.002)
    run = np.convolve(above.astype(float), np.ones(k), "full")[k - 1:len(above) + k - 1] if len(above) >= k else above
    return max(int(np.argmax(run >= k - 0.5)) - 2, 0) * H


def _load(d, name):
    v = json.load(open(os.path.join(d, name + ".json")))
    return list(v.values()) if isinstance(v, dict) else v


def notes(d, instrument, klass=None, mic=None, players=None, packs=None):
    """[dict(path, midi, player, pack, mic, klass, dyn, string (0 = lowest or None), bow_velocity,
    bridge_position, sound_id)] for the takes whose files are present."""
    sounds = {s["id"]: s for s in _load(d, "sounds") if s["instrument"] == instrument}
    pk = {p["id"]: p["name"] for p in _load(d, "packs")}
    out = []
    for t in _load(d, "takes"):
        s = sounds.get(t["sound_id"])
        if s is None or (mic and t["microphone"] != mic):
            continue
        k = (s["klass"] or "").strip()
        if klass and k not in (klass if isinstance(klass, (list, tuple, set)) else [klass]):
            continue
        if players and s["player"] not in players:
            continue
        if packs and pk[s["pack_id"]] not in packs:
            continue
        path = os.path.join(d, "good-sounds", t["filename"])
        if not os.path.exists(path):
            continue
        out.append(dict(path=path, midi=12 * (s["octave"] + 1) + NOTE[s["note"]], player=s["player"],
                        pack=pk[s["pack_id"]], mic=t["microphone"], klass=k, dyn=s["dynamics"],
                        string=None if s["string"] is None else NSTRINGS - int(s["string"]),
                        bow_velocity=s["bow_velocity"], bridge_position=s["bridge_position"],
                        sound_id=s["id"]))
    return out


if __name__ == "__main__":
    import argparse
    from collections import Counter
    ap = argparse.ArgumentParser()
    ap.add_argument("dir")
    ap.add_argument("instrument")
    ap.add_argument("--klass")
    ap.add_argument("--mic")
    a = ap.parse_args()
    ns = notes(a.dir, a.instrument, a.klass, a.mic)
    for k, v in sorted(Counter((n["pack"], n["mic"], n["klass"], n["dyn"]) for n in ns).items(), key=str):
        print(*k, v)
    ms = [n["midi"] for n in ns]
    if ms:
        print(f"{len(ns)} takes, MIDI {min(ms)}-{max(ms)}")
