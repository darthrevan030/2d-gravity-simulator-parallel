#include "particle_system.hpp"

#include <utility>
#include <vector>

namespace aos {

  particle_system::particle_system(std::vector<particle> particles)
      : particles_(std::move(particles)) {}

  std::vector<particle> const & particle_system::particles() const noexcept { return particles_; }

}  // namespace aos
