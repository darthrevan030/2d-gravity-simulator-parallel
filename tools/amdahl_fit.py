#!/usr/bin/env python3
"""Estimate the effective serial fraction (Amdahl) from a scripts/run_par_perf.sh sweep.

Standard library only. Works from any directory.

Usage:
    tools/amdahl_fit.py RESULTS.csv [more.csv ...] [--partitioner P] [--grain-force G]
                        [--max-threads N] [-o AMDAHL.csv]

For each (input, layout) the time at every thread count is the best (smallest) one over the
partitioners and grain sizes in the CSV, or only the ones picked by --partitioner and --grain-force.
Speedup S(p) = T(1) / T(p), where T(1) is the same parallel build on one thread (not Project 1's
sequential program). Per thread count p it reports
  - efficiency S / p
  - the Karp-Flatt serial fraction e = (1/S - 1/p) / (1 - 1/p)
  - the Amdahl limit 1 / e
and per (input, layout) a least-squares serial fraction f fitted to 1/S = f + (1 - f) / p over the
thread counts up to --max-threads (default 56, the physical cores of a stan node; beyond that SMT
and oversubscription change the shape), with its limit 1 / f.

This is an effective fraction: it also contains parallel overhead, load imbalance and memory
bandwidth, not only code that really runs on one thread. The phase timers of a PARGRAV_PROFILE
build (scripts/run_profile.sh) show how much of it is sequential code.
"""

import argparse
import csv
from pathlib import Path


def read_best_times(paths, partitioner, grain_force):
    """(scenario, layout, threads) -> smallest time_s over the partitioners and grains kept."""
    best = {}
    for path in paths:
        with open(path, newline="") as f:
            for r in csv.DictReader(f):
                try:
                    if r["threads"].strip() == "default":
                        continue
                    if partitioner and r["partitioner"].strip() != partitioner:
                        continue
                    if grain_force and r["grain_force"].strip() != grain_force:
                        continue
                    key = (r["scenario"].strip(), r["layout"].strip(), int(r["threads"]))
                    time = float(r["time_s"])
                except (KeyError, ValueError) as e:
                    raise SystemExit(f"amdahl_fit.py: {path}: bad row {r} ({e})")
                if key not in best or time < best[key]:
                    best[key] = time
    if not best:
        raise SystemExit("amdahl_fit.py: no rows left after the filters")
    return best


def karp_flatt(speedup, p):
    return (1 / speedup - 1 / p) / (1 - 1 / p)


def fit_serial_fraction(points):
    """Least squares through the origin of 1/S - 1/p = f * (1 - 1/p), over (p, S) points with p > 1."""
    xs = [1 - 1 / p for p, _ in points]
    ys = [1 / s - 1 / p for p, s in points]
    return sum(x * y for x, y in zip(xs, ys)) / sum(x * x for x in xs)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("csv", nargs="+", type=Path)
    ap.add_argument("--partitioner", help="only this partitioner (simple, static, auto)")
    ap.add_argument("--grain-force", help="only this grain_force value")
    ap.add_argument("--max-threads", type=int, default=56, help="largest thread count used for the fit (default 56)")
    ap.add_argument("-o", "--output", type=Path, help="write the table to this CSV")
    args = ap.parse_args()

    best = read_best_times(args.csv, args.partitioner, args.grain_force)
    groups = sorted({(s, l) for s, l, _ in best}, key=lambda g: (len(g[0]), g))
    out = []
    for scen, layout in groups:
        threads = sorted(p for s, l, p in best if (s, l) == (scen, layout))
        if 1 not in threads:
            print(f"== input {scen} {layout}: no 1-thread run, so no speedup; skipped")
            continue
        t1 = best[(scen, layout, 1)]
        print(f"\n== input {scen} {layout}: T(1) = {t1:.4g} s")
        print(f"  {'threads':>7} {'time_s':>9} {'speedup':>8} {'effic.':>7} {'serial e':>9} {'limit 1/e':>10}")
        fit_points = []
        for p in threads:
            t = best[(scen, layout, p)]
            s = t1 / t
            if p == 1:
                print(f"  {p:>7} {t:>9.4g} {s:>8.2f} {1.0:>7.2f}")
                out.append([scen, layout, p, f"{t:.6g}", f"{s:.4f}", "1.0000", "", ""])
                continue
            e = karp_flatt(s, p)
            print(f"  {p:>7} {t:>9.4g} {s:>8.2f} {s / p:>7.2f} {e:>9.3f} {1 / e if e > 0 else float('inf'):>10.1f}")
            out.append([scen, layout, p, f"{t:.6g}", f"{s:.4f}", f"{s / p:.4f}", f"{e:.4f}",
                        f"{1 / e:.2f}" if e > 0 else ""])
            if p <= args.max_threads:
                fit_points.append((p, s))
        if fit_points:
            f = fit_serial_fraction(fit_points)
            print(f"  fit over threads 2..{args.max_threads}: serial fraction f = {f:.3f}, "
                  f"Amdahl limit 1/f = {1 / f if f > 0 else float('inf'):.1f}x")
            out.append([scen, layout, f"fit<={args.max_threads}", "", "", "", f"{f:.4f}",
                        f"{1 / f:.2f}" if f > 0 else ""])

    if args.output:
        with open(args.output, "w", newline="") as fh:
            w = csv.writer(fh)
            w.writerow(["scenario", "layout", "threads", "time_s", "speedup", "efficiency",
                        "serial_fraction", "amdahl_limit"])
            w.writerows(out)
        print(f"\ntable written to {args.output}")


if __name__ == "__main__":
    main()
