#!/usr/bin/env bash
# Functional tests for pargrav-aos, pargrav-soa and pargrav (the real executables).
#
# Usage: ./ftest.sh [--no-build] [--full] [--threads T,...] [--partitioners P,...]
#   --no-build          use existing binaries in out/build/default/{aos,soa,pargrav}/Release
#   --full              also run the instructor's 10K reference case (~1 min per configuration)
#   --threads T,...     run the hand and reference cases once per PARGRAV_THREADS value
#   --partitioners P,.. ... and once per PARGRAV_PARTITIONER value (simple, static, auto)
# With both, every (threads, partitioner) pair runs. Without them the variables are unset (TBB
# default thread count, the default partitioner). PARGRAV_* variables from the calling shell are ignored.
#
# Test groups
#   1. Error cases      wrong argument count / bad values / missing input / bad PARGRAV_* value
#                       -> exit code != 0, message on stderr prefixed "pargrav-xxx:" (or "pargrav:")
#   2. Hand cases       ftest/cases/<name>/: small inputs, one rule each
#   3. Reference cases  ftest/reference/<name>/: instructor's inputs and outputs
#
# Each case folder holds: args, input.txt, expected/{init,final}_config.txt.
# Outputs are compared with tools/compare.py (values within 0.001). With more than one
# configuration, each one's output must also be byte-identical (cmp) to the first one's.
# Every run happens in a fresh temp directory with its own input/input.txt,
# so the repository's input/ folder is never touched.
set -uo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD=1
FULL=0
THREADS_LIST=""
PARTS_LIST=""
usage() { echo "usage: $0 [--no-build] [--full] [--threads T,...] [--partitioners P,...]" >&2; exit 2; }
while (( $# )); do
  case "$1" in
    --no-build) BUILD=0 ;;
    --full) FULL=1 ;;
    --threads) (( $# >= 2 )) || usage; THREADS_LIST="$2"; shift ;;
    --partitioners) (( $# >= 2 )) || usage; PARTS_LIST="$2"; shift ;;
    *) usage ;;
  esac
  shift
done

# Configurations as <threads>:<partitioner>, "-" meaning the variable stays unset
IFS=, read -r -a THREADS <<<"${THREADS_LIST:--}"
IFS=, read -r -a PARTS <<<"${PARTS_LIST:--}"
CONFIGS=()
for t in "${THREADS[@]}"; do
  for p in "${PARTS[@]}"; do CONFIGS+=("$t:$p"); done
done

if (( BUILD )); then
  (cd "$ROOT" && cmake --preset default >/dev/null && cmake --build --preset release) || exit 1
fi

AOS="$ROOT/out/build/default/aos/Release/pargrav-aos"
SOA="$ROOT/out/build/default/soa/Release/pargrav-soa"
PAR="$ROOT/out/build/default/pargrav/Release/pargrav"
COMPARE="$ROOT/tools/compare.py"
for b in "$AOS" "$SOA" "$PAR"; do
  [[ -x "$b" ]] || { echo "missing binary: $b" >&2; exit 1; }
done

PASS=0
FAIL=0
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT

ok()   { PASS=$((PASS + 1)); printf '  PASS %s\n' "$1"; }
fail() { FAIL=$((FAIL + 1)); printf '  FAIL %s\n' "$1"; [[ -n "${2:-}" ]] && sed 's/^/       /' <<<"$2"; }

# fresh_dir <name> [input file]: new working dir with optional input/input.txt
fresh_dir() {
  local d="$TMP/$1"
  rm -rf "$d"; mkdir -p "$d/input"
  [[ -n "${2:-}" ]] && cp "$2" "$d/input/input.txt"
  echo "$d"
}

# run_in <dir> <binary> <args...>: run binary inside dir, stdout/stderr to files. The only
# PARGRAV_* variables it sees are the VAR=value entries in RUN_ENV.
RUN_ENV=()
run_in() {
  local dir="$1" bin="$2"; shift 2
  (cd "$dir" && env -u PARGRAV_THREADS -u PARGRAV_PARTITIONER -u PARGRAV_GRAIN_FORCE \
     -u PARGRAV_GRAIN_MOVE -u PARGRAV_GRAIN_COLLIDE ${RUN_ENV[@]+"${RUN_ENV[@]}"} \
     "$bin" "$@" >stdout.txt 2>stderr.txt)
}

# use_config <threads>:<partitioner>: sets RUN_ENV for it, and LABEL (empty when both are unset)
use_config() {
  local thr="${1%%:*}" part="${1#*:}" parts=()
  RUN_ENV=()
  if [[ "$thr" != - ]]; then RUN_ENV+=("PARGRAV_THREADS=$thr"); parts+=("threads=$thr"); fi
  if [[ "$part" != - ]]; then RUN_ENV+=("PARGRAV_PARTITIONER=$part"); parts+=("$part"); fi
  LABEL="${parts[*]+ [${parts[*]}]}"
}

# ---------------------------------------------------------------------------
echo "== 1. Error cases"
VALID_INPUT="$TMP/valid_input.txt"
echo "10.0 1.0 50.0 50.0 0.0 0.0" >"$VALID_INPUT"

# error_case <name> <args...>: all binaries must fail with a prefixed stderr message
error_case() {
  local name="$1"; shift
  local bin exe d
  for bin in "$AOS" "$SOA" "$PAR"; do
    exe="$(basename "$bin")"
    d="$(fresh_dir "err_${exe}_${name}" "$VALID_INPUT")"
    if run_in "$d" "$bin" "$@"; then
      fail "$exe $name: exit code 0, expected failure"
    elif ! grep -q "^$exe:" "$d/stderr.txt"; then
      fail "$exe $name: no stderr message prefixed with '$exe:'" "$(cat "$d/stderr.txt")"
    else
      ok "$exe $name"
    fi
  done
}

error_case "no_args"
error_case "3_args"            100 1000 500
error_case "5_args"            100 1000 500 0.25 7
error_case "iters_zero"        0 1000 500 0.25
error_case "iters_negative"    -5 1000 500 0.25
error_case "iters_not_number"  abc 1000 500 0.25
error_case "iters_not_integer" 1.5 1000 500 0.25
error_case "width_negative"    100 -1000 500 0.25
error_case "width_zero"        100 0 500 0.25
error_case "width_not_number"  100 abc 500 0.25
error_case "height_negative"   100 1000 -500 0.25
error_case "height_zero"       100 1000 0 0.25
error_case "dt_negative"       100 1000 500 -0.25
error_case "dt_zero"           100 1000 500 0
error_case "dt_not_number"     100 1000 500 xyz

# env_error_case <name> <VAR=value>: valid arguments, one bad PARGRAV_* variable
env_error_case() {
  RUN_ENV=("$2")
  error_case "$1" 10 100 100 0.1
  RUN_ENV=()
}

env_error_case "env_threads_zero"         PARGRAV_THREADS=0
env_error_case "env_threads_empty"        PARGRAV_THREADS=
env_error_case "env_threads_negative"     PARGRAV_THREADS=-4
env_error_case "env_threads_not_number"   PARGRAV_THREADS=abc
env_error_case "env_partitioner_unknown"  PARGRAV_PARTITIONER=guided
env_error_case "env_grain_force_zero"     PARGRAV_GRAIN_FORCE=0
env_error_case "env_grain_move_fraction"  PARGRAV_GRAIN_MOVE=1.5
env_error_case "env_grain_collide_text"   PARGRAV_GRAIN_COLLIDE=8x

# Team decision: missing input/input.txt is an error (not specified in the statement).
for bin in "$AOS" "$SOA" "$PAR"; do
  exe="$(basename "$bin")"
  d="$(fresh_dir "err_${exe}_no_input")"
  if ! run_in "$d" "$bin" 10 100 100 0.1 && [[ -s "$d/stderr.txt" ]]; then
    ok "$exe missing_input"
  else
    fail "$exe missing_input: expected non-zero exit + stderr message"
  fi
done

# ---------------------------------------------------------------------------
# run_case <case dir>: run all binaries on the case once per configuration, compare with
# expected/, and with more than one configuration check each output equals the first one's
run_case() {
  local case_dir="$1" name bin exe cfg d f msg start secs first first_label
  name="$(basename "$case_dir")"
  read -r -a args <"$case_dir/args"
  for bin in "$AOS" "$SOA" "$PAR"; do
    exe="$(basename "$bin")"
    first=""
    for cfg in "${CONFIGS[@]}"; do
      use_config "$cfg"
      d="$(fresh_dir "${exe}_${name}_${cfg//[^A-Za-z0-9]/_}" "$case_dir/input.txt")"
      start=$(date +%s.%N)
      if ! run_in "$d" "$bin" "${args[@]}"; then
        fail "$exe $name$LABEL: non-zero exit" "$(cat "$d/stderr.txt")"; continue
      fi
      secs=$(awk -v s="$start" -v e="$(date +%s.%N)" 'BEGIN { printf "%.2f", e - s }')
      for f in init_config.txt final_config.txt; do
        if [[ ! -f "$d/$f" ]]; then
          fail "$exe $name$LABEL: $f not written"; continue 2
        fi
        if ! msg="$(python3 "$COMPARE" "$d/$f" "$case_dir/expected/$f" 2>&1)"; then
          fail "$exe $name$LABEL: $f" "$msg"; continue 2
        fi
        if [[ -n "$first" ]] && ! cmp -s "$first/$f" "$d/$f"; then
          fail "$exe $name$LABEL: $f differs from${first_label:- the default run}"; continue 2
        fi
      done
      [[ -n "$first" ]] || { first="$d"; first_label="$LABEL"; }
      ok "$exe $name$LABEL (${secs}s)"
    done
  done
  # pargrav is built from the SOA sources, so it must give exactly pargrav-soa's output
  for cfg in "${CONFIGS[@]}"; do
    use_config "$cfg"
    local suffix="${name}_${cfg//[^A-Za-z0-9]/_}" same=1
    [[ -d "$TMP/pargrav-soa_$suffix" && -d "$TMP/pargrav_$suffix" ]] || continue
    for f in init_config.txt final_config.txt; do
      cmp -s "$TMP/pargrav-soa_$suffix/$f" "$TMP/pargrav_$suffix/$f" || same=0
    done
    if (( same )); then ok "pargrav = pargrav-soa $name$LABEL"; else fail "pargrav differs from pargrav-soa: $name$LABEL"; fi
  done
  RUN_ENV=()
}

echo "== 2. Hand cases"
for case_dir in "$ROOT"/ftest/cases/*/; do
  run_case "$case_dir"
done

echo "== 3. Instructor reference cases"
run_case "$ROOT/ftest/reference/1k"
if (( FULL )); then
  run_case "$ROOT/ftest/reference/10k"
else
  echo "  skip 10k (use --full)"
fi

# ---------------------------------------------------------------------------
echo
echo "Functional tests: $PASS passed, $FAIL failed"
(( FAIL == 0 ))
