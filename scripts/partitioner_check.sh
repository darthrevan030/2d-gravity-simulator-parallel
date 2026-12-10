#!/bin/bash
#SBATCH --job-name=partcheck
#SBATCH --output=slurm-out/partcheck-%j.out
#SBATCH --error=slurm-out/partcheck-%j.err
#SBATCH --partition=stan
#SBATCH --exclusive
#SBATCH --time=00:10:00
# Head-to-head of simple and auto on several input sizes, for the shipped default.
# Run from the repo root after a release build:  sbatch partitioner_check.sh
# Preview without running anything:     bash partitioner_check.sh --dry-run
# Runs are interleaved (every setting once per round), so slow drift hits all of them alike.
set -eu
# A locale with a decimal comma would split perf's -x, fields and break the parsing.
export LC_ALL=C

DRY_RUN=0
case "${1:-}" in
  "") ;;
  --dry-run) DRY_RUN=1 ;;
  *) echo "usage: $0 [--dry-run]" >&2; exit 2 ;;
esac

ROOT="${SLURM_SUBMIT_DIR:-$PWD}"
BIN="${BIN:-$ROOT/out/build/default/soa/Release/pargrav-soa}"
REPS="${REPS:-10}"
INPUT="$ROOT/ftest/reference/10k/input.txt"
# objects:iterations, chosen so that even the small runs are long enough to measure
SIZES="100:5000 500:1000 1000:500 4000:200 10000:100"
THREADS="28 56"
PARTS="simple auto"
# Rough seconds per run, for the dry-run estimate only. The head-to-head of 10 Dec did 20 runs
# of 1k and 10k in about 20 s.
EST_RUN_S="${EST_RUN_S:-1}"
# The cluster caps jobs at 10 minutes. Stop starting rounds before that, so the summary still prints.
LIMIT_S="${LIMIT_S:-570}"

if [ "$DRY_RUN" -eq 1 ]; then
  runs=0
  for size in $SIZES; do
    for thr in $THREADS; do
      for part in $PARTS; do
        echo "objects=${size%:*} iterations=${size#*:} threads=$thr partitioner=$part grain_force=1"
        runs=$((runs + REPS))
      done
    done
  done
  est=$((runs * EST_RUN_S))
  echo "total: $runs runs ($REPS rounds of the settings above)"
  echo "estimate: about $((est / 60)) min $((est % 60)) s at $EST_RUN_S s per run (rough, queue wait not included); cluster job limit 10 min"
  if [ "$est" -gt "$LIMIT_S" ]; then
    echo "WARNING: only about $((LIMIT_S * REPS / est)) of $REPS rounds would fit; the job stops early and summarises those."
  fi
  echo "binary: $BIN $([ -x "$BIN" ] && echo "(found)" || echo "(MISSING, run scripts/build.sh)")"
  echo "input:  $INPUT $([ -r "$INPUT" ] && echo "(found)" || echo "(MISSING)")"
  exit 0
fi

[ -n "${SLURM_JOB_ID:-}" ] || { echo "ERROR: submit it to a compute node: sbatch partitioner_check.sh" >&2; exit 1; }
[ -x "$BIN" ] || { echo "ERROR: no binary at $BIN; run scripts/build.sh first." >&2; exit 1; }

work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT

# show what perf actually wrote, then stop
perf_failed() {
  echo "ERROR: $1 on $(hostname). perf wrote:" >&2
  cat "$work/perf.csv" >&2 2>/dev/null || echo "(no perf.csv)" >&2
  exit 1
}
mkdir "$work/input"
raw="$work/raw.txt"
: >"$raw"
cd "$work"

for r in $(seq "$REPS"); do
  round_start=$SECONDS
  for size in $SIZES; do
    n="${size%:*}"
    it="${size#*:}"
    head -n "$n" "$INPUT" >input/input.txt
    for thr in $THREADS; do
      for part in $PARTS; do
        PARGRAV_THREADS="$thr" PARGRAV_PARTITIONER="$part" PARGRAV_GRAIN_FORCE=1 \
          perf stat -a -x, -e duration_time,power/energy-pkg/ -o perf.csv \
          "$BIN" "$it" 1000 1000 0.25 >/dev/null || perf_failed "perf or the binary failed"
        awk -F, -v n="$n" -v cfg="$part-$thr" '
          $3 ~ /duration_time/ { t = $1 / 1e9 }
          $3 ~ /energy-pkg/    { e = $1 }
          END { if (!t || e + 0 <= 0) exit 1
                print n, cfg, t, e }' perf.csv >>"$raw" || perf_failed "no time/energy from perf"
      done
    done
  done
  echo "round $r/$REPS done" >&2
  if [ "$r" -lt "$REPS" ] && [ $((2 * SECONDS - round_start)) -gt "$LIMIT_S" ]; then
    echo "stopping after $r rounds: the next one would not fit in the time limit" >&2
    break
  fi
done

# Mean per size and setting, then each setting against the best one at that size
awk '
  { k = $1 " " $2; c[k]++; T[k] += $3; E[k] += $4
    if (!($1 in sn)) { sn[$1] = 1; sizes[++ns] = $1 }
    if (!($2 in sc)) { sc[$2] = 1; cfgs[++nc] = $2 } }
  END {
    printf "%-7s %-10s %10s %10s\n", "objects", "setting", "time_s", "energy_J"
    for (i = 1; i <= ns; i++) {
      s = sizes[i]; bt[s] = 0; be[s] = 0
      for (j = 1; j <= nc; j++) {
        k = s " " cfgs[j]; t = T[k] / c[k]; e = E[k] / c[k]
        if (!bt[s] || t < bt[s]) bt[s] = t
        if (!be[s] || e < be[s]) be[s] = e
        printf "%-7s %-10s %10.4f %10.2f\n", s, cfgs[j], t, e
      }
    }
    printf "\nTimes the best at each size (1.00 = best)\n"
    printf "%-10s %10s %10s %10s %10s\n", "setting", "time_avg", "time_worst", "en_avg", "en_worst"
    for (j = 1; j <= nc; j++) {
      lt = 0; le = 0; wt = 0; we = 0
      for (i = 1; i <= ns; i++) {
        s = sizes[i]; k = s " " cfgs[j]
        rt = T[k] / c[k] / bt[s]; re = E[k] / c[k] / be[s]
        lt += log(rt); le += log(re)
        if (rt > wt) wt = rt
        if (re > we) we = re
      }
      printf "%-10s %10.3f %10.3f %10.3f %10.3f\n", cfgs[j], exp(lt / ns), wt, exp(le / ns), we
    }
  }' "$raw"