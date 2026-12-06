#include "particle_system.hpp"

#include <cmath> // abs value
#include <gsl/gsl>
#include <cstddef>
#include <iterator>
#include <ranges>  // std::views::zip get several vectors side by side
#include <vector> // std::vector

namespace soa { 
    namespace { // ai reccomended a namespace helper
        constexpr double gravitational_constant = 6.674e-11;
    
        // wall rebound for one value along one axis: put the particle back on the wall and point its velocity inward
        void rebound(double & pos, double & vel, double rad, double limit) {
            if (pos - rad <= 0.0) {     // left/bottom edge at or past 0: touching or past the near wall
                pos = rad;              // particle exactly on the wall
                vel = std::abs(vel);    // velocity positive -> moving away from the near wall
            }
            if (pos + rad >= limit) {   // right/top edge at or past the far wall
                pos = limit - rad;      // particle exactly on the far wall
                vel = -std::abs(vel);   // velocity negative -> moving away from the far wall
            }
        }

        // wall rebound along one axis for every particle (kept for the bounce_off_walls tests)
        void bounce_one_axis(std::vector<double> & position, std::vector<double> & velocity, std::vector<double> const & radius, double limit){
            for (auto && [pos, vel, rad] : std::views::zip(position, velocity, radius)){ // one particle at a time
                rebound(pos, vel, rad, limit);
            }
        }

        // velocity then position for one value along one axis (velocity first, so position uses the new velocity)
        void kick_drift(double & pos, double & vel, double acc, double time_step) {
            vel = vel + acc * time_step;
            pos = pos + vel * time_step;
        }

        // velocity then position along one axis for every particle (kept for the move_particles tests)
        void move_one_axis(std::vector<double> & position, std::vector<double> & velocity, std::vector<double> const & acceleration, double time_step) {
            for (auto && [pos, vel, acc] : std::views::zip(position, velocity, acceleration)) { // one particle at a time
                kick_drift(pos, vel, acc, time_step);
            }
        }

        // one particle's whole update for a step: move in x and y, then bounce off the walls in x and y
        // touches only particle i, so different particles can later run on different threads
        void move_and_bounce_particle(particle_system & system, gsl::index i, simulation_settings const & settings) {
            double const rad = gsl::at(system.radius, i);  // radius, read once
            kick_drift(gsl::at(system.x, i), gsl::at(system.vx, i), gsl::at(system.ax, i), settings.time_step);
            kick_drift(gsl::at(system.y, i), gsl::at(system.vy, i), gsl::at(system.ay, i), settings.time_step);
            rebound(gsl::at(system.x, i), gsl::at(system.vx, i), rad, settings.width);   // left and right walls
            rebound(gsl::at(system.y, i), gsl::at(system.vy, i), rad, settings.height);  // bottom and top walls
        }

        // gravity froce on one particle from a block of other particles
        struct force_sum{
            double fx = 0.0;
            double fy = 0.0;
        };
        
        // adds up the gravity that particles [first,last) put on particle i (i never on block)
        // only reads the vectors and keeps the sum in locals, so particles i can later run on different threads
        //  without writing to the same place; plain iterators so g++ can still vectorise the loop
        force_sum force_from_block(particle_system const & system, gsl::index i, gsl::index first, gsl::index last) {
            double const xi = gsl::at(system.x, i);     // particle i's values, read once
            double const yi = gsl::at(system.y, i);
            double const mi = gsl::at(system.mass, i);
            double fx       = 0.0;                      // running sum, kept in a local (a register)
            double fy       = 0.0;
            auto xj = system.x.cbegin() + first;        // first particle of the block
            auto yj = system.y.cbegin() + first;
            auto mj = system.mass.cbegin() + first;
            for (auto const x_end = system.x.cbegin() + last; xj != x_end; ++xj, ++yj, ++mj) {
                double const dx         = *xj - xi;                      // p_j - p_i
                double const dy         = *yj - yi;
                double const dist_sq    = dx * dx + dy * dy;             // |p_j - p_i|^2
                double const dist_cubed = dist_sq * std::sqrt(dist_sq);  // |p_j - p_i|^3, no pow()
                double const scale      = gravitational_constant * mi * *mj / dist_cubed; // one division per pair
                fx += scale * dx;  // i is pulled toward j
                fy += scale * dy;
            }
            return force_sum{fx, fy};
        }

        // particle i's acceleration from every other particle: the ones before it and the ones after it,
        // as two separate loops so there is no "j == i" check inside the loop
        void row_acceleration(particle_system & system, gsl::index i) {
            gsl::index const n = std::ssize(system.mass);                   // number of particles
            force_sum const before = force_from_block(system, i, 0, i);     // particles 0 .. i-1
            force_sum const after  = force_from_block(system, i, i + 1, n); // particles i+1 .. n-1
            double const mi = gsl::at(system.mass, i);
            gsl::at(system.ax, i) = (before.fx + after.fx) / mi;  // a = F / m, written only into i's own slot
            gsl::at(system.ay, i) = (before.fy + after.fy) / mi;
        }
    } // namespace

    void bounce_off_walls(particle_system & system, double width, double height) {
        bounce_one_axis(system.x, system.vx, system.radius, width); // left and right walls: x positions, x velocities
        bounce_one_axis(system.y, system.vy, system.radius, height); // bottom and top walls: y positions, y velocities
    }

    void move_particles(particle_system & system, double time_step){
        move_one_axis(system.x, system.vx, system.ax, time_step); // x direction: x, vx, ax
        move_one_axis(system.y, system.vy, system.ay, time_step); // y direction: y, vy, ay
    }

    void move_and_bounce(particle_system & system, simulation_settings const & settings){
        common::par_for(particle_count(system), settings.par.grain_move, settings.par.partitioner, [&system, &settings](std::size_t begin, std::size_t end) { //split particles 0..n-1 into chunks, one per task. runs on one thread for its own chunk [begin, end)
            for (std::size_t i = begin; i != end; ++i) { // every particle in this chunk
                move_and_bounce_particle(system, gsl::narrow_cast<gsl::index>(i), settings); // writes only particle i, so threads never clash
            }
      });
    }

    void compute_accelerations(particle_system & system, common::par_config const & par) { 
        common::par_for(particle_count(system), par.grain_force, par.partitioner, [&system](std::size_t begin, std::size_t end) { // no "= ..." here: the default lives only in the header.split particles 0..n-1 into chunks, one per task. runs on one thread for its own chunk [begin, end)
            for (std::size_t i = begin; i != end; ++i) { // every particle in this chunk
                row_acceleration(system, gsl::narrow_cast<gsl::index>(i)); // reads everyone, writes only ax[i]/ay[i]: no race
            }
        });
    }

    void simulate_step(particle_system & system, simulation_settings const & settings) {
        compute_accelerations(system, settings.par); // 1. gravity: every particle's acceleration, using the run's parallel settings
        move_and_bounce(system, settings); // 2-3. v= v + a*dt, p = p + v*dt, then walls, one pass per particle
        resolve_collisions(system); // 4. merge overlapping particles
    }

    void run_simulation(particle_system & system, simulation_settings const & settings) {
        for (std::size_t step = 0; step < settings.iterations; ++step) { // repeat `iterations` times
            simulate_step(system, settings);
        }
    }

} // soa namespace