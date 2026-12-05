#!/bin/sh
#SBATCH --job-name=probe
#SBATCH --output=slurm-out/probe-%j.out
#SBATCH --error=slurm-out/probe-%j.err
#SBATCH --partition=stan
#SBATCH --exclusive
#SBATCH --time=00:02:00
# Records what the compute node looks like (cores, sockets, SMT, caches, NUMA, frequency policy,
# TBB version, whether RAPL energy counters can be read) in perf/results/node-info.txt.
# The thread counts in the parallel evaluation are chosen from this file.
#
# Usage: sbatch scripts/probe_node.sh   (submit from the repo root; slurm-out/ and perf/results/
#        must exist before sbatch is called)
# Same queue and options as the perf jobs, so it lands on the node the measurements run on.
set -eu

ROOT="${SLURM_SUBMIT_DIR:-$(cd "$(dirname "$0")/.." && pwd)}"
OUT="$ROOT/perf/results/node-info.txt"
[ -d "$ROOT/perf/results" ] || { echo "ERROR: $ROOT/perf/results not found." >&2; exit 1; }

# section <title> <command...>: the command's output, or a note if it is missing or fails
section() {
  title="$1"; shift
  echo
  echo "== $title"
  if command -v "$1" >/dev/null 2>&1; then
    "$@" 2>&1 || echo "(command failed)"
  else
    echo "($1 not available)"
  fi
}

# file_value <title> <file>: one-line sysfs/proc value
file_value() {
  printf '%s: ' "$1"
  if [ -r "$2" ]; then cat "$2"; else echo "(not available)"; fi
}

# lscpu_field <field>: the value of one "Field: value" line from lscpu
lscpu_field() {
  lscpu 2>/dev/null | awk -F: -v f="$1" '$1 == f { sub(/^[ \t]+/, "", $2); print $2; exit }'
}

{
  echo "Node probe $(date '+%Y-%m-%d %H:%M:%S')"
  echo "Host: $(hostname)  Slurm job: ${SLURM_JOB_ID:-none}  node: ${SLURMD_NODENAME:-unknown}"

  echo
  echo "== Summary (what the thread scan needs)"
  echo "Model name: $(lscpu_field 'Model name')"
  echo "Logical CPUs: $(nproc --all 2>/dev/null || echo '?')  (available to this job: $(nproc 2>/dev/null || echo '?'))"
  echo "Sockets: $(lscpu_field 'Socket(s)')"
  echo "Cores per socket: $(lscpu_field 'Core(s) per socket')"
  echo "Threads per core (SMT): $(lscpu_field 'Thread(s) per core')"
  echo "NUMA nodes: $(lscpu_field 'NUMA node(s)')"
  file_value "SMT active (1 = on)" /sys/devices/system/cpu/smt/active

  section "lscpu" lscpu
  section "Caches (lscpu -C)" lscpu -C
  section "NUMA layout" numactl --hardware
  section "CPU affinity of this job" taskset -cp $$

  echo
  echo "== Frequency policy"
  file_value "scaling governor" /sys/devices/system/cpu/cpu0/cpufreq/scaling_governor
  file_value "current frequency (kHz)" /sys/devices/system/cpu/cpu0/cpufreq/scaling_cur_freq
  file_value "max frequency (kHz)" /sys/devices/system/cpu/cpu0/cpufreq/cpuinfo_max_freq
  file_value "intel_pstate no_turbo (1 = turbo off)" /sys/devices/system/cpu/intel_pstate/no_turbo

  section "Memory" free -h
  section "Slurm node" scontrol show node "${SLURMD_NODENAME:-$(hostname)}"

  echo
  echo "== TBB"
  for header in /usr/include/oneapi/tbb/version.h /usr/include/tbb/version.h; do
    if [ -r "$header" ]; then
      echo "header: $header"
      grep -E '#define +(TBB_VERSION_(MAJOR|MINOR|PATCH)|TBB_INTERFACE_VERSION) ' "$header" || true
    fi
  done
  if command -v ldconfig >/dev/null 2>&1; then ldconfig -p 2>/dev/null | grep -i tbb || echo "(no libtbb in ldconfig)"; fi
  section "Compiler" g++ --version

  echo
  echo "== Energy counters (RAPL)"
  file_value "perf_event_paranoid" /proc/sys/kernel/perf_event_paranoid
  section "perf version" perf --version
  if command -v perf >/dev/null 2>&1; then
    echo "-- perf list (energy events)"
    perf list 2>/dev/null | grep -i energy || echo "(no energy events listed)"
    echo "-- perf stat -a -e duration_time,power/energy-pkg/ sleep 1"
    perf stat -a -e duration_time,power/energy-pkg/ sleep 1 2>&1 || echo "(RAPL not readable: the energy results would be empty)"
  fi
  if [ -d /sys/class/powercap ]; then
    echo "-- /sys/class/powercap"
    ls /sys/class/powercap
  fi
} >"$OUT"

echo "Wrote $OUT"
