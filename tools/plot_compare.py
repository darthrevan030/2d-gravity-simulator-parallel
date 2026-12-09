#!/usr/bin/env python3
"""Compare the sequential (Project 1) runs with the parallel sweep.

Needs matplotlib (pip install matplotlib). Works from any directory.

Usage:
    tools/plot_compare.py ITEM1 ITEM2 [-o OUTDIR] [--partitioner P] [--threads N] [--grain-force G]

ITEM1 and ITEM2 are two result folders, one with sequential runs and one with a parallel sweep, in
either order, e.g. perf/results/project-2/seq-stan-reference and
perf/results/project-2/post-parallelisation. Each folder is searched (top level only) for
  - a scripts/run_perf.sh CSV, header "tag,impl,scenario,n,..." (only its "reference" rows are used:
    1000 particles x 500 iterations = 1k, 10000 x 100 = 10k), and
  - a scripts/run_par_perf.sh CSV, header "stage,layout,partitioner,threads,...".
Other CSVs in the folder (ranking, amdahl, profile, per-case files) are ignored; when a folder has
several matching files the last by name is used (the names carry the date) and it is printed.
Both folders must come from the same node. Error bars are the standard error of the mean that
perf stat reports (the *_rsd_pct columns of the sequential CSV and the *_sem_pct columns of the
parallel one are the same thing).

For the parallel runs, each layout uses its best configuration (smallest value of the basis being
compared, over partitioner, thread count and grain_force) unless --partitioner, --threads or
--grain-force fix some of them. Output, in OUTDIR (default perf/results/project-2/compare), one
folder per basis of comparison, named <ITEM1>_<ITEM2>_<basis> after the two folder names as given,
e.g. seq-stan-reference_post-parallelisation_time:
  ..._time/    <input>_bars.png     sequential vs parallel, AOS and SOA side by side
  ..._energy/  <input>_threads.png  parallel value at every thread count, sequential as a
  ..._edp/                          horizontal line (where they cross is the break-even)
  ..._speedup/ <input>_threads.png  sequential time / parallel time against threads
The bars are only made for time, energy and EDP (EDP = energy x time).
"""

import argparse
import csv
import math
from pathlib import Path

from matplotlib.lines import Line2D
from matplotlib.ticker import NullLocator

from plot_par import NODE_MARKS, plain_log_axis, plt, read_rows

BASES = {"time": "Execution time (s)", "energy": "Package energy (J)", "edp": "Energy-delay product (J·s)"}
LAYOUT_COLOURS = {"aos": "#1f77b4", "soa": "#d62728"}
SEQ_INPUTS = {1000: "1k", 10000: "10k"}  # the reference cases of run_perf.sh
DEFAULT_OUT = Path(__file__).resolve().parent.parent / "perf" / "results" / "project-2" / "compare"


SEQ_COLUMNS = {"tag", "impl", "scenario", "n", "time_s"}
PAR_COLUMNS = {"stage", "layout", "partitioner", "threads", "time_s"}


def find_csvs(folder):
    """{"seq": path, "par": path}: the last sequential and parallel CSV (by name) in the folder."""
    if not folder.is_dir():
        raise SystemExit(f"plot_compare.py: {folder} is not a folder")
    found = {}
    for path in sorted(folder.glob("*.csv")):
        with open(path, newline="") as f:
            header = set(next(csv.reader(f), []))
        if SEQ_COLUMNS <= header:
            found["seq"] = path
        elif PAR_COLUMNS <= header:
            found["par"] = path
    return found


def read_sequential(path):
    """(input, layout) -> row with the same keys as plot_par.read_rows (SEMs in percent)."""
    rows = {}
    with open(path, newline="") as f:
        for r in csv.DictReader(f):
            if r["scenario"].strip() != "reference":
                continue
            try:
                scenario = SEQ_INPUTS[int(r["n"])]
                rows[(scenario, r["impl"].strip())] = {
                    "time": float(r["time_s"]), "time_sem": float(r["time_rsd_pct"]),
                    "energy": float(r["energy_j"]), "energy_sem": float(r["energy_rsd_pct"]),
                }
            except (KeyError, ValueError) as e:
                raise SystemExit(f"plot_compare.py: {path}: bad row {r} ({e})")
    if not rows:
        raise SystemExit(f"plot_compare.py: {path}: no 'reference' rows for 1000 or 10000 particles")
    return rows


def measure(row, basis):
    """(value, standard error) of one row for the basis; EDP errors are propagated."""
    t, e = row["time"], row["energy"]
    rt, re_ = row["time_sem"] / 100, row["energy_sem"] / 100
    if basis == "time":
        return t, t * rt
    if basis == "energy":
        return e, e * re_
    return t * e, t * e * math.hypot(rt, re_)


def best_by(rows, key, basis):
    """key(row) -> the row with the smallest value of the basis."""
    best = {}
    for r in rows:
        k = key(r)
        if k not in best or measure(r, basis)[0] < measure(best[k], basis)[0]:
            best[k] = r
    return best


def config_text(row):
    return f"{row['part']}, {row['threads']} threads, grain {row['grains']['force'] or 'default'}"


def bars(outdir, scenario, basis, seq, best):
    layouts = [l for l in sorted(best) if (scenario, l) in seq]
    fig, ax = plt.subplots(figsize=(7.0, 4.4))
    top = 0.0
    for i, layout in enumerate(layouts):
        s, s_err = measure(seq[(scenario, layout)], basis)
        p, p_err = measure(best[layout], basis)
        for x, v, err, colour in ((i - 0.2, s, s_err, "0.55"), (i + 0.2, p, p_err, LAYOUT_COLOURS.get(layout))):
            ax.bar(x, v, 0.38, yerr=err, capsize=3, color=colour)
            ax.text(x, v + err, f"{v:.3g}", ha="center", va="bottom", fontsize=9)
        ax.text(i + 0.2, p + p_err + 0.12 * max(s, p), f"{s / p:.2f}× lower", ha="center", va="bottom",
                fontsize=9, fontweight="bold")
        top = max(top, s + s_err, p + p_err)
    ax.set_ylim(0, top * 1.2)
    ax.set_xticks(range(len(layouts)),
                  [f"{l.upper()}\nparallel: {config_text(best[l])}" for l in layouts], fontsize=8)
    ax.set_ylabel(BASES[basis])
    ax.set_title(f"{scenario}: sequential vs parallel, {basis}", pad=10)
    ax.grid(True, axis="y", alpha=0.3)
    ax.set_axisbelow(True)
    ax.legend(handles=[Line2D([], [], marker="s", linestyle="", color="0.55", label="sequential (Project 1)"),
                       Line2D([], [], marker="s", linestyle="", color=LAYOUT_COLOURS["aos"], label="parallel AOS"),
                       Line2D([], [], marker="s", linestyle="", color=LAYOUT_COLOURS["soa"], label="parallel SOA")],
              fontsize=8, loc="upper left", bbox_to_anchor=(1.01, 1), frameon=False)
    fig.savefig(outdir / f"{scenario}_bars.png", dpi=150, bbox_inches="tight")
    plt.close(fig)


def thread_curves(outdir, scenario, basis, seq, rows):
    """basis may be "speedup": sequential time / parallel time."""
    fig, ax = plt.subplots(figsize=(8.0, 4.4))
    drawn = False
    for layout in sorted({r["impl"] for r in rows}):
        if (scenario, layout) not in seq:
            continue
        pick = "time" if basis == "speedup" else basis
        by_threads = best_by([r for r in rows if r["impl"] == layout and r["threads"] is not None],
                             lambda r: r["threads"], pick)
        if not by_threads:
            continue
        threads = sorted(by_threads)
        colour = LAYOUT_COLOURS.get(layout)
        seq_row = seq[(scenario, layout)]
        if basis == "speedup":
            s, s_err = measure(seq_row, "time")
            ys, errs = [], []
            for t in threads:
                p, p_err = measure(by_threads[t], "time")
                ys.append(s / p)
                errs.append(s / p * math.hypot(s_err / s, p_err / p))
        else:
            ys, errs = zip(*(measure(by_threads[t], basis) for t in threads))
            ax.axhline(measure(seq_row, basis)[0], color=colour, linestyle="--", linewidth=1,
                       label=f"{layout.upper()} sequential")
        ax.errorbar(threads, ys, yerr=errs, capsize=3, markersize=5, color=colour,
                    marker="o" if layout == "aos" else "s", label=f"{layout.upper()} parallel")
        drawn = True
    if not drawn:
        plt.close(fig)
        return
    if basis == "speedup":
        ax.axhline(1.0, color="black", linestyle=":", linewidth=0.8, label="sequential (speedup 1)")
    ax.set_xscale("log", base=2)
    ax.xaxis.set_minor_locator(NullLocator())
    all_threads = sorted({r["threads"] for r in rows if r["threads"] is not None})
    powers = [t for t in all_threads if t & (t - 1) == 0]
    ax.set_xticks(powers, [str(t) for t in powers])
    for t, text in NODE_MARKS.items():
        if t in all_threads:
            ax.axvline(t, color="0.7", linewidth=0.8, linestyle=":", zorder=0)
            ax.text(t, 1.01, text, transform=ax.get_xaxis_transform(), ha="center", va="bottom",
                    fontsize=7, color="0.4")
    ax.set_yscale("log")
    plain_log_axis(ax.yaxis)
    ax.set_xlabel("Threads")
    ax.set_ylabel("Speedup over sequential" if basis == "speedup" else BASES[basis])
    ax.set_title(f"{scenario}: sequential vs parallel, {basis} against threads", pad=16)
    ax.grid(True, which="major", alpha=0.3)
    ax.legend(fontsize=8, loc="upper left", bbox_to_anchor=(1.01, 1), frameon=False)
    fig.savefig(outdir / f"{scenario}_threads.png", dpi=150, bbox_inches="tight")
    plt.close(fig)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("item1", type=Path, help="a result folder (sequential or parallel runs)")
    ap.add_argument("item2", type=Path, help="a result folder (the other kind)")
    ap.add_argument("-o", "--outdir", type=Path, default=DEFAULT_OUT)
    ap.add_argument("--partitioner", help="only this partitioner (simple, static, auto)")
    ap.add_argument("--threads", type=int, help="only this thread count")
    ap.add_argument("--grain-force", type=int, help="only this grain_force")
    args = ap.parse_args()

    found = [find_csvs(args.item1), find_csvs(args.item2)]
    if "seq" in found[0] and "par" in found[1]:
        seq_csv, par_csv = found[0]["seq"], found[1]["par"]
    elif "par" in found[0] and "seq" in found[1]:
        seq_csv, par_csv = found[1]["seq"], found[0]["par"]
    else:
        raise SystemExit("plot_compare.py: need one folder with a run_perf.sh CSV and one with a "
                         f"run_par_perf.sh CSV; found {sorted(found[0])} in {args.item1}, "
                         f"{sorted(found[1])} in {args.item2}")
    print(f"sequential: {seq_csv}\nparallel:   {par_csv}")
    name = f"{args.item1.resolve().name}_{args.item2.resolve().name}"

    seq = read_sequential(seq_csv)
    rows = [r for r in read_rows([par_csv])
            if (not args.partitioner or r["part"] == args.partitioner)
            and (args.threads is None or r["threads"] == args.threads)
            and (args.grain_force is None or r["grains"]["force"] == args.grain_force)]
    if not rows:
        raise SystemExit("plot_compare.py: no parallel rows left after the filters")

    for basis in (*BASES, "speedup"):
        outdir = args.outdir / f"{name}_{basis}"
        outdir.mkdir(parents=True, exist_ok=True)
        print(f"== {basis}")
        for scenario in sorted({r["scenario"] for r in rows}, key=lambda s: (len(s), s)):
            scen_rows = [r for r in rows if r["scenario"] == scenario]
            if not any((scenario, l) in seq for l in {r["impl"] for r in scen_rows}):
                print(f"  {scenario}: no sequential reference for it, skipped")
                continue
            if basis != "speedup":
                best = best_by([r for r in scen_rows if r["threads"] is not None], lambda r: r["impl"], basis)
                bars(outdir, scenario, basis, seq, best)
                for layout in sorted(best):
                    if (scenario, layout) in seq:
                        s, p = measure(seq[(scenario, layout)], basis)[0], measure(best[layout], basis)[0]
                        print(f"  {scenario} {layout}: sequential {s:.4g}  parallel {p:.4g}  "
                              f"x{s / p:.2f}  ({config_text(best[layout])})")
            thread_curves(outdir, scenario, basis, seq, scen_rows)
    print(f"plot_compare.py: figures written to {args.outdir}")


if __name__ == "__main__":
    main()
