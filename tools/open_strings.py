#!/usr/bin/env python3
"""Open strings' pitch under the bow at three dynamics (cents vs equal
temperament, Intonation Style 0). Use after changing friction, string or
the open-string allowance (InstrumentDef::openTuneCents): each should be
within a few cents.   python3 tools/open_strings.py [--instrument cello|viola]   (RENDER=... to pick a build)"""
import sys
from evalkit import REFERENCE, render, pitch, cents, mtof, instrument_arg, INSTRUMENTS, OPEN_STRINGS

inst, _ = instrument_arg(sys.argv[1:])
OPENS, NAMES = OPEN_STRINGS[inst]

for dyn in (0.15, 0.5, 0.85):
    ev, t = [], 0
    for n in OPENS:
        ev += [{"t": t, "on": n, "vel": 80}, {"t": t + 2.0, "off": n}]
        t += 2.3
    sr, x = render({"patch": REFERENCE, "length": t + 0.5,
                    "params": {"room.mix": 0, "finger.style": 0, "bow.dynamics": dyn, "finger.avoidOpen": 0, "instrument": INSTRUMENTS[inst]}, "events": ev})
    row = []
    for i, n in enumerate(OPENS):
        seg = x[int((i * 2.3 + 0.6) * sr):int((i * 2.3 + 1.9) * sr)]
        row.append(cents(pitch(seg, sr, mtof(n)), mtof(n)))
    print(f"dynamics {dyn}: " + "  ".join(f"{s} {c:+.1f}" for s, c in zip(NAMES, row)))
