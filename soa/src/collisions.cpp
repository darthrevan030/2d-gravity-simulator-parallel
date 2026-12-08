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

        // the particles as common::apply_merges sees them: mass and velocity can change, radius and id are only read
        struct merge_view {
            particle_system * system; // the system being merged (not owned)

            [[nodiscard]] static gsl::index pos(std::size_t k) { return gsl::narrow_cast<gsl::index>(k); } // gsl::at wants a gsl::index
            [[nodiscard]] double & mass(std::size_t k) const { return gsl::at(system->mass, pos(k)); }
            [[nodiscard]] double & vx(std::size_t k) const { return gsl::at(system->vx, pos(k)); }
            [[nodiscard]] double & vy(std::size_t k) const { return gsl::at(system->vy, pos(k)); }
            [[nodiscard]] double radius(std::size_t k) const { return gsl::at(system->radius, pos(k)); }
            [[nodiscard]] std::size_t id(std::size_t k) const { return gsl::at(system->id, pos(k)); }
        };

    } // namespace

    void remove_absorbed(particle_system & system) {
        gsl::index kept = 0; // how many survivors so far = where the next one goes
        gsl::index const n = std::ssize(system.mass);
        for (gsl::index k = 0; k < n; ++k) { // every position, in order
            if (not common::is_absorbed(gsl::at(system.mass, k))) { // absorbed particles have mass 0 (shared rule)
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
        common::apply_merges(pairs, merge_view{&system}); // 2. apply, in (i, j) order, with the shared rules (same as AOS)
        common::profile::scoped_timer const timer{common::profile::phase::compaction};
        remove_absorbed(system); // 3. drop the absorbed particles from all 9 vectors
    }
}
