#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <vector>
#include <algorithm>
#include <string>

#include "par_config.hpp"
#include "particle_system.hpp"
#include "reference_sim.hpp"
#include "scenarios.hpp"
#include "simulation.hpp"
#include "test_helpers.hpp"

namespace {

  // Relative tolerance: both sides do the same maths in a different order, so results agree to
  // rounding error, not bit for bit.
  void expect_close(double actual, double expected) {
    double const tol = 1e-9 * std::max({1.0, std::abs(actual), std::abs(expected)});
    EXPECT_NEAR(actual, expected, tol);
  }

    [[nodiscard]] std::vector<aos::particle> to_aos(std::vector<reference::body> const & bodies) {
    std::vector<aos::particle> out;
    out.reserve(bodies.size());
    for (auto const & b : bodies) {
      out.push_back(aos::particle{out.size(), b.mass, b.radius, common::point{b.x, b.y},
                                  common::vec2d{b.vx, b.vy}});
    }
    return out;
  }

  // Runs both implementations on the same scenario and compares every particle.
  // Returns the number of survivors so callers can check collisions really happened.
  // `par` is used for the aos side only; the defaults if left out.
  std::size_t run_and_compare(testutil::scenario const & s,
                              common::par_config const & par = common::par_config{}) {
    auto const expected = reference::simulate(s.bodies, {s.iterations, s.dt, s.width, s.height});

    auto const thread_cap = common::limit_threads(par);  // at most par.threads until we return
    auto system           = test::make_system(to_aos(s.bodies), par);
    common::run_steps(system, common::run_settings{s.iterations, s.dt, {s.width, s.height}, par});
    auto const & actual = system.particles();

    EXPECT_EQ(actual.size(), expected.size());
    if (actual.size() != expected.size()) { return actual.size(); }

    for (std::size_t i = 0; i < expected.size(); ++i) {
      SCOPED_TRACE("particle " + std::to_string(i));
      expect_close(actual.at(i).mass, expected.at(i).mass);
      expect_close(actual.at(i).radius, expected.at(i).radius);
      expect_close(actual.at(i).pos.x, expected.at(i).x);
      expect_close(actual.at(i).pos.y, expected.at(i).y);
      expect_close(actual.at(i).vel.x, expected.at(i).vx);
      expect_close(actual.at(i).vel.y, expected.at(i).vy);
    }
    return actual.size();
  }
  [[nodiscard]] std::vector<aos::particle> run_with(testutil::scenario const & s, common::par_config const & par) {
    auto const thread_cap = common::limit_threads(par);  // at most par.threads until we return
    auto system           = test::make_system(to_aos(s.bodies), par);
    common::run_steps(system, common::run_settings{s.iterations, s.dt, {s.width, s.height}, par});
    return system.particles();
  }

  // Every value of every particle exactly equal (not just close).
  void expect_identical(std::vector<aos::particle> const & a, std::vector<aos::particle> const & b) {
    ASSERT_EQ(a.size(), b.size());
    for (std::size_t i = 0; i < a.size(); ++i) {
      SCOPED_TRACE("particle " + std::to_string(i));
      EXPECT_EQ(a.at(i).id, b.at(i).id);
      EXPECT_EQ(a.at(i).mass, b.at(i).mass);
      EXPECT_EQ(a.at(i).radius, b.at(i).radius);
      EXPECT_EQ(a.at(i).pos.x, b.at(i).pos.x);
      EXPECT_EQ(a.at(i).pos.y, b.at(i).pos.y);
      EXPECT_EQ(a.at(i).vel.x, b.at(i).vel.x);
      EXPECT_EQ(a.at(i).vel.y, b.at(i).vel.y);
    }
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

// the parallel code gives the same result on 1 and on 8 threads, for every
// partitioner and for the smallest (1) and largest (n) grain size.
TEST(test_equivalence, same_result_on_1_and_8_threads) {
  using common::partitioner_kind;
  std::vector<testutil::scenario> const scenarios{
      testutil::make_scenario(3, 100, 2000.0, 100),  // roomy world: mostly gravity
      testutil::make_scenario(5, 30, 100.0, 50),     // tiny world: many collisions
  };
  for (auto const & s : scenarios) {
    std::size_t const n = s.bodies.size();
    for (partitioner_kind const kind :
         {partitioner_kind::simple, partitioner_kind::static_, partitioner_kind::auto_}) {
      for (std::size_t const grain : {std::size_t{1}, n}) {
        SCOPED_TRACE("partitioner " + std::to_string(static_cast<int>(kind)) + ", grain " +
                     std::to_string(grain));
        auto const one   = run_with(s, common::par_config{1, kind, grain, grain, grain});
        auto const eight = run_with(s, common::par_config{8, kind, grain, grain, grain});
        expect_identical(one, eight);
      }
    }
  }
}

// The parallel runs also match the sequential reference (a plain full n^2 sum in index order, like
// Project 1's physics), not just each other: every partitioner, 1 and 8 threads, grain 1 and n.
TEST(test_equivalence, matches_reference_on_1_and_8_threads_for_every_partitioner) {
  using common::partitioner_kind;
  std::vector<testutil::scenario> const scenarios{
      testutil::make_scenario(3, 100, 2000.0, 100),  // roomy world: mostly gravity
      testutil::make_scenario(5, 30, 100.0, 50),     // tiny world: many collisions
      testutil::make_scenario(2, 15, 30.0, 20),      // most particles overlap at the start
  };
  for (auto const & s : scenarios) {
    std::size_t const n = s.bodies.size();
    for (std::size_t const threads : {std::size_t{1}, std::size_t{8}}) {
      for (partitioner_kind const kind :
           {partitioner_kind::simple, partitioner_kind::static_, partitioner_kind::auto_}) {
        for (std::size_t const grain : {std::size_t{1}, n}) {
          SCOPED_TRACE(std::to_string(threads) + " threads, partitioner " +
                       std::to_string(static_cast<int>(kind)) + ", grain " +
                       std::to_string(grain));
          run_and_compare(s, common::par_config{threads, kind, grain, grain, grain});
        }
      }
    }
  }
}
