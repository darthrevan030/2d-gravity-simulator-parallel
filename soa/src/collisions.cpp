#include "particle_system.hpp"
#include "collision_grid.hpp" // common::collision_grid: finds the particles close enough to collide
#include "collision_rules.hpp"
#include "par_config.hpp"
#include "point.hpp"
#include "profile.hpp" // common::profile::scoped_timer: per-phase times, only with -DPARGRAV_PROFILE

#include <gsl/gsl> // gsl::at, gsl::index
#include <algorithm> // std::ranges::find_if
#include <cstddef>
#include <iterator>
#include <ranges> // std::views::zip
#include <vector>

namespace soa{

    namespace { // helpers only used in this file

        // keeps the values of the particles that are still alive, in order, starting at position `first`
        // (everything before it is already in place); one vector at a time, so each is read and written in one pass
        // `mass` must be compacted last: the other vectors read it to know who survived
        template <class T>
        void keep_survivors(std::vector<T> & values, std::vector<double> const & mass, std::ptrdiff_t first) {
            auto out = values.begin() + first; // where the next survivor goes
            auto alive = mass.cbegin() + first; // mass of the particle being looked at
            for (auto in = out; in != values.end(); ++in, ++alive) {
                if (not common::is_absorbed(*alive)) { // absorbed particles have mass 0 (shared rule)
                    *out = *in;
                    ++out;
                }
            }
            values.erase(out, values.end()); // drop everything after the last survivor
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
        // everything before the first absorbed particle already sits in the right place, so start there
        std::ptrdiff_t const first = std::distance(system.mass.begin(), std::ranges::find_if(system.mass, common::is_absorbed));
        keep_survivors(system.id, system.mass, first);
        keep_survivors(system.radius, system.mass, first);
        keep_survivors(system.x, system.mass, first);
        keep_survivors(system.y, system.mass, first);
        keep_survivors(system.vx, system.mass, first);
        keep_survivors(system.vy, system.mass, first);
        keep_survivors(system.ax, system.mass, first);
        keep_survivors(system.ay, system.mass, first);
        keep_survivors(system.mass, system.mass, first); // last: the ones above needed the old masses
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
