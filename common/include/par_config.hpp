#ifndef COMMON_PAR_CONFIG_HPP
#define COMMON_PAR_CONFIG_HPP

#include <oneapi/tbb/blocked_range.h>
#include <oneapi/tbb/parallel_for.h>
#include <oneapi/tbb/partitioner.h>

#include <cstddef>

namespace common {

/// Which TBB partitioner `par_for` uses to split a range.
enum class partitioner_kind { simple, static_, auto_ };

/// Parallel tuning knobs shared by both layouts. A thread count of 0 means the TBB default.
/// All grain sizes must be at least 1.
struct par_config {
  std::size_t threads = 0;
  partitioner_kind partitioner = partitioner_kind::auto_;
  std::size_t grain_force = 1;
  std::size_t grain_move = 1;
  std::size_t grain_collide = 1;
};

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
