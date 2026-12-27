#!/usr/bin/env python3
"""How fast a note dies after the bow leaves it: the level 0.1/0.2/0.3/0.5 s after
the release (the last moment within 10 dB of the peak), re the held level just
before, below 250 Hz and above. Recordings: the Iowa MIS bass singles (anechoic,
tails untrimmed; ff, no vibrato); the synth plays each note on its string at
velocity 110, held as long as the recording, Room 0.

    python3 tools/release_decay.py [--iowa ~/data/iowa/bass/wav/arco] [--every 3] [render ...]

The Philharmonia samples can't be used for this: most are faded to digital
silence within ~0.5 s of the release, so tools/perceptual.py's release window
reads the fade (the bass's low band "+19 to +38 dB", docs/EVALUATION.md).
"""
import argparse, glob, json, os, subprocess, sys, tempfile
import numpy as np
import soundfile as sf
from scipy.signal import butter, sosfiltfilt

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import iowa  # noqa: E402

# The settings the reference numbers were measured at (evalkit.REFERENCE), not the synth's defaults.
REFERENCE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "tests", "patches", "reference.json")

TIMES = (0.1, 0.2, 0.3, 0.5)


def env_db(y, sr, band):
    kind = "bandpass" if isinstance(band, list) else "lowpass"
    s = sosfiltfilt(butter(4, band, kind, fs=sr, output="sos"), y)
    e = np.sqrt(sosfiltfilt(butter(2, 30, "lowpass", fs=sr, output="sos"), s ** 2).clip(1e-20))
    return 20 * np.log10(e + 1e-12)


def marks(y, sr):
    tot = env_db(y, sr, [30, 8000])
    return int(np.argmax(tot > tot.max() - 25)), int(np.where(tot > tot.max() - 10)[0][-1])


def decay(y, sr):
    _, rel = marks(y, sr)
    out = []
    for band in (250, [250, 8000]):
        e = env_db(y, sr, band)
        ref = np.median(e[max(rel - int(0.3 * sr), 0):rel])
        out.append([e[min(rel + int(t * sr), len(e) - 1)] - ref for t in TIMES])
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--iowa", default=os.path.expanduser("~/data/iowa/bass/wav/arco"))
    ap.add_argument("--every", type=int, default=3, help="every Nth file")
    ap.add_argument("renders", nargs="*", default=["build/stringmodel_render"])
    a = ap.parse_args()
    rec, syn = [], [[] for _ in a.renders]
    with tempfile.TemporaryDirectory() as tmp:
        for f in sorted(glob.glob(os.path.join(a.iowa, "*.wav")))[::a.every]:
            try:
                notes = iowa.iowa_notes(f)
            except Exception:
                continue
            if not notes or notes[0][0] < 28:
                continue
            m, string = int(notes[0][0]), int(notes[0][1])
            y, sr = sf.read(f, always_2d=True)
            y = y.mean(1)
            on, rel = marks(y, sr)
            if len(y) - rel < 0.6 * sr:
                continue
            held = (rel - on) / sr
            rec.append(decay(y, sr))
            for i, r in enumerate(a.renders):
                scen, wav = os.path.join(tmp, "r.json"), os.path.join(tmp, "r.wav")
                with open(scen, "w") as fh:
                    json.dump({"patch": REFERENCE, "length": 0.3 + held + 1.5,
                               "params": {"instrument": 3, "vib.depth": 0, "room.mix": 0, "string.select": string},
                               "events": [{"t": 0.3, "on": m, "vel": 110}, {"t": 0.3 + held, "off": m}]}, fh)
                subprocess.run([r, scen, "--out", wav, "--sr", "48000"], check=True, capture_output=True)
                z, _ = sf.read(wav, always_2d=True)
                syn[i].append(decay(z.mean(1), 48000))
    def line(name, rows):
        R = np.array(rows)
        lo, hi = np.median(R[:, 0], 0), np.median(R[:, 1], 0)
        print(f"{name:28s} below 250 Hz " + " ".join(f"{v:+5.0f}" for v in lo)
              + "   above " + " ".join(f"{v:+5.0f}" for v in hi))
    print(f"median over {len(rec)} notes, dB re the held level at {', '.join(str(t) for t in TIMES)} s after the release")
    line("Iowa singles", rec)
    for r, rows in zip(a.renders, syn):
        line(r[-28:], rows)


if __name__ == "__main__":
    main()
