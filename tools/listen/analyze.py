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

A page with separate ratings (make_test.py --ratings attack,sustain) is reported per rating. With
13.2b's versions (old, candidate), it starts with them: each version's mean rating per instrument,
and trial by trial which of today's synth (modelled), the old and the candidate was rated highest.
"""
import json
import sys
from collections import defaultdict

import numpy as np
from scipy.stats import spearmanr

TERMS = ["score", "attack", "early", "sustain", "common", "diff", "rate"]
MODELS = ("modelled", "pickup", "library", "vibrato", "smooth", "old", "candidate")
PAIRS = [("pickup", "modelled"), ("library", "modelled"), ("vibrato", "modelled"), ("smooth", "modelled"),
         ("old", "modelled"), ("candidate", "modelled"), ("candidate", "old")]
FRICTION = ("modelled", "old", "candidate")   # 13.2b: today's, before Phase 12.4, the compromise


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
        rec = defaultdict(list)
        for r in res["ratings"]:
            rec[(r["trial"], r["version"])].append(r["rating"])
        found = np.mean([np.mean(rec[(t, "recording")]) >= 90 for t in by if (t, "recording") in rec])
        anchor = np.mean([np.mean(v) for (t, ver), v in rec.items() if ver == "anchor"])
        keep = (found >= 0.85 and anchor < 90) or "--keep-all" in sys.argv
        print(f"{res.get('who') or f}: {len(by)} trials, hidden recording found in {100 * found:.0f} %, "
              f"anchor rated {anchor:.0f}{'' if keep else '  — left out'}")
        if keep:
            allr += [dict(r, who=res.get("who") or f) for r in res["ratings"]]
    if not allr:
        return
    aspects = sorted({r.get("aspect", "") for r in allr})
    if any(v in {r["version"] for r in allr} for v in ("old", "candidate")):
        friction(allr, dist, aspects)
    for asp in aspects:
        if asp:
            print(f"\n======== {asp} ========")
        report([r for r in allr if r.get("aspect", "") == asp], dist)


def friction(allr, dist, aspects):
    """13.2b: today's synth (modelled), before Phase 12.4 (old) and the compromise (candidate)."""
    vers = [v for v in FRICTION if v in {r["version"] for r in allr}]
    insts = sorted({dist[(r["trial"], r["version"])]["instrument"] for r in allr})
    print("\n13.2b: mean rating (± standard error) per instrument; today = modelled")
    print(f"  {'':18s}" + "".join(f"{v:>16s}" for v in vers))
    for asp in aspects:
        for inst in insts + ["all"]:
            line = f"  {(asp or 'rating') + ' ' + inst:18s}"
            for v in vers:
                x = [r["rating"] for r in allr if r["version"] == v and r.get("aspect", "") == asp
                     and (inst == "all" or dist[(r["trial"], v)]["instrument"] == inst)]
                se = np.std(x, ddof=1) / np.sqrt(len(x)) if len(x) > 1 else 0
                line += f"{np.mean(x):10.1f} ± {se:3.1f}" if x else f"{'-':>16s}"
            print(line)
    print("\n  trial by trial (highest rated first; = ties):")
    by = defaultdict(dict)
    for r in allr:
        if r["version"] in vers:
            by[(r["who"], r["trial"], r.get("aspect", ""))][r["version"]] = r["rating"]
    wins = defaultdict(lambda: defaultdict(float))
    for (who, trial, asp), rr in sorted(by.items(), key=lambda kv: (kv[0][2], kv[0][1], kv[0][0])):
        m = dist[(trial, vers[0])]
        order = sorted(rr, key=lambda v: -rr[v])
        top = [v for v in order if rr[v] == rr[order[0]]]
        for v in top:
            wins[asp][v] += 1 / len(top)
        name = f"{m['instrument']} {m['note']} {m['dyn']}"
        print(f"  {asp:8s} {who:8s} {name:24s} " + "  ".join(f"{v} {rr[v]:.0f}" for v in order))
    for asp in aspects:
        print(f"  highest rated, {asp or 'rating'}: " + ", ".join(f"{v} {wins[asp][v]:.1f}" for v in vers))


def report(allr, dist):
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

    present = {r["version"] for r in allr}
    for a, b in PAIRS:
        if a not in present or b not in present:
            continue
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
