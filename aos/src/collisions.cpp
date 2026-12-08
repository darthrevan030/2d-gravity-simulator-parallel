#include <algorithm>
#include <cstddef>
#include <iterator>
#include <span>
#include <vector>

#include "collision_grid.hpp"
#include "collision_rules.hpp"
#include "par_config.hpp"
#include "particle_system.hpp"
#include "point.hpp"
#include "profile.hpp"

namespace aos {

  namespace {

    // The particles as common::apply_merges sees them
    struct merge_view {
      std::span<particle> all;

      [[nodiscard]] particle & at(std::size_t k) const { return all.subspan(k, 1).front(); }
      [[nodiscard]] double & mass(std::size_t k) const { return at(k).mass; }
      [[nodiscard]] double & vx(std::size_t k) const { return at(k).vel.x; }
      [[nodiscard]] double & vy(std::size_t k) const { return at(k).vel.y; }
      [[nodiscard]] double radius(std::size_t k) const { return at(k).radius; }
      [[nodiscard]] std::size_t id(std::size_t k) const { return at(k).id; }
    };

  }  // namespace

  // Merges every overlapping pair in one pass with the shared search and merge rules (same as
  // SOA), then erases the absorbed particles. Only gathering the centres and the erase depend on
  // the layout.
  void particle_system::resolve_collisions(common::par_config const & par) {
    if (particles_.size() < 2) { return; }

    std::vector<common::point> centres;
    std::vector<double> radii;
    {
      common::profile::scoped_timer const timer{common::profile::phase::grid};
      centres.reserve(particles_.size());
      radii.reserve(particles_.size());
      std::ranges::transform(particles_, std::back_inserter(centres), &particle::pos);
      std::ranges::transform(particles_, std::back_inserter(radii), &particle::radius);
    }
    auto const pairs = common::find_overlapping_pairs(centres, radii, par);
    if (pairs.empty()) { return; }

    common::apply_merges(pairs, merge_view{particles_});
    common::profile::scoped_timer const timer{common::profile::phase::compaction};
    std::erase_if(particles_, [](particle const & p) { return common::is_absorbed(p.mass); });
  }

}  // namespace aos
