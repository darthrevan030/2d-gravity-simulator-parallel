#include <gtest/gtest.h>

#include <oneapi/tbb/global_control.h>

#include <atomic>
#include <cstddef>
#include <vector>

#include "par_config.hpp"

namespace {

using common::par_config;
using common::partitioner_kind;

constexpr partitioner_kind all_kinds[] = {partitioner_kind::simple, partitioner_kind::static_,
                                          partitioner_kind::auto_};

TEST(ParConfig, Defaults) {
  par_config const cfg;
  EXPECT_EQ(cfg.threads, 0U);
  EXPECT_EQ(cfg.partitioner, partitioner_kind::auto_);
  EXPECT_EQ(cfg.grain_force, 1U);
  EXPECT_EQ(cfg.grain_move, 1U);
  EXPECT_EQ(cfg.grain_collide, 1U);
}

// Every index must be visited exactly once, whatever the partitioner, grain or thread count
void expect_exact_cover(std::size_t n, std::size_t grain, partitioner_kind kind) {
  std::vector<std::atomic<int>> hits(n);
  common::par_for(n, grain, kind, [&](std::size_t begin, std::size_t end) {
    for (std::size_t i = begin; i < end; ++i) { hits[i].fetch_add(1); }
  });
  for (auto const & h : hits) { EXPECT_EQ(h.load(), 1); }
}

TEST(ParFor, CoversRangeExactlyOnceForEveryKindAndGrain) {
  std::size_t const n = 1000;
  for (auto const kind : all_kinds) {
    for (std::size_t const grain : {std::size_t{1}, std::size_t{7}, n}) {
      expect_exact_cover(n, grain, kind);
    }
  }
}

TEST(ParFor, CoversRangeWithOneAndEightThreads) {
  for (std::size_t const threads : {std::size_t{1}, std::size_t{8}}) {
    tbb::global_control const limit{tbb::global_control::max_allowed_parallelism, threads};
    for (auto const kind : all_kinds) {
      expect_exact_cover(1000, 1, kind);
      expect_exact_cover(1000, 1000, kind);
    }
  }
}

TEST(ParFor, GrainLargerThanRangeStillCoversIt) {
  for (auto const kind : all_kinds) { expect_exact_cover(5, 64, kind); }
}

TEST(ParFor, EmptyRangeVisitsNothing) {
  for (auto const kind : all_kinds) {
    std::atomic<int> visited{0};
    common::par_for(0, 1, kind, [&](std::size_t begin, std::size_t end) {
      for (std::size_t i = begin; i < end; ++i) { visited.fetch_add(1); }
    });
    EXPECT_EQ(visited.load(), 0);
  }
}

}  // namespace
