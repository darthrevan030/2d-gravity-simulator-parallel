#!/bin/sh
#SBATCH --job-name=parperf
#SBATCH --output=slurm-out/parperf-%j.out
#SBATCH --error=slurm-out/parperf-%j.err
#SBATCH --partition=stan
#SBATCH --exclusive
#SBATCH --time=00:10:00
# Measures time and energy of the parallel builds on compute nodes, over layouts, partitioners,
# thread counts and grain sizes (needs the release build). Run on the frontend without sbatch.
# Same structure as run_perf.sh: jobs are capped at 10 minutes and at a few per user, so there is
# one job per (layout, partitioner, threads) (or per grain_force value too, with --split-grain),
# submitted one at a time by a background loop on the frontend. Inside a job the grain sizes and the two inputs are looped over. Progress:
# slurm-out/parperf-batch-<batch>.log
#
# Usage: scripts/run_par_perf.sh --stage N [options]
#   --stage N           0..3 or full, sets the defaults below (the report's evaluation stages, or
#                       every combination of the options)
#   --layouts L,...     aos, soa (or pargrav for the final build)
#   --partitioners P,.. simple, static, auto
#   --threads T,...     numbers, "default" (PARGRAV_THREADS unset: TBB default) or "max" (nproc of
#                       the node the job runs on)
#   --grain-force G,... \
#   --grain-move G,...   > numbers, "default" (variable unset), "n" (number of particles) or "nt"
#   --grain-collide G,. /  (ceil(n / threads)). An entry NAME=G applies to partitioner NAME only,
#                          e.g. --grain-force simple=64,static=1024,auto=256
#   --inputs I,...      1k (1000 particles, 500 iterations), 10k (10000 particles, 100 iterations)
#   --reps R            repetitions per point (default 5; fewer if they don't fit in the time limit)
#   --split-grain       one job per grain_force value instead of one per (layout, partitioner,
#                       threads), so a big grid fits in the 10 minute job limit (on for --stage full)
#   --est-run-s S       seconds per run, only for the cost estimate (default 4; a 10k run at one
#                       thread takes much longer, a 1k run at 16 threads much less)
#   --dry-run           print the jobs that would be submitted, with the cost estimate, and stop
# The cost estimate (jobs, runs, hours) is printed before every batch, with a warning for each
# job that would not fit in the time limit.
#
# Stage defaults (an option on the command line replaces the default):
#   0  AOS vs SOA   layouts aos,soa; partitioner auto; threads 1,2,4,...,256 plus 28,56,112; default grains
#   1  grain scan   partitioners simple,static,auto; threads 16,max; grain-force 1,4,16,64,256,1024,nt
#                   needs --layouts
#   2  thread scan  partitioners simple,static,auto; threads 1,2,4,...,256 plus 28,56,112, default
#                   needs --layouts and --grain-force (per partitioner)
#   3  move/collide grain-move and grain-collide 1,64,256,1024,4096,n, each varied on its own with
#                   the other left at its default; needs --layouts, --partitioners, --threads and
#                   --grain-force
#   full every combination: layouts aos,soa; partitioners simple,static,auto; threads
#                   1,2,4,...,256 plus 28,56,112, default; grain-force 1,4,16,64,256,1024,nt; grain-move and
#                   grain-collide default. Give --grain-move/--grain-collide lists to include
#                   those too: every extra value multiplies the number of runs (the full grid with
#                   six values each is over 15,000 points per repetition). Rank the result with
#                   tools/best_config.py.
#   Inputs default to 1k,10k. To repeat a stage for the other layout, run it again with --layouts.
#
# Output: perf/results/p2-stage<N>/parperf_<batch>.csv (raw per-rep rows in raw_<batch>/)
# Columns: stage,layout,partitioner,threads,grain_force,grain_move,grain_collide,scenario,n,
#          iterations,reps,time_s,time_sem_pct,energy_j,energy_sem_pct,power_w,final_objects
# "threads" is the number used ("default" when unset); a "max" or "nt" is stored resolved.
#
# time = duration_time, energy = RAPL power/energy-pkg/, power = energy / time (all from perf stat)
# time_sem_pct / energy_sem_pct = standard error of the mean in %
#
# Each run sets PARGRAV_THREADS, PARGRAV_PARTITIONER and PARGRAV_GRAIN_* (see the unset ones above)
# and calls the binary with the Project 1 command line, so the Project 1 binaries (which ignore
# these variables) can be used to test the script. Points that do not fit in the 10 minute job
# limit are skipped and listed at the end of the batch log.
set -eu

LIMIT_S="${LIMIT_S:-570}"  # stay under the 10 min job limit

require_job() {
  [ -n "${SLURM_JOB_ID:-}" ] || { echo "ERROR: $1 is only for the Slurm job; run scripts/run_par_perf.sh." >&2; exit 1; }
}

# list <a,b,c>: one item per line
list() { echo "$1" | tr , '\n'; }

# filter_part <list> <partitioner>: the entries that apply to the partitioner (plain entries and
# NAME=value entries for that name, with the NAME= removed), as a comma-separated list
filter_part() {
  list "$1" | while read -r item; do
    case "$item" in
      *=*) if [ "${item%%=*}" = "$2" ]; then echo "${item#*=}"; fi ;;
      *) echo "$item" ;;
    esac
  done | paste -s -d, -
}

# find_bin <root> <layout>: path of the release binary of a layout (pargrav-<layout> after the
# targets are renamed, grav-<layout> before)
find_bin() {
  for name in "pargrav-$2" "grav-$2" "$2"; do
    b="$1/out/build/default/$2/Release/$name"
    if [ -x "$b" ]; then echo "$b"; return 0; fi
  done
  return 1
}

# resolve_grain <token> <n> <threads>: a grain token as a number, or "default"
resolve_grain() {
  case "$1" in
    default) echo default ;;
    n) echo "$2" ;;
    nt) echo $((($2 + $3 - 1) / $3)) ;;
    *) echo "$1" ;;
  esac
}

# --job <root> <work> <raw csv> <stage> <layout> <partitioner> <threads> <inputs> <grain force list>
#       <grain move list> <grain collide list> <mode> <reps>
# One job: every (input, grain combination) for one (layout, partitioner, threads)
par_job() {
  root="$1"; work="$2"; raw="$3"; stage="$4"; layout="$5"; part="$6"; thr="$7"; inputs="$8"
  gfs="$(filter_part "$9" "$part")"; gms="$(filter_part "${10}" "$part")"; gcs="$(filter_part "${11}" "$part")"
  mode="${12}"; reps="${13}"
  bin="$(find_bin "$root" "$layout")" || { echo "ERROR: no binary for $layout; run scripts/build.sh first." >&2; exit 1; }
  trap 'rm -rf "$work" 2>/dev/null || true' EXIT
  skipped="${raw%.csv}.skipped"
  cores="$(nproc)"
  case "$thr" in max) thr="$cores" ;; esac
  eff_thr="$thr"
  [ "$thr" != default ] || eff_thr="$cores"

  job_start="$(date +%s)"
  est_1k=0
  est_10k=0
  for scen in $(list "$inputs"); do
    case "$scen" in
      1k) input="$root/ftest/reference/1k/input.txt"; n=1000; it=500 ;;
      10k) input="$root/ftest/reference/10k/input.txt"; n=10000; it=100 ;;
      *) echo "ERROR: unknown input $scen" >&2; exit 1 ;;
    esac
    head -n "$n" "$input" >"$work/input/input.txt"

    # grain combinations for this input, as "force move collide" lines
    combos="$work/combos.txt"
    : >"$combos"
    for gf in $(list "$gfs"); do
      gf="$(resolve_grain "$gf" "$n" "$eff_thr")"
      if [ "$mode" = separate ]; then
        echo "$gf default default" >>"$combos"
        for gm in $(list "$gms"); do echo "$gf $(resolve_grain "$gm" "$n" "$eff_thr") default" >>"$combos"; done
        for gc in $(list "$gcs"); do echo "$gf default $(resolve_grain "$gc" "$n" "$eff_thr")" >>"$combos"; done
      else
        for gm in $(list "$gms"); do
          for gc in $(list "$gcs"); do
            echo "$gf $(resolve_grain "$gm" "$n" "$eff_thr") $(resolve_grain "$gc" "$n" "$eff_thr")" >>"$combos"
          done
        done
      fi
    done
    awk '!seen[$0]++' "$combos" >"$combos.uniq"

    while read -r gf gm gc; do
      label="$layout $part threads=$thr grain=$gf/$gm/$gc $scen"
      case "$scen" in 1k) est="$est_1k" ;; *) est="$est_10k" ;; esac
      if [ $(($(date +%s) - job_start + est)) -gt "$LIMIT_S" ]; then
        echo "  SKIPPED (time limit): $label" >&2
        echo "$label" >>"$skipped"
        continue
      fi
      key="$stage,$layout,$part,$thr,$gf,$gm,$gc,$scen,$n,$it"
      r=0
      while [ "$r" -lt "$reps" ]; do
        r=$((r + 1))
        t0="$(date +%s)"
        (
          cd "$work"
          unset PARGRAV_THREADS PARGRAV_PARTITIONER PARGRAV_GRAIN_FORCE PARGRAV_GRAIN_MOVE PARGRAV_GRAIN_COLLIDE
          [ "$thr" = default ] || export PARGRAV_THREADS="$thr"
          export PARGRAV_PARTITIONER="$part"
          [ "$gf" = default ] || export PARGRAV_GRAIN_FORCE="$gf"
          [ "$gm" = default ] || export PARGRAV_GRAIN_MOVE="$gm"
          [ "$gc" = default ] || export PARGRAV_GRAIN_COLLIDE="$gc"
          perf stat -a -x, -e duration_time,power/energy-pkg/ \
            -o "$work/perf.csv" "$bin" "$it" 1000 1000 0.25 >/dev/null
        ) || { echo "ERROR: run failed: $label" >&2; exit 1; }
        # perf -x, lines: value,unit,event,...  (duration_time in ns, energy in J)
        awk -F, -v key="$key" -v r="$r" -v reps="$reps" -v label="$label" \
            -v objs="$(awk 'NR==1 {print $4}' "$work/final_config.txt")" '
          $3 ~ /duration_time/ { t = $1 / 1e9 }
          $3 ~ /energy-pkg/    { e = $1 }
          END {
            if (t == "" || t == 0 || e == "") { print "perf output missing time/energy" > "/dev/stderr"; exit 1 }
            printf "%s,%.6f,%.4f,%s\n", key, t, e, objs
            printf "  %-52s rep %d/%d %9.3f s %10.2f J %8.2f W\n", label, r, reps, t, e, e / t > "/dev/stderr"
          }' "$work/perf.csv" >>"$raw"
        now="$(date +%s)"
        rep_s=$((now - t0))
        case "$scen" in 1k) est_1k="$rep_s" ;; *) est_10k="$rep_s" ;; esac
        if [ "$r" -lt "$reps" ] && [ $((now - job_start + rep_s)) -gt "$LIMIT_S" ]; then
          echo "  stopping after $r reps: the next one would not fit in the time limit" >&2
          break
        fi
      done
    done <"$combos.uniq"
  done
}

# collect <raw dir> <out csv>: one row per point, averaged over its reps
collect() {
  raw="$1"; out="$2"
  echo "stage,layout,partitioner,threads,grain_force,grain_move,grain_collide,scenario,n,iterations,reps,time_s,time_sem_pct,energy_j,energy_sem_pct,power_w,final_objects" >"$out"
  cat "$raw"/*.csv 2>/dev/null | awk -F, '
    function sem_pct(sum, sq, c,   mean, var) {
      if (c < 2) return 0
      mean = sum / c; var = (sq - c * mean * mean) / (c - 1)
      if (var < 0) var = 0
      return sqrt(var / c) / mean * 100
    }
    {
      k = $1; for (f = 2; f <= 10; f++) k = k "," $f
      if (!(k in c)) order[++m] = k
      c[k]++; st[k] += $11; sst[k] += $11 * $11; se[k] += $12; sse[k] += $12 * $12; objs[k] = $13
    }
    END {
      for (i = 1; i <= m; i++) {
        k = order[i]; t = st[k] / c[k]; e = se[k] / c[k]
        printf "%s,%d,%.6f,%.2f,%.4f,%.2f,%.3f,%s\n", k, c[k], t, sem_pct(st[k], sst[k], c[k]),
               e, sem_pct(se[k], sse[k], c[k]), e / t, objs[k]
      }
    }' >>"$out"
  echo "== $(($(wc -l <"$out") - 1)) points written to $out"
}

case "${1:-}" in
  --job) require_job --job; shift; par_job "$@"; exit 0 ;;
esac

# Frontend: make every directory here (the nodes can't), then submit the jobs one at a time.
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
if [ ! -f "$ROOT/scripts/run_par_perf.sh" ]; then
  echo "ERROR: cannot find the repo root; run scripts/run_par_perf.sh directly, without sbatch." >&2
  exit 1
fi
cd "$ROOT"

STAGE=""
LAYOUTS=""
PARTITIONERS=""
THREADS=""
GRAIN_FORCE=""
GRAIN_MOVE=""
GRAIN_COLLIDE=""
INPUTS=""
REPS=5
DRY_RUN=0
SPLIT=0
EST_RUN_S=4
MODE=product
while [ $# -gt 0 ]; do
  case "$1" in
    --stage) STAGE="$2"; shift ;;
    --layouts) LAYOUTS="$2"; shift ;;
    --partitioners) PARTITIONERS="$2"; shift ;;
    --threads) THREADS="$2"; shift ;;
    --grain-force) GRAIN_FORCE="$2"; shift ;;
    --grain-move) GRAIN_MOVE="$2"; shift ;;
    --grain-collide) GRAIN_COLLIDE="$2"; shift ;;
    --inputs) INPUTS="$2"; shift ;;
    --reps) REPS="$2"; shift ;;
    --split-grain) SPLIT=1 ;;
    --est-run-s) EST_RUN_S="$2"; shift ;;
    --dry-run) DRY_RUN=1 ;;
    *) echo "unknown option $1" >&2; exit 2 ;;
  esac
  shift
done

die() { echo "ERROR: $*" >&2; exit 2; }

[ -n "$STAGE" ] || die "--stage N is required (0..3 or full); see the usage at the top of this script."
# powers of two plus the stan node's one socket (28), physical cores (56) and logical CPUs (112),
# from perf/results/node-info.txt
THREAD_SCAN="1,2,4,8,16,28,32,56,64,112,128,256"
GRAINS_N="1,64,256,1024,4096,n"
case "$STAGE" in
  0)
    : "${LAYOUTS:=aos,soa}"
    : "${PARTITIONERS:=auto}"
    : "${THREADS:=$THREAD_SCAN}" ;;
  1)
    : "${PARTITIONERS:=simple,static,auto}"
    : "${THREADS:=16,max}"
    : "${GRAIN_FORCE:=1,4,16,64,256,1024,nt}" ;;
  2)
    : "${PARTITIONERS:=simple,static,auto}"
    : "${THREADS:=$THREAD_SCAN,default}" ;;
  3)
    : "${GRAIN_MOVE:=$GRAINS_N}"
    : "${GRAIN_COLLIDE:=$GRAINS_N}"
    MODE=separate ;;
  full)
    : "${LAYOUTS:=aos,soa}"
    : "${PARTITIONERS:=simple,static,auto}"
    : "${THREADS:=$THREAD_SCAN,default}"
    : "${GRAIN_FORCE:=1,4,16,64,256,1024,nt}"
    SPLIT=1 ;;
  *) die "--stage must be 0, 1, 2, 3 or full" ;;
esac
: "${GRAIN_FORCE:=default}"
: "${GRAIN_MOVE:=default}"
: "${GRAIN_COLLIDE:=default}"
: "${INPUTS:=1k,10k}"

[ -n "$LAYOUTS" ] || die "stage $STAGE needs --layouts (the layout chosen in stage 0, or the one to repeat for)"
[ -n "$PARTITIONERS" ] || die "stage $STAGE needs --partitioners"
[ -n "$THREADS" ] || die "stage $STAGE needs --threads"
if [ "$STAGE" = 2 ] && [ "$GRAIN_FORCE" = default ]; then
  die "stage 2 needs --grain-force (the best grain per partitioner from stage 1, e.g. simple=64,static=1024,auto=256)"
fi
case "$REPS" in ''|*[!0-9]*|0) die "--reps must be a positive number" ;; esac
case "$EST_RUN_S" in ''|*[!0-9]*|0) die "--est-run-s must be a positive whole number of seconds" ;; esac

# positive_or <list> <what> <words that are also allowed>
check_list() {
  list "$1" | while read -r item; do
    item="${item#*=}"
    case "$item" in
      '') die "empty entry in $2" ;;
      *[!0-9]*) case " $3 " in *" $item "*) ;; *) die "bad entry '$item' in $2 (allowed: numbers, $3)" ;; esac ;;
      0|0[0-9]*) die "bad entry '$item' in $2: zero is not allowed" ;;
    esac
  done
}
for p in $(list "$PARTITIONERS"); do
  case "$p" in simple|static|auto) ;; *) die "unknown partitioner '$p' (simple, static, auto)" ;; esac
done
for i in $(list "$INPUTS"); do
  case "$i" in 1k|10k) ;; *) die "unknown input '$i' (1k, 10k)" ;; esac
done
check_list "$THREADS" --threads "default max"
check_list "$GRAIN_FORCE" --grain-force "default n nt"
check_list "$GRAIN_MOVE" --grain-move "default n nt"
check_list "$GRAIN_COLLIDE" --grain-collide "default n nt"
for p in $(list "$PARTITIONERS"); do
  for pair in "GRAIN_FORCE:$GRAIN_FORCE" "GRAIN_MOVE:$GRAIN_MOVE" "GRAIN_COLLIDE:$GRAIN_COLLIDE"; do
    [ -n "$(filter_part "${pair#*:}" "$p")" ] || die "no ${pair%%:*} entry for partitioner $p"
  done
done
if [ "$DRY_RUN" -eq 0 ]; then
  for l in $(list "$LAYOUTS"); do
    find_bin "$ROOT" "$l" >/dev/null || die "no release binary for layout $l; run scripts/build.sh first"
  done
  for input in "$ROOT/ftest/reference/1k/input.txt" "$ROOT/ftest/reference/10k/input.txt"; do
    [ -f "$input" ] || die "$input not found"
  done
fi

new_work() {
  w="$(mktemp -d "$ROOT/perf/work.XXXXXX")"
  mkdir "$w/input"
  echo "$w"
}

# wait_job <id>: block until the job has left the queue
wait_job() {
  while [ -n "$(squeue -h -j "$1" 2>/dev/null)" ]; do sleep 20; done
}

# submit_wait <label> <run_par_perf.sh args...>: submit (retrying while over the job limit), then wait
submit_wait() {
  label="$1"; shift
  tries=0
  while ! id="$(sbatch --parsable scripts/run_par_perf.sh "$@")"; do
    tries=$((tries + 1))
    [ "$tries" -lt 60 ] || { echo "$(date +%T) giving up on $label: sbatch kept failing"; return 1; }
    echo "$(date +%T) sbatch failed for $label, retrying in 60 s"
    sleep 60
  done
  echo "$(date +%T) job $id: $label"
  wait_job "$id"
}

BATCH="$(date +%Y%m%d-%H%M%S)"
LOG="$ROOT/slurm-out/parperf-batch-$BATCH.log"
OUT_DIR="$ROOT/perf/results/p2-stage$STAGE"
RAW="$OUT_DIR/raw_$BATCH"
OUT="$OUT_DIR/parperf_$BATCH.csv"

# list_jobs: one "layout partitioner threads grain_force_list" line per job. The grain_force list
# is the partitioner's whole list, or a single value with --split-grain.
list_jobs() {
  for layout in $(list "$LAYOUTS"); do
    for part in $(list "$PARTITIONERS"); do
      if [ "$SPLIT" -eq 1 ]; then gf_jobs="$(list "$(filter_part "$GRAIN_FORCE" "$part")")"
      else gf_jobs="$(filter_part "$GRAIN_FORCE" "$part")"; fi
      for thr in $(list "$THREADS"); do
        for gf in $gf_jobs; do echo "$layout $part $thr $gf"; done
      done
    done
  done
}

# count <a,b,c>: the number of entries
count() { list "$1" | wc -l | tr -d ' '; }

# runs_in_job <partitioner> <grain_force list>: runs one job makes (points x inputs x reps)
runs_in_job() {
  n_gf="$(count "$2")"
  n_gm="$(count "$(filter_part "$GRAIN_MOVE" "$1")")"
  n_gc="$(count "$(filter_part "$GRAIN_COLLIDE" "$1")")"
  if [ "$MODE" = separate ]; then points=$((n_gf * (1 + n_gm + n_gc))); else points=$((n_gf * n_gm * n_gc)); fi
  echo $((points * $(count "$INPUTS") * REPS))
}

JOBS="$(mktemp "$ROOT/perf/work.XXXXXX")"

# plan: print the cost of the batch (and each job with --dry-run)
plan() {
  n_jobs=0; n_runs=0; n_long=0
  while read -r layout part thr gf; do
    runs="$(runs_in_job "$part" "$gf")"
    est=$((runs * EST_RUN_S))
    n_jobs=$((n_jobs + 1)); n_runs=$((n_runs + runs))
    note=""
    if [ "$est" -gt "$LIMIT_S" ]; then n_long=$((n_long + 1)); note="  <- over the time limit, will be cut short"; fi
    if [ "$DRY_RUN" -eq 1 ]; then
      echo "job: $layout $part threads=$thr grain_force=$gf  runs=$runs est=${est}s$note"
    fi
  done <"$JOBS"
  total_s=$((n_runs * EST_RUN_S))
  echo "plan: $n_jobs jobs, $n_runs runs, about $((total_s / 3600)) h $((total_s % 3600 / 60)) min at ${EST_RUN_S} s per run (rough; jobs run one after another)"
  if [ "$n_long" -gt 0 ]; then
    echo "WARNING: $n_long job(s) would not fit in the $LIMIT_S s limit at that rate; their last points are skipped."
    echo "         Use --split-grain, fewer values, or fewer --reps."
  fi
}

run_batch() {
  while read -r layout part thr gf; do
    label="$layout $part threads=$thr grain_force=$gf"
    JOB_NO=$((${JOB_NO:-0} + 1))
    raw="$RAW/$(printf %04d "$JOB_NO")_${layout}_${part}_${thr}.csv"
    submit_wait "$label" --job "$ROOT" "$(new_work)" "$raw" "$STAGE" "$layout" "$part" "$thr" \
      "$INPUTS" "$gf" "$GRAIN_MOVE" "$GRAIN_COLLIDE" "$MODE" "$REPS" || true
  done <"$JOBS"
  rm -f "$JOBS"
  collect "$RAW" "$OUT"
  if ls "$RAW"/*.skipped >/dev/null 2>&1; then
    echo "WARNING: points skipped because they did not fit in the job time limit (rerun them with fewer reps):"
    cat "$RAW"/*.skipped
  fi
}

list_jobs >"$JOBS"
plan
if [ "$DRY_RUN" -eq 1 ]; then
  rm -f "$JOBS"
  exit 0
fi

mkdir -p slurm-out "$OUT_DIR" "$RAW"
( trap '' HUP; run_batch ) </dev/null >"$LOG" 2>&1 &
echo "parallel perf batch $BATCH (stage $STAGE) started in the background (one job at a time; safe to log out)"
echo "progress: tail -f $LOG"
echo "results:  $OUT"
