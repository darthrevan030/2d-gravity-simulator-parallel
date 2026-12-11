#ifndef COMMON_PAR_CONFIG_HPP
#define COMMON_PAR_CONFIG_HPP

#include <oneapi/tbb/blocked_range.h>
#include <oneapi/tbb/global_control.h>
#include <oneapi/tbb/info.h>
#include <oneapi/tbb/parallel_for.h>
#include <oneapi/tbb/partitioner.h>
#include <oneapi/tbb/task_arena.h>

#include <algorithm>
#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <utility>

namespace common {

/// Which TBB partitioner `par_for` uses to split a range.
enum class partitioner_kind { simple, static_, auto_ };

/// The CPUs TBB would use by default, which follows the CPUs the job was given (Slurm, affinity).
[[nodiscard]] inline std::size_t available_threads() {
  return static_cast<std::size_t>(std::max(1, tbb::info::default_concurrency()));
}

/// The thread count used when PARGRAV_THREADS is not set, for an input of `objects` particles. On an
/// avignon `stan` node, 56 (the physical cores) was fastest and used the least energy from 1,000
/// objects up, while below that the extra threads cost more than they save (28 won at 100 objects:
/// perf/results/project-2). Never more than `available`, so a small allocation is not oversubscribed.
[[nodiscard]] inline std::size_t default_threads(std::size_t objects,
                                                 std::size_t available = available_threads()) {
  constexpr std::size_t many_objects = 1000;
  return std::min<std::size_t>(objects < many_objects ? 28 : 56, available);
}

/// Parallel tuning knobs shared by both layouts. `threads` is empty until PARGRAV_THREADS sets it;
/// `resolve_threads` then fills it in from the number of objects. The other defaults are the best
/// configuration of the full sweep (SOA, `simple`, grain 1), so the program runs at its best with no
/// PARGRAV_* variable set. All grain sizes must be at least 1. A gravity row is O(n) work, so its grain stays at 1; a move
/// or collision-detection row is a few nanoseconds, so smaller chunks than 256 cost more to
/// schedule than they save (measured on 1K and 10K particles: 1K gets faster, 10K is unchanged).
struct par_config {
  std::optional<std::size_t> threads;
  partitioner_kind partitioner = partitioner_kind::simple;
  std::size_t grain_force = 1;
  std::size_t grain_move = 256;
  std::size_t grain_collide = 256;
};

/// Returns the value of an environment variable, or nothing when it is not set.
using env_lookup = std::function<std::optional<std::string>(std::string const &)>;

/// Builds the config from PARGRAV_THREADS, PARGRAV_PARTITIONER (simple, static or auto) and
/// PARGRAV_GRAIN_FORCE / _MOVE / _COLLIDE, read through `lookup`. An unset variable keeps its
/// default. Throws `std::invalid_argument` for a set but bad value: empty, zero, negative, not a
/// whole number, out of range, or an unknown partitioner.
[[nodiscard]] par_config par_config_from_env(env_lookup const & lookup);

/// Same, reading the real environment. Call it once in `main`, before any thread starts.
[[nodiscard]] par_config par_config_from_env();

/// `cfg` with `threads` set: kept as it is when PARGRAV_THREADS gave a value (even 56), otherwise
/// `default_threads(objects, available)`. Call it once the input has been read.
[[nodiscard]] inline par_config resolve_threads(par_config cfg, std::size_t objects,
                                                std::size_t available = available_threads()) {
  if (not cfg.threads) { cfg.threads = default_threads(objects, available); }
  return cfg;
}

/// Sets the number of threads TBB uses to `threads`, for as long as the object lives. The cap alone
/// (`tbb::global_control`) can only lower the count: the implicit arena of the calling thread has
/// as many slots as the machine has CPUs, so asking for more adds no thread. Code that should run
/// on that many threads, more than the CPUs included, must therefore run inside `execute`.
class thread_limit {
public:
  explicit thread_limit(std::size_t threads);

  /// Runs `body` on the calling thread, with its parallel loops using up to `threads` threads.
  template <class Body>
  decltype(auto) execute(Body && body) {
    return arena_.execute(std::forward<Body>(body));
  }

private:
  tbb::global_control cap_;  // declared first: it must outlive the arena's workers
  tbb::task_arena arena_;
};

/// Caps TBB at `cfg.threads` threads for as long as the result lives, so keep it in a variable in
/// `main`. Empty (no cap, TBB default) when `cfg.threads` is unset.
[[nodiscard]] std::optional<thread_limit> limit_threads(par_config const & cfg);

/// Calls `body(begin, end)` on sub-ranges that together cover [0, n) exactly once, in parallel.
/// `grain` is the smallest sub-range (at least 1). `body` runs on several threads at once, so it
/// may only write to the elements of its own sub-range.
template <class Body>
void par_for(std::size_t n, std::size_t grain, partitioner_kind kind, Body const & body) {
  tbb::blocked_range<std::size_t> const range{0, n, grain};
  auto const run = [&body](tbb::blocked_range<std::size_t> const & r) { body(r.begin(), r.end()); };
  switch (kind) {
    case partitioner_kind::simple: tbb::parallel_for(range, run, tbb::simple_partitioner{}); break;
    case partitioner_kind::static_: tbb::parallel_for(range, run, tbb::static_partitioner{}); break;
    case partitioner_kind::auto_: tbb::parallel_for(range, run, tbb::auto_partitioner{}); break;
  }
}

}  // namespace common

#endif  // COMMON_PAR_CONFIG_HPP
