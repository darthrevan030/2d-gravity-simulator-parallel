#include <gtest/gtest.h>

#include <cstddef>
#include <vector>

#include "par_config.hpp"

namespace {

using common::par_config;
using common::partitioner_kind;

TEST(ParConfig, Defaults) {
  par_config const cfg;
  EXPECT_EQ(cfg.threads, 0U);
  EXPECT_EQ(cfg.partitioner, partitioner_kind::auto_);
  EXPECT_EQ(cfg.grain_force, 1U);
  EXPECT_EQ(cfg.grain_move, 1U);
  EXPECT_EQ(cfg.grain_collide, 1U);
}

TEST(ParFor, CoversRangeExactlyOnceForEveryKindAndGrain) {
  std::size_t const n = 100;
  for (auto const kind : {partitioner_kind::simple, partitioner_kind::static_,
                          partitioner_kind::auto_}) {
    for (std::size_t const grain : {std::size_t{1}, std::size_t{7}, n}) {
      std::vector<int> hits(n, 0);
      common::par_for(n, grain, kind, [&](std::size_t begin, std::size_t end) {
        for (std::size_t i = begin; i < end; ++i) { ++hits[i]; }
      });
      for (int const h : hits) { EXPECT_EQ(h, 1); }
    }
  }
}

TEST(ParFor, EmptyRangeVisitsNothing) {
  int visited = 0;
  common::par_for(0, 1, partitioner_kind::auto_, [&](std::size_t begin, std::size_t end) {
    for (std::size_t i = begin; i < end; ++i) { ++visited; }
  });
  EXPECT_EQ(visited, 0);
}

}  // namespace
