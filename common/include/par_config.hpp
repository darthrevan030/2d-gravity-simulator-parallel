#ifndef COMMON_PAR_CONFIG_HPP
#define COMMON_PAR_CONFIG_HPP

#include <cstddef>
#include <utility>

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

/// Calls `body(begin, end)` on sub-ranges that together cover [0, n) exactly once.
/// For now this is sequential: one call with the whole range. The signature is final.
template <class Body>
void par_for(std::size_t n, [[maybe_unused]] std::size_t grain,
             [[maybe_unused]] partitioner_kind kind, Body && body) {
  std::forward<Body>(body)(std::size_t{0}, n);
}

}  // namespace common

#endif  // COMMON_PAR_CONFIG_HPP
