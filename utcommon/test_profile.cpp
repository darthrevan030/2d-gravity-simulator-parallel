#include <gtest/gtest.h>

#include <chrono>
#include <sstream>

#include "profile.hpp"

using common::profile::phase;
using common::profile::totals;

TEST(ProfileTotals, PrintsNothingWhenNothingRan) {
  totals const t;
  std::ostringstream out;
  t.print(out);
  EXPECT_TRUE(out.str().empty());
}

TEST(ProfileTotals, AddsTimeAndCallsPerPhase) {
  totals t;
  t.add(phase::gravity, std::chrono::milliseconds{1500});
  t.add(phase::gravity, std::chrono::milliseconds{500});
  t.add(phase::merge, std::chrono::microseconds{250});
  std::ostringstream out;
  t.print(out);
  EXPECT_EQ(out.str(), "profile gravity 2.000000 2\nprofile merge 0.000250 1\n");
}

TEST(ProfileTotals, PrintsEveryPhaseInOrder) {
  totals t;
  for (auto const which : {phase::compaction, phase::merge, phase::detection, phase::grid,
                           phase::move, phase::gravity}) {
    t.add(which, std::chrono::seconds{1});
  }
  std::ostringstream out;
  t.print(out);
  EXPECT_EQ(out.str(),
            "profile gravity 1.000000 1\n"
            "profile move 1.000000 1\n"
            "profile grid 1.000000 1\n"
            "profile detection 1.000000 1\n"
            "profile merge 1.000000 1\n"
            "profile compaction 1.000000 1\n");
}

TEST(ProfileScopedTimer, CountsOnlyWhenProfilingIsOn) {
  auto const before = [] {
    std::ostringstream out;
    common::profile::run_totals().print(out);
    return out.str();
  }();
  { common::profile::scoped_timer const timer{phase::detection}; }
  std::ostringstream after;
  common::profile::run_totals().print(after);
  if constexpr (common::profile::enabled) {
    EXPECT_NE(after.str(), before);
  } else {
    EXPECT_EQ(after.str(), before);
    EXPECT_TRUE(after.str().empty());
  }
}
