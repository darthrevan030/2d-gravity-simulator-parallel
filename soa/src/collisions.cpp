#include "particle_system.hpp"
#include "collision_grid.hpp" // common::collision_grid: finds the particles close enough to collide
#include "collision_rules.hpp"
#include "par_config.hpp"
#include "point.hpp"
#include "profile.hpp" // common::profile::scoped_timer: per-phase times, only with -DPARGRAV_PROFILE

#include <gsl/gsl> // gsl::at, gsl::index
#include <cstddef>
#include <iterator>
#include <ranges> // std::views::zip
#include <vector>

namespace soa{

    namespace { // helpers only used in this file

        // a particle is alive until it is absorbed; absorbed particles get mass 0 ("tombstone")
        // no real particle has mass 0, because input masses must be positive
        bool is_alive(particle_system const & system, gsl::index k) {
            return gsl::at(system.mass, k) > 0.0;
        }

        // copies every value of particle `from` into position `to` (all 9 vectors, so particle k stays lined up)
        void copy_particle(particle_system & system, gsl::index from, gsl::index to) {
            gsl::at(system.id, to) = gsl::at(system.id, from);
            gsl::at(system.mass, to) = gsl::at(system.mass, from);
            gsl::at(system.radius, to) = gsl::at(system.radius, from);
            gsl::at(system.x, to) = gsl::at(system.x, from);
            gsl::at(system.y, to) = gsl::at(system.y, from);
            gsl::at(system.vx, to) = gsl::at(system.vx, from);
            gsl::at(system.vy, to) = gsl::at(system.vy, from);
            gsl::at(system.ax, to) = gsl::at(system.ax, from);
            gsl::at(system.ay, to) = gsl::at(system.ay, from);
        }

        // cuts every vector down to `count` particles (drops the leftovers at the end)
        void shrink_to(particle_system & system, std::size_t count) {
            system.id.resize(count);
            system.mass.resize(count);
            system.radius.resize(count);
            system.x.resize(count);
            system.y.resize(count);
            system.vx.resize(count);
            system.vy.resize(count);
            system.ax.resize(count);
            system.ay.resize(count);
        }

        // every particle's centre, for the shared overlap search
        std::vector<common::point> centres(particle_system const & system) {
            std::vector<common::point> out;
            out.reserve(particle_count(system));
            for (auto && [x, y] : std::views::zip(system.x, system.y)) { out.push_back({x, y}); }
            return out;
        }

        // apply one pair: the winner absorbs the loser, and the loser is marked with mass 0 (tombstone)
        void merge_pair(particle_system & system, gsl::index i, gsl::index j) {
            if (first_absorbs_second(system, i, j)) { // i wins
                absorb(system, i, j);
                gsl::at(system.mass, j) = 0.0; // j is gone
            } else { // j wins
                absorb(system, j, i);
                gsl::at(system.mass, i) = 0.0; // i is gone
            }
        }

    } // namespace

    bool particles_collide(particle_system const & system, gsl::index i, gsl::index j) {
        // shared rule: overlap if distance squared < (r_i + r_j) squared; exactly touching no collision
        return common::overlaps(gsl::at(system.x, i) - gsl::at(system.x, j), gsl::at(system.y, i) - gsl::at(system.y, j), gsl::at(system.radius, i), gsl::at(system.radius, j));
    }

    bool first_absorbs_second(particle_system const & system, gsl::index i, gsl::index j){
        // shared rule: greater mass wins, then greater radius, then smaller id
        return common::first_absorbs_second(gsl::at(system.mass, i), gsl::at(system.radius, i), gsl::at(system.id, i), gsl::at(system.mass, j), gsl::at(system.radius, j), gsl::at(system.id, j));
    }

    void absorb(particle_system & system, gsl::index absorber, gsl::index absorbed) { 
        // shared rule: absorber gets the absorbed mass and velocity added; radius and position stay the absorber's own
        common::merge_into(gsl::at(system.mass, absorber), gsl::at(system.vx, absorber), gsl::at(system.vy, absorber), gsl::at(system.mass, absorbed), gsl::at(system.vx, absorbed), gsl::at(system.vy, absorbed));
    }

    void remove_absorbed(particle_system & system) {
        gsl::index kept = 0; // how many survivors so far = where the next one goes
        gsl::index const n = std::ssize(system.mass);
        for (gsl::index k = 0; k < n; ++k) { // every position, in order
            if (is_alive(system, k)) {
                copy_particle(system, k, kept); // slide the survivor down to the next free spot
                ++kept;
            }
        }
        shrink_to(system, static_cast<std::size_t>(kept)); // drop everything after the last survivor
    }

    void resolve_collisions(particle_system & system, common::par_config const & par) {
        if (particle_count(system) < 2) { return; } // nothing can collide
        // 1. find: every overlapping pair (i < j), sorted by (i, j), with the shared search (same as AOS)
        // nothing moves during the pass, so a grid built once stays valid for all of it
        auto const points = [&system] {
            common::profile::scoped_timer const timer{common::profile::phase::grid}; // copying the centres counts as grid time
            return centres(system);
        }();
        auto const pairs = common::find_overlapping_pairs(points, system.radius, par);
        if (pairs.empty()) { return; } // most steps: nothing overlaps
        { // 2. apply, in (i, j) order; the first pair always merges, so there is always something to remove after
            common::profile::scoped_timer const timer{common::profile::phase::merge};
            for (auto const & [i, j] : pairs) {
                auto const a = gsl::narrow_cast<gsl::index>(i);
                auto const b = gsl::narrow_cast<gsl::index>(j);
                if (not is_alive(system, a) or not is_alive(system, b)) { continue; } // one already absorbed: skip
                merge_pair(system, a, b);
            }
        }
        common::profile::scoped_timer const timer{common::profile::phase::compaction};
        remove_absorbed(system);
    }
}
