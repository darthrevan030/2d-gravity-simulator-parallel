#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <random>
#include <span>
#include <utility>
#include <vector>

#include "collision_grid.hpp"
#include "collision_rules.hpp"
#include "par_config.hpp"
#include "point.hpp"

namespace {

  struct circle {
    common::point centre;
    double radius;
  };

  [[nodiscard]] std::vector<common::point> centres_of(std::vector<circle> const & circles) {
    std::vector<common::point> out;
    out.reserve(circles.size());
    std::ranges::transform(circles, std::back_inserter(out), &circle::centre);
    return out;
  }

  [[nodiscard]] double max_radius_of(std::vector<circle> const & circles) {
    return std::ranges::max(circles, {}, &circle::radius).radius;
  }

  [[nodiscard]] bool overlap(circle const & a, circle const & b) {
    return std::hypot(a.centre.x - b.centre.x, a.centre.y - b.centre.y) < a.radius + b.radius;
  }

  [[nodiscard]] std::vector<std::pair<std::size_t, std::size_t>> brute_force_pairs(
    std::span<common::point const> centres, std::span<double const> radii) {
  std::vector<std::pair<std::size_t, std::size_t>> expected;
  for (std::size_t i = 0; i < centres.size(); ++i) {
    auto const ci = centres.subspan(i, 1).front();
    double const ri = radii.subspan(i, 1).front();
    for (std::size_t j = i + 1; j < centres.size(); ++j) {
      auto const cj = centres.subspan(j, 1).front();
      double const rj = radii.subspan(j, 1).front();
      if (common::checkcollision(ci, ri, cj, rj)) {
        expected.emplace_back(i, j);
      }
    }
  }
  return expected;
}
}  // namespace

TEST(CollisionGrid, FindsEveryOverlappingLaterParticle) {
  // 2000 circles spread over a 100 x 100 box by fractional parts of irrational steps: fixed, so the
  // test is repeatable, but irregular enough to give many overlaps in different cells
  std::vector<circle> circles;
  circles.reserve(2'000);
  for (int k = 0; k < 2'000; ++k) {
    auto const kd = static_cast<double>(k);
    circles.push_back({
      {std::fmod(kd * 61.803398875, 100.0), std::fmod(kd * 41.421356237, 100.0)},
      0.1 + std::fmod(kd * 0.7320508076, 1.9)
    });
  }
  auto const centres = centres_of(circles);
  common::collision_grid const grid{centres, max_radius_of(circles)};

  std::vector<std::size_t> near;
  std::size_t overlaps = 0;
  for (std::size_t i = 0; i < circles.size(); ++i) {
    grid.later_neighbours(i, near);
    EXPECT_TRUE(std::ranges::is_sorted(near));
    EXPECT_TRUE(std::ranges::all_of(near, [i](std::size_t j) { return j > i; }));
    for (std::size_t j = i + 1; j < circles.size(); ++j) {
      if (not overlap(circles.at(i), circles.at(j))) { continue; }
      ++overlaps;
      EXPECT_TRUE(std::ranges::binary_search(near, j)) << "pair " << i << ", " << j << " missed";
    }
  }
  EXPECT_GT(overlaps, 0U);  // the test only means something if some pairs overlap
}

TEST(CollisionGrid, FarParticlesAreNotCandidates) {
  std::vector<circle> const circles{
    {    {0.0, 0.0}, 1.0},
    {    {1.0, 0.0}, 1.0},
    {{500.0, 500.0}, 1.0}
  };
  auto const centres = centres_of(circles);
  common::collision_grid const grid{centres, max_radius_of(circles)};
  std::vector<std::size_t> near;
  grid.later_neighbours(0, near);
  EXPECT_EQ(near, std::vector<std::size_t>{1});
  grid.later_neighbours(2, near);
  EXPECT_TRUE(near.empty());
}

TEST(CollisionGrid, SingleParticleHasNoCandidates) {
  std::vector<common::point> const centres{
    {10.0, 10.0}
  };
  common::collision_grid const grid{centres, 1.0};
  std::vector<std::size_t> near{7};
  grid.later_neighbours(0, near);
  EXPECT_TRUE(near.empty());
}

TEST(FindOverlappingPairs, EmptyAndSingleParticleReturnEmpty) {
  common::par_config const par{};
  EXPECT_TRUE(common::find_overlapping_pairs({}, {}, par).empty());

  std::vector<common::point> const one_centre{
    {3.0, 4.0}
  };
  std::vector<double> const one_radius{1.5};
  EXPECT_TRUE(common::find_overlapping_pairs(one_centre, one_radius, par).empty());
}

TEST(FindOverlappingPairs, MatchesBruteForceOnSeededSets) {
  common::par_config const par{};
  constexpr int num_seeds = 50;
  constexpr double two_pi = 6.28318530717958647692;
  std::size_t total_pairs_checked = 0;

  for (int seed = 1; seed <= num_seeds; ++seed) {
    std::mt19937_64 rng(static_cast<std::uint64_t>(seed) * 104729ULL);
    std::uniform_int_distribution<std::size_t> n_dist(2, 500);
    std::size_t const n = n_dist(rng);

    double half_box = 250.0;
    if (seed <= 15) {
      half_box = 1.5;
    } else if (seed <= 35) {
      half_box = 20.0;
    }

    std::uniform_real_distribution<double> pos_dist(-half_box, half_box);
    std::uniform_real_distribution<double> rad_dist(0.05, 1.5);

    std::vector<common::point> centres(n);
    std::vector<double> radii(n);
    for (std::size_t i = 0; i < n; ++i) {
      centres.at(i) = common::point{.x = pos_dist(rng), .y = pos_dist(rng)};
      radii.at(i) = rad_dist(rng);
    }

    // Place several pairs just inside and just outside r_i + r_j (touching boundary)
    std::uniform_real_distribution<double> angle_dist(0.0, two_pi);
    std::size_t const touch_count = std::min<std::size_t>(n / 2, 12);
    for (std::size_t k = 0; k + 1 < 2 * touch_count; k += 2) {
      double const theta = angle_dist(rng);
      double const delta = (k % 4 == 0) ? -1e-9 : 1e-9;
      double const dist = radii.at(k) + radii.at(k + 1) + delta;
      centres.at(k + 1).x = centres.at(k).x + dist * std::cos(theta);
      centres.at(k + 1).y = centres.at(k).y + dist * std::sin(theta);
    }

    auto actual = common::find_overlapping_pairs(centres, radii, par);
    auto expected = brute_force_pairs(centres, radii);

    std::ranges::sort(actual);
    std::ranges::sort(expected);

    total_pairs_checked += expected.size();
    EXPECT_EQ(actual, expected) << "Mismatch on seed=" << seed << " (n=" << n << ")";
  }

  EXPECT_GT(total_pairs_checked, 0U);
}
}
