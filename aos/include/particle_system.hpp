#ifndef AOS_PARTICLE_SYSTEM_HPP
#define AOS_PARTICLE_SYSTEM_HPP

#include <cstddef>
#include <vector>

#include "particle.hpp"
#include "vector.hpp"

namespace aos{
class particle_system{
public:
    explicit particle_system(std::vector<particle> particles);
    void simulate(
      std::size_t iterations,
      double dt,
      double width,
      double height);
    [[nodiscard]] std::vector<particle> const & particles() const noexcept;

private:
    std::vector<particle> particles_;
    [[nodiscard]] std::vector<common::vec2d> compute_accelerations() const;
    [[nodiscard]] common::vec2d row_acceleration(std::size_t i) const; 
    void process_collisions();
};
}

#endif
