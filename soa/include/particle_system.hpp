#ifndef SOA_PARTICLE_SYSTEM_HPP
#define SOA_PARTICLE_SYSTEM_HPP

#include <cstddef>
#include <vector>
#include <gsl/gsl> // gsl::at, gsl::index
#include "particle_record.hpp" // common::particle_record
#include "par_config.hpp" // common::par_config, common::par_for
#include "simulation.hpp" // common::run_settings


namespace soa {
    // The input values of one particle, in the form add_particle takes them.
    struct particle_values{
        double mass = 0.0;
        double radius = 0.0;
        double x = 0.0;
        double y = 0.0;
        double vx = 0.0;
        double vy = 0.0;
    };

    // Structure of arrays: particle k is at index k of every vector, so all vectors always have the
    // same length.
    struct particle_system{
        std::vector<std::size_t> id; // the input id, written to the output; has gaps where input lines were discarded
        std::vector<double> mass;
        std::vector<double> radius;
        std::vector<double> x;
        std::vector<double> y;
        std::vector<double> vx;
        std::vector<double> vy;
        std::vector<double> ax; // set by compute_accelerations, read by move_and_bounce
        std::vector<double> ay;
    };

    // Appends a particle with zero acceleration; its id is the current particle count.
    void add_particle(particle_system & system, particle_values const & p);

    [[nodiscard]] std::size_t particle_count(particle_system const & system);

    // Removes every absorbed particle (mass 0) from all vectors, keeping the order.
    void remove_absorbed(particle_system & system);

    // Merges every overlapping pair, then removes the absorbed particles. `par` sets the grain
    // size and partitioner of the overlap search.
    void resolve_collisions(particle_system & system, common::par_config const & par = common::par_config{});

    // Velocity, then position, then the wall rebound, for every particle. Uses run.dt, run.box
    // and the move grain size and partitioner of run.par.
    void move_and_bounce(particle_system & system, common::run_settings const & run);

    // Sets every particle's acceleration from the gravity of all the others.
    void compute_accelerations(particle_system & system, common::par_config const & par = common::par_config{});

    // The step order and the loop over the iterations are common::run_step / common::run_steps.

    // Builds the system from the parsed records, keeping each record's id.
    [[nodiscard]] particle_system from_records(std::vector<common::particle_record> const & records);

    // The particles as records, in order, for the common writer.
    [[nodiscard]] std::vector<common::particle_record> to_records(particle_system const & system);
}
#endif
