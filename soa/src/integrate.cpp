#include "particle_system.hpp"
#include "profile.hpp"
#include "physics.hpp"

#include <gsl/gsl>
#include <cstddef>
#include <iterator>
#include <vector>

namespace soa {
    namespace {

        // Moves particle i, then bounces it off the walls. Touches only particle i, so different
        // particles can run on different threads.
        void move_and_bounce_particle(particle_system & system, gsl::index i, common::run_settings const & run) {
            double const rad = gsl::at(system.radius, i);
            common::kick_drift(gsl::at(system.x, i), gsl::at(system.vx, i), gsl::at(system.ax, i), run.dt);
            common::kick_drift(gsl::at(system.y, i), gsl::at(system.vy, i), gsl::at(system.ay, i), run.dt);
            common::rebound_axis(gsl::at(system.x, i), gsl::at(system.vx, i), rad, run.box.width);
            common::rebound_axis(gsl::at(system.y, i), gsl::at(system.vy, i), rad, run.box.height);
        }

        struct force_sum{
            double fx = 0.0;
            double fy = 0.0;
        };

        // The force on particle i from particles [first, last), which must not include i. Only
        // reads the vectors, so rows can run on different threads; plain iterators and local sums
        // let g++ vectorise the loop.
        force_sum force_from_block(particle_system const & system, gsl::index i, gsl::index first, gsl::index last) {
            double const xi = gsl::at(system.x, i);
            double const yi = gsl::at(system.y, i);
            double const mi = gsl::at(system.mass, i);
            double fx = 0.0;
            double fy = 0.0;
            auto xj = system.x.cbegin() + first;
            auto yj = system.y.cbegin() + first;
            auto mj = system.mass.cbegin() + first;
            for (auto const x_end = system.x.cbegin() + last; xj != x_end; ++xj, ++yj, ++mj) {
                common::force_2d const f = common::pair_force(*xj - xi, *yj - yi, mi, *mj);
                fx += f.fx;
                fy += f.fy;
            }
            return force_sum{fx, fy};
        }

        // Particle i's acceleration from all the others, as two blocks (before and after i) so
        // the loop needs no j == i check. Writes only ax[i] and ay[i].
        void row_acceleration(particle_system & system, gsl::index i) {
            gsl::index const n = std::ssize(system.mass);
            force_sum const before = force_from_block(system, i, 0, i);
            force_sum const after  = force_from_block(system, i, i + 1, n);
            double const mi = gsl::at(system.mass, i);
            gsl::at(system.ax, i) = (before.fx + after.fx) / mi;
            gsl::at(system.ay, i) = (before.fy + after.fy) / mi;
        }
    } // namespace

    void move_and_bounce(particle_system & system, common::run_settings const & run){
        common::profile::scoped_timer const timer{common::profile::phase::move};
        common::par_for(particle_count(system), run.par.grain_move, run.par.partitioner, [&system, &run](std::size_t begin, std::size_t end) {
            for (std::size_t i = begin; i != end; ++i) {
                move_and_bounce_particle(system, gsl::narrow_cast<gsl::index>(i), run);
            }
      });
    }

    void compute_accelerations(particle_system & system, common::par_config const & par) {
        common::profile::scoped_timer const timer{common::profile::phase::gravity};
        common::par_for(particle_count(system), par.grain_force, par.partitioner, [&system](std::size_t begin, std::size_t end) {
            for (std::size_t i = begin; i != end; ++i) {
                row_acceleration(system, gsl::narrow_cast<gsl::index>(i));
            }
        });
    }

} // soa namespace
