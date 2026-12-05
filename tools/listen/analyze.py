#!/usr/bin/env python3
"""Do the listening test's ratings agree with the perceptual terms?

    python3 -I tools/listen/analyze.py strings.json results1.json [results2.json …] [--keep-all]

strings.json is what make_test.py wrote next to the page (every version's distances); the
results are what the page gave each listener. It reports:

  - whether each listener found the hidden recording (≥ 90 in most trials) and rated the anchor
    lower: a listener who didn't is left out, as MUSHRA does;
  - per version, the mean rating and each term;
  - per term, among the synth's versions only (the recording and the anchor are easy ends and
    flatter a correlation): the rank correlation with the ratings, and how many pairs of
    versions in one trial the term orders as the listener did;
  - the three questions the test was built for, trial by trial: is the Pickup rated below
    Modelled, Library Mic against Modelled, deeper vibrato against Modelled; and which terms
    predicted each answer.
"""
import json
import sys
from collections import defaultdict

import numpy as np
from scipy.stats import spearmanr

TERMS = ["score", "attack", "early", "sustain", "common", "diff", "rate"]
MODELS = ("modelled", "pickup", "library", "vibrato", "smooth")
PAIRS = [("pickup", "modelled"), ("library", "modelled"), ("vibrato", "modelled"), ("smooth", "modelled")]


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    man = json.load(open(args[0]))
    dist = {(m["trial"], m["version"]): m for m in man}
    allr = []
    for f in args[1:]:
        res = json.load(open(f))
        by = defaultdict(dict)
        for r in res["ratings"]:
            by[r["trial"]][r["version"]] = r["rating"]
        found = np.mean([t.get("recording", 0) >= 90 for t in by.values()])
        anchor = np.mean([t["anchor"] for t in by.values() if "anchor" in t])
        keep = (found >= 0.85 and anchor < 90) or "--keep-all" in sys.argv
        print(f"{res.get('who') or f}: {len(by)} trials, hidden recording found in {100 * found:.0f} %, "
              f"anchor rated {anchor:.0f}{'' if keep else '  — left out'}")
        if keep:
            allr += [dict(r, who=res.get("who") or f) for r in res["ratings"]]
    if not allr:
        return
    val = lambda r, k: dist[(r["trial"], r["version"])].get(k, np.nan)

    print(f"\n{'version':10s} {'rating':>7s}" + "".join(f"{t:>8s}" for t in TERMS))
    vers = defaultdict(list)
    for r in allr:
        vers[r["version"]].append(r)
    for v, rs in sorted(vers.items(), key=lambda kv: -np.mean([r["rating"] for r in kv[1]])):
        print(f"{v:10s} {np.mean([r['rating'] for r in rs]):7.1f}" + "".join(f"{np.nanmean([val(r, t) for r in rs]):8.1f}" for t in TERMS))

    models = [r for r in allr if r["version"] in MODELS]
    groups = defaultdict(list)
    for r in models:
        groups[(r["who"], r["trial"])].append(r)
    print(f"\nsynth versions only ({len(models)} ratings): rank correlation with the rating (want < 0), "
          f"and pairs in one trial ordered as the listener did")
    for t in TERMS:
        x = [(r["rating"], val(r, t)) for r in models if val(r, t) == val(r, t)]
        rho = spearmanr(*zip(*x))[0] if len(x) > 3 else np.nan
        agree = total = 0
        for rows in groups.values():
            for i in range(len(rows)):
                for j in range(i + 1, len(rows)):
                    a, b = rows[i], rows[j]
                    da, db = val(a, t), val(b, t)
                    if a["rating"] == b["rating"] or da != da or db != db or da == db:
                        continue
                    total += 1
                    agree += (a["rating"] > b["rating"]) == (da < db)
        print(f"  {t:8s} ρ {rho:+.2f}   pairs {agree:3d} of {total:3d} ({100 * agree / max(total, 1):.0f} %)")

    for a, b in PAIRS:
        print(f"\n{a} vs {b}, trial by trial (+: {a} rated higher):")
        hits = defaultdict(int)
        n = 0
        for (who, trial), rows in sorted(groups.items()):
            rr = {r["version"]: r for r in rows}
            if a not in rr or b not in rr or rr[a]["rating"] == rr[b]["rating"]:
                continue
            n += 1
            better = rr[a]["rating"] > rr[b]["rating"]
            pred = []
            for t in TERMS:
                da, db = val(rr[a], t), val(rr[b], t)
                if da == da and db == db and da != db and (da < db) == better:
                    hits[t] += 1
                    pred.append(t)
            name = f"{dist[(trial, a)]['instrument']} {dist[(trial, a)]['note']} {dist[(trial, a)]['dyn']}"
            print(f"  {who:8s} {name:24s} {rr[a]['rating'] - rr[b]['rating']:+4.0f}   predicted by: {' '.join(pred) or '—'}")
        if n:
            print("  terms right: " + ", ".join(f"{t} {hits[t]}/{n}" for t in TERMS))


if __name__ == "__main__":
    main()
