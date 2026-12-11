"""Each string's own colour, from two measurements of it (radiation_target.py --by-string --json):
per octave band, the string's residual less the mean of the strings ("rel": what the string adds
to the body's colour, which all strings share), kept only where both measurements agree in sign,
as the smaller of the two (docs/MODEL.md "String colour"). Prints InstrumentDef::stringColourDb.

  python3 tools/string_colour.py a.json b.json
  python3 tools/string_colour.py fit.json --gate check.json    # b only gates (measuring-only data)
"""
import argparse, json

BANDS = [125, 250, 500, 1000, 2000, 4000, 8000]


def rel(path):
    d = json.load(open(path))
    out = {}
    for c, per in d.items():
        for s, v in per.items():
            if len(v) >= 4 and v[3] == v[3]:  # not nan: all strings present in the band
                out[(int(float(c)), int(s))] = v[3]
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("a"); ap.add_argument("b", nargs="?"); ap.add_argument("--gate")
    o = ap.parse_args()
    A, B = rel(o.a), rel(o.b or o.gate)
    rows = []
    for s in range(4):
        row = []
        for c in BANDS:
            a, b = A.get((c, s)), B.get((c, s))
            if a is None or b is None or a * b <= 0:
                row.append(0.0)
            elif o.gate:
                row.append(a if abs(a) <= abs(b) else (abs(b) if a > 0 else -abs(b)))
            else:
                row.append(a if abs(a) <= abs(b) else b)
        rows.append(row)
    print("// bands " + ", ".join(f"{c}" for c in BANDS) + " Hz; strings from the lowest")
    print("{" + ", ".join("{" + ", ".join(f"{v:.1f}f" for v in r) + "}" for r in rows) + "}")


if __name__ == "__main__":
    main()
