#ifndef COMMON_COLLISION_RULES_HPP
#define COMMON_COLLISION_RULES_HPP

#include <concepts>
#include <cstddef>
#include <span>
#include <utility>

#include "profile.hpp"

// The collision rules both layouts share. The single-pair rules take plain doubles, so SOA calls
// them on its arrays and AOS on its struct members; apply_merges runs a whole pass through a small
// view over either layout's storage.
namespace common {

  // Two particles whose centres are (dx, dy) apart overlap when the distance is strictly less
  // than r1 + r2; exactly touching is not a collision.
  [[nodiscard]] constexpr bool overlaps(double dx, double dy, double r1, double r2) noexcept {
    double const dist_sq    = dx * dx + dy * dy;
    double const radius_sum = r1 + r2;
    return dist_sq < radius_sum * radius_sum;
  }

  // True when particle 1 absorbs particle 2: the heavier one wins, then the larger radius, then
  // the lower id.
  [[nodiscard]] constexpr bool first_absorbs_second(  // NOLINT(readability-function-size)
      double m1, double r1, std::size_t id1, double m2, double r2, std::size_t id2) noexcept {
    if (m1 != m2) { return m1 > m2; }
    if (r1 != r2) { return r1 > r2; }
    return id1 < id2;
  }

  // Adds the absorbed particle's mass and velocity to the absorber. Its radius and position stay.
  constexpr void merge_into(  // NOLINT(readability-function-size)
      double & m_dst, double & vx_dst, double & vy_dst, double m_src, double vx_src,
      double vy_src) noexcept {
    m_dst  += m_src;
    vx_dst += vx_src;
    vy_dst += vy_src;
  }

  // An absorbed particle keeps its slot, with mass 0, until its layout removes it after the pass.
  // No real particle has mass 0: input masses must be positive.
  [[nodiscard]] constexpr bool is_absorbed(double mass) noexcept { return mass <= 0.0; }

  // A layout's particles as apply_merges sees them: a small view over the layout's storage where
  // particle k's mass and velocity can be changed and its radius and id only read.
  template <class Bodies>
  concept merge_bodies = requires(Bodies const & bodies, std::size_t k) {
    { bodies.mass(k) } -> std::same_as<double &>;
    { bodies.vx(k) } -> std::same_as<double &>;
    { bodies.vy(k) } -> std::same_as<double &>;
    { bodies.radius(k) } -> std::convertible_to<double>;
    { bodies.id(k) } -> std::convertible_to<std::size_t>;
  };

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
      bool const i_wins = first_absorbs_second(bodies.mass(i), bodies.radius(i), bodies.id(i),
                                               bodies.mass(j), bodies.radius(j), bodies.id(j));
      std::size_t const winner = i_wins ? i : j;
      std::size_t const loser  = i_wins ? j : i;
      merge_into(bodies.mass(winner), bodies.vx(winner), bodies.vy(winner), bodies.mass(loser),
                 bodies.vx(loser), bodies.vy(loser));
      bodies.mass(loser) = 0.0;
    }
  }

}  // namespace common

#endif  // COMMON_COLLISION_RULES_HPP
