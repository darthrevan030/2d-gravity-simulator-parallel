#!/usr/bin/env python3
"""Plot the Project 2 parallel evaluation from scripts/run_par_perf.sh CSV files.

Meant to run locally on a copy of the CSVs from avignon (needs matplotlib:
pip install matplotlib). Works from any directory.

Usage:
    tools/plot_par.py RESULTS.csv [more.csv ...] [-o OUTDIR] [--grain G]

Give the CSV(s) of one stage (perf/results/p2-stage<N>/parperf_*.csv), so one command
makes every figure of that stage. Columns written by run_par_perf.sh:
    stage,layout,partitioner,threads,grain_force,grain_move,grain_collide,scenario,n,
    iterations,reps,time_s,time_sem_pct,energy_j,energy_sem_pct,power_w,final_objects
  layout       aos | soa
  partitioner  simple | static | auto
  threads      1, 2, 4, ... 256, or "default" (TBB default, no PARGRAV_THREADS)
  grain_*      a number, or "default" (variable unset)
  scenario     1k | 10k

Produces one set of figures per case (stage + input), in OUTDIR (default: a
"plots" folder next to the first CSV):
  <case>_time.png        execution time vs threads
  <case>_speedup.png     speedup vs threads (against 1 thread, same series) + ideal line
  <case>_efficiency.png  speedup / threads
  <case>_energy.png      package energy vs threads
  <case>_power.png       average power vs threads
  <case>_edp.png         energy-delay product (energy x time) vs threads
  <case>_grain-<axis>_<layout>_<partitioner>.png   time vs grain, one line per thread count
  <case>_heatmap-<axis>_<layout>_t<threads>.png    partitioner x grain, coloured by time
                                                   (the best cell is outlined)
The grain figures are made for each axis (force, move, collide) that was scanned. For the move
and collide axes only the runs where the other of the two is at its default are used, so stage 3
gives one curve per grain.
One line per layout and partitioner, so the AOS vs SOA comparison and the partitioner
comparison come out of the same command. A "threads = default" run is drawn as a dash-dot
horizontal line, since its thread count is not known. When a series was run with several
grain_force values, the thread plots use the fastest grain at each thread count, unless
--grain fixes one. Thread axes are log2. Error bars = standard error of the mean from perf
stat (propagated for speedup, efficiency and EDP).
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
from matplotlib.colors import LogNorm  # noqa: E402
from matplotlib.lines import Line2D  # noqa: E402
from matplotlib.patches import Rectangle  # noqa: E402
from matplotlib.ticker import FuncFormatter, LogLocator, NullLocator  # noqa: E402

plt.rcParams.update({"axes.titlesize": 11, "axes.labelsize": 10, "xtick.labelsize": 9, "ytick.labelsize": 9})

# One fixed colour per series and one marker per layout, so every figure in the
# report uses the same style for the same thing.
COLOURS = {"auto": "#1f77b4", "simple": "#d62728", "static": "#2ca02c", "default": "#7f7f7f"}
MARKERS = {"aos": "o", "soa": "s"}
LINESTYLES = {"aos": "-", "soa": "--"}

# stan node (perf/results/node-info.txt): the thread plots mark where the physical cores and the
# SMT siblings end
NODE_MARKS = {56: "56 cores", 112: "112 SMT"}

GRAIN_AXES = ("force", "move", "collide")
# For each axis, the other grains that must be at their default for a run to belong to it
OTHER_AXES = {"force": ("move", "collide"), "move": ("collide",), "collide": ("move",)}


def plain_log_axis(axis):
    """Log axis with ticks at 1, 2 and 5 times a power of ten, written as plain numbers."""
    axis.set_major_locator(LogLocator(base=10, subs=(1, 2, 5)))
    axis.set_major_formatter(FuncFormatter(lambda v, _: f"{v:g}"))
    axis.set_minor_locator(NullLocator())


def nice_ticks(low, high):
    """1, 2, 3 and 5 times a power of ten inside [low, high]."""
    ticks = []
    for exponent in range(math.floor(math.log10(low)) - 1, math.ceil(math.log10(high)) + 1):
        ticks += [m * 10.0 ** exponent for m in (1, 2, 3, 5) if low <= m * 10.0 ** exponent <= high]
    return ticks


def grain_value(text):
    """A grain column as a number; 0 stands for "default"."""
    text = text.strip()
    return 0 if text in ("", "default") else int(float(text))


def read_rows(paths):
    rows = []
    for path in paths:
        with open(path, newline="") as f:
            for r in csv.DictReader(f):
                try:
                    threads = r["threads"].strip()
                    rows.append({
                        "stage": r.get("stage", "").strip(),
                        "impl": r["layout"].strip(),
                        "scenario": r["scenario"].strip(),
                        "n": int(r["n"]),
                        "part": r["partitioner"].strip(),
                        "threads": None if threads == "default" else int(threads),
                        "grains": {axis: grain_value(r[f"grain_{axis}"]) for axis in GRAIN_AXES},
                        "time": float(r["time_s"]),
                        "time_sem": float(r.get("time_sem_pct") or 0),
                        "energy": float(r["energy_j"]),
                        "energy_sem": float(r.get("energy_sem_pct") or 0),
                        "power": float(r["power_w"]),
                        "objects": r.get("final_objects", "").strip(),
                    })
                except (KeyError, ValueError) as e:
                    raise SystemExit(f"plot_par.py: {path}: bad row {r} ({e})")
    if not rows:
        raise SystemExit("plot_par.py: no data rows")
    return rows


def fastest(rows, key):
    """One row per value of key(row): the fastest."""
    best = {}
    for r in rows:
        k = key(r)
        if k not in best or r["time"] < best[k]["time"]:
            best[k] = r
    return [best[k] for k in sorted(best)]


def best_per_threads(rows, grain):
    """For one series: one row per thread count (the fixed grain, or the fastest one)."""
    return fastest([r for r in rows if grain is None or r["grain"] == grain], lambda r: r["threads"])


def derived(series, base=None):
    """Adds speedup, efficiency and EDP (with errors) to each point of one series.

    base is the 1-thread point to compare with (found in the series when not given)."""
    base = base or next((p for p in series if p["threads"] == 1), None)
    for p in series:
        rt, re_ = p["time_sem"] / 100, p["energy_sem"] / 100
        p["time_err"] = p["time"] * rt
        p["energy_err"] = p["energy"] * re_
        p["edp"] = p["energy"] * p["time"]
        p["edp_err"] = p["edp"] * math.hypot(rt, re_)
        p["power_err"] = 0.0
        if base:
            rb = base["time_sem"] / 100
            p["speedup"] = base["time"] / p["time"]
            p["speedup_err"] = p["speedup"] * math.hypot(rb, rt)
            if p["threads"]:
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
    series = {}   # (layout, partitioner) -> points per thread count
    default = {}  # (layout, partitioner) -> the TBB-default run
    for key, rows in sorted(groups.items()):
        numeric = [r for r in rows if r["threads"] is not None]
        pts = derived(best_per_threads(numeric, grain))
        series[key] = pts
        base = next((p for p in pts if p["threads"] == 1), None)
        unset = fastest([r for r in rows if r["threads"] is None and (grain is None or r["grain"] == grain)],
                        lambda r: None)
        if unset:
            default[key] = derived(unset, base)[0]
    all_threads = sorted({p["threads"] for s in series.values() for p in s})
    if len(all_threads) < 2 and not default:
        return
    for metric, (ylabel, logy) in PLOTS.items():
        fig, ax = plt.subplots(figsize=(8.0, 4.4))
        drawn = False
        has_default = False
        peak = 0.0
        for (impl, part), pts in series.items():
            pts = [p for p in pts if metric in p]
            if pts:
                ax.errorbar([p["threads"] for p in pts], [p[metric] for p in pts],
                            yerr=[p[metric + "_err"] for p in pts], capsize=3, markersize=5,
                            color=COLOURS.get(part), marker=MARKERS.get(impl, "^"),
                            linestyle=LINESTYLES.get(impl, ":"), label=f"{impl.upper()} {part}")
                peak = max(peak, *(p[metric] for p in pts))
                drawn = True
            if metric in default.get((impl, part), {}):
                ax.axhline(default[(impl, part)][metric], color=COLOURS.get(part), linewidth=0.8,
                           alpha=0.6, linestyle="-.")
                peak = max(peak, default[(impl, part)][metric])
                has_default = drawn = True
        if not drawn:
            plt.close(fig)
            continue
        if has_default:  # one legend entry for all the TBB-default lines (their colour is the partitioner's)
            ax.add_line(Line2D([], [], color="0.4", linewidth=0.8, linestyle="-.", label="TBB default threads"))
        if metric == "speedup" and all_threads:
            ax.plot(all_threads, all_threads, color="black", linewidth=0.8, linestyle=":", label="ideal")
            ax.set_ylim(0.8, 2.5 * peak)  # the ideal line would otherwise squash the measured curves
        if metric == "efficiency":
            ax.axhline(1.0, color="black", linewidth=0.8, linestyle=":")
            ax.set_ylim(bottom=0)
        if all_threads:
            ax.set_xscale("log", base=2)
            ax.xaxis.set_minor_locator(NullLocator())
            powers = [t for t in all_threads if t & (t - 1) == 0]
            ax.set_xticks(powers, [str(t) for t in powers])
            for t, text in NODE_MARKS.items():
                if t in all_threads:
                    ax.axvline(t, color="0.7", linewidth=0.8, linestyle=":", zorder=0)
                    ax.text(t, 1.01, text, transform=ax.get_xaxis_transform(), ha="center", va="bottom",
                            fontsize=7, color="0.4")
        if logy:
            ax.set_yscale("log")
            plain_log_axis(ax.yaxis)
        ax.set_xlabel("Threads")
        ax.set_ylabel(ylabel)
        ax.set_title(f"{case.replace('_', ' ')}: {ylabel.split(' (')[0].lower()}", pad=16)
        ax.grid(True, which="major", alpha=0.3)
        ax.legend(fontsize=8, loc="upper left", bbox_to_anchor=(1.01, 1), frameon=False)
        fig.savefig(outdir / f"{case}_{metric}.png", dpi=150, bbox_inches="tight")
        plt.close(fig)


def thread_label(t):
    return "default" if t is None else str(t)


def grain_plots(case, groups, outdir, axis):
    for (impl, part), rows in sorted(groups.items()):
        if len({r["grain"] for r in rows}) < 2:
            continue
        by_t = defaultdict(list)
        for r in rows:
            by_t[r["threads"]].append(r)
        grains = sorted({r["grain"] for r in rows if r["grain"]})
        # label only the grains most thread counts share; "n / threads" gives every thread count
        # its own value, and labelling all of them makes the axis unreadable
        shared = [g for g in grains if sum(any(r["grain"] == g for r in by_t[t]) for t in by_t) * 2 >= len(by_t)]
        fig, ax = plt.subplots(figsize=(8.0, 4.4))
        cmap = plt.get_cmap("viridis", max(len(by_t), 2))
        for k, t in enumerate(sorted(by_t, key=lambda t: (t is None, t or 0))):
            pts = sorted((r for r in by_t[t] if r["grain"]), key=lambda r: r["grain"])
            unset = [r for r in by_t[t] if not r["grain"]]
            label = f"{thread_label(t)} threads"
            if pts:
                ax.errorbar([p["grain"] for p in pts], [p["time"] for p in pts],
                            yerr=[p["time"] * p["time_sem"] / 100 for p in pts], capsize=2,
                            marker="o", color=cmap(k), label=label)
                label = None
            if unset:  # the grain left at its default: a reference line
                ax.axhline(min(r["time"] for r in unset), color=cmap(k), linewidth=1, linestyle="-.",
                           label=label or f"{thread_label(t)} threads, default grain")
        if grains:
            ax.set_xscale("log", base=2)
            ax.xaxis.set_minor_locator(NullLocator())
            ax.set_xticks(shared, [str(g) for g in shared])
        ax.set_yscale("log")
        plain_log_axis(ax.yaxis)
        ax.set_xlabel(f"grain_{axis}")
        ax.set_ylabel("Execution time (s)")
        ax.set_title(f"{case.replace('_', ' ')}: grain_{axis}, {impl.upper()} {part}")
        ax.grid(True, alpha=0.3)
        ax.legend(fontsize=8, loc="upper left", bbox_to_anchor=(1.01, 1), frameon=False)
        fig.savefig(outdir / f"{case}_grain-{axis}_{impl}_{part}.png", dpi=150, bbox_inches="tight")
        plt.close(fig)


def heatmaps(case, groups, outdir, axis):
    """Partitioner x grain, coloured by time, one figure per layout and thread count."""
    for impl in sorted({impl for impl, _ in groups}):
        parts = sorted(part for i, part in groups if i == impl)
        if len(parts) < 2:
            continue
        rows = [r for part in parts for r in groups[(impl, part)]]
        for t in sorted({r["threads"] for r in rows}, key=lambda t: (t is None, t or 0)):
            grains = sorted({r["grain"] for r in rows if r["threads"] == t})
            if len(grains) < 2:
                continue
            grid = [[min((r["time"] for r in groups[(impl, part)] if r["threads"] == t and r["grain"] == g),
                         default=math.nan) for g in grains] for part in parts]
            values = [v for row in grid for v in row if not math.isnan(v)]
            norm = LogNorm(vmin=min(values), vmax=max(values) * 1.0001)
            fig, ax = plt.subplots(figsize=(2.2 + 0.95 * len(grains), 1.8 + 0.7 * len(parts)))
            image = ax.imshow(grid, aspect="auto", cmap="viridis_r", norm=norm)
            best = min(values)
            for i, row in enumerate(grid):
                for j, v in enumerate(row):
                    if math.isnan(v):
                        continue
                    ax.text(j, i, f"{v:.3g}", ha="center", va="center", fontsize=9,
                            color="white" if norm(v) > 0.55 else "black",
                            fontweight="bold" if v == best else "normal")
                    if v == best:
                        ax.add_patch(Rectangle((j - 0.5, i - 0.5), 1, 1, fill=False, edgecolor="red", linewidth=2))
            ax.set_xticks(range(len(grains)), ["default" if g == 0 else str(g) for g in grains])
            ax.set_yticks(range(len(parts)), parts)
            ax.set_xlabel(f"grain_{axis}")
            ax.set_title(f"{case.replace('_', ' ')}: time (s), {impl.upper()}, {thread_label(t)} threads")
            colorbar = fig.colorbar(image, ax=ax, label="Execution time (s)")
            colorbar.set_ticks(nice_ticks(min(values), max(values)))  # plain numbers, not 10^n
            colorbar.ax.yaxis.set_major_formatter(FuncFormatter(lambda v, _: f"{v:g}"))
            colorbar.ax.yaxis.set_minor_locator(NullLocator())
            fig.savefig(outdir / f"{case}_heatmap-{axis}_{impl}_t{thread_label(t)}.png", dpi=150,
                        bbox_inches="tight")
            plt.close(fig)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("csv", nargs="+", type=Path)
    ap.add_argument("-o", "--outdir", type=Path)
    ap.add_argument("--grain", type=int, help="use only this grain_force in the thread plots")
    args = ap.parse_args()

    rows = read_rows(args.csv)
    outdir = args.outdir or args.csv[0].resolve().parent / "plots"
    outdir.mkdir(parents=True, exist_ok=True)

    cases = defaultdict(list)
    for r in rows:
        stage = ("full-sweep_" if r["stage"] == "full" else f"stage{r['stage']}_") if r["stage"] else ""
        cases[f"{stage}{r['scenario']}"].append(r)
    for case, case_rows in sorted(cases.items()):
        objects = {r["objects"] for r in case_rows if r["objects"]}
        if len(objects) > 1:  # the physics must not depend on the parallel settings
            print(f"plot_par.py: WARNING {case}: final_objects differs between runs {sorted(objects)}; "
                  "a setting changed the result, so check those runs before trusting their timings")
        for axis in GRAIN_AXES:
            axis_rows = [dict(r, grain=r["grains"][axis]) for r in case_rows
                         if all(r["grains"][other] == 0 for other in OTHER_AXES[axis])]
            groups = defaultdict(list)
            for r in axis_rows:
                groups[(r["impl"], r["part"])].append(r)
            if axis == "force":
                thread_plots(case, groups, outdir, args.grain)
            if len({r["grain"] for r in axis_rows}) > 1:
                grain_plots(case, groups, outdir, axis)
                heatmaps(case, groups, outdir, axis)
    print(f"plot_par.py: figures written to {outdir}")


if __name__ == "__main__":
    main()
