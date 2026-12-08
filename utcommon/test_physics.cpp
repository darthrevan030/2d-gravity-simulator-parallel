#include <gtest/gtest.h>

#include "constants.hpp"
#include "physics.hpp"

namespace {

  constexpr double limit  = 100.0;
  constexpr double radius = 1.0;

  struct axis {
    double pos;
    double vel;
  };

  [[nodiscard]] axis rebound(axis a) {
    common::rebound_axis(a.pos, a.vel, radius, limit);
    return a;
  }

}  // namespace

TEST(PairForce, KnownValue) {
  auto const [fx, fy]     = common::pair_force(3.0, 4.0, 1.0, 1.0);
  double const expected_x = common::constants::G * 0.024;
  double const expected_y = common::constants::G * 0.032;
  EXPECT_NEAR(fx, expected_x, 1e-12 * expected_x);
  EXPECT_NEAR(fy, expected_y, 1e-12 * expected_y);
}

TEST(PairForce, IsOppositeWhenSwapped) {
  auto const f12 = common::pair_force(6.0, -5.0, 2.0, 5.0);
  auto const f21 = common::pair_force(-6.0, 5.0, 5.0, 2.0);
  EXPECT_DOUBLE_EQ(f12.fx, -f21.fx);
  EXPECT_DOUBLE_EQ(f12.fy, -f21.fy);
}

TEST(PairForce, IsZeroForCoincidentParticles) {
  auto const [fx, fy] = common::pair_force(0.0, 0.0, 1.0, 1.0);
  EXPECT_EQ(fx, 0.0);  // guarded, not 0/0
  EXPECT_EQ(fy, 0.0);
}

TEST(PairForce, JustAboveEpsilonIsNotZeroed) {
  auto const [fx, fy]     = common::pair_force(1e-6, 0.0, 1.0, 1.0);  // above EPSILON (1e-9)
  double const expected_x = common::constants::G * 1e12;               // G * m1 * m2 / d^2
  EXPECT_NEAR(fx, expected_x, 1e-9 * expected_x);
  EXPECT_DOUBLE_EQ(fy, 0.0);
}

TEST(KickDrift, UsesTheNewVelocityForThePosition) {
  double pos = 2.0;
  double vel = 3.0;
  common::kick_drift(pos, vel, 4.0, 1.0);
  EXPECT_DOUBLE_EQ(vel, 7.0);  // 3 + 4 * 1
  EXPECT_DOUBLE_EQ(pos, 9.0);  // 2 + 7 * 1
}

TEST(KickDrift, ScalesWithTheTimeStep) {
  double pos = 0.0;
  double vel = 1.0;
  common::kick_drift(pos, vel, 0.5, 2.0);
  EXPECT_DOUBLE_EQ(vel, 2.0);  // 1 + 0.5 * 2
  EXPECT_DOUBLE_EQ(pos, 4.0);  // 0 + 2 * 2
}

TEST(ReboundAxis, InsideChangesNothing) {
  auto const a = rebound({50.0, -4.0});
  EXPECT_DOUBLE_EQ(a.pos, 50.0);
  EXPECT_DOUBLE_EQ(a.vel, -4.0);
}

TEST(ReboundAxis, LowWallClampsAndReverses) {
  auto const a = rebound({0.5, -2.0});
  EXPECT_DOUBLE_EQ(a.pos, 1.0);  // radius
  EXPECT_DOUBLE_EQ(a.vel, 2.0);
}

TEST(ReboundAxis, HighWallClampsAndReverses) {
  auto const a = rebound({99.5, 5.0});
  EXPECT_DOUBLE_EQ(a.pos, 99.0);  // limit - radius
  EXPECT_DOUBLE_EQ(a.vel, -5.0);
}

TEST(ReboundAxis, ExactlyTouchingCountsAsAWall) {
  auto const low  = rebound({1.0, -3.0});
  auto const high = rebound({99.0, 3.0});
  EXPECT_DOUBLE_EQ(low.vel, 3.0);
  EXPECT_DOUBLE_EQ(high.vel, -3.0);
}

// Past a wall but already moving back into the box: clamp the position, keep the velocity.
TEST(ReboundAxis, LowWallMovingAwayKeepsVelocity) {
  auto const a = rebound({0.5, 2.0});
  EXPECT_DOUBLE_EQ(a.pos, 1.0);
  EXPECT_DOUBLE_EQ(a.vel, 2.0);
}

TEST(ReboundAxis, HighWallMovingAwayKeepsVelocity) {
  auto const a = rebound({99.5, -3.0});
  EXPECT_DOUBLE_EQ(a.pos, 99.0);
  EXPECT_DOUBLE_EQ(a.vel, -3.0);
}
