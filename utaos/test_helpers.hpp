#ifndef UTAOS_TEST_HELPERS_HPP
#define UTAOS_TEST_HELPERS_HPP

#include <cstddef>
#include <utility>
#include <vector>

#include "enclosure.hpp"
#include "par_config.hpp"
#include "particle.hpp"
#include "particle_system.hpp"
#include "simulation.hpp"

namespace test {

  [[nodiscard]] inline aos::particle make_particle(double mass, double radius, common::point pos,
                                                   common::vec2d vel = {}) {
    return aos::particle{0, mass, radius, pos, vel};  // record layout: id, mass, radius, pos, vel
  }

  [[nodiscard]] inline aos::particle with_id(aos::particle p, std::size_t id) {
    p.id = id;
    return p;
  }

  // What common::run_program does before the first step: build the system, merge initial overlaps
  [[nodiscard]] inline aos::particle_system make_system(std::vector<aos::particle> particles,
                                                        common::par_config const & par = {}) {
    aos::particle_system system{std::move(particles)};
    system.resolve_collisions(par);
    return system;
  }

  // `iterations` steps in `box`, through the shared step loop, with the default parallel settings
  inline void run(aos::particle_system & system, std::size_t iterations, double dt,
                  common::enclosure box) {
    common::run_steps(system, common::run_settings{iterations, dt, box, common::par_config{}});
  }

}  // namespace test

#endif
