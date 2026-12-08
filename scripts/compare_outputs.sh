#!/usr/bin/env bash
# Byte-for-byte comparison of two builds' outputs on the instructor's reference inputs, to see
# whether a change altered what the program prints at all.
#
# Usage: scripts/compare_outputs.sh BASE_BUILD HEAD_BUILD
#   BASE_BUILD, HEAD_BUILD  build trees (like out/build/default) holding pargrav-aos and
#                           pargrav-soa under aos/ and soa/ (in Release/ for multi-config builds)
# Runs both layouts of both builds on every ftest/reference/<case>/ with the PARGRAV_* variables
# unset, and compares init_config.txt and final_config.txt with cmp. For a file that differs it
# also says whether the values still agree within tools/compare.py's 0.001 tolerance.
# Exit code: 0 = all identical, 1 = some output differs, 2 = usage error, missing binary or a
# failed run.
set -uo pipefail

usage() { echo "usage: $0 BASE_BUILD HEAD_BUILD" >&2; exit 2; }
(( $# == 2 )) || usage

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
COMPARE="$ROOT/tools/compare.py"
# absolute, because each run happens inside its own temporary directory
abs() { if [[ -d "$1" ]]; then (cd "$1" && pwd); else echo "$1"; fi; }
BASE_TREE="$(abs "$1")"
HEAD_TREE="$(abs "$2")"

# bin <base|head> <layout>: path of that build's binary (multi-config Release/ or single-config)
bin() {
  local tree="$BASE_TREE"
  [[ "$1" == head ]] && tree="$HEAD_TREE"
  local dir="$tree/$2"
  if [[ -x "$dir/Release/pargrav-$2" ]]; then echo "$dir/Release/pargrav-$2"; else echo "$dir/pargrav-$2"; fi
}

for side in base head; do
  for layout in aos soa; do
    [[ -x "$(bin "$side" "$layout")" ]] || { echo "missing binary: $(bin "$side" "$layout")" >&2; exit 2; }
  done
done

TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT
STATUS=0

for case_dir in "$ROOT"/ftest/reference/*/; do
  name="$(basename "$case_dir")"
  read -r -a args <"$case_dir/args"
  for layout in aos soa; do
    for side in base head; do
      d="$TMP/$name-$layout-$side"
      mkdir -p "$d/input"
      cp "$case_dir/input.txt" "$d/input/input.txt"
      if ! (cd "$d" && env -u PARGRAV_THREADS -u PARGRAV_PARTITIONER -u PARGRAV_GRAIN_FORCE \
              -u PARGRAV_GRAIN_MOVE -u PARGRAV_GRAIN_COLLIDE \
              "$(bin "$side" "$layout")" "${args[@]}" >stdout.txt 2>stderr.txt); then
        echo "run failed: $side pargrav-$layout on $name" >&2
        sed 's/^/  /' "$d/stderr.txt" >&2
        exit 2
      fi
    done
    for file in init_config.txt final_config.txt; do
      base_out="$TMP/$name-$layout-base/$file"
      head_out="$TMP/$name-$layout-head/$file"
      if cmp -s "$base_out" "$head_out"; then
        printf '  same     %-4s pargrav-%s %s\n' "$name" "$layout" "$file"
      else
        STATUS=1
        if python3 "$COMPARE" "$head_out" "$base_out" >/dev/null 2>&1; then
          note="values within 0.001"
        else
          note="values differ by more than 0.001"
        fi
        printf '  DIFFERS  %-4s pargrav-%s %s (%s)\n' "$name" "$layout" "$file" "$note"
      fi
    done
  done
done

if (( STATUS == 0 )); then
  echo "All outputs are byte-identical."
else
  echo "Some outputs differ from the base build."
fi
exit "$STATUS"
