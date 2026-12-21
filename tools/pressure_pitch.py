#!/usr/bin/env python3
"""How far a held note's pitch moves with Pressure, against the real string's flattening
(docs/HISTORY.md 13.1b; docs/MODEL.md "Flattening that follows the force").

Pressure only scales the bow force (x 2^(1.5 Pressure)): bow speed and beta stay. Each note is
held 4 s in instrument_lab (the whole instrument; `chord`, the string forced, no vibrato,
velocity 0.6 so the dynamic is the one asked for) and its pitch taken from the bridge force,
the median over 0.2 s windows from 1 s on (partials 1-8, as mdw_steady.py: the note wanders by
a few cents, bow changes included), re the same note at Pressure 0. Only Helmholtz rows count (the stick test). Notes: each open
string and a stopped one a major third up (a fifth up rings with the next open string).

The target is the robot-bowed cello G string's (mdw Vienna part 1, CC BY 4.0;
tools/mdw_steady.py): flattening linear in force, FLAT_K (1/v_b - 1/FLAT_V0) cents per
newton, none past FLAT_V0, about the same at every beta; other strings by force / Z0 [T].

  python3 tools/pressure_pitch.py [--instrument cello] [--holdout] [--json a.json]
      the pitch change at three dynamics x Pressures -0.3 / +0.25 / +0.5, synth vs the law;
      --holdout: dynamics 0.3 / 0.7 and Pressures -0.15 / +0.15 / +0.4 (not the fit's grid)
  python3 tools/pressure_pitch.py --instrument cello --fit
      InstrumentDef::flatExcess (open strings): per string, at the performer's dynamics
      0, 0.125 .. 1, how much more the synth flattens per newton than the law
      (Pressure -0.15 vs +0.15; >= 0), with the correction off (LAB_FLAT=0). Stopped notes
      are measured too, as a check: this model's flatten no more than the law (13.1b), so
      they need no table.
  --off: the synth without the correction (LAB_FLAT=0), for before/after.
"""
import concurrent.futures as cf
import json
import os
import subprocess
import sys
import tempfile
import numpy as np
from scipy.io import wavfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from evalkit import instrument_arg, OPEN_STRINGS   # noqa: E402
from mdw_steady import pitch   # noqa: E402

LAB = os.environ.get("LAB", os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "build", "instrument_lab"))
# The robot's law: tools/mdw_steady.py --json, its sweeps at beta 0.035-0.16, a soft-L1 fit
# (rms 1.9 cents per newton).
FLAT_K, FLAT_V0 = 0.32, 0.25
Z0 = {"violin": (0.33, 0.24, 0.20, 0.19), "viola": (0.496, 0.325, 0.226, 0.181),
      "cello": (1.46, 1.00, 0.67, 0.56), "bass": (3.78, 2.74, 1.99, 1.47)}
STOP = 4
NODES = tuple(np.round(np.linspace(0, 1, 9), 3))   # InstrumentDef::kFlatNodes

inst, argv = instrument_arg(sys.argv[1:])
FIT = "--fit" in argv
JSON = argv[argv.index("--json") + 1] if "--json" in argv else None
OFF = FIT or "--off" in argv
JOBS = int(argv[argv.index("-j") + 1]) if "-j" in argv else (os.cpu_count() or 2)
DYNS, PRESSURES = (0.15, 0.5, 0.85), (-0.3, 0.0, 0.25, 0.5)
if "--holdout" in argv:
    DYNS, PRESSURES = (0.3, 0.7), (-0.15, 0.0, 0.15, 0.4)
if FIT:
    DYNS, PRESSURES = tuple(float(x) for x in NODES), (-0.15, 0.0, 0.15)


def held(s, note, dyn, p):
    fd, w = tempfile.mkstemp(suffix=".wav")
    os.close(fd)
    o = subprocess.run([LAB, "chord", str(note)], capture_output=True, text=True,
                       env={**os.environ, "SM_INSTRUMENT": inst, "LAB_STRING": str(s), "LAB_DYN": str(dyn),
                            "LAB_PRESSURE": str(p), "LAB_CENTS": "1", "LAB_VIB": "0", "LAB_WAV": w,
                            "LAB_HOLD": "4", "LAB_VEL": "0.6",
                            **({"LAB_FLAT": "0"} if OFF else {})}).stdout
    sr, x = wavfile.read(w)
    os.unlink(w)
    f0 = 440 * 2 ** ((note - 69) / 12)
    cs = []
    for t in np.arange(1.0, 3.8, 0.1):
        hz, sp = pitch(x[int(t * sr):int((t + 0.2) * sr)].astype(float), sr, f0 * 0.92, f0 * 1.08)
        if hz == hz and sp < 3:
            cs.append(1200 * np.log2(hz / f0))
    line = next((l for l in o.splitlines() if l.strip().startswith("cents")), "")
    reg = next((l for l in o.splitlines() if ": force" in l), "").rsplit(":", 1)[-1].strip()
    num = lambda key: float(line.split(key + " ")[1].split()[0]) if line else float("nan")
    ok = reg == "helmholtz" and len(cs) >= 15
    return dict(cents=float(np.median(cs)) if cs else float("nan"), F=num("force"), vb=num("v_b"),
                beta=num("beta"), dyn=num("dyn"), ok=ok)


def law(vb, z0):
    """The real string's flattening, cents per newton (<= 0)."""
    return -FLAT_K * max(1 / vb - 1 / FLAT_V0, 0.0) / z0


def measure():
    opens, names = OPEN_STRINGS[inst]
    jobs = [(s, opens[s] + st, d, p) for s in range(4) for st in (0, STOP) for d in DYNS for p in PRESSURES]
    with cf.ThreadPoolExecutor(JOBS) as ex:
        return opens, names, dict(zip(jobs, ex.map(lambda j: held(*j), jobs)))


def fit():
    opens, names, R = measure()
    print(f"{inst}: the synth's flattening per newton / the string's law (cents/N), by the performer's dynamic")
    tables = {}
    for st in (0, STOP):
        rows = []
        for s in range(4):
            pts = []
            for d in DYNS:
                lo, mid, hi = (R[(s, opens[s] + st, d, p)] for p in PRESSURES)
                if not (lo["ok"] and hi["ok"] and mid["ok"]) or hi["F"] - lo["F"] < 1e-4:
                    continue
                m = (hi["cents"] - lo["cents"]) / (hi["F"] - lo["F"])
                pts.append((mid["dyn"], m, law(mid["vb"], Z0[inst][s]), mid["vb"]))
            if len(pts) >= 3:          # fewer: too little to go on, left off
                P = np.array(sorted(pts))
                node = np.interp(NODES, P[:, 0], np.maximum(P[:, 2] - P[:, 1], 0.0))   # held flat past the ends
            else:
                P, node = np.zeros((0, 4)), np.zeros(len(NODES))
            rows.append(node)
            det = "  ".join(f"d{d:.2f} {m:+.1f}/{l:+.1f}" for d, m, l, v in P)
            print(f"  {names[s]} {'open' if not st else f'+{STOP}':5s} {det}")
        tables["es" if st else "e"] = rows
    print(f"  stopped notes: largest excess {max(max(r) for r in tables['es']):.1f} cents/N (none needed if ~0)")
    print("  for model/defs (InstrumentDef::flatExcess, lowest string first; dynamics 0, 0.125 .. 1):")
    print("    const float e[4][9] = {" + ",\n        ".join("{" + ", ".join(f"{x:.1f}f" for x in r) + "}" for r in tables["e"]) + "};")


def evaluate():
    opens, names, R = measure()
    print(f"{inst}: pitch change re Pressure 0 (cents), synth / the string's law; '-' not Helmholtz")
    w = 9 * (len(PRESSURES) - 1)
    print(f"  {'':10s}" + "".join(f"{f'dyn {d}':>{w}s}" for d in DYNS))
    print(f"  {'':10s}" + "".join("".join(f"{f'P{p:+.2f}':>9s}" for p in PRESSURES if p) for _ in DYNS))
    out = {"rows": []}
    for s in range(4):
        for st in (0, STOP):
            note = opens[s] + st
            line = f"  {names[s]} {'open' if not st else f'+{STOP}':5s}  "
            for d in DYNS:
                r0 = R[(s, note, d, 0.0)]
                for p in PRESSURES:
                    if not p:
                        continue
                    r = R[(s, note, d, p)]
                    if not (r0["ok"] and r["ok"]):
                        line += f"{'-':>9s}"
                        continue
                    dc = r["cents"] - r0["cents"]
                    tg = law(r["vb"], Z0[inst][s]) * (r["F"] - r0["F"])
                    line += f"{dc:+5.1f}/{tg:+3.0f}"
                    out["rows"].append(dict(string=names[s], stopped=bool(st), dyn=d, pressure=p, dc=dc, target=tg,
                                            F=r["F"], F0=r0["F"], vb=r["vb"], beta=r["beta"]))
            print(line)
    e = np.array([r["dc"] - r["target"] for r in out["rows"]])
    if len(e):
        print(f"  synth - string: median {np.median(e):+.1f} cents, rms {np.sqrt(np.mean(e ** 2)):.1f}, "
              f"90% within {np.percentile(np.abs(e), 90):.1f}, worst {np.abs(e).max():.1f}; |err| > 3 cents "
              f"{np.mean(np.abs(e) > 3):.0%} of {len(e)}")
        out.update(rms=float(np.sqrt(np.mean(e ** 2))), median=float(np.median(e)), worst=float(np.abs(e).max()))
    if JSON:
        json.dump(out, open(JSON, "w"), indent=1)


if __name__ == "__main__":
    fit() if FIT else evaluate()
