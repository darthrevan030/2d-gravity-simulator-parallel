# 2D Gravity Simulator

C++23 simulation of gravitationally interacting objects in a closed 2D enclosure,
for the Computer Architecture course at UC3M, parallelised with Intel oneTBB
(Project 2). There are two implementations of the same simulation, built from the
same repository:

| Executable | Particle storage |
|---|---|
| `pargrav` | the delivered program: the structure-of-arrays layout, which won the evaluation |
| `pargrav-aos` | array of structures (one `particle` struct per object), kept for the evaluation |
| `pargrav-soa` | structure of arrays (one vector per attribute), kept for the evaluation; `pargrav` is built from its sources |

Thread count, partitioner and grain sizes come from `PARGRAV_*` environment
variables (see [Parallel settings](#parallel-settings)). The Project 1 sequential
version is the `Project-1-Delivered` tag.

## Quick start

```bash
CXX=g++-15 cmake --preset default      # configure (downloads GSL and GoogleTest)
cmake --build --preset release         # builds pargrav, pargrav-aos and pargrav-soa

mkdir -p run/input && cp input/input1K.txt run/input/input.txt
cd run
../out/build/default/aos/Release/pargrav-aos 500 1000 1000 0.25
PARGRAV_THREADS=8 ../out/build/default/soa/Release/pargrav-soa 500 1000 1000 0.25
```

Run the programs from a directory that contains `input/input.txt`. They write
`init_config.txt` and `final_config.txt` into that same directory.

## Requirements

- g++-15 (set `CXX=g++-15` if it is not your default compiler)
- CMake 4.0 or newer
- Ninja (the presets use the Ninja Multi-Config generator)
- clang-tidy (optional, for static analysis)

GSL (v5.0.0) and GoogleTest (v1.18.0) are downloaded automatically at configure time.
Intel oneTBB is not downloaded: install it first (`find_package(TBB REQUIRED)` fails without it).

| Platform | Install |
|---|---|
| macOS | `brew install tbb` |
| Ubuntu, WSL, CI | `sudo apt install -y libtbb-dev` |

Python 3 is needed for `tools/compare.py` (used by the functional tests), `tools/best_config.py` and
`tools/amdahl_fit.py` (standard library only); matplotlib is needed only for the plotting tools
(`tools/plot.py`, `tools/plot_par.py`, ...).

## Build

```bash
cmake --preset default
cmake --build --preset release          # or: debug
```

| Preset | Kind | What it does |
|---|---|---|
| `default` | configure | Ninja Multi-Config, Release and Debug configurations, build tree in `out/build/default/` |
| `clang-tidy` | configure | same as `default` with clang-tidy enabled |
| `release`, `debug` | build and test | build (or test) the Release / Debug configuration of `default` |
| `clang-tidy-release`, `clang-tidy-debug` | build | build with clang-tidy (run `cmake --preset clang-tidy` first) |

Release flags: `-O3 -DNDEBUG -fno-math-errno -fassociative-math -fno-signed-zeros
-fno-trapping-math` (set in `CMakePresets.json`). All builds use `-Wall -Wextra
-Wpedantic -Wconversion -Wsign-conversion` with warnings treated as errors.

Without presets, the equivalent manual commands are:

```bash
cmake -S . -B out/build/default -G "Ninja Multi-Config" \
  -DCMAKE_CXX_COMPILER=g++-15 \
  -DCMAKE_CXX_FLAGS_RELEASE="-O3 -DNDEBUG -fno-math-errno -fassociative-math -fno-signed-zeros -fno-trapping-math"
cmake --build out/build/default --config Release
ctest --test-dir out/build/default -C Release --output-on-failure
```

### Where the binaries end up

Build tree: `out/build/default/<folder>/<Configuration>/<target>`

| Target | Kind | Source folder | Release binary |
|---|---|---|---|
| `pargrav` | executable | `pargrav/` (main) and `soa/` (the rest) | `out/build/default/pargrav/Release/pargrav` |
| `pargrav-aos` | executable | `aos/` | `out/build/default/aos/Release/pargrav-aos` |
| `pargrav-soa` | executable | `soa/` | `out/build/default/soa/Release/pargrav-soa` |
| `common` | static library | `common/` | linked into all the executables |
| `utcommon` | unit tests | `utcommon/` | `out/build/default/utcommon/Release/utcommon` |
| `utaos` | unit tests | `utaos/` | `out/build/default/utaos/Release/utaos` |
| `utsoa` | unit tests | `utsoa/` | `out/build/default/utsoa/Release/utsoa` |

Naming: `pargrav-<layout>` for the simulators and `ut<folder>` for the unit-test
executables (`ut` + `common`, `aos` or `soa`). Replace `Release` with `Debug` for the debug build.

## Run

```
pargrav <num_iterations> <width> <height> <time_step>
pargrav-aos <num_iterations> <width> <height> <time_step>
pargrav-soa <num_iterations> <width> <height> <time_step>
```

| Argument | Meaning |
|---|---|
| `num_iterations` | number of time steps to simulate |
| `width`, `height` | size of the enclosure |
| `time_step` | duration of one step |

Example: `pargrav 100 1000 1000 0.25`

**Input:** `input/input.txt` in the current directory. One object per line, six
values: mass, radius, x, y, vx, vy. Invalid objects are dropped.
**Output**, written to the current directory:

| File | Contents |
|---|---|
| `init_config.txt` | state after the initial collision pass, before the first iteration |
| `final_config.txt` | state after the last iteration |

Both start with a header line `width height time_step count`, followed by one line
per object: `id: m r x y vx vy`. All the executables produce the same results.
On wrong arguments, a bad `PARGRAV_*` value or missing input they exit with a
non-zero code and print a message prefixed `pargrav:` / `pargrav-aos:` / `pargrav-soa:` on stderr.

Example inputs in the repository's `input/` folder: `input1.txt`, `input1K.txt`
(1,000 objects) and `input10K.txt` (10,000 objects). Copy one to `input/input.txt`
in your run directory.

### Parallel settings

Read once at start-up (`common::par_config_from_env`). An unset variable keeps its default;
a set variable must be a whole number of at least 1 (or a partitioner name), otherwise the
program stops with an error.

| Variable | Values | Default |
|---|---|---|
| `PARGRAV_THREADS` | maximum number of threads (`tbb::global_control`) | 56 (the physical cores of an avignon `stan` node), or fewer if the machine has fewer |
| `PARGRAV_PARTITIONER` | `simple`, `static` or `auto` | `simple` |
| `PARGRAV_GRAIN_FORCE` | grain size of the gravity loop | 1 |
| `PARGRAV_GRAIN_MOVE` | grain size of the move and walls loop | 256 |
| `PARGRAV_GRAIN_COLLIDE` | grain size of the overlap detection loop | 256 |

Example: `PARGRAV_THREADS=16 PARGRAV_PARTITIONER=static PARGRAV_GRAIN_FORCE=64 pargrav-soa 100 1000 1000 0.25`

### Profiling build

Configuring with `-DPARGRAV_PROFILE=ON` (off by default, never in the delivered build) adds
per-phase timers. After a successful run the program prints one line per phase to stderr:
`profile <phase> <seconds> <calls>`, for `gravity`, `move`, `grid`, `detection`, `merge` and
`compaction`. Use a separate build directory so the normal binaries stay untimed.
`scripts/run_profile.sh` does this on a cluster node: it builds `out/build/profile` and runs both
layouts over the thread counts and inputs, writing one CSV row per run and phase.

## Test

```bash
ctest --preset release --output-on-failure      # all unit tests (or: --preset debug)
```

To run one test executable directly, for example
`out/build/default/utaos/Release/utaos` (also accepts `--gtest_filter=...`).

| Test | Where | Notes |
|---|---|---|
| Unit tests (GoogleTest) | `utcommon/`, `utaos/`, `utsoa/`, helpers in `testutil/` | one executable per folder, registered with ctest |
| Functional tests | `ftest/cases/<name>/` | small hand-made cases; each has `args`, `input.txt`, `expected/{init,final}_config.txt` |
| Reference cases | `ftest/reference/{1k,10k}/` | the instructor's inputs and outputs |

To check a functional case by hand, run an executable with the case's `args` in a
directory whose `input/input.txt` is the case's `input.txt`, then compare the outputs with
`expected/` (`python3 tools/compare.py <ours> <expected>` accepts values within 0.001).

The helper scripts are in `scripts/` and are not needed to build or run:
`utest.sh`, `ftest.sh` (all functional cases plus error cases), `check_coverage.sh`
(coverage), and `build.sh`, `run_perf.sh`, `run_build_perf.sh`, `run_par_perf.sh`,
`run_profile.sh`, `probe_node.sh` (slurm jobs for the avignon cluster). The measurements are in
`perf/results/` (see [Performance results](#performance-results)).

`ftest.sh --threads 1,8 --partitioners simple,static,auto` runs every functional case once per
(threads, partitioner) pair and also checks that all of them give byte-identical output.
`compare_outputs.sh <base build> <new build>` runs two builds (e.g. before and after a change) on
the 1k and 10k references and reports, file by file, whether the output is byte-identical and,
if not, whether it still agrees within 0.001.
CI (`.github/workflows/`) builds Debug and Release with g++-15 and runs the tests (the
functional ones, 10k included, at 1 and 4 threads under each partitioner) and clang-tidy on pull
requests. It also builds the PR's base branch and warns if the PR changes the output at all.

## Performance results

Measurements are in `perf/results/`. Node: one stan node, 2 × Intel Xeon Gold 6330 (56 physical
cores, 112 logical CPUs with SMT), see `perf/results/node-info.txt`. Time and energy come from
`perf stat` (energy is the CPU package only, RAPL `power/energy-pkg/`).

| Folder | Contents |
|---|---|
| `project-1/` | Project 1 (sequential) measurements, plots and valgrind results |
| `project-2/seq-stan-reference/` | the sequential version re-measured on stan, 1k and 10k inputs, with plots |
| `project-2/seq-stan-scalability/` | the sequential version over the number of objects and iterations |
| `project-2/post-parallelisation/` | the full sweep of the parallel versions (`parperf_*.csv`, raw per-repetition rows in `raw_*/`), `ranking.csv`, `amdahl.csv` and `plots/` |
| `project-2/profile/` | per-phase times from the profiling build (`profile_<job>.csv`) |
| `project-2/compare/` | sequential vs parallel plots, one folder per basis of comparison, named `<folder1>_<folder2>_<basis>` (basis: time, energy, edp, speedup) |

The scripts write new runs to `perf/results/p2-stage<N>/` (sweeps) and `perf/results/p2-profile/`;
finished runs are moved into `project-2/`.

The full sweep covers every layout × partitioner × thread count (1 to 256, plus the TBB default) ×
`grain_force`, on both inputs. The configuration it ranks first on time, energy and EDP overall is
SOA, `simple` partitioner, 56 threads, `grain_force=1`. Against the sequential SOA version on the
same node that is 0.359 s → 0.117 s on 1k (3.1×) and 3.68 s → 0.393 s on 10k (9.4×, best at 64
threads). The parallel build on one thread is slower than the sequential one (it computes every
pair force twice), so speedups in `plots/` are against the parallel build on one thread.

Reproduce, from a checkout (the `sbatch` and `run_*` steps run on the cluster):

```bash
scripts/run_par_perf.sh --stage full                       # the sweep (about 5 h of jobs)
python3 tools/best_config.py <sweep>.csv --objective all -o ranking.csv   # rank by time, energy and EDP
python3 tools/amdahl_fit.py <sweep>.csv -o amdahl.csv      # speedup and serial fraction per thread count
python3 tools/plot_par.py <sweep>.csv -o plots             # figures (needs matplotlib)
python3 tools/plot_compare.py <sequential folder> <sweep folder>   # sequential vs parallel, into project-2/compare/
sbatch scripts/run_profile.sh                              # per-phase profile for the Amdahl analysis
scripts/run_par_perf.sh --stage 3 --layouts soa --partitioners simple --threads 56 --grain-force 1
                                                           # grain_move / grain_collide
```

Sequential results are plotted with `tools/plot.py`, `tools/plot_stages.py` and
`tools/plot_valgrind.py`.

## Design

Component diagram:

![Component diagram](docs/Project--1-diagrams/component-diagram.png)

Main loop:

![Main loop](docs/Project--1-diagrams/main-loop-diagram.png)

Class diagram:

![Class diagram](docs/Project--1-diagrams/class-diagram.png)

Sequence diagram, one run:

![Sequence diagram, one run](docs/Project--1-diagrams/sequence-diagram-one-run.png)

Sequence diagram, one iteration:

![Sequence diagram, one iteration](docs/Project--1-diagrams/sequence-diagram-one-iteration.png)

Collision pass:

![Collision pass](docs/Project--1-diagrams/collision-pass-diagram.png)

Life of a particle:

![Life of a particle](docs/Project--1-diagrams/partical-lifetime-diagram.png)

## Project layout

```
.
├── CMakeLists.txt, CMakePresets.json, cmake/   build configuration (presets, test helper)
├── common/        static library shared by both versions
│   ├── include/   progargs, input_parser, config_writer, physics, collision_rules,
│   │              collision_grid, point, vector, enclosure, particle_record, constants,
│   │              par_config, profile, simulation
│   └── src/       progargs, input_parser, config_writer, collision_grid, par_config, profile,
│                  simulation
├── aos/           pargrav-aos
│   ├── include/   particle, particle_system
│   └── src/       main, particle_system, integrate, collisions
├── soa/           pargrav-soa
├── pargrav/       pargrav: main.cpp only, the rest is built from soa/
│   ├── include/   particle_system
│   └── src/       main, particle_system, integrate, collisions
├── utcommon/, utaos/, utsoa/   unit tests (GoogleTest), one folder per library/executable
├── testutil/      helpers shared by the unit tests
├── ftest/         functional tests: cases/ (hand-made) and reference/ (instructor's 1k, 10k)
├── scripts/       build.sh, utest.sh, ftest.sh, compare_outputs.sh, check_coverage.sh, run_perf.sh,
│                  run_build_perf.sh, run_par_perf.sh, run_profile.sh, probe_node.sh
├── tools/         compare.py (output comparison), plot.py, plot_par.py, plot_stages.py,
│                  plot_valgrind.py, plot_compare.py (performance plots; plot_compare puts the
│                  sequential and parallel runs side by side), best_config.py (configuration ranking by
│                  time, energy and EDP), amdahl_fit.py (speedup and serial fraction)
├── input/         example inputs: input1.txt, input1K.txt, input10K.txt
├── perf/results/  performance measurements (see Performance results)
├── docs/          Project--1-diagrams/ (design diagrams), project-statements/ (the assignments)
└── .github/       CI workflows (tests, clang-tidy)
```

Generated, not tracked: `out/` (build tree and binaries).

