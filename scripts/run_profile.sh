#!/bin/sh
#SBATCH --job-name=profile
#SBATCH --output=slurm-out/profile-%j.out
#SBATCH --error=slurm-out/profile-%j.err
#SBATCH --partition=stan
#SBATCH --exclusive
#SBATCH --time=00:10:00
# Per-phase profile of the parallel builds for the Amdahl analysis. Builds a separate profiling
# binary (-DPARGRAV_PROFILE=ON, in out/build/profile, so the binaries of the other runs stay
# untimed) and runs it for every (layout, threads, input), a few repetitions each.
#
# Usage: sbatch scripts/run_profile.sh           (submit from the repo root; slurm-out/ must exist)
#        scripts/run_profile.sh                  (run directly on a node)
# Settings, as environment variables (sbatch passes them on):
#   LAYOUTS=soa,aos          aos, soa (comma separated)
#   THREADS=1,2,4,8,16,28,56,64,112,128,256      thread counts, or "max" (nproc of the node)
#   INPUTS=1k,10k
#   PARTITIONER=simple   GRAIN_FORCE=1   (the winning configuration of the full sweep)
#   REPS=3
#   BUILD=1              0 reuses an existing out/build/profile
#
# Output: perf/results/p2-profile/profile_<job id or timestamp>.csv, one row per (run, phase):
#   layout,partitioner,threads,grain_force,scenario,n,iterations,rep,wall_s,phase,seconds,calls
# wall_s is the whole run, so the part outside the timed phases is wall_s minus the sum of seconds.
# The phases (gravity, move, grid, detection, merge, compaction) are timed on the main thread
# around whole parallel loops, so with several threads each is elapsed time, not CPU time.
set -eu

: "${LAYOUTS:=soa,aos}"
: "${THREADS:=1,2,4,8,16,28,56,64,112,128,256}"
: "${INPUTS:=1k,10k}"
: "${PARTITIONER:=simple}"
: "${GRAIN_FORCE:=1}"
: "${REPS:=3}"
: "${BUILD:=1}"

ROOT="${SLURM_SUBMIT_DIR:-$(cd "$(dirname "$0")/.." && pwd)}"
cd "$ROOT"
[ -f "$ROOT/scripts/run_profile.sh" ] || { echo "ERROR: run this from the repo root." >&2; exit 1; }

list() { echo "$1" | tr , '\n'; }

if [ "$BUILD" = 1 ]; then
  # -B replaces the preset's build directory; the other preset settings (release flags) stay
  cmake --preset default -B out/build/profile -DPARGRAV_PROFILE=ON
  for layout in $(list "$LAYOUTS"); do
    cmake --build out/build/profile --config Release --target "pargrav-$layout"
  done
fi

out_dir="$ROOT/perf/results/p2-profile"
mkdir -p "$out_dir" "$ROOT/perf"
out="$out_dir/profile_${SLURM_JOB_ID:-$(date +%Y%m%d-%H%M%S)}.csv"
echo "layout,partitioner,threads,grain_force,scenario,n,iterations,rep,wall_s,phase,seconds,calls" >"$out"

work="$(mktemp -d "$ROOT/perf/work.XXXXXX")"
trap 'rm -rf "$work"' EXIT
mkdir -p "$work/input"
cores="$(nproc)"

for layout in $(list "$LAYOUTS"); do
  bin="$ROOT/out/build/profile/$layout/Release/pargrav-$layout"
  [ -x "$bin" ] || { echo "ERROR: no profiling binary $bin" >&2; exit 1; }
  for thr in $(list "$THREADS"); do
    [ "$thr" != max ] || thr="$cores"
    for scen in $(list "$INPUTS"); do
      case "$scen" in
        1k) input="$ROOT/ftest/reference/1k/input.txt"; n=1000; it=500 ;;
        10k) input="$ROOT/ftest/reference/10k/input.txt"; n=10000; it=100 ;;
        *) echo "ERROR: unknown input $scen (1k, 10k)" >&2; exit 1 ;;
      esac
      head -n "$n" "$input" >"$work/input/input.txt"
      rep=0
      while [ "$rep" -lt "$REPS" ]; do
        rep=$((rep + 1))
        t0="$(date +%s%N)"
        (
          cd "$work"
          unset PARGRAV_THREADS PARGRAV_PARTITIONER PARGRAV_GRAIN_FORCE PARGRAV_GRAIN_MOVE PARGRAV_GRAIN_COLLIDE
          export PARGRAV_THREADS="$thr" PARGRAV_PARTITIONER="$PARTITIONER" PARGRAV_GRAIN_FORCE="$GRAIN_FORCE"
          "$bin" "$it" 1000 1000 0.25 >/dev/null 2>"$work/stderr.txt"
        ) || { echo "ERROR: run failed: $layout threads=$thr $scen" >&2; cat "$work/stderr.txt" >&2; exit 1; }
        t1="$(date +%s%N)"
        # stderr lines: profile <phase> <seconds> <calls>
        awk -v key="$layout,$PARTITIONER,$thr,$GRAIN_FORCE,$scen,$n,$it,$rep" -v wall="$(( (t1 - t0) ))" '
          $1 == "profile" { printf "%s,%.6f,%s,%s,%s\n", key, wall / 1e9, $2, $3, $4; found = 1 }
          END { if (!found) { print "no profile lines: is this a PARGRAV_PROFILE build?" > "/dev/stderr"; exit 1 } }
        ' "$work/stderr.txt" >>"$out" || exit 1
        echo "  $layout threads=$thr $scen rep $rep/$REPS done" >&2
      done
    done
  done
done
echo "== profile written to $out"
