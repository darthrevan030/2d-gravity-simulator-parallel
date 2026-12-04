#include <cstddef>
#include <vector>

#include "particle_system.hpp"
#include "physics.hpp"

namespace aos {

  //One row per particle: it reads all particles and writes only its own entry, so rows are independent and can run in parallel without races.
  common::vec2d particle_system::row_acceleration(std::size_t i) const {
    particle const & pi = particles_[i];
    double low_x = 0.0;
    double low_y = 0.0;
    for (std::size_t j = 0; j < i; ++j) {          // same argument order as before → same rounding
      particle const & pj = particles_[j];
      auto const force = common::compute_force(pj.pos, pj.mass, pi.pos, pi.mass);
      low_x -= force.x;
      low_y -= force.y;
    }
    double high_x = 0.0;
    double high_y = 0.0;
    for (std::size_t j = i + 1; j < particles_.size(); ++j) {
      particle const & pj = particles_[j];
      auto const force = common::compute_force(pi.pos, pi.mass, pj.pos, pj.mass);
      high_x += force.x;
      high_y += force.y;
    }
    return common::vec2d{(low_x + high_x) / pi.mass, (low_y + high_y) / pi.mass};
  }
  std::vector<common::vec2d> particle_system::compute_accelerations() const {
    std::vector<common::vec2d> acc(particles_.size());
    for (std::size_t i = 0; i < particles_.size(); ++i) {   // becomes par_for when A1 lands
      acc[i] = row_acceleration(i);
    }
    return acc;
  }

}  // namespace aos
