#ifndef COMMON_COLLISION_RULES_HPP
#define COMMON_COLLISION_RULES_HPP

#include "particle_record.hpp"
#include <cmath>
struct particle_props {
  double mass;
  double radius;
  std::size_t id;
};
struct body_state {
  double mass;
  double vx;
  double vy;
};
namespace common{
inline bool overlap(double dx, double dy, double r1, double r2) {

  double const dist_sq = dx * dx + dy * dy;
  double const radius_sum = r1 + r2;
  return dist_sq < radius_sum * radius_sum;
}
    [[nodiscard]] inline bool checkcollision(point p1,double r1,point p2, double r2){
        return overlap(p1.getx() - p2.getx(), p1.gety() - p2.gety(), r1, r2);
}
inline void merge_particles( particle_record & absorber, particle_record const & absorbed) {
  absorber.mass += absorbed.mass;
    absorber.vel.setx(absorber.vel.getx() + absorbed.vel.getx());
    absorber.vel.sety(absorber.vel.gety() + absorbed.vel.gety());
}

[[nodiscard]] constexpr bool first_absorbs_second_c(// NOLINT(readability-function-size)
    double m1, double r1, std::size_t id1, double m2, double r2, std::size_t id2) noexcept {
  if (m1 != m2) {
    return m1 > m2;
  }
  if (r1 != r2) {
    return r1 > r2;
  }
  return id1 < id2;
}
constexpr void merge_into_c( // NOLINT(readability-function-size) 
                            double & m_dst,
                            double & vx_dst,
                            double & vy_dst,
                            double m_src,
                            double vx_src,
                            double vy_src) noexcept {
  double const total_mass = m_dst + m_src;
  if (total_mass <= 0.0) {
    return;
  }
  vx_dst = (m_dst * vx_dst + m_src * vx_src) / total_mass;
  vy_dst = (m_dst * vy_dst + m_src * vy_src) / total_mass;
  m_dst  = total_mass;
}
}
#endif