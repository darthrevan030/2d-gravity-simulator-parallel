#!/usr/bin/env python3
"""Plot the Project 2 parallel evaluation from scripts/run_par_perf.sh CSV files.

Meant to run locally on a copy of the CSVs from avignon (needs matplotlib:
pip install matplotlib). Works from any directory.

Usage:
    tools/plot_par.py RESULTS.csv [more.csv ...] [-o OUTDIR] [--grain G]

Expected CSV columns (the Project 1 run_perf.sh columns plus three new ones):
    tag,impl,scenario,n,iterations,reps,time_s,time_rsd_pct,energy_j,
    energy_rsd_pct,power_w,final_objects,partitioner,threads,grain
  impl         aos | soa
  partitioner  auto | simple | static | default   (default = TBB without a partitioner)
  threads      1, 2, 4, ... 256
  grain        grain size used (0 or empty when not relevant)

Produces one set of figures per case (scenario + n), in OUTDIR (default: a
"plots" folder next to the first CSV):
  <case>_time.png        execution time vs threads
  <case>_speedup.png     speedup vs threads (against 1 thread, same series) + ideal line
  <case>_efficiency.png  speedup / threads
  <case>_energy.png      package energy vs threads
  <case>_power.png       average power vs threads
  <case>_edp.png         energy-delay product (energy x time) vs threads
  <case>_grain_<impl>_<partitioner>.png   time vs grain, one line per thread count
                                          (only when the CSV has more than one grain)
One line per implementation and partitioner, so the AOS vs SOA comparison and
the partitioner comparison come out of the same command. When a series was run
with several grains, the thread plots use the fastest grain at each thread
count, unless --grain fixes one. Thread axes are log2. Error bars = standard
error of the mean reported by perf stat (propagated for speedup, efficiency
and EDP).
"""

import argparse
import csv
import math
from collections import defaultdict
from pathlib import Path

try:
    import matplotlib
except ImportError:
    raise SystemExit("plot_par.py: matplotlib is required (pip install matplotlib)")

matplotlib.use("Agg")
import matplotlib.pyplot as plt  # noqa: E402

# One fixed colour per series and one marker per layout, so every figure in the
# report uses the same style for the same thing.
COLOURS = {"auto": "#1f77b4", "simple": "#d62728", "static": "#2ca02c", "default": "#7f7f7f"}
MARKERS = {"aos": "o", "soa": "s"}
LINESTYLES = {"aos": "-", "soa": "--"}


def read_rows(paths):
    rows = []
    for path in paths:
        with open(path, newline="") as f:
            for r in csv.DictReader(f):
                try:
                    rows.append({
                        "impl": r["impl"].strip(),
                        "scenario": r.get("scenario", "").strip(),
                        "n": int(r["n"]),
                        "part": r.get("partitioner", "default").strip() or "default",
                        "threads": int(r["threads"]),
                        "grain": int(float(r.get("grain") or 0)),
                        "time": float(r["time_s"]),
                        "time_rsd": float(r.get("time_rsd_pct") or 0),
                        "energy": float(r["energy_j"]),
                        "energy_rsd": float(r.get("energy_rsd_pct") or 0),
                        "power": float(r["power_w"]),
                    })
                except (KeyError, ValueError) as e:
                    raise SystemExit(f"plot_par.py: {path}: bad row {r} ({e})")
    if not rows:
        raise SystemExit("plot_par.py: no data rows")
    return rows


def best_per_threads(rows, grain):
    """For one series: one row per thread count (the fixed grain, or the fastest one)."""
    by_t = defaultdict(list)
    for r in rows:
        if grain is None or r["grain"] == grain:
            by_t[r["threads"]].append(r)
    return [min(by_t[t], key=lambda r: r["time"]) for t in sorted(by_t)]


def derived(series):
    """Adds speedup, efficiency and EDP (with errors) to each point of one series."""
    base = next((p for p in series if p["threads"] == 1), None)
    for p in series:
        rt, re_ = p["time_rsd"] / 100, p["energy_rsd"] / 100
        p["time_err"] = p["time"] * rt
        p["energy_err"] = p["energy"] * re_
        p["edp"] = p["energy"] * p["time"]
        p["edp_err"] = p["edp"] * math.hypot(rt, re_)
        p["power_err"] = 0.0
        if base:
            rb = base["time_rsd"] / 100
            p["speedup"] = base["time"] / p["time"]
            p["speedup_err"] = p["speedup"] * math.hypot(rb, rt)
            p["efficiency"] = p["speedup"] / p["threads"]
            p["efficiency_err"] = p["speedup_err"] / p["threads"]
    return series


PLOTS = {  # key: (y label, log y axis)
    "time": ("Execution time (s)", True),
    "speedup": ("Speedup (vs 1 thread)", True),
    "efficiency": ("Parallel efficiency", False),
    "energy": ("Package energy (J)", True),
    "power": ("Average power (W)", False),
    "edp": ("Energy-delay product (J·s)", True),
}


def thread_plots(case, groups, outdir, grain):
    series = {key: derived(best_per_threads(rows, grain)) for key, rows in sorted(groups.items())}
    all_threads = sorted({p["threads"] for s in series.values() for p in s})
    for metric, (ylabel, logy) in PLOTS.items():
        fig, ax = plt.subplots(figsize=(6.4, 4.2))
        drawn = False
        for (impl, part), pts in series.items():
            pts = [p for p in pts if metric in p]
            if not pts:
                continue
            ax.errorbar([p["threads"] for p in pts], [p[metric] for p in pts],
                        yerr=[p[metric + "_err"] for p in pts], capsize=3,
                        color=COLOURS.get(part), marker=MARKERS.get(impl, "^"),
                        linestyle=LINESTYLES.get(impl, ":"), label=f"{impl.upper()} {part}")
            drawn = True
        if not drawn:
            plt.close(fig)
            continue
        if metric == "speedup":
            ax.plot(all_threads, all_threads, color="black", linewidth=0.8, linestyle=":", label="ideal")
        if metric == "efficiency":
            ax.axhline(1.0, color="black", linewidth=0.8, linestyle=":")
            ax.set_ylim(bottom=0)
        ax.set_xscale("log", base=2)
        ax.set_xticks(all_threads, [str(t) for t in all_threads])
        if logy:
            ax.set_yscale("log")
        ax.set_xlabel("Threads")
        ax.set_ylabel(ylabel)
        ax.set_title(f"{case}: {ylabel.split(' (')[0].lower()}")
        ax.grid(True, which="major", alpha=0.3)
        ax.legend(fontsize=8)
        fig.tight_layout()
        fig.savefig(outdir / f"{case}_{metric}.png", dpi=150)
        plt.close(fig)


def grain_plots(case, groups, outdir):
    for (impl, part), rows in sorted(groups.items()):
        grains = sorted({r["grain"] for r in rows})
        if len(grains) < 2:
            continue
        by_t = defaultdict(list)
        for r in rows:
            by_t[r["threads"]].append(r)
        fig, ax = plt.subplots(figsize=(6.4, 4.2))
        cmap = plt.get_cmap("viridis", max(len(by_t), 2))
        for k, t in enumerate(sorted(by_t)):
            pts = sorted(by_t[t], key=lambda r: r["grain"])
            ax.errorbar([p["grain"] for p in pts], [p["time"] for p in pts],
                        yerr=[p["time"] * p["time_rsd"] / 100 for p in pts], capsize=2,
                        marker="o", color=cmap(k), label=f"{t} threads")
        ax.set_xscale("log", base=2)
        ax.set_xticks(grains, [str(g) for g in grains])
        ax.set_yscale("log")
        ax.set_xlabel("Grain size")
        ax.set_ylabel("Execution time (s)")
        ax.set_title(f"{case}: grain size, {impl.upper()} {part}")
        ax.grid(True, alpha=0.3)
        ax.legend(fontsize=7, ncol=2, loc="upper left", bbox_to_anchor=(1.01, 1))
        fig.tight_layout()
        fig.savefig(outdir / f"{case}_grain_{impl}_{part}.png", dpi=150)
        plt.close(fig)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("csv", nargs="+", type=Path)
    ap.add_argument("-o", "--outdir", type=Path)
    ap.add_argument("--grain", type=int, help="use only this grain in the thread plots")
    args = ap.parse_args()

    rows = read_rows(args.csv)
    outdir = args.outdir or args.csv[0].resolve().parent / "plots"
    outdir.mkdir(parents=True, exist_ok=True)

    cases = defaultdict(lambda: defaultdict(list))
    for r in rows:
        case = f"{r['scenario']}-{r['n']}" if r["scenario"] else str(r["n"])
        cases[case][(r["impl"], r["part"])].append(r)
    for case, groups in sorted(cases.items()):
        thread_plots(case, groups, outdir, args.grain)
        grain_plots(case, groups, outdir)
    print(f"plot_par.py: figures written to {outdir}")


if __name__ == "__main__":
    main()
