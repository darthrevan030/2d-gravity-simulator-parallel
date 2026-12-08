#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <string>
#include <vector>

#include "particle_system.hpp"
#include "par_config.hpp" // common::par_config, partitioner_kind, limit_threads (cap the number of threads)
#include "reference_sim.hpp"
#include "scenarios.hpp"
#include "simulation.hpp" // common::run_settings, run_steps: the step loop shared with AOS

namespace {

  // Relative tolerance: both sides do the same maths in a different order, so results agree to
  // rounding error, not bit for bit.
  void expect_close(double actual, double expected) {
    double const tol = 1e-9 * std::max({1.0, std::abs(actual), std::abs(expected)});
    EXPECT_NEAR(actual, expected, tol);
  }

  [[nodiscard]] soa::particle_system to_soa(std::vector<reference::body> const & bodies) {
    soa::particle_system system;
    for (auto const & b : bodies) {
      soa::add_particle(system, soa::particle_values{b.mass, b.radius, b.x, b.y, b.vx, b.vy});
    }
    return system;
  }

  // Runs both implementations on the same scenario and compares every particle.
  // Returns the number of survivors so callers can check collisions really happened.
  // par: the parallel settings for the soa side; defaults (TBB thread count, auto partitioner, grain 1) if left out
  std::size_t run_and_compare(testutil::scenario const & s, common::par_config const & par = common::par_config{}) {
    auto const expected = reference::simulate(s.bodies, {s.iterations, s.dt, s.width, s.height});

    auto const thread_cap = common::limit_threads(par); // TBB uses at most par.threads threads until this function ends
    soa::particle_system system = to_soa(s.bodies);
    soa::resolve_collisions(system, par);  // main() merges initial overlaps once before the first step
    common::run_steps(system, common::run_settings{s.iterations, s.dt, {s.width, s.height}, par});

    EXPECT_EQ(soa::particle_count(system), expected.size());
    if (soa::particle_count(system) != expected.size()) { return soa::particle_count(system); }

    for (std::size_t i = 0; i < expected.size(); ++i) {
      SCOPED_TRACE("particle " + std::to_string(i));
      expect_close(system.mass.at(i), expected.at(i).mass);
      expect_close(system.radius.at(i), expected.at(i).radius);
      expect_close(system.x.at(i), expected.at(i).x);
      expect_close(system.y.at(i), expected.at(i).y);
      expect_close(system.vx.at(i), expected.at(i).vx);
      expect_close(system.vy.at(i), expected.at(i).vy);
    }
    return soa::particle_count(system);
  }

  // runs one scenario with the given parallel settings and returns the particles left at the end
  [[nodiscard]] soa::particle_system run_with(testutil::scenario const & s, common::par_config const & par) {
    auto const thread_cap = common::limit_threads(par); // TBB uses at most par.threads threads until this function ends
    soa::particle_system system = to_soa(s.bodies); // same starting particles every time
    soa::resolve_collisions(system); // merge overlaps before the first step, like main() does
    common::run_steps(system, common::run_settings{s.iterations, s.dt, {s.width, s.height}, par}); // run with these settings (shared step loop)
    return system; // the final particles
  }

  // checks that two runs ended with exactly the same particles (every value, bit for bit)
  void expect_identical(soa::particle_system const & a, soa::particle_system const & b) {
    EXPECT_EQ(a.id, b.id);         // same particles survived
    EXPECT_EQ(a.mass, b.mass);     // whole vectors compared at once, exactly
    EXPECT_EQ(a.radius, b.radius);
    EXPECT_EQ(a.x, b.x);
    EXPECT_EQ(a.y, b.y);
    EXPECT_EQ(a.vx, b.vx);
    EXPECT_EQ(a.vy, b.vy);
  }

}  // namespace

TEST(test_equivalence, single_particle) {
  for (unsigned seed = 1; seed <= 10; ++seed) {
    SCOPED_TRACE("seed " + std::to_string(seed));
    run_and_compare(testutil::make_scenario(seed, 1, 1000.0, 100));
  }
}

TEST(test_equivalence, two_particles) {
  for (unsigned seed = 1; seed <= 20; ++seed) {
    SCOPED_TRACE("seed " + std::to_string(seed));
    run_and_compare(testutil::make_scenario(seed, 2, 500.0, 100));
  }
}

TEST(test_equivalence, sparse_world_few_collisions) {
  for (unsigned seed = 1; seed <= 20; ++seed) {
    SCOPED_TRACE("seed " + std::to_string(seed));
    run_and_compare(testutil::make_scenario(seed, 20, 5000.0, 100));
  }
}

TEST(test_equivalence, dense_world_many_collisions) {
  std::size_t total_merged = 0;
  for (unsigned seed = 1; seed <= 20; ++seed) {
    SCOPED_TRACE("seed " + std::to_string(seed));
    auto const s = testutil::make_scenario(seed, 30, 100.0, 50);
    total_merged += s.bodies.size() - run_and_compare(s);
  }
  // the scenario is only a useful test if merges actually happen
  EXPECT_GT(total_merged, 0U);
}

TEST(test_equivalence, many_particles_long_run) {
  for (unsigned seed = 1; seed <= 3; ++seed) {
    SCOPED_TRACE("seed " + std::to_string(seed));
    run_and_compare(testutil::make_scenario(seed, 100, 2000.0, 200));
  }
}

TEST(test_equivalence, overlapping_at_start) {
  // tiny world: most particles overlap before the first step
  for (unsigned seed = 1; seed <= 10; ++seed) {
    SCOPED_TRACE("seed " + std::to_string(seed));
    auto const s = testutil::make_scenario(seed, 15, 30.0, 20);
    EXPECT_LT(run_and_compare(s), s.bodies.size());
  }
}

TEST(test_equivalence, zero_iterations_only_merges_initial_overlaps) {
  for (unsigned seed = 1; seed <= 10; ++seed) {
    SCOPED_TRACE("seed " + std::to_string(seed));
    run_and_compare(testutil::make_scenario(seed, 15, 30.0, 0));
  }
}

TEST(test_equivalence, small_and_large_time_steps) {
  for (double const dt : {0.001, 0.1, 1.0}) {
    SCOPED_TRACE("dt " + std::to_string(dt));
    auto s = testutil::make_scenario(7, 10, 500.0, 50);
    s.dt = dt;
    run_and_compare(s);
  }
}

// D5: the parallel code gives exactly the same answer on 1 thread and on 8 threads,
// for every partitioner and for the smallest (1) and the largest (n) grain size
TEST(test_equivalence, same_result_on_1_and_8_threads) {
  using common::partitioner_kind; // lets us write partitioner_kind::simple instead of common::partitioner_kind::simple
  std::vector<testutil::scenario> const scenarios{
      testutil::make_scenario(3, 100, 2000.0, 100), // 100 particles, roomy world: mostly gravity
      testutil::make_scenario(5, 30, 100.0, 50),    // 30 particles, tiny world: many collisions
  };
  for (auto const & s : scenarios) { // each scenario
    std::size_t const n = s.bodies.size(); // number of particles = the largest useful grain
    for (partitioner_kind const kind : {partitioner_kind::simple, partitioner_kind::static_, partitioner_kind::auto_}) { // each partitioner
      for (std::size_t const grain : {std::size_t{1}, n}) { // smallest and largest grain
        SCOPED_TRACE("partitioner " + std::to_string(static_cast<int>(kind)) + ", grain " + std::to_string(grain)); // printed if a check fails
        common::par_config const one{1, kind, grain, grain, grain};   // 1 thread
        common::par_config const eight{8, kind, grain, grain, grain}; // 8 threads, same partitioner and grain
        expect_identical(run_with(s, one), run_with(s, eight)); // 1 thread vs 8 threads: must be exactly equal
      }
    }
  }
}

// B4/D5: the parallel runs also match the sequential reference (a plain full n^2 sum in index order,
// like Project 1's physics), not just each other, for every partitioner, 1 and 8 threads, grain 1 and n
TEST(test_equivalence, matches_reference_on_1_and_8_threads_for_every_partitioner) {
  using common::partitioner_kind;
  std::vector<testutil::scenario> const scenarios{
      testutil::make_scenario(3, 100, 2000.0, 100), // 100 particles, roomy world: mostly gravity
      testutil::make_scenario(5, 30, 100.0, 50),    // 30 particles, tiny world: many collisions
      testutil::make_scenario(2, 15, 30.0, 20),     // most particles overlap before the first step
  };
  for (auto const & s : scenarios) { // each scenario
    std::size_t const n = s.bodies.size(); // number of particles = the largest useful grain
    for (std::size_t const threads : {std::size_t{1}, std::size_t{8}}) {
      for (partitioner_kind const kind : {partitioner_kind::simple, partitioner_kind::static_, partitioner_kind::auto_}) { // each partitioner
        for (std::size_t const grain : {std::size_t{1}, n}) { // smallest and largest grain
          SCOPED_TRACE(std::to_string(threads) + " threads, partitioner " + std::to_string(static_cast<int>(kind)) + ", grain " + std::to_string(grain)); // printed if a check fails
          run_and_compare(s, common::par_config{threads, kind, grain, grain, grain});
        }
      }
    }
  }
}
