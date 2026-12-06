#include "particle_system.hpp"

#include <cstddef>
#include <utility>
#include <vector>

namespace aos {

particle_system::particle_system(
    std::vector<particle> particles, common::par_config const & par)
    : particles_(std::move(particles)), par_(par)
{
    process_collisions();
}

const std::vector<particle>&
particle_system::particles() const noexcept
{
    return particles_;
}

void particle_system::simulate(
    std::size_t iterations,
    double dt,
    double width,
    double height)
{
    common::enclosure const box{width, height};
    std::vector<common::vec2d> accelerations;
    for (std::size_t step = 0; step < iterations; ++step)
    {
        accelerations.resize(particles_.size());  // shrinks after merges
        compute_accelerations(accelerations);
        move_particles(accelerations, dt, box);
        process_collisions();
    }
     
}

}
