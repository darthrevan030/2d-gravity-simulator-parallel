#ifndef AOS_PARTICLE_SYSTEM_HPP
#define AOS_PARTICLE_SYSTEM_HPP

#include <cstddef>
#include <vector>

#include "particle.hpp"
#include "vector.hpp"
#include "enclosure.hpp"
#include "par_config.hpp"

namespace aos{
class particle_system{
public:
    explicit particle_system(std::vector<particle> particles, common::par_config const & par = common::par_config{});
    void simulate(
      std::size_t iterations,
      double dt,
      double width,
      double height);
    [[nodiscard]] std::vector<particle> const & particles() const noexcept;

private:
    std::vector<particle> particles_;
    common::par_config par_;
    void compute_accelerations(std::vector<common::vec2d> & acc) const;
    void move_particles(std::vector<common::vec2d> const & acc, double dt, common::enclosure const & box);
    [[nodiscard]] common::vec2d row_acceleration(std::size_t i) const;
    void process_collisions();
};
}

#endif
