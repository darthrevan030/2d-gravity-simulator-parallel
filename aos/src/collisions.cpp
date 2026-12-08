#include <algorithm>
#include <cstddef>
#include <iterator>
#include <vector>

#include "collision_grid.hpp"
#include "collision_rules.hpp"
#include "particle_system.hpp"
#include "point.hpp"
#include "profile.hpp"

namespace aos {

  // Merges every overlapping pair in one pass, in (i, j) order (index = id order).
  // An absorbed particle is marked with mass 0 and skipped; all of them are erased once at the end.
  // Same result as restarting the scan after every merge: a merge never moves the survivor or
  // changes its radius, so every pair checked earlier still does not overlap.
  void particle_system::process_collisions() {
    if (particles_.size() < 2) { return; }

    // 1. Find: every overlapping pair (i < j), sorted by (i, j), with the shared search (same as
    //    SOA). A merge only changes mass and velocity, never positions or radii, so all pairs can
    //    be found before any merge.
    std::vector<common::point> centres;
    std::vector<double> radii;
    {
      common::profile::scoped_timer const timer{common::profile::phase::grid};
      centres.reserve(particles_.size());
      radii.reserve(particles_.size());
      std::ranges::transform(particles_, std::back_inserter(centres), &particle::pos);
      std::ranges::transform(particles_, std::back_inserter(radii), &particle::radius);
    }
    auto const pairs = common::find_overlapping_pairs(centres, radii, par_);
    if (pairs.empty()) { return; }

    // 2. Apply in (i, j) order; a particle already absorbed (mass 0) is skipped. The first pair
    //    always merges, so there is always something to erase afterwards.
    {
      common::profile::scoped_timer const timer{common::profile::phase::merge};
      for (auto const & [i, j] : pairs) {
        particle & first  = particles_.at(i);
        particle & second = particles_.at(j);
        if (first.mass <= 0.0 or second.mass <= 0.0) { continue; }
        bool const first_wins = common::first_absorbs_second(
            first.mass, first.radius, first.id, second.mass, second.radius, second.id);
        particle & absorber = first_wins ? first : second;
        particle & absorbed = first_wins ? second : first;
        common::merge_into(absorber.mass, absorber.vel.x, absorber.vel.y, absorbed.mass,
                           absorbed.vel.x, absorbed.vel.y);
        absorbed.mass = 0.0;
      }
    }
    common::profile::scoped_timer const timer{common::profile::phase::compaction};
    std::erase_if(particles_, [](particle const & p) { return p.mass <= 0.0; });
  }

}  // namespace aos
