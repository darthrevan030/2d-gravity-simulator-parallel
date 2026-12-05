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
    
        // wall rebound alone one direction (x or y) for every particle 
        void bounce_one_axis(std::vector<double> & position, std::vector<double> & velocity, std::vector<double> const & radius, double limit){
            // positions to fix: x or y; velocity to fix: vx or vy; radii: only read; limit is far wall
            for (auto && [pos, vel, rad] : std::views::zip(position, velocity, radius)){
                // pos, vel, and rad is one particles position, velocity, and radius
                if(pos-rad <= 0.0){  // left/bottom edge of the circle at or past 0: touching or past the near wall
                    pos = rad; // parctile exactly on wall 
                    vel = std::abs(vel); // make velocity positive --> moving away from the far wall
                }

                if(pos + rad >= limit){ // right/top at or past the far wall: touching or past it
                    pos = limit - rad; // particle exactly on far wall
                    vel = -std::abs(vel); // velocity negatice --> moving away from the far wall
                }
            }
        }
        // velocity then position update along one direcetion for every particle
        void move_one_axis(std::vector<double> & position, std::vector<double> & velocity, std::vector<double> const & acceleration, double time_step) {
            // positions change (x/y), velocities change(vx/vy), acceleration only read
            for (auto && [pos, vel, acc] : std::views::zip(position, velocity, acceleration)) {
                // changing real values in the vectors, writing to them changes the vectors
                vel = vel + acc * time_step;
                pos = pos + vel * time_step;
            }
        } // velocity first so when the position line runs, vel holds new velocity, otherwise the positions would use old velocity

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

    void compute_accelerations(particle_system & system) {
        gsl::index const n = std::ssize(system.mass);
        for (gsl::index i = 0; i < n; ++i) { // every particle on its own, so this loop can become par_for later
            row_acceleration(system, i);      // overwrites ax[i] and ay[i], so no reset to zero is needed
        }
    }

    void simulate_step(particle_system & system, simulation_settings const & settings) {
        compute_accelerations(system); // 1. gravity: every particle's acceleration
        move_particles(system, settings.time_step); // 2. v = v + a*dt, then p = p + v*dt
        bounce_off_walls(system, settings.width, settings.height); // 3. push back anything that hit a wall
        resolve_collisions(system); // 4. merge overlapping particles
    }

    void run_simulation(particle_system & system, simulation_settings const & settings) {
        for (std::size_t step = 0; step < settings.iterations; ++step) { // repeat `iterations` times
            simulate_step(system, settings);
        }
    }

} // soa namespace