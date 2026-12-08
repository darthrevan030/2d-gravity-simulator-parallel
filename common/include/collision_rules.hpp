#ifndef COMMON_COLLISION_RULES_HPP
#define COMMON_COLLISION_RULES_HPP

#include <cstddef>

// The collision rules both layouts share. They take plain doubles, so SOA calls them on its
// arrays and AOS on its struct members.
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

}  // namespace common

#endif  // COMMON_COLLISION_RULES_HPP
