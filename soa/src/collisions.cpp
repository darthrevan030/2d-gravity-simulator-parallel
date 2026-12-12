#include "particle_system.hpp"
#include "collision_grid.hpp"
#include "collision_rules.hpp"
#include "par_config.hpp"
#include "point.hpp"
#include "profile.hpp"

#include <gsl/gsl>
#include <algorithm> // std::ranges::find_if
#include <cstddef>
#include <iterator>
#include <ranges> // std::views::zip
#include <vector>

namespace soa{

    namespace {

        // Compacts `values` to the particles still alive, from index `first` on (everything
        // before it is already in place). `mass` must be compacted last: the other vectors read it
        // to tell who survived.
        template <class T>
        void keep_survivors(std::vector<T> & values, std::vector<double> const & mass, std::ptrdiff_t first) {
            auto out = values.begin() + first;
            auto alive = mass.cbegin() + first;
            for (auto in = out; in != values.end(); ++in, ++alive) {
                if (not common::is_absorbed(*alive)) {
                    *out = *in;
                    ++out;
                }
            }
            values.erase(out, values.end());
        }

        std::vector<common::point> centres(particle_system const & system) {
            std::vector<common::point> out;
            out.reserve(particle_count(system));
            for (auto && [x, y] : std::views::zip(system.x, system.y)) { out.push_back({x, y}); }
            return out;
        }

        // The particles as common::apply_merges sees them: mass and velocity can change, radius
        // and id are only read.
        struct merge_view {
            particle_system * system; // not owned

            [[nodiscard]] static gsl::index pos(std::size_t k) { return gsl::narrow_cast<gsl::index>(k); }
            [[nodiscard]] double & mass(std::size_t k) const { return gsl::at(system->mass, pos(k)); }
            [[nodiscard]] double & vx(std::size_t k) const { return gsl::at(system->vx, pos(k)); }
            [[nodiscard]] double & vy(std::size_t k) const { return gsl::at(system->vy, pos(k)); }
            [[nodiscard]] double radius(std::size_t k) const { return gsl::at(system->radius, pos(k)); }
            [[nodiscard]] std::size_t id(std::size_t k) const { return gsl::at(system->id, pos(k)); }
        };

    } // namespace

    void remove_absorbed(particle_system & system) {
        std::ptrdiff_t const first = std::distance(system.mass.begin(), std::ranges::find_if(system.mass, common::is_absorbed));
        keep_survivors(system.id, system.mass, first);
        keep_survivors(system.radius, system.mass, first);
        keep_survivors(system.x, system.mass, first);
        keep_survivors(system.y, system.mass, first);
        keep_survivors(system.vx, system.mass, first);
        keep_survivors(system.vy, system.mass, first);
        keep_survivors(system.ax, system.mass, first);
        keep_survivors(system.ay, system.mass, first);
        keep_survivors(system.mass, system.mass, first); // last: the others read the old masses
    }

    void resolve_collisions(particle_system & system, common::par_config const & par) {
        if (particle_count(system) < 2) { return; }
        // Nothing moves during the pass, so one grid serves the whole search.
        auto const points = [&system] {
            common::profile::scoped_timer const timer{common::profile::phase::grid}; // copying the centres counts as grid time
            return centres(system);
        }();
        auto const pairs = common::find_overlapping_pairs(points, system.radius, par);
        if (pairs.empty()) { return; }
        common::apply_merges(pairs, merge_view{&system});
        common::profile::scoped_timer const timer{common::profile::phase::compaction};
        remove_absorbed(system);
    }
}
