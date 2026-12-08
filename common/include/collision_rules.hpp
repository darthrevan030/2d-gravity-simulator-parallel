#ifndef COMMON_COLLISION_RULES_HPP
#define COMMON_COLLISION_RULES_HPP

#include <concepts>
#include <cstddef>
#include <span>
#include <utility>

#include "profile.hpp"

// The collision rules both layouts share. overlaps and first_absorbs_second take plain values, so
// SOA calls them on its arrays and AOS on its struct members; merge_into and apply_merges work
// through a small view over either layout's storage.
namespace common {

  // Two particles whose centres are (dx, dy) apart overlap when the distance is strictly less
  // than r1 + r2; exactly touching is not a collision.
  [[nodiscard]] constexpr bool overlaps(double dx, double dy, double r1, double r2) noexcept {
    double const dist_sq    = dx * dx + dy * dy;
    double const radius_sum = r1 + r2;
    return dist_sq < radius_sum * radius_sum;
  }

  // What decides which of two colliding particles survives
  struct merge_rank {
    double mass;
    double radius;
    std::size_t id;
  };

  // True when particle `a` absorbs particle `b`: the heavier one wins, then the larger radius, then
  // the lower id.
  [[nodiscard]] constexpr bool first_absorbs_second(merge_rank const & a,
                                                    merge_rank const & b) noexcept {
    if (a.mass != b.mass) { return a.mass > b.mass; }
    if (a.radius != b.radius) { return a.radius > b.radius; }
    return a.id < b.id;
  }

  // An absorbed particle keeps its slot, with mass 0, until its layout removes it after the pass.
  // No real particle has mass 0: input masses must be positive.
  [[nodiscard]] constexpr bool is_absorbed(double mass) noexcept { return mass <= 0.0; }

  // A layout's particles as merge_into and apply_merges see them: a small view over the layout's
  // storage where particle k's mass and velocity can be changed and its radius and id only read.
  template <class Bodies>
  concept merge_bodies = requires(Bodies const & bodies, std::size_t k) {
    { bodies.mass(k) } -> std::same_as<double &>;
    { bodies.vx(k) } -> std::same_as<double &>;
    { bodies.vy(k) } -> std::same_as<double &>;
    { bodies.radius(k) } -> std::convertible_to<double>;
    { bodies.id(k) } -> std::convertible_to<std::size_t>;
  };

  // Particle k's rank, for first_absorbs_second
  template <merge_bodies Bodies>
  [[nodiscard]] constexpr merge_rank rank_of(Bodies const & bodies, std::size_t k) {
    return merge_rank{bodies.mass(k), bodies.radius(k), bodies.id(k)};
  }

  // Adds particle `loser`'s mass and velocity to particle `winner`. The winner keeps its own radius
  // and position; the loser is left as it is.
  template <merge_bodies Bodies>
  constexpr void merge_into(Bodies const & bodies, std::size_t winner, std::size_t loser) {
    bodies.mass(winner) += bodies.mass(loser);
    bodies.vx(winner)   += bodies.vx(loser);
    bodies.vy(winner)   += bodies.vy(loser);
  }

  // Merges the overlapping `pairs` (from find_overlapping_pairs, sorted by (i, j)) in that order:
  // the winner absorbs the loser, whose mass becomes 0. A pair with an already absorbed particle is
  // skipped. Same result as restarting the scan after every merge: a merge never moves the winner
  // or changes its radius, so no pair checked earlier starts to overlap.
  // All particles must be alive on entry, so a non-empty `pairs` always absorbs at least one; the
  // caller then removes the absorbed particles from its storage.
  template <merge_bodies Bodies>
  void apply_merges(std::span<std::pair<std::size_t, std::size_t> const> pairs,
                    Bodies const & bodies) {
    profile::scoped_timer const timer{profile::phase::merge};
    for (auto const & [i, j] : pairs) {
      if (is_absorbed(bodies.mass(i)) or is_absorbed(bodies.mass(j))) { continue; }
      bool const i_wins        = first_absorbs_second(rank_of(bodies, i), rank_of(bodies, j));
      std::size_t const winner = i_wins ? i : j;
      std::size_t const loser  = i_wins ? j : i;
      merge_into(bodies, winner, loser);
      bodies.mass(loser) = 0.0;
    }
  }

}  // namespace common

#endif  // COMMON_COLLISION_RULES_HPP
