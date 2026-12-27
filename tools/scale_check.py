#!/usr/bin/env python3
"""Scales (docs/MODEL.md "Scales"): every note of a retuned scale sounds at
the scale's own pitch, on every instrument, bowed, plucked and as harmonics,
in double stops and in Poly; open strings stay in their own tuning, and the
piano-tuned scales leave Intonation Style alone. Also the sequencer's Key
Sound switch and a curve in the bend wheel's place (docs/MODEL.md "The
arpeggiator"). Exit 1 on a failure (CI).
python3 tools/scale_check.py [build/stringmodel_render] [-v]"""
import sys

import numpy as np

import evalkit
from evalkit import REFERENCE, INSTRUMENTS, OPEN_STRINGS, cents, level_db, mtof, pitch, render

# root (0 = C), then [key, cents] above it, as a patch saves a scale.
BAYATI_D = (2, 12, 1200, [[0, 0], [2, 150], [3, 300], [5, 500], [7, 700], [8, 800], [10, 1000]])
JUST_C = (0, 12, 1200, [[0, 0], [2, 203.91], [4, 386.31], [5, 498.04], [7, 701.96], [9, 884.36], [11, 1088.27]])
EDO19 = (0, 19, 1200, [[k, k * 1200 / 19] for k in range(19)])
MAJOR_C = (0, 12, 1200, [[k, 100 * k] for k in (0, 2, 4, 5, 7, 9, 11)])


def bank(s):
    return {"sk.scale": {"slots": [{"root": s[0], "scale": {"name": "test", "group": "test", "kind": "theory", "source": "test",
                                                            "keys": s[1], "period": s[2], "notes": s[3]}}]}}


def where(s, key):
    """The scale's pitch for a key in it, as a fractional MIDI note (API.md §4c)."""
    root, keys, period, notes = s
    o, d = divmod(key - 60 - root, keys)
    return 60 + root + o * period / 100 + dict(map(tuple, notes))[d] / 100


def in_scale(s, lo, hi):
    # (From C1: the keys below are the keyswitches, whatever the scale.)
    ks = [k for k in range(24, 128) if (k - 60 - s[0]) % s[1] in dict(map(tuple, s[3]))]
    return [k for k in ks if lo <= where(s, k) <= hi]


def play(s, groups, params, dur=1.4, gap=0.35, custom=None):
    ev, t = [], 0.1
    for g in groups:
        for k in g:
            ev += [{"t": round(t, 3), "on": int(k), "vel": 80}, {"t": round(t + dur, 3), "off": int(k)}]
        t += dur + gap
    c = dict(bank(s) if s else {}, **(custom or {}))
    sc = {"patch": REFERENCE, "length": t + 0.5, "events": ev, "custom": c,
          "params": {"room.mix": 0, "vib.depth": 0, "finger.wander": 0, "bow.wander": 0, **params}}
    return render(sc)


def heard(seg, sr, want):
    # (Low notes from their upper partials: the fundamental is weak, and a
    # ringing neighbour is only a few Hz away.)
    return pitch(seg, sr, want, (1, 2, 3) if want > 200 else (3, 4, 5, 6, 7) if want > 80 else (5, 6, 7, 8, 9, 10))


def measure(s, groups, params, dur=1.4, gap=0.35, pluck=False):
    sr, x = play(s, groups, params, dur, gap)
    out, t = [], 0.1
    for g in groups:
        a, b = (0.12, 0.7) if pluck else (0.5, dur - 0.05)
        seg = x[int((t + a) * sr):int((t + b) * sr)]
        out.append([cents(heard(seg, sr, mtof(where(s, k))), mtof(where(s, k))) for k in g])
        t += dur + gap
    return out


bad = 0
verbose = "-v" in sys.argv


def expect(name, ok, text):
    global bad
    bad += not ok
    if verbose or not ok:
        print(f"{'ok  ' if ok else 'FAIL'}  {name}: {text}")


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("-")]
    if args:
        evalkit.RENDER = args[0]
    # Style 1 would move a piano-tuned note by up to ~8 cents: a retuned one stays.
    for name, inst in INSTRUMENTS.items():
        lo = OPEN_STRINGS[name][0][0]
        for sname, s in (("Bayati on D", BAYATI_D), ("just C major", JUST_C), ("19 equal steps", EDO19)):
            keys = in_scale(s, lo + 0.4, lo + 34)
            keys = keys[::2] if s is EDO19 else keys[::1 if name == "violin" else 2]
            for how, p, limit, pluck in (("bowed", {}, 6, False), ("Poly", {"chord.poly": 1}, 6, False), ("pizzicato", {"artic": 4}, 6, True)):
                ks = keys if how == "bowed" else keys[::3]
                c = [r[0] for r in measure(s, [[k] for k in ks], {"instrument": inst, "finger.style": 1, **p}, pluck=pluck)]
                # (The cello's and bass's low bowed notes are up to ~7 cents off in piano tuning too.)
                over = [abs(v) - (max(limit, 9) if where(s, k) < 48.6 else limit) for v, k in zip(c, ks)]
                w = int(np.argmax(np.abs(c)))
                expect(f"{name}, {sname}, {how}", max(over) <= 0,
                       f"{len(c)} notes, mean {np.mean(c):+.1f}, worst {c[w]:+.1f} cents (key {ks[w]})")
        # Double stops: each note at the scale's pitch, not pure against the other.
        a = OPEN_STRINGS[name][0][2]  # (the third string's note and up: two strings can share them)
        for sname, s in (("Bayati on D", BAYATI_D), ("19 equal steps", EDO19)):
            ks = in_scale(s, a - 4, a + 9)
            pairs = [[k, m] for k in ks for m in ks if 3.4 <= where(s, m) - where(s, k) <= 5.6][:5]
            c = np.array(measure(s, pairs, {"instrument": inst, "finger.style": 1}))
            expect(f"{name}, {sname}, double stops", np.abs(c).max() <= 8, f"{len(pairs)} pairs, worst {np.abs(c).max():.1f} cents (limit 8)")
        s = BAYATI_D
        ks = in_scale(s, OPEN_STRINGS[name][0][0] + 25, OPEN_STRINGS[name][0][0] + 40)[:5]
        c = [r[0] for r in measure(s, [[k] for k in ks], {"instrument": inst, "artic": 5})]
        expect(f"{name}, Bayati on D, harmonics", max(map(abs, c)) <= 20, "cents " + " ".join(f"{v:+.0f}" for v in c) + " (limit 20)")

    # A scale at the piano's own pitches changes nothing but which keys play.
    line = [[k] for k in (62, 64, 65, 67, 69, 71)]
    same = np.array_equal(play(None, line, {}, 0.5)[1], play(MAJOR_C, line, {}, 0.5)[1])
    expect("C major (piano pitches)", same, "bit for bit as with no scale" if same else "differs from no scale")
    # Slurred, and back to a held key: the note under it keeps its pitch.
    ev = [{"t": 0.1, "on": 64, "vel": 80}, {"t": 1.2, "on": 65, "vel": 80}, {"t": 2.3, "off": 65}, {"t": 3.6, "off": 64}]
    sr, x = render({"patch": REFERENCE, "length": 4.2, "events": ev, "custom": bank(BAYATI_D), "params": {"room.mix": 0, "vib.depth": 0}})
    c = [cents(pitch(x[int(t * sr):int((t + 0.8) * sr)], sr, mtof(where(BAYATI_D, k))), mtof(where(BAYATI_D, k))) for t, k in ((0.35, 64), (1.45, 65), (2.6, 64))]
    expect("a slur and back", max(map(abs, c)) <= 6, "cents " + " ".join(f"{v:+.1f}" for v in c))

    # The sequencer's Key Sound: off, a held key is silent; switched while it's held, it ends and starts.
    def seq(auto=None, curve=None, steps=(), **params):
        p = {"steps": 16, "notes": list(steps)}
        q = {"patterns": [p]}
        if auto:
            q["auto"], p["auto"] = [{"id": 1, "mode": "set", "keys": True, **auto}], {"1": curve}
        return {"custom": {"sk.seq": q}, "params": {"room.mix": 0, "vib.depth": 0, "arp.on": 2, "arp.rate": 6, **params}}

    def run(sc, key=67, extra=()):
        ev = [{"t": 0.1, "on": key, "vel": 80}, {"t": 3.6, "off": key}, *extra]
        return render({"patch": REFERENCE, "length": 4.5, "transport": {"bpm": 120, "playing": True}, "events": ev, **sc})

    for poly in (0, 1):
        sr, on = run(seq(**{"chord.poly": poly}))
        sr, off = run(seq(**{"arp.keyOn": 0, "chord.poly": poly}))
        a, b = level_db(on[sr:3 * sr]), level_db(off[sr:3 * sr])
        expect(f"Key Sound off ({'Poly' if poly else 'Solo'})", b < -100 < -40 < a, f"on {a:.0f} dB, off {b:.0f} dB")
    # A curve in the bend wheel's place (up to +1 = the bend range, 2 semitones), Solo and Poly; the wheel itself still works.
    for poly in (0, 1):
        sr, x = run(seq({"target": "sk.bend"}, [[0, 0, 1], [8, 1, 1]], **{"chord.poly": poly}))
        c = [cents(pitch(x[int(t * sr):int((t + 0.6) * sr)], sr, mtof(67) * 2 ** (st / 12)), mtof(67)) for t, st in ((0.8, 0), (2.4, 2))]
        expect(f"bend curve ({'Poly' if poly else 'Solo'})", abs(c[0]) < 10 and abs(c[1] - 200) < 10, f"{c[0]:+.0f}, then {c[1]:+.0f} cents (want 0, 200)")
    print("scale check:", "FAILED" if bad else "ok")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
