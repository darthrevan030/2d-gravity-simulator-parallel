# 2D Gravity Simulator

C++23 simulation of gravitationally interacting objects in a closed 2D enclosure, for the Computer
Architecture course at UC3M, parallelised with Intel oneTBB (Project 2). Three executables are built
from this repository:

| Executable | Particle storage |
|---|---|
| `pargrav` | the delivered program: the structure-of-arrays layout, which won the evaluation |
| `pargrav-aos` | array of structures (one `particle` struct per object), kept for the evaluation |
| `pargrav-soa` | structure of arrays (one vector per attribute), kept for the evaluation; `pargrav` is built from its sources |

The Project 1 sequential version is the `Project-1-Delivered` tag.

## Build

Requires g++-15 (set `CXX=g++-15` if it is not your default), CMake 4.0+, Ninja and Intel oneTBB
(`brew install tbb` on macOS, `sudo apt install -y libtbb-dev` on Ubuntu/WSL). GSL and GoogleTest are
downloaded at configure time. clang-tidy is optional.

```bash
cmake --preset default            # Ninja Multi-Config, build tree in out/build/default/
cmake --build --preset release    # or: debug
```

Binaries: `out/build/default/{pargrav,aos,soa}/Release/pargrav{,-aos,-soa}`. Release builds use `-O3` with fast-math
flags (see `CMakePresets.json`); all builds use `-Wall -Wextra -Wpedantic -Wconversion
-Wsign-conversion` as errors. The `clang-tidy` preset (`cmake --preset clang-tidy`, then
`--preset clang-tidy-release`) builds with clang-tidy enabled.

## Run

```bash
mkdir -p run/input && cp input/input1K.txt run/input/input.txt
cd run
../out/build/default/pargrav/Release/pargrav <num_iterations> <width> <height> <time_step>
# e.g. PARGRAV_THREADS=8 ../out/build/default/pargrav/Release/pargrav 500 1000 1000 0.25
```

- **Input:** `input/input.txt` in the current directory, one object per line: `mass radius x y vx vy`.
  Invalid objects are dropped. Examples are in `input/` (`input1.txt`, `input1K.txt`, `input10K.txt`).
- **Output**, in the current directory: `init_config.txt` (after the initial collision pass) and
  `final_config.txt`. Both start with `width height time_step count`, then one line per object:
  `id: m r x y vx vy`. All the executables give the same results.
- **Errors** (wrong arguments, bad `PARGRAV_*` value, missing input): a message on stderr prefixed with
  the executable name, and a non-zero exit code.

### Parallel settings

Read once at start-up. An unset variable keeps its default; a set one must be a whole number of at
least 1 (or a partitioner name), otherwise the program stops with an error.

| Variable | Meaning | Default |
|---|---|---|
| `PARGRAV_THREADS` | number of threads; may be above the number of CPUs | by input size, see below |
| `PARGRAV_PARTITIONER` | `simple`, `static` or `auto` | `simple` |
| `PARGRAV_GRAIN_FORCE` | grain size of the gravity loop | 1 |
| `PARGRAV_GRAIN_MOVE` | grain size of the move and walls loop | 256 |
| `PARGRAV_GRAIN_COLLIDE` | grain size of the overlap detection loop | 256 |

**Default thread count.** When `PARGRAV_THREADS` is unset, the number of valid objects in the input
chooses it: fewer than 1,000 objects get `min(28, T)` threads, 1,000 or more get `min(56, T)`, where `T` is
what TBB would use by default (the CPUs the job was given). On an avignon `stan` node 56 is the number of
physical cores and 28 is half of them: below 1,000 objects the extra threads cost more than they save
(100 objects: 0.101 s and 26 J on 28 threads, 0.111 s and 34 J on 56), above it 56 wins (10,000 objects:
0.354 s and 110 J on 28, 0.251 s and 87 J on 56). A set `PARGRAV_THREADS` always wins, even `56`. The rule
is in `run_program`, so `pargrav`, `pargrav-aos` and `pargrav-soa` all follow it.

`PARGRAV_THREADS` is applied with a `tbb::global_control` plus a `tbb::task_arena` of the same size.
The cap alone can only lower TBB's default of one thread per CPU; the arena is what allows more.

### Profiling build

Configuring with `-DPARGRAV_PROFILE=ON` (off by default) prints one `profile <phase> <seconds> <calls>`
line per phase to stderr (`gravity`, `move`, `grid`, `detection`, `merge`, `compaction`). Use a separate
build directory; `scripts/run_profile.sh` does this on a cluster node.

## Test

```bash
ctest --preset release --output-on-failure      # all unit tests (or: --preset debug)
```

| Test | Where |
|---|---|
| Unit tests (GoogleTest) | `utcommon/`, `utaos/`, `utsoa/`, helpers in `testutil/` |
| Functional tests | `ftest/cases/<name>/`: `args`, `input.txt`, `expected/{init,final}_config.txt` |
| Reference cases | `ftest/reference/{1k,10k}/`: the instructor's inputs and outputs |

`scripts/ftest.sh` runs all functional cases and the error cases; `--threads 1,8 --partitioners
simple,static,auto` repeats them for every pair and checks the outputs are byte-identical.
`scripts/compare_outputs.sh <base build> <new build>` compares two builds on the references.
`tools/compare.py <ours> <expected>` compares two outputs within 0.001. CI (`.github/workflows/`)
builds Debug and Release, runs the tests at 1 and 4 threads under each partitioner, and runs clang-tidy
on pull requests.

## Performance results

Measured on one stan node (2 × Xeon Gold 6330: 56 physical cores, 112 logical CPUs), with `perf stat`
for time and package energy. Results are in `perf/results/project-2/`:

| Folder | Contents |
|---|---|
| `post-fix-merged/` | **final sweep**: `parperf_merged.csv`, `ranking.csv`, `amdahl.csv`, `plots/` |
| `post-parallelisation/` | first sweep; its 128 and 256 thread rows only ran 112 threads, so use `post-fix-merged/` |
| `post-thread-count-fix-128-256-only/` | the rerun of the 128 and 256 thread points, merged into `post-fix-merged/` |
| `grain-move-collide/` | `grain_move` / `grain_collide` scan (SOA, `simple`, 56 threads) |
| `profile-1/`, `profile-2-post-thread-count-fix/` | per-phase times, up to 112 and up to 256 threads |
| `seq-stan-reference/`, `seq-stan-scalability/` | the sequential version on stan |
| `compare/` | sequential vs parallel plots, one folder per `<folder1>_<folder2>_<basis>` |

Project 1 results are in `perf/results/project-1/`.

**Findings.**

- Best configuration on time, energy and EDP: SOA, `simple` partitioner, 56 threads, `grain_force=1`.
  Against the sequential SOA version that is 0.359 s → 0.117 s on 1k (3.1×) and 3.68 s → 0.393 s on 10k
  (9.4×, best at 64 threads).
- The parallel build on one thread is slower than the sequential one (it computes every pair force
  twice), so the speedups in `plots/` are against the parallel build on one thread.
- Past 56 threads nothing is gained: 256 threads is slower than 56 on both inputs and layouts (SOA, 1k:
  0.117 s vs 0.166 s). That loss is overhead and oversubscription, not more serial code.
- Amdahl fit up to 56 threads: serial fraction about 0.20 on 1k (limit about 5×) and 0.035 on 10k
  (limit 27–30×).

**Reproduce** (the `run_*` and `sbatch` steps run on the cluster; plotting needs matplotlib):

```bash
scripts/run_par_perf.sh --stage full                         # the sweep (about 5 h of jobs)
python3 tools/merge_parperf.py <old>.csv <rerun>.csv -o parperf_merged.csv   # rerun thread counts replace old rows
python3 tools/best_config.py <sweep>.csv --objective all -o ranking.csv      # rank by time, energy, EDP
python3 tools/amdahl_fit.py <sweep>.csv -o amdahl.csv        # speedup and serial fraction
python3 tools/plot_par.py <sweep>.csv -o plots               # figures
python3 tools/plot_compare.py <sequential folder> <sweep folder>             # into compare/
sbatch scripts/run_profile.sh                                # per-phase profile
```

## Design

![Component diagram](docs/Project-2-diagrams/component-diagram.png)

The other parallel version diagrams (main loop, thread model, classes, sequence, collision pass) are
in `docs/Project-2-diagrams/`, as PNGs with their Mermaid sources (`.mmd`). The sequential version's
diagrams are in `docs/Project-1-diagrams/`.

## Project layout

```text
common/       static library shared by both versions (input, output, physics, collisions, par_config)
aos/, soa/    pargrav-aos and pargrav-soa
pargrav/      pargrav: main.cpp only, the rest is built from soa/
utcommon/, utaos/, utsoa/, testutil/    unit tests and their helpers
ftest/        functional tests: cases/ (hand-made) and reference/ (instructor's 1k, 10k)
scripts/      build, test and cluster job scripts (utest, ftest, run_par_perf, run_profile, ...)
tools/        output comparison, result ranking, Amdahl fit, plotting
input/        example inputs
perf/results/ performance measurements
docs/         design diagrams and the project statements
cmake/, CMakePresets.json, .github/    build configuration and CI
```

`out/` (build tree and binaries) is generated and not tracked.
