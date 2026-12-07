#include <gtest/gtest.h>

#include "collision_rules.hpp"
#include "point.hpp"
TEST(CollisionRules, CollsionDetection) {
  common::point  const p1{0.0, 0.0};
  common::point const  p2{1.0, 1.0};
  double const r1 = 1.0;
  double const r2 = 1.0;

  EXPECT_TRUE(common::checkcollision(p1, r1, p2, r2));

}
TEST(CollisionRules, NoCollisionDetection) {
  common::point const p1{0.0, 0.0};
  common::point const p2{3.0, 4.0};
  double const r1 = 1.0;
  double const r2 = 1.0;

  EXPECT_FALSE(common::checkcollision(p1, r1, p2, r2));

}
TEST(CollisionRules, MergeParticles) {
  common::particle_record  absorber{0,2.0, 1.0, {0.0, 0.0}, {1.0, 1.0}};
  common::particle_record  const absorbed{1,3.0, 2.0, {1.0, 1.0}, {2.0, 2.0}};

  common::merge_particles( absorber, absorbed);

  EXPECT_DOUBLE_EQ(absorber.mass, 5.0);
  EXPECT_DOUBLE_EQ(absorber.radius, 1.0);  
  EXPECT_DOUBLE_EQ(absorber.pos.getx(), 0.0);
  EXPECT_DOUBLE_EQ(absorber.pos.gety(), 0.0);
  EXPECT_DOUBLE_EQ(absorber.vel.getx(), 3.0);
  EXPECT_DOUBLE_EQ(absorber.vel.gety(), 3.0);
}
TEST(CollisionRules, TestOverlaps){
  
  EXPECT_TRUE(common::overlap(0.0,0.0,1.0,1.0));
  EXPECT_FALSE(common::overlap(3.0,4.0,1.0,1.0));
  EXPECT_FALSE(common::overlap(3.0,4.0,2.0,3.0));
    EXPECT_TRUE(common::overlap(3.0,4.0,3.0,3.0));

}
TEST(CollisionRules, CheckCollisionWrapper) {
  common::point const p1{1.0, 2.0};
  common::point const p2{4.0, 6.0};  // distance = 5.0

  EXPECT_TRUE(common::checkcollision(p1, 3.0, p2, 3.0));
  EXPECT_FALSE(common::checkcollision(p1, 2.0, p2, 3.0));  // exact touch
  EXPECT_FALSE(common::checkcollision(p1, 1.0, p2, 1.0));
}

TEST(CollisionRules, FirstAbsorbsSecondMassPriority) {
  // Larger mass wins even with smaller radius and higher ID
  EXPECT_TRUE(common::first_absorbs_second_c(10.0, 1.0, 99, 5.0, 50.0, 0));
  EXPECT_FALSE(common::first_absorbs_second_c(5.0, 50.0, 0, 10.0, 1.0, 99));
}

TEST(CollisionRules, FirstAbsorbsSecondRadiusTieBreaker) {
  // Equal mass -> larger radius wins even with higher ID
  EXPECT_TRUE(common::first_absorbs_second_c(10.0, 4.0, 99, 10.0, 2.0, 0));
  EXPECT_FALSE(common::first_absorbs_second_c(10.0, 2.0, 0, 10.0, 4.0, 99));
}

TEST(CollisionRules, FirstAbsorbsSecondIdTieBreaker) {
  // Equal mass and equal radius -> lower ID wins
  EXPECT_TRUE(common::first_absorbs_second_c(10.0, 2.0, 1, 10.0, 2.0, 2));
  EXPECT_FALSE(common::first_absorbs_second_c(10.0, 2.0, 2, 10.0, 2.0, 1));

  // Identical ID (self-comparison edge case) -> returns false
  EXPECT_FALSE(common::first_absorbs_second_c(10.0, 2.0, 5, 10.0, 2.0, 5));
}

TEST(CollisionRules, MergeInto) {
  double mass_dst = 12.5;
  double vx_dst   = 3.0;
  double vy_dst   = -2.5;

  common::merge_into_c(mass_dst, vx_dst, vy_dst, 7.5, -1.5, 4.0);

  EXPECT_DOUBLE_EQ(mass_dst, 20.0);
  EXPECT_DOUBLE_EQ(vx_dst, 1.3125);
  EXPECT_DOUBLE_EQ(vy_dst, -0.0625);
}
