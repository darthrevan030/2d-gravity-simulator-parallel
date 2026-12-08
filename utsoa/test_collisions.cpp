#include "collision_rules.hpp" // common::overlaps, first_absorbs_second: the shared rules, for the slow reference scan
#include "particle_system.hpp"
#include <gtest/gtest.h>
#include <gsl/gsl>
#include <cstddef>
#include <iterator>
#include <random>
#include <vector>

namespace{
    // helpers:
    // builds value of one particle - vel=0
    soa::particle_values make_values(double mass, double radius, double x, double y){
        soa::particle_values p; // start with all zeros
        // fill with the four given values
        p.mass = mass;
        p.radius = radius;
        p.x = x;
        p.y = y;
        return p; 
    }
}

// overlap, winner and merge rules (the rules themselves are tested in utcommon; these check SOA applies them)
TEST(test_collisions, overlapping_particles_merge){
    soa::particle_system system; // empty system
    soa::add_particle(system, make_values(1.0, 2.5, 10.0, 10.0)); // particle 0: radius 2.5 at (10, 10)
    soa::add_particle(system, make_values(1.0, 2.6, 13.0, 14.0)); // particle 1: radius 2.6 at (13, 14)
    soa::resolve_collisions(system);
    EXPECT_EQ(soa::particle_count(system), 1U); // radii add up to 5.1 > distance 5 (they overlap)
}

TEST(test_collisions, separated_particles_do_not_merge) {
    soa::particle_system system;
    soa::add_particle(system, make_values(1.0, 2.0, 10.0, 10.0)); // partcile 0: radius 2.0
    soa::add_particle(system, make_values(1.0, 2.9, 13.0, 14.0)); // particle 1: radius 2.9
    soa::resolve_collisions(system);
    EXPECT_EQ(soa::particle_count(system), 2U); // radii add up to 4.9 < distance 5 (gap between them)
}

TEST(test_collisions, heavier_particle_absorbs) {
  soa::particle_system system;
  soa::add_particle(system, make_values(2.0, 9.0, 10.0, 10.0));  // particle 0: light but big (mass is checked first)
  soa::add_particle(system, make_values(5.0, 1.0, 11.0, 10.0));  // particle 1: heavy but small
  soa::resolve_collisions(system);
  ASSERT_EQ(soa::particle_count(system), 1U);
  EXPECT_EQ(system.id.front(), 1U); // heavy particle 1 absorbed light particle 0
}

TEST(test_collisions, same_mass_bigger_radius_absorbs) {
  soa::particle_system system;
  soa::add_particle(system, make_values(5.0, 1.0, 10.0, 10.0));  // particle 0: small
  soa::add_particle(system, make_values(5.0, 3.0, 11.0, 10.0));  // particle 1: same mass, bigger
  soa::resolve_collisions(system);
  ASSERT_EQ(soa::particle_count(system), 1U);
  EXPECT_EQ(system.id.front(), 1U); // bigger particle 1 absorbed smaller particle 0
}

TEST(test_collisions, full_tie_smaller_id_absorbs) {
  soa::particle_system system;
  soa::add_particle(system, make_values(5.0, 1.0, 10.0, 10.0));  // particle 0
  soa::add_particle(system, make_values(5.0, 1.0, 11.0, 10.0));  // particle 1: identical mass and radius
  soa::resolve_collisions(system);
  ASSERT_EQ(soa::particle_count(system), 1U);
  EXPECT_EQ(system.id.front(), 0U); // tie: smaller id 0 wins
}

TEST(test_collisions, merge_adds_mass_and_velocity_and_keeps_absorber_radius_and_position) {
  soa::particle_system system;
  soa::particle_values big = make_values(3.0, 2.0, 10.0, 20.0);   // will be particle 0, the absorber
  big.vx = 1.0;                                                   // give it a velocity
  big.vy = 2.0;
  soa::particle_values small = make_values(1.0, 5.0, 12.0, 21.0);  // will be particle 1, overlapping 0
  small.vx = 3.0;
  small.vy = -4.0;
  soa::add_particle(system, big);    // particle 0
  soa::add_particle(system, small);  // particle 1

  soa::resolve_collisions(system);

  ASSERT_EQ(soa::particle_count(system), 1U);
  EXPECT_EQ(system.mass.front(), 4.0);    // 3 + 1
  EXPECT_EQ(system.vx.front(), 4.0);      // 1 + 3
  EXPECT_EQ(system.vy.front(), -2.0);     // 2 + -4
  EXPECT_EQ(system.radius.front(), 2.0);  // still 2, not 5
  EXPECT_EQ(system.x.front(), 10.0);      // still 10, not 12
  EXPECT_EQ(system.y.front(), 20.0);      // still 20, not 21
}


// ---- remove_abdorbed and resolve_collisions ---

namespace{
    // slow reference version statment: find the 1st overlapping pair in id order, merge it, remove the loser, start again from beginning
    // return false when no pair is left
    bool merge_first_collision(soa::particle_system & system) {
        gsl::index const n = std::ssize(system.mass);
        for (gsl::index i = 0; i < n; ++i) {
            for (gsl::index j = i + 1; j < n; ++j) {
                if (not common::overlaps(gsl::at(system.x, i) - gsl::at(system.x, j), gsl::at(system.y, i) - gsl::at(system.y, j), gsl::at(system.radius, i), gsl::at(system.radius, j))) { continue; }
                bool const i_wins = common::first_absorbs_second({gsl::at(system.mass, i), gsl::at(system.radius, i), gsl::at(system.id, i)},
                                                                 {gsl::at(system.mass, j), gsl::at(system.radius, j), gsl::at(system.id, j)});
                gsl::index const winner = i_wins ? i : j;
                gsl::index const loser = i_wins ? j : i;
                gsl::at(system.mass, winner) += gsl::at(system.mass, loser); // winner gets the loser's mass and velocity
                gsl::at(system.vx, winner) += gsl::at(system.vx, loser);
                gsl::at(system.vy, winner) += gsl::at(system.vy, loser);
                gsl::at(system.mass, loser) = 0.0;
                soa::remove_absorbed(system);  // remove immediately...
                return true;                   // ...and restart from the beginning
            }
        }
        return false;
    }
    // keeps merging until no overlpaping pair is left, word for word to ensure correctness
    void resolve_collisions_slowly(soa::particle_system & system) {
        while (merge_first_collision(system)) {} // real system passed in, system merges when done
    }

    // many random particles packed in so many collisions
    // masses are only 1, 2 or 3, so ties (and the tie-break rules) happen often
    soa::particle_system random_crowded_system(unsigned int seed, int count) {
        std::mt19937 generator{seed}; // fixed seed: the same "random" particles every run
        std::uniform_real_distribution<double> position{5.0, 95.0};
        std::uniform_real_distribution<double> radius{0.5, 3.0};
        std::uniform_real_distribution<double> velocity{-1.0, 1.0};
        std::uniform_int_distribution<int> mass{1, 3};
        soa::particle_system system;
        for (int k = 0; k < count; ++k) {
            soa::particle_values p;
            p.mass   = static_cast<double>(mass(generator));
            p.radius = radius(generator);
            p.x      = position(generator);
            p.y      = position(generator);
            p.vx     = velocity(generator);
            p.vy     = velocity(generator);
            soa::add_particle(system, p);
        }
        return system;
    }

} // namespace

TEST(test_collisions, remove_absorbed_keeps_order_and_ids) {
    soa::particle_system system;
    soa::add_particle(system, make_values(1.0, 1.0, 10.0, 10.0)); // id 0
    soa::add_particle(system, make_values(2.0, 1.0, 20.0, 20.0)); // id 1
    soa::add_particle(system, make_values(3.0, 1.0, 30.0, 30.0)); // id 2
    gsl::at(system.mass, 1) = 0.0;                                // mark id 1 as absorbed

    soa::remove_absorbed(system);

    std::vector<std::size_t> const expected_ids{0, 2};
    EXPECT_EQ(system.id, expected_ids);  // id 1 is gone, the others keep their order
    EXPECT_EQ(system.x.back(), 30.0);    // id 2's values moved down with it
    EXPECT_EQ(system.ay.size(), 2U);     // every vector shrank
    EXPECT_EQ(system.radius.size(), 2U);
}

TEST(test_collisions, resolve_does_nothing_without_collisions) {
    soa::particle_system system;
    soa::add_particle(system, make_values(1.0, 2.0, 10.0, 10.0));
    soa::add_particle(system, make_values(1.0, 2.0, 14.0, 10.0)); // exactly touching: no collision
    soa::resolve_collisions(system);
    EXPECT_EQ(soa::particle_count(system), 2U);
}

TEST(test_collisions, resolve_handles_empty_system) {
    soa::particle_system system;
    soa::resolve_collisions(system); // must not crash
    EXPECT_EQ(soa::particle_count(system), 0U);
}

TEST(test_collisions, resolve_merges_a_chain_in_id_order) {
    // same input as the team's merge_chain functional test
    soa::particle_system system;
    soa::particle_values p0 = make_values(5.0, 1.0, 50.0, 50.0);
    p0.vx = 1.0;
    soa::particle_values p1 = make_values(10.0, 1.5, 52.0, 50.0);
    p1.vy = 1.0;
    soa::particle_values p2 = make_values(3.0, 1.0, 54.0, 50.0);
    p2.vx = 2.0;
    p2.vy = 2.0;
    soa::add_particle(system, p0);                                // id 0
    soa::add_particle(system, p1);                                // id 1
    soa::add_particle(system, p2);                                // id 2
    soa::add_particle(system, make_values(7.0, 1.0, 80.0, 80.0)); // id 3: far away

    soa::resolve_collisions(system);

    std::vector<std::size_t> const expected_ids{1, 3};
    EXPECT_EQ(system.id, expected_ids);
    EXPECT_EQ(system.mass.front(), 18.0); // 5 + 10 + 3
    EXPECT_EQ(system.x.front(), 52.0);    // id 1 kept its own position
    EXPECT_EQ(system.vx.front(), 3.0);    // 1 + 0 + 2
    EXPECT_EQ(system.vy.front(), 3.0);    // 0 + 1 + 2
}

TEST(test_collisions, resolve_continues_after_the_first_particle_is_absorbed) {
    // id 0 is absorbed by id 1; the scan must still check id 1 against id 2
    soa::particle_system system;
    soa::add_particle(system, make_values(1.0, 1.0, 10.0, 10.0)); // id 0: light
    soa::add_particle(system, make_values(5.0, 1.0, 11.0, 10.0)); // id 1: heavy, overlaps id 0
    soa::add_particle(system, make_values(1.0, 1.0, 12.5, 10.0)); // id 2: overlaps id 1 only
    soa::resolve_collisions(system);
    ASSERT_EQ(soa::particle_count(system), 1U);
    EXPECT_EQ(system.id.front(), 1U);
    EXPECT_EQ(system.mass.front(), 7.0);  // 1 + 5 + 1
}

TEST(test_collisions, fast_scan_matches_slow_restart_scan) {
    for (unsigned int seed = 1; seed <= 5; ++seed) {      // five different random inputs
        soa::particle_system fast = random_crowded_system(seed, 200);
        soa::particle_system slow = fast;                   // identical copy

        soa::resolve_collisions(fast);                      // our fast scan
        resolve_collisions_slowly(slow);                    // by-the-book restart scan

        EXPECT_LT(soa::particle_count(fast), 200U);         // collisions really happened
        EXPECT_EQ(fast.id, slow.id);                        // same survivors...
        EXPECT_EQ(fast.mass, slow.mass);                    // ...with exactly the same values
        EXPECT_EQ(fast.vx, slow.vx);
        EXPECT_EQ(fast.vy, slow.vy);
        EXPECT_EQ(fast.x, slow.x);
    }
}