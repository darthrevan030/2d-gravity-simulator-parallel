#include <gtest/gtest.h>

#include <cstddef>
#include <span>
#include <utility>
#include <vector>

#include "collision_rules.hpp"

namespace {

  struct body {
    double mass;
    double radius;
    std::size_t id;
    double vx;
    double vy;
  };

  // The simplest storage apply_merges can work on, like a layout's merge view
  struct body_view {
    std::span<body> all;

    [[nodiscard]] body & at(std::size_t k) const { return all.subspan(k, 1).front(); }
    [[nodiscard]] double & mass(std::size_t k) const { return at(k).mass; }
    [[nodiscard]] double & vx(std::size_t k) const { return at(k).vx; }
    [[nodiscard]] double & vy(std::size_t k) const { return at(k).vy; }
    [[nodiscard]] double radius(std::size_t k) const { return at(k).radius; }
    [[nodiscard]] std::size_t id(std::size_t k) const { return at(k).id; }
  };

  using pair_list = std::vector<std::pair<std::size_t, std::size_t>>;

}  // namespace

TEST(CollisionRules, OverlapsWhenCloserThanTheRadii) {
  EXPECT_TRUE(common::overlaps(0.0, 0.0, 1.0, 1.0));  // same centre
  EXPECT_TRUE(common::overlaps(1.0, 1.0, 1.0, 1.0));
  EXPECT_TRUE(common::overlaps(3.0, 4.0, 3.0, 3.0));  // distance 5 < 6
}

TEST(CollisionRules, NoOverlapWhenFartherThanTheRadii) {
  EXPECT_FALSE(common::overlaps(3.0, 4.0, 1.0, 1.0));
  EXPECT_FALSE(common::overlaps(-30.0, 40.0, 10.0, 10.0));
}

TEST(CollisionRules, ExactTouchIsNotAnOverlap) {
  EXPECT_FALSE(common::overlaps(3.0, 4.0, 2.0, 3.0));  // distance 5 == 2 + 3
  EXPECT_FALSE(common::overlaps(0.0, 2.0, 1.0, 1.0));
}

TEST(CollisionRules, OverlapsIsSymmetric) {
  // Swapping the particles flips the sign of (dx, dy) and swaps the radii
  EXPECT_EQ(common::overlaps(3.0, 4.0, 3.0, 3.0), common::overlaps(-3.0, -4.0, 3.0, 3.0));
  EXPECT_EQ(common::overlaps(3.0, 4.0, 2.0, 3.0), common::overlaps(-3.0, -4.0, 3.0, 2.0));
  EXPECT_EQ(common::overlaps(1.0, -2.0, 0.5, 2.0), common::overlaps(-1.0, 2.0, 2.0, 0.5));
}

TEST(CollisionRules, FirstAbsorbsSecondMassPriority) {
  // Larger mass wins even with smaller radius and higher ID
  EXPECT_TRUE(common::first_absorbs_second({10.0, 1.0, 99}, {5.0, 50.0, 0}));
  EXPECT_FALSE(common::first_absorbs_second({5.0, 50.0, 0}, {10.0, 1.0, 99}));
}

TEST(CollisionRules, FirstAbsorbsSecondRadiusTieBreaker) {
  // Equal mass -> larger radius wins even with higher ID
  EXPECT_TRUE(common::first_absorbs_second({10.0, 4.0, 99}, {10.0, 2.0, 0}));
  EXPECT_FALSE(common::first_absorbs_second({10.0, 2.0, 0}, {10.0, 4.0, 99}));
}

TEST(CollisionRules, FirstAbsorbsSecondIdTieBreaker) {
  // Equal mass and equal radius -> lower ID wins
  EXPECT_TRUE(common::first_absorbs_second({10.0, 2.0, 1}, {10.0, 2.0, 2}));
  EXPECT_FALSE(common::first_absorbs_second({10.0, 2.0, 2}, {10.0, 2.0, 1}));

  // Identical ID (self-comparison edge case) -> returns false
  EXPECT_FALSE(common::first_absorbs_second({10.0, 2.0, 5}, {10.0, 2.0, 5}));
}

TEST(CollisionRules, FirstAbsorbsSecondIsSymmetric) {
  // For two different particles exactly one of them wins, at every tie-break level
  EXPECT_NE(common::first_absorbs_second({10.0, 1.0, 9}, {5.0, 2.0, 0}),
            common::first_absorbs_second({5.0, 2.0, 0}, {10.0, 1.0, 9}));
  EXPECT_NE(common::first_absorbs_second({10.0, 4.0, 9}, {10.0, 2.0, 0}),
            common::first_absorbs_second({10.0, 2.0, 0}, {10.0, 4.0, 9}));
  EXPECT_NE(common::first_absorbs_second({10.0, 2.0, 1}, {10.0, 2.0, 2}),
            common::first_absorbs_second({10.0, 2.0, 2}, {10.0, 2.0, 1}));
}

TEST(CollisionRules, MergeInto) {
  std::vector<body> bodies{
    {12.5, 1.0, 0,  3.0, -2.5},
    { 7.5, 4.0, 1, -1.5,  4.0}
  };

  common::merge_into(body_view{bodies}, 0, 1);

  EXPECT_DOUBLE_EQ(bodies.at(0).mass, 20.0);
  EXPECT_DOUBLE_EQ(bodies.at(0).vx, 1.5);
  EXPECT_DOUBLE_EQ(bodies.at(0).vy, 1.5);
  EXPECT_DOUBLE_EQ(bodies.at(0).radius, 1.0);  // the winner keeps its own radius
  EXPECT_DOUBLE_EQ(bodies.at(1).mass, 7.5);    // the loser is left as it is
}

TEST(CollisionRules, IsAbsorbed) {
  EXPECT_TRUE(common::is_absorbed(0.0));
  EXPECT_TRUE(common::is_absorbed(-1.0));
  EXPECT_FALSE(common::is_absorbed(1e-300));
}

TEST(ApplyMerges, EmptyPairListChangesNothing) {
  std::vector<body> bodies{
    {1.0, 1.0, 0, 1.0, 0.0},
    {2.0, 1.0, 1, 0.0, 1.0}
  };
  common::apply_merges(pair_list{}, body_view{bodies});
  EXPECT_DOUBLE_EQ(bodies.at(0).mass, 1.0);
  EXPECT_DOUBLE_EQ(bodies.at(1).mass, 2.0);
}

TEST(ApplyMerges, WinnerAbsorbsAndLoserIsMarkedAbsorbed) {
  std::vector<body> bodies{
    {1.0, 5.0, 0, 1.0,  2.0},
    {3.0, 1.0, 1, 3.0, -4.0}
  };
  common::apply_merges(pair_list{{0, 1}}, body_view{bodies});
  EXPECT_TRUE(common::is_absorbed(bodies.at(0).mass));  // lighter particle 0 lost
  EXPECT_DOUBLE_EQ(bodies.at(1).mass, 4.0);
  EXPECT_DOUBLE_EQ(bodies.at(1).radius, 1.0);  // the winner keeps its own radius
  EXPECT_DOUBLE_EQ(bodies.at(1).vx, 4.0);
  EXPECT_DOUBLE_EQ(bodies.at(1).vy, -2.0);
}

TEST(ApplyMerges, SkipsPairsWithAnAbsorbedParticle) {
  // 1 absorbs 0; (0, 2) is then skipped, so 2 is absorbed by 1 instead
  std::vector<body> bodies{
    {1.0, 1.0, 0, 0.0, 0.0},
    {5.0, 1.0, 1, 0.0, 0.0},
    {2.0, 1.0, 2, 0.0, 0.0}
  };
  common::apply_merges(pair_list{{0, 1}, {0, 2}, {1, 2}}, body_view{bodies});
  EXPECT_TRUE(common::is_absorbed(bodies.at(0).mass));
  EXPECT_DOUBLE_EQ(bodies.at(1).mass, 8.0);
  EXPECT_TRUE(common::is_absorbed(bodies.at(2).mass));
}

TEST(ApplyMerges, FullTiesAreMergedInPairOrderByLowerId) {
  // three identical particles: 0 absorbs 1, then 0 absorbs 2, and (1, 2) is skipped
  std::vector<body> bodies{
    {2.0, 1.0, 0, 1.0, 0.0},
    {2.0, 1.0, 1, 0.0, 1.0},
    {2.0, 1.0, 2, 1.0, 1.0}
  };
  common::apply_merges(pair_list{{0, 1}, {0, 2}, {1, 2}}, body_view{bodies});
  EXPECT_DOUBLE_EQ(bodies.at(0).mass, 6.0);
  EXPECT_DOUBLE_EQ(bodies.at(0).vx, 2.0);
  EXPECT_DOUBLE_EQ(bodies.at(0).vy, 2.0);
  EXPECT_TRUE(common::is_absorbed(bodies.at(1).mass));
  EXPECT_TRUE(common::is_absorbed(bodies.at(2).mass));
}
