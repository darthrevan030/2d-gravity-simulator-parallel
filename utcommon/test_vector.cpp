#include "vector.hpp"

#include <gtest/gtest.h>

TEST(test_vector, default_constructor) {
  common::vec2d const v;
  EXPECT_EQ(v.getx(), 0.0);
  EXPECT_EQ(v.gety(), 0.0);
}

TEST(test_vector, value_constructor) {
  common::vec2d const v{1.5, -2.5};
  EXPECT_EQ(v.getx(), 1.5);
  EXPECT_EQ(v.gety(), -2.5);
}

TEST(test_vector, setters_chain) {
  common::vec2d v;
  const common::vec2d & ref = v.setx(3.0).sety(4.0);
  EXPECT_EQ(&ref, &v);
  EXPECT_EQ(v.getx(), 3.0);
  EXPECT_EQ(v.gety(), 4.0);
}
