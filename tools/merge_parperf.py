#!/usr/bin/env python3
"""Combine two scripts/run_par_perf.sh sweeps into a third CSV; neither input is changed.

Standard library only. Works from any directory.

Usage:
    tools/merge_parperf.py BASE.csv NEW.csv -o MERGED.csv

Every thread count that appears in NEW replaces the rows of BASE with that thread count (so a rerun
of only 128 and 256 threads takes the place of the old 128 and 256 rows, and the rest of BASE is
kept). The result is BASE without those rows followed by NEW. The merge stops with an error when
the headers differ, when a point (stage, layout, partitioner, threads, grain_force, grain_move,
grain_collide, scenario) occurs twice in the result, or when -o is one of the inputs.

The other tools read the merged file like any sweep CSV. tools/plot_compare.py uses the last
parallel CSV (by name) in a folder, so a name such as parperf_merged.csv wins over parperf_2026*.csv.
"""

import argparse
import csv
from collections import Counter
from pathlib import Path

POINT_COLUMNS = ("stage", "layout", "partitioner", "threads", "grain_force", "grain_move",
                 "grain_collide", "scenario")


def read_sweep(path):
    """(header, rows) of a sweep CSV, each row a dict."""
    with open(path, newline="") as f:
        reader = csv.DictReader(f)
        header = reader.fieldnames or []
        missing = [c for c in POINT_COLUMNS if c not in header]
        if missing:
            raise SystemExit(f"merge_parperf.py: {path}: not a sweep CSV, missing {missing}")
        rows = list(reader)
    if not rows:
        raise SystemExit(f"merge_parperf.py: {path}: no rows")
    return header, rows


def merge(base_rows, new_rows):
    """(merged rows, thread counts replaced, number of base rows dropped)."""
    replaced = {r["threads"] for r in new_rows}
    kept = [r for r in base_rows if r["threads"] not in replaced]
    merged = kept + new_rows
    point = lambda r: tuple(r[c] for c in POINT_COLUMNS)  # noqa: E731
    twice = [p for p, n in Counter(point(r) for r in merged).items() if n > 1]
    if twice:
        raise SystemExit(f"merge_parperf.py: {len(twice)} point(s) occur twice in the result, "
                         f"e.g. {dict(zip(POINT_COLUMNS, twice[0]))}")
    return merged, replaced, len(base_rows) - len(kept)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("base", type=Path, help="the earlier sweep CSV")
    ap.add_argument("new", type=Path, help="the rerun; its thread counts replace the base's")
    ap.add_argument("-o", "--output", type=Path, required=True, help="the merged CSV to write")
    args = ap.parse_args()

    if args.output.resolve() in (args.base.resolve(), args.new.resolve()):
        raise SystemExit("merge_parperf.py: -o must be a new file, not one of the inputs")
    base_header, base_rows = read_sweep(args.base)
    new_header, new_rows = read_sweep(args.new)
    if base_header != new_header:
        raise SystemExit(f"merge_parperf.py: the headers differ:\n  {args.base}: {base_header}\n"
                         f"  {args.new}: {new_header}")

    merged, replaced, dropped = merge(base_rows, new_rows)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    with open(args.output, "w", newline="") as f:
        writer = csv.DictWriter(f, fieldnames=base_header, lineterminator="\n")
        writer.writeheader()
        writer.writerows(merged)

    print(f"replaced threads {sorted(replaced, key=lambda t: (not t.isdigit(), int(t) if t.isdigit() else 0, t))}: "
          f"dropped {dropped} of {len(base_rows)} base rows, added {len(new_rows)}")
    print(f"== {len(merged)} points written to {args.output}")


if __name__ == "__main__":
    main()
