#ifndef COMMON_PHYSICS_HPP
#define COMMON_PHYSICS_HPP

#include <cmath>

#include "constants.hpp"

// The physics kernels both layouts share. They take plain doubles, one axis at a time, so SOA
// calls them on its arrays and AOS on its struct members.
namespace common {

  struct force_2d {
    double fx;
    double fy;
  };

  // Gravity on particle 1 from particle 2, where (dx, dy) = position 2 - position 1. Closer than
  // EPSILON the force is 0. The guard is a select, not a branch, so the loops still vectorise.
  [[nodiscard]] inline force_2d pair_force(double dx, double dy, double m1, double m2) noexcept {
    double const dist_sq   = (dx * dx) + (dy * dy);
    double const ep_sq     = constants::EPSILON * constants::EPSILON;
    bool const safe        = (dist_sq >= ep_sq);
    double const safe_dist = safe ? dist_sq : 1.0;
    double const onebydist = 1.0 / (safe_dist * std::sqrt(safe_dist));
    double const scalar    = safe ? (constants::G * (m1 * m2) * onebydist) : 0.0;
    return force_2d{dx * scalar, dy * scalar};
  }

  // Velocity first, then position with the new velocity.
  inline void kick_drift(double & pos, double & vel, double accel, double dt) noexcept {
    vel += accel * dt;
    pos += vel * dt;
  }

  // Touching or past a wall: put the particle back on the wall and, if it is still moving
  // towards that wall, reverse its velocity.
  inline void rebound_axis(double & pos, double & vel, double radius, double limit) noexcept {
    if (pos - radius <= 0.0) {
      pos = radius;
      if (vel < 0.0) { vel = -vel; }
    }
    if (pos + radius >= limit) {
      pos = limit - radius;
      if (vel > 0.0) { vel = -vel; }
    }
  }

}  // namespace common

#endif  // COMMON_PHYSICS_HPP
