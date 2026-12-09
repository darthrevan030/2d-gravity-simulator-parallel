#!/usr/bin/env python3
"""Rank every configuration in scripts/run_par_perf.sh CSV files and report the best one.

Standard library only. Works from any directory.

Usage:
    tools/best_config.py RESULTS.csv [more.csv ...] [--objective time|energy|edp|all]
                         [--top N] [--layout aos|soa] [--max-sem PCT] [-o RANKING.csv]

A configuration is (layout, partitioner, threads, grain_force, grain_move, grain_collide).
For each input (1k, 10k) the configurations are ranked by the objective: time_s, energy_j, or
EDP = energy x time (time is the default; time and energy are graded separately and EDP balances them).
--objective all ranks by each of the three in turn; -o then holds every ranking, one row per
(objective, input or "overall", configuration).
Then the configurations measured on every input are ranked together by the geometric mean of
value / best value on that input, so one default setting can be chosen for both. A "=" marks a
configuration that is within 2 standard errors of the best one, i.e. not a real difference.

Runs that are left out of the ranking, and counted in the output:
  - final_objects different from the usual value for that input: a setting changed the result
  - a standard error of the objective above --max-sem percent (default 0, which keeps everything;
    short runs are noisy, so a cutoff drops most of them and biases the ranking)
A "nt" grain is stored as the number it resolved to (n / threads), which differs between
inputs, so such configurations are only ranked together when the numbers happen to match.
"""

import argparse
import csv
import math
from collections import Counter, defaultdict
from pathlib import Path

OBJECTIVES = {"time": "time (s)", "energy": "energy (J)", "edp": "EDP (J*s)"}
KEY_COLUMNS = ("layout", "partitioner", "threads", "grain_force", "grain_move", "grain_collide")


def read_rows(paths):
    """One row per (input, configuration); when a configuration appears twice, the one with more reps."""
    best = {}
    for path in paths:
        with open(path, newline="") as f:
            for r in csv.DictReader(f):
                try:
                    row = {
                        "scenario": r["scenario"].strip(),
                        "key": tuple(r[c].strip() for c in KEY_COLUMNS),
                        "reps": int(r["reps"]),
                        "time": float(r["time_s"]),
                        "time_sem": float(r.get("time_sem_pct") or 0) / 100,
                        "energy": float(r["energy_j"]),
                        "energy_sem": float(r.get("energy_sem_pct") or 0) / 100,
                        "objects": r.get("final_objects", "").strip(),
                    }
                except (KeyError, ValueError) as e:
                    raise SystemExit(f"best_config.py: {path}: bad row {r} ({e})")
                k = (row["scenario"], row["key"])
                if k not in best or row["reps"] >= best[k]["reps"]:
                    best[k] = row
    if not best:
        raise SystemExit("best_config.py: no data rows")
    return list(best.values())


def value(row, objective):
    if objective == "time":
        return row["time"]
    if objective == "energy":
        return row["energy"]
    return row["time"] * row["energy"]


def rel_sem(row, objective):
    if objective == "time":
        return row["time_sem"]
    if objective == "energy":
        return row["energy_sem"]
    return math.hypot(row["time_sem"], row["energy_sem"])


def describe(key):
    layout, part, threads, gf, gm, gc = key
    text = f"{layout} {part} threads={threads} grain_force={gf}"
    if gm != "default" or gc != "default":
        text += f" grain_move={gm} grain_collide={gc}"
    return text


def tied(v1, e1, v2, e2):
    """Within 2 standard errors of each other (errors are absolute)."""
    return abs(v1 - v2) <= 2 * math.hypot(e1, e2)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("csv", nargs="+", type=Path)
    ap.add_argument("--objective", choices=[*OBJECTIVES, "all"], default="time")
    ap.add_argument("--top", type=int, default=10, help="rows to print per ranking (default 10)")
    ap.add_argument("--layout", help="only this layout (aos, soa)")
    ap.add_argument("--max-sem", type=float, default=0.0,
                    help="leave out runs whose objective has a standard error above this percent (0: keep all)")
    ap.add_argument("-o", "--output", type=Path, help="write the rankings to this CSV")
    args = ap.parse_args()

    rows = read_rows(args.csv)
    if args.layout:
        rows = [r for r in rows if r["key"][0] == args.layout]
        if not rows:
            raise SystemExit(f"best_config.py: no rows for layout {args.layout}")

    # a setting that changes the result is not a valid configuration
    usual = {}
    for scen in {r["scenario"] for r in rows}:
        counts = Counter(r["objects"] for r in rows if r["scenario"] == scen and r["objects"])
        if counts:
            usual[scen] = counts.most_common(1)[0][0]
    wrong = [r for r in rows if r["objects"] and r["objects"] != usual.get(r["scenario"])]
    rows = [r for r in rows if r not in wrong]

    out = []
    for obj in (OBJECTIVES if args.objective == "all" else [args.objective]):
        if out:
            print()
        out += rank(rows, wrong, usual, obj, args)

    if args.output:
        with open(args.output, "w", newline="") as f:
            w = csv.writer(f)
            w.writerow(["objective", "scope", "rank", "value", "ratio_to_best", "indistinguishable_from_best", *KEY_COLUMNS])
            w.writerows(out)
        print(f"rankings written to {args.output}")


def rank(rows, wrong, usual, obj, args):
    """Print the rankings for one objective; return them as CSV rows."""
    out = []
    noisy = [r for r in rows if args.max_sem > 0 and rel_sem(r, obj) * 100 > args.max_sem]
    rows = [r for r in rows if r not in noisy]
    print(f"objective: {OBJECTIVES[obj]}   {len(rows)} runs ranked; left out: "
          f"{len(wrong)} with a different final_objects, {len(noisy)} noisier than {args.max_sem:g}%")
    if wrong:
        print("  WARNING: these configurations changed the result, check them:")
        for r in wrong[:5]:
            print(f"    {r['scenario']}: {describe(r['key'])} (final_objects {r['objects']}, usual {usual.get(r['scenario'])})")
    if not rows:
        raise SystemExit(f"best_config.py: nothing left to rank for {obj}")

    by_scen = defaultdict(dict)  # scenario -> key -> row
    for r in rows:
        by_scen[r["scenario"]][r["key"]] = r

    best_of = {}
    for scen in sorted(by_scen, key=lambda s: (len(s), s)):
        ranked = sorted(by_scen[scen].values(), key=lambda r: value(r, obj))
        top = ranked[0]
        best_of[scen] = top
        v0, e0 = value(top, obj), value(top, obj) * rel_sem(top, obj)
        n_tied = sum(tied(value(r, obj), value(r, obj) * rel_sem(r, obj), v0, e0) for r in ranked)
        print(f"\n== input {scen}: best {describe(top['key'])}  {v0:.4g}  "
              f"({n_tied} of {len(ranked)} configurations within 2 SEM of it)")
        for i, r in enumerate(ranked[:args.top], 1):
            v, e = value(r, obj), value(r, obj) * rel_sem(r, obj)
            mark = "=" if tied(v, e, v0, e0) else " "
            print(f"  {i:>3}{mark} {v:>10.4g} ±{e:<8.2g} x{v / v0:<6.3f} {describe(r['key'])}")
        out += [[obj, scen, i, f"{value(r, obj):.6g}", f"{value(r, obj) / v0:.4f}",
                 int(tied(value(r, obj), value(r, obj) * rel_sem(r, obj), v0, e0)), *r["key"]]
                for i, r in enumerate(ranked, 1)]

    # configurations measured on every input, ranked together
    scens = sorted(by_scen, key=lambda s: (len(s), s))
    common = set.intersection(*(set(by_scen[s]) for s in scens))
    dropped = len(set.union(*(set(by_scen[s]) for s in scens))) - len(common)
    if len(scens) < 2 or not common:
        if len(scens) > 1:
            print("\nno configuration was measured on every input, so there is no overall ranking")
        return out
    overall = []
    for key in common:
        logs = [math.log(value(by_scen[s][key], obj) / value(best_of[s], obj)) for s in scens]
        overall.append((math.exp(sum(logs) / len(logs)), key))
    overall.sort()
    score0, key0 = overall[0]
    print(f"\n== all inputs together ({'+'.join(scens)}): geometric mean of value / best on that input"
          f"   ({len(common)} configurations; {dropped} measured on only some inputs)")
    rows_out = []
    for i, (score, key) in enumerate(overall, 1):
        same = all(tied(value(by_scen[s][key], obj), value(by_scen[s][key], obj) * rel_sem(by_scen[s][key], obj),
                        value(by_scen[s][key0], obj), value(by_scen[s][key0], obj) * rel_sem(by_scen[s][key0], obj))
                   for s in scens)
        rows_out.append((i, score, same, key))
        out.append([obj, "overall", i, "", f"{score:.4f}", int(same), *key])
        if i <= args.top:
            print(f"  {i:>3}{'=' if same else ' '} x{score:<7.3f} {describe(key)}")
    print(f"\nbest overall: {describe(key0)}")
    print(f"indistinguishable from it on every input: {sum(1 for _, _, s, _ in rows_out if s)} configuration(s)"
          " (marked =); among those, prefer fewer threads if energy matters")

    groups = {}
    for _, score, _, key in rows_out:
        groups.setdefault(key[:2], (score, key))
    print("\nbest per layout and partitioner:")
    for (layout, part), (score, key) in sorted(groups.items()):
        print(f"  {layout} {part:<6} x{score:<7.3f} {describe(key)}")

    return out

if __name__ == "__main__":
    main()
