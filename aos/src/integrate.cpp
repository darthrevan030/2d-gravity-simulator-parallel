#include <cstddef>
#include <span>
#include <vector>

#include "par_config.hpp"
#include "simulation.hpp"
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
      auto const force =
          common::pair_force(pj.pos.x - pi.pos.x, pj.pos.y - pi.pos.y, pi.mass, pj.mass);
      low_x += force.fx;
      low_y += force.fy;
    }
    double high_x = 0.0;
    double high_y = 0.0;
    for (particle const & pj : all.subspan(i + 1)) {
      auto const force =
          common::pair_force(pj.pos.x - pi.pos.x, pj.pos.y - pi.pos.y, pi.mass, pj.mass);
      high_x += force.fx;
      high_y += force.fy;
    }
    return common::vec2d{(low_x + high_x) / pi.mass, (low_y + high_y) / pi.mass};
  }

  void particle_system::compute_accelerations(common::par_config const & par) {
    // Each row reads every particle and writes only acc_[i], so the chunks never write to the
    // same place: no races, and the result is the same for any thread count or partitioner.
    common::profile::scoped_timer const timer{common::profile::phase::gravity};
    acc_.resize(particles_.size());
    common::par_for(particles_.size(), par.grain_force, par.partitioner,
                    [this](std::size_t begin, std::size_t end) {
                      for (std::size_t i = begin; i < end; ++i) {
                        acc_.at(i) = row_acceleration(i);
                      }
                    });
  }

  void particle_system::move_and_bounce(common::run_settings const & run) {
    // Each particle only touches itself, so the chunks run in parallel without races.
    common::profile::scoped_timer const timer{common::profile::phase::move};
    common::par_for(particles_.size(), run.par.grain_move, run.par.partitioner,
                    [this, &run](std::size_t begin, std::size_t end) {
                      for (std::size_t i = begin; i < end; ++i) {
                        auto & p        = particles_.at(i);
                        auto const & ai = acc_.at(i);
                        common::kick_drift(p.pos.x, p.vel.x, ai.x, run.dt);
                        common::kick_drift(p.pos.y, p.vel.y, ai.y, run.dt);
                        common::rebound_axis(p.pos.x, p.vel.x, p.radius, run.box.width);
                        common::rebound_axis(p.pos.y, p.vel.y, p.radius, run.box.height);
                      }
                    });
  }

}  // namespace aos
