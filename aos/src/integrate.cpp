#include <cstddef>
#include <span>
#include <vector>

#include "particle_system.hpp"
#include "physics.hpp"

namespace aos {

  // Acceleration of particle i alone: every row reads the particles and writes only its own
  // entry, so rows are independent and can run in parallel with no races.
  common::vec2d particle_system::row_acceleration(std::size_t i) const {
    std::span<particle const> const all{particles_};
    particle const & pi = particles_.at(i);
    double low_x = 0.0;
    double low_y = 0.0;
    for (particle const & pj : all.first(i)) {
      auto const force = common::compute_force(pj.pos, pj.mass, pi.pos, pi.mass);
      low_x -= force.x;
      low_y -= force.y;
    }
    double high_x = 0.0;
    double high_y = 0.0;
    for (particle const & pj : all.subspan(i + 1)) {
      auto const force = common::compute_force(pi.pos, pi.mass, pj.pos, pj.mass);
      high_x += force.x;
      high_y += force.y;
    }
    return common::vec2d{(low_x + high_x) / pi.mass, (low_y + high_y) / pi.mass};
  }

  std::vector<common::vec2d> particle_system::compute_accelerations() const {
    std::vector<common::vec2d> acc(particles_.size());
    for (std::size_t i = 0; i < particles_.size(); ++i) {
      acc.at(i) = row_acceleration(i);
    }
    return acc;
  }

}  // namespace aos
