#ifndef AOS_PARTICLE_SYSTEM_HPP
#define AOS_PARTICLE_SYSTEM_HPP

#include <cstddef>
#include <vector>

#include "par_config.hpp"
#include "particle.hpp"
#include "particle_record.hpp"
#include "simulation.hpp"
#include "vector.hpp"

namespace aos {

  // The particles as one array of structs. Only the layout-specific phases live here; the step
  // order and the program around it are common::run_steps and common::run_program.
  class particle_system {
  public:
    explicit particle_system(std::vector<particle> particles);

    [[nodiscard]] std::vector<particle> const & particles() const noexcept;

    // Gravity: every particle's acceleration from all the others, kept for move_and_bounce
    void compute_accelerations(common::par_config const & par);
    // Velocity, then position, then the walls, using the accelerations from the last
    // compute_accelerations
    void move_and_bounce(common::run_settings const & run);
    // Merges every overlapping pair and erases the absorbed particles
    void resolve_collisions(common::par_config const & par);

  private:
    std::vector<particle> particles_;
    std::vector<common::vec2d> acc_;  // reused every step; shrinks after merges

    [[nodiscard]] common::vec2d row_acceleration(std::size_t i) const;
  };

  // The phases as free functions, the form common::simulation_layout expects
  inline void compute_accelerations(particle_system & system, common::par_config const & par) {
    system.compute_accelerations(par);
  }

  inline void move_and_bounce(particle_system & system, common::run_settings const & run) {
    system.move_and_bounce(run);
  }

  inline void resolve_collisions(particle_system & system, common::par_config const & par) {
    system.resolve_collisions(par);
  }

  // An AOS particle already is a common::particle_record, so this is a plain copy
  [[nodiscard]] inline std::vector<common::particle_record> to_records(
      particle_system const & system) {
    return system.particles();
  }

}  // namespace aos

#endif
