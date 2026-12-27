#!/usr/bin/env python3
"""The mod matrix against the instrument (docs/MODEL.md "Modulation"; CI runs it).

The instrument plays in processGlobal, where the kit's per-note sources count
as 0, so the synth passes each note's values over from its silent voice. This
checks that they arrive: every destination moves the sound (from a per-note
source, in Solo and in Poly), per-note sources reach the note they belong to,
Pitch Offset moves the pitch by what it says (open strings too, without a
jump as it crosses 0), Voice Level the level, and a string ringing after its
key-up keeps its note's modulation.

    python3 tools/mod_check.py [build/stringmodel_render]
"""
import json
import os
import subprocess
import sys
import tempfile
import wave

import numpy as np

RENDER = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else "build/stringmodel_render")
TMP = tempfile.mkdtemp()
ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
SR = 48000
fails = 0
# Straight, steady notes, dry: what moves is the modulation.
REFERENCE = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "tests", "patches", "reference.json")  # (evalkit.REFERENCE)
DRY = {**json.load(open(REFERENCE))["params"], "room.mix": 0, "vib.depth": 0, "bow.wander": 0, "finger.wander": 0, "bow.velSens": 0, "bow.swell": 0}


def render(routes, events, length=2.0, params=None, multi=None):
    d = {"length": length, "events": events}
    if multi:
        d["multi"] = multi
    else:
        d["patch"] = {"synthkit": 1, "synth": "string-model", "patchVersion": 2, "name": "x",
                      "params": {**DRY, **(params or {})}, "mod": routes}
    f, w = os.path.join(TMP, "s.json"), os.path.join(TMP, "s.wav")
    with open(f, "w") as h:
        json.dump(d, h)
    r = subprocess.run([RENDER, f, "--out", w], capture_output=True, text=True, cwd=ROOT)
    if "ignored" in r.stdout + r.stderr or r.returncode:
        sys.exit(f"render failed: {r.stdout}{r.stderr}")
    with wave.open(w) as h:
        n, width, ch = h.getnframes(), h.getsampwidth(), h.getnchannels()
        raw = h.readframes(n)
    if width == 3:
        b = np.frombuffer(raw, np.uint8).reshape(-1, 3).astype(np.int32)
        x = ((b[:, 0] << 8 | b[:, 1] << 16 | b[:, 2] << 24) >> 8) / 2.0**23
    else:
        x = np.frombuffer(raw, {2: np.int16, 4: np.int32}[width]) / 2.0 ** (8 * width - 1)
    return x.reshape(-1, ch).mean(axis=1)


def route(src, dst, amt, via=None):
    r = {"src": src, "dst": dst, "amt": amt}
    if via:
        r["via"] = via
    return r


def note(n, t0, t1, vel=90):
    return [{"t": t0, "on": n, "vel": vel}, {"t": t1, "off": n}]


def db(x, t0, t1):
    s = x[int(t0 * SR):int(t1 * SR)]
    return 10 * np.log10(np.mean(s * s) + 1e-20)


def cents(x, t0, t1, ref):
    """Pitch re `ref` Hz: the phase slope of the demodulated fundamental."""
    s = x[int(t0 * SR):int(t1 * SR)]
    t = np.arange(len(s)) / SR
    z = s * np.exp(-2j * np.pi * ref * t)
    k = int(SR / ref * 8)
    z = np.convolve(z, np.hanning(k), "valid")[::48]
    hz = np.polyfit(np.arange(len(z)) * 48 / SR, np.unwrap(np.angle(z)), 1)[0] / (2 * np.pi)
    return 1200 * np.log2(1 + hz / ref)


def check(name, ok, detail=""):
    global fails
    fails += not ok
    print(f"{'ok  ' if ok else 'FAIL'} {name}{'  ' + detail if detail else ''}")


# ---- every destination, from a per-note source ----
OWN = """bow.dynamics bow.pressure bow.contact bow.pontStyle bow.tilt bow.bite bow.swell bow.change
bow.releaseRing bow.wander artic.tremRate vib.depth vib.rate vib.delay vib.shape finger.shift finger.portamento
finger.wander bow.noise bow.catch bow.hairNoise finger.noise body.coupling body.wolf body.hill body.resonance
body.a0 body.nasal body.brilliance body.softness body.voice body.stringColour out.width mic.angle mic.elevation
mic.distance room.mix sk.pitch sk.level eq.hp eq.lp eq.low.freq eq.mid.freq eq.high.freq eq.low.gain eq.mid.gain
eq.high.gain eq.low.q eq.mid.q eq.high.q""".split()
for poly in (0, 1):
    # two overlapping stopped notes: a shift in Solo (a sixth on one string, slurred), two players in Poly
    ev = note(64, 0.1, 1.0, 100) + note(76, 0.7, 1.4, 60)
    setup = {
        "artic.tremRate": {"artic": 3}, "body.wolf": {"instrument": 1}, "bow.catch": {"instrument": 1},
        "bow.pontStyle": {"bow.contact": 0.7}, "vib.rate": {"vib.depth": 40}, "vib.delay": {"vib.depth": 40},
        "vib.shape": {"vib.depth": 40}, "bow.change": {"bow.legato": 0},
        "finger.shift": {"string.select": 2, "bow.slurRange": 24},
        "finger.noise": {"string.select": 2, "bow.slurRange": 24, "finger.shift": 0.2},
        "finger.portamento": {"finger.portamento": 0.0, "string.select": 0},
    }
    setup.update({d: {"eq.on": 1, "eq.low.gain": 9, "eq.mid.gain": -9, "eq.high.gain": 9} for d in OWN if d.startswith("eq.")})
    # Slides need one player; a slow, slurred leap for Portamento.
    solo_only = {"finger.shift", "finger.noise", "finger.portamento", "bow.change"}
    dead = []
    for d in OWN:
        if poly and d in solo_only:
            continue
        p = {**setup.get(d, {}), "chord.poly": poly}
        e = note(64, 0.1, 1.5, 100) + note(71, 1.3, 1.9, 30) if d == "finger.portamento" else ev
        a = render([], e, params=p)
        # up, else down: some start at an end of their range
        if all(np.max(np.abs(a - render([route("velocity", d, amt)], e, params=p))) < 1e-4 for amt in (0.4, -0.4)):
            dead.append(d)
    check(f"every destination moves the sound ({'Poly' if poly else 'Solo'})", not dead, " ".join(dead))

# ---- every kind of source ----
for name, r, p in [
    ("velocity", route("velocity", "bow.contact", 0.4), {}),
    ("key", route("key", "bow.contact", 0.4), {}),
    ("random", route("random", "bow.contact", 0.4), {}),
    ("note.age", route("note.age", "bow.contact", 0.4), {}),
    ("LFO, global", route("lfo1", "bow.contact", 0.4), {}),
    ("LFO, per voice", route("lfo1", "bow.contact", 0.4), {"lfo1.mode": 1}),
    ("LFO, fade-in", route("lfo1", "bow.contact", 0.4), {"lfo1.fade": 1}),
    ("shape, per note", route("shape1", "bow.contact", 0.4), {}),
    ("shape, first note", route("shape1", "bow.contact", 0.4), {"shape1.trigger": 1}),
    ("via", route("lfo1", "bow.contact", 0.4, "velocity"), {}),
    ("release.vel", route("release.vel", "bow.releaseRing", -1), {}),
]:
    ev = note(69, 0.1, 1.2)
    a, b = render([], ev, params=p), render([r], ev, params=p)
    check(f"source: {name}", np.max(np.abs(a - b)) > 1e-4)

# ---- each note gets its own ----
lv = [route("velocity", "sk.level", 1)]
x = render(lv, note(69, 0.1, 1.0, 127) + note(71, 2.5, 3.4, 32), 4, {"sk.level": 0})
y = render([], note(69, 0.1, 1.0, 127) + note(71, 2.5, 3.4, 32), 4)
got = [db(x, a, b) - db(y, a, b) for a, b in ((0.5, 0.9), (2.9, 3.3))]
want = [0, 20 * np.log10(32 / 127)]
check("velocity -> Voice Level, note by note", all(abs(g - w) < 0.5 for g, w in zip(got, want)), f"{got[0]:.1f}, {got[1]:.1f} dB")
g = db(x, 1.1, 1.4) - db(y, 1.1, 1.4), db(x, 3.5, 3.8) - db(y, 3.5, 3.8)
check("kept while the string rings", abs(g[0]) < 0.5 and abs(g[1] - want[1]) < 0.5, f"{g[0]:.1f}, {g[1]:.1f} dB")

p = {"sk.level": 0, "chord.poly": 1}


def band(x, hz):
    s = x[int(0.8 * SR):int(1.8 * SR)] * np.hanning(SR)
    return 20 * np.log10(np.abs(np.dot(s, np.exp(-2j * np.pi * hz * np.arange(SR) / SR))) + 1e-9)


ev = note(62, 0.1, 1.9, 127) + note(71, 0.2, 1.9, 13)
x, y = render(lv, ev, 2, p), render([], ev, 2, {"chord.poly": 1})
g = [band(x, h) - band(y, h) for h in (293.66, 493.88)]
check("Poly: each key's own level", abs(g[0]) < 1 and abs(g[1] + 19.8) < 1.5, f"{g[0]:.1f}, {g[1]:.1f} dB (want 0, -19.8)")

p = {"player.number": 3, "player.timing": 50, "player.tuning": 0, "sk.level": 0}
ev = note(69, 0.1, 1.0, 127) + note(71, 1.0, 1.9, 32)
x, y = render(lv, ev, 2.5, p), render([], ev, 2.5, {**p, "sk.level": 1})
g = [db(x, a, b) - db(y, a, b) for a, b in ((0.5, 0.99), (1.3, 1.8))]
check("a late Player's notes keep their own", abs(g[0]) < 0.5 and abs(g[1] - want[1]) < 0.5, f"{g[0]:.1f}, {g[1]:.1f} dB")

# ---- Pitch Offset: 1/24 of its range is a semitone ----
for n, what in ((71, "stopped"), (69, "open string")):
    f0 = 440 * 2 ** ((n - 69) / 12)
    p = {"finger.style": 0, "finger.avoidOpen": 0}
    base = cents(render([], note(n, 0.1, 1.9), 2, p), 0.8, 1.8, f0)
    up = cents(render([route("const", "sk.pitch", 1 / 24)], note(n, 0.1, 1.9), 2, p), 0.8, 1.8, f0)
    check(f"Pitch Offset +1 semitone, {what}", abs(up - base - 100) < 6, f"{up - base:.1f} cents")
    tiny = cents(render([route("const", "sk.pitch", 0.02 / 24)], note(n, 0.1, 1.9), 2, p), 0.8, 1.8, f0)
    check(f"Pitch Offset +2 cents, {what}: no jump", abs(tiny - base - 2) < 1, f"{tiny - base:.2f} cents")

# ---- Voice Level: a slow square tremolo, also after the key-up, also in Poly ----
for poly in (0, 1):
    p = {"lfo1.shape": 4, "lfo1.rate": 2, "chord.poly": poly, "bow.release": 1}
    x = render([route("lfo1", "sk.level", 0.5), route("const", "sk.level", -0.5)], note(62, 0.1, 1.0), 2.2, p)
    on, off = [], []
    for k in range(1, 8):
        (on if k % 2 == 0 else off).append(db(x, 0.25 * k + 0.12, 0.25 * k + 0.24))
    check(f"tremolo to silence and back, ringing on ({'Poly' if poly else 'Solo'})",
          min(on) - max(off) > 15 and on[-1] > -60, f"on {[round(v) for v in on]} off {[round(v) for v in off]} dB")

# ---- the mod wheel ----
wheel = [{"t": 0, "cc": 1, "value": 127}]
old = {"synthkit": 1, "synth": "string-model", "patchVersion": 1, "name": "old", "params": {**DRY, "bow.dynamics": 0.3}}
f, w = os.path.join(TMP, "o.json"), os.path.join(TMP, "o.wav")


def old_patch(ev):
    with open(f, "w") as h:
        json.dump({"patch": old, "length": 2, "events": ev}, h)
    subprocess.run([RENDER, f, "--out", w], capture_output=True, cwd=ROOT, check=True)
    return open(w, "rb").read()


check("a sound saved before (version 1) keeps its wheel: full wheel = CC 11 full",
      old_patch(wheel + note(69, 0.1, 1.8)) == old_patch([{"t": 0, "cc": 11, "value": 127}] + note(69, 0.1, 1.8)))
a = render([], note(69, 0.1, 1.8))
b = render([], wheel + note(69, 0.1, 1.8))
check("without a route the wheel does nothing", np.array_equal(a, b))

# ---- a multi: each part its own routes ----
part = {"synthkit": 1, "synth": "string-model", "patchVersion": 2, "name": "p", "params": {**DRY, "sk.level": 0}}
m = {"format": "sk.multi", "version": 1, "synth": "string-model", "name": "m",
     "parts": [{"patch": {**part, "mod": lv}}, {"patch": {**part, "mod": []}}],
     "zones": [{"part": 0, "key": [70, 103]}, {"part": 1, "key": [55, 69]}]}
x = render(None, note(74, 0.1, 0.9, 127) + note(62, 2.5, 3.4, 127), 4, multi=m)
check("a multi's parts have their own routes", db(x, 0.5, 0.9) > -50 and db(x, 2.9, 3.3) < -90, f"{db(x, 0.5, 0.9):.0f}, {db(x, 2.9, 3.3):.0f} dB")

print("all passed" if not fails else f"{fails} failed")
sys.exit(1 if fails else 0)
