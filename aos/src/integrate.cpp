#include <cstddef>
#include <span>
#include <vector>

#include "par_config.hpp"
#include "particle_system.hpp"
#include "physics.hpp"
#include "profile.hpp"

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

   void particle_system::compute_accelerations(std::vector<common::vec2d> & acc) const {
    // Each row reads every particle and writes only acc[i], so the chunks never write to the
    // same place: no races, and the result is the same for any thread count or partitioner.
    common::profile::scoped_timer const timer{common::profile::phase::gravity};
    common::par_for(particles_.size(), par_.grain_force, par_.partitioner,
                    [this, &acc](std::size_t begin, std::size_t end) {
                      for (std::size_t i = begin; i < end; ++i) {
                        acc.at(i) = row_acceleration(i);
                      }
                    });
  }

  void particle_system::move_particles(std::vector<common::vec2d> const & acc, double dt,
                                       common::enclosure const & box) {
    // Each particle only touches itself, so the chunks run in parallel without races.
    common::profile::scoped_timer const timer{common::profile::phase::move};
    common::par_for(particles_.size(), par_.grain_move, par_.partitioner,
                    [this, &acc, dt, &box](std::size_t begin, std::size_t end) {
                      for (std::size_t i = begin; i < end; ++i) {
                        auto & p = particles_.at(i);
                        common::update_kinematics(p.pos, p.vel, acc.at(i), dt);
                        common::apply_rebound(p.pos, p.vel, p.radius, box);
                      }
                    });
  }

}  // namespace aos
