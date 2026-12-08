#include <gtest/gtest.h>

#include "collision_rules.hpp"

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
  EXPECT_TRUE(common::first_absorbs_second(10.0, 1.0, 99, 5.0, 50.0, 0));
  EXPECT_FALSE(common::first_absorbs_second(5.0, 50.0, 0, 10.0, 1.0, 99));
}

TEST(CollisionRules, FirstAbsorbsSecondRadiusTieBreaker) {
  // Equal mass -> larger radius wins even with higher ID
  EXPECT_TRUE(common::first_absorbs_second(10.0, 4.0, 99, 10.0, 2.0, 0));
  EXPECT_FALSE(common::first_absorbs_second(10.0, 2.0, 0, 10.0, 4.0, 99));
}

TEST(CollisionRules, FirstAbsorbsSecondIdTieBreaker) {
  // Equal mass and equal radius -> lower ID wins
  EXPECT_TRUE(common::first_absorbs_second(10.0, 2.0, 1, 10.0, 2.0, 2));
  EXPECT_FALSE(common::first_absorbs_second(10.0, 2.0, 2, 10.0, 2.0, 1));

  // Identical ID (self-comparison edge case) -> returns false
  EXPECT_FALSE(common::first_absorbs_second(10.0, 2.0, 5, 10.0, 2.0, 5));
}

TEST(CollisionRules, FirstAbsorbsSecondIsSymmetric) {
  // For two different particles exactly one of them wins, at every tie-break level
  EXPECT_NE(common::first_absorbs_second(10.0, 1.0, 9, 5.0, 2.0, 0),
            common::first_absorbs_second(5.0, 2.0, 0, 10.0, 1.0, 9));
  EXPECT_NE(common::first_absorbs_second(10.0, 4.0, 9, 10.0, 2.0, 0),
            common::first_absorbs_second(10.0, 2.0, 0, 10.0, 4.0, 9));
  EXPECT_NE(common::first_absorbs_second(10.0, 2.0, 1, 10.0, 2.0, 2),
            common::first_absorbs_second(10.0, 2.0, 2, 10.0, 2.0, 1));
}

TEST(CollisionRules, MergeInto) {
  double mass_dst = 12.5;
  double vx_dst   = 3.0;
  double vy_dst   = -2.5;

  common::merge_into(mass_dst, vx_dst, vy_dst, 7.5, -1.5, 4.0);

  EXPECT_DOUBLE_EQ(mass_dst, 20.0);
  EXPECT_DOUBLE_EQ(vx_dst, 1.5);
  EXPECT_DOUBLE_EQ(vy_dst, 1.5);
}
