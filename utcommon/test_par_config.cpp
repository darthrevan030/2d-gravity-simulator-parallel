#include <gtest/gtest.h>

#include <oneapi/tbb/global_control.h>
#include <oneapi/tbb/info.h>
#include <oneapi/tbb/task_arena.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdlib>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include "par_config.hpp"

namespace {

using common::par_config;
using common::partitioner_kind;

constexpr std::array all_kinds{partitioner_kind::simple, partitioner_kind::static_,
                               partitioner_kind::auto_};

constexpr std::array count_vars{"PARGRAV_THREADS", "PARGRAV_GRAIN_FORCE", "PARGRAV_GRAIN_MOVE",
                                "PARGRAV_GRAIN_COLLIDE"};

// Reads the config from a fake environment holding only `vars`
par_config from_vars(std::map<std::string, std::string> const & vars) {
  return common::par_config_from_env([&vars](std::string const & name) -> std::optional<std::string> {
    auto const it = vars.find(name);
    if (it == vars.end()) { return std::nullopt; }
    return it->second;
  });
}

void expect_defaults(par_config const & cfg) {
  EXPECT_FALSE(cfg.threads.has_value());  // unset: chosen from the number of objects
  EXPECT_EQ(cfg.partitioner, partitioner_kind::simple);
  EXPECT_EQ(cfg.grain_force, 1U);
  EXPECT_EQ(cfg.grain_move, 256U);
  EXPECT_EQ(cfg.grain_collide, 256U);
}

TEST(ParConfig, Defaults) { expect_defaults(par_config{}); }

TEST(ParConfigFromEnv, UnsetVariablesKeepTheDefaults) { expect_defaults(from_vars({})); }

TEST(ParConfigFromEnv, ReadsEveryVariable) {
  auto const cfg = from_vars({{"PARGRAV_THREADS", "8"},
                              {"PARGRAV_PARTITIONER", "static"},
                              {"PARGRAV_GRAIN_FORCE", "64"},
                              {"PARGRAV_GRAIN_MOVE", "128"},
                              {"PARGRAV_GRAIN_COLLIDE", "1024"}});
  EXPECT_EQ(cfg.threads, 8U);  // compared as an optional: unset would not equal 8
  EXPECT_EQ(cfg.partitioner, partitioner_kind::static_);
  EXPECT_EQ(cfg.grain_force, 64U);
  EXPECT_EQ(cfg.grain_move, 128U);
  EXPECT_EQ(cfg.grain_collide, 1024U);
}

TEST(ParConfigFromEnv, ReadsEachPartitionerName) {
  EXPECT_EQ(from_vars({{"PARGRAV_PARTITIONER", "simple"}}).partitioner, partitioner_kind::simple);
  EXPECT_EQ(from_vars({{"PARGRAV_PARTITIONER", "static"}}).partitioner, partitioner_kind::static_);
  EXPECT_EQ(from_vars({{"PARGRAV_PARTITIONER", "auto"}}).partitioner, partitioner_kind::auto_);
}

TEST(ParConfigFromEnv, ExplicitFiftySixIsNotTheSameAsUnset) {
  auto const cfg = from_vars({{"PARGRAV_THREADS", "56"}});
  EXPECT_EQ(cfg.threads, 56U);  // compared as an optional: unset would not equal 56
}

TEST(ParConfigFromEnv, OneVariableLeavesTheOthersAtTheirDefaults) {
  auto const cfg = from_vars({{"PARGRAV_GRAIN_MOVE", "32"}});
  EXPECT_EQ(cfg.grain_move, 32U);
  EXPECT_FALSE(cfg.threads.has_value());
  EXPECT_EQ(cfg.partitioner, partitioner_kind::simple);
  EXPECT_EQ(cfg.grain_force, 1U);
  EXPECT_EQ(cfg.grain_collide, 256U);
}

void expect_rejected(std::string const & name, std::string const & value) {
  EXPECT_THROW((void) from_vars({{name, value}}), std::invalid_argument) << name << "='" << value << "'";
}

TEST(ParConfigFromEnv, BadCountsThrowForEveryVariable) {
  // empty, zero, negative, signed, spaces, trailing text, not a number, fraction, > SIZE_MAX
  for (auto const * const name : count_vars) {
    for (auto const * const bad : {"", "0", "-1", "+4", " 4", "4 ", "4x", "abc", "1.5",
                                   "99999999999999999999999"}) {
      expect_rejected(name, bad);
    }
  }
}

TEST(ParConfigFromEnv, BadPartitionerThrows) {
  for (auto const * const bad : {"", "Auto", "static_", "guided", " auto"}) {
    expect_rejected("PARGRAV_PARTITIONER", bad);
  }
}

TEST(ParConfigFromEnv, MessageNamesTheVariableAndValue) {
  try {
    (void) from_vars({{"PARGRAV_GRAIN_FORCE", "0"}});
    FAIL() << "no exception";
  } catch (std::invalid_argument const & e) {
    std::string const msg = e.what();
    EXPECT_NE(msg.find("PARGRAV_GRAIN_FORCE"), std::string::npos) << msg;
    EXPECT_NE(msg.find("'0'"), std::string::npos) << msg;
  }
}

// The real environment: set one variable, read it, then remove it again
TEST(ParConfigFromEnv, ReadsTheProcessEnvironment) {
  ASSERT_EQ(setenv("PARGRAV_PARTITIONER", "static", 1), 0);  // not the default, so it proves the variable was read
  EXPECT_EQ(common::par_config_from_env().partitioner, partitioner_kind::static_);
  ASSERT_EQ(setenv("PARGRAV_PARTITIONER", "nope", 1), 0);
  EXPECT_THROW((void) common::par_config_from_env(), std::invalid_argument);
  ASSERT_EQ(unsetenv("PARGRAV_PARTITIONER"), 0);
  EXPECT_EQ(common::par_config_from_env().partitioner, partitioner_kind::simple);
}

std::size_t active_parallelism() {
  return tbb::global_control::active_value(tbb::global_control::max_allowed_parallelism);
}

// A stan node: 112 CPUs, 56 of them physical cores
constexpr std::size_t stan_cpus = 112;

TEST(DefaultThreads, FewerThanAThousandObjectsGetTwentyEight) {
  EXPECT_EQ(common::default_threads(999, stan_cpus), 28U);
  EXPECT_EQ(common::default_threads(100, stan_cpus), 28U);
  EXPECT_EQ(common::default_threads(1, stan_cpus), 28U);
}

TEST(DefaultThreads, AThousandObjectsOrMoreGetFiftySix) {
  EXPECT_EQ(common::default_threads(1000, stan_cpus), 56U);
  EXPECT_EQ(common::default_threads(1001, stan_cpus), 56U);
  EXPECT_EQ(common::default_threads(10000, stan_cpus), 56U);
}

TEST(DefaultThreads, NeverMoreThanTheCpusAvailable) {
  EXPECT_EQ(common::default_threads(999, 8), 8U);
  EXPECT_EQ(common::default_threads(1000, 8), 8U);
  EXPECT_EQ(common::default_threads(999, 28), 28U);
  EXPECT_EQ(common::default_threads(1000, 40), 40U);
  EXPECT_EQ(common::default_threads(1000, 1), 1U);
}

TEST(DefaultThreads, DefaultsToWhatTbbWouldUse) {
  auto const tbb_default = static_cast<std::size_t>(std::max(1, tbb::info::default_concurrency()));
  EXPECT_EQ(common::default_threads(999), std::min<std::size_t>(28, tbb_default));
  EXPECT_EQ(common::default_threads(1000), std::min<std::size_t>(56, tbb_default));
}

TEST(ResolveThreads, UnsetThreadsFollowTheObjectCount) {
  EXPECT_EQ(common::resolve_threads(par_config{}, 999, stan_cpus).threads, 28U);
  EXPECT_EQ(common::resolve_threads(par_config{}, 1000, stan_cpus).threads, 56U);
}

TEST(ResolveThreads, ASetCountWinsOverTheObjectCount) {
  EXPECT_EQ(common::resolve_threads(from_vars({{"PARGRAV_THREADS", "8"}}), 10000, stan_cpus).threads, 8U);
  EXPECT_EQ(common::resolve_threads(from_vars({{"PARGRAV_THREADS", "56"}}), 100, stan_cpus).threads, 56U);
  EXPECT_EQ(common::resolve_threads(from_vars({{"PARGRAV_THREADS", "28"}}), 10000, stan_cpus).threads, 28U);
}

TEST(ResolveThreads, ASetCountMayExceedTheCpus) {
  EXPECT_EQ(common::resolve_threads(from_vars({{"PARGRAV_THREADS", "256"}}), 1000, stan_cpus).threads, 256U);
}

TEST(ResolveThreads, LeavesTheOtherSettingsAlone) {
  auto const cfg = common::resolve_threads(
      from_vars({{"PARGRAV_PARTITIONER", "static"}, {"PARGRAV_GRAIN_MOVE", "32"}}), 1000, stan_cpus);
  EXPECT_EQ(cfg.partitioner, partitioner_kind::static_);
  EXPECT_EQ(cfg.grain_force, 1U);
  EXPECT_EQ(cfg.grain_move, 32U);
  EXPECT_EQ(cfg.grain_collide, 256U);
}

TEST(LimitThreads, UnsetThreadsSetNoCap) {
  EXPECT_FALSE(common::limit_threads(par_config{}).has_value());
}

TEST(LimitThreads, CapsTbbWhileTheResultLives) {
  std::size_t const before = active_parallelism();
  {
    par_config cfg;
    cfg.threads      = 3;
    auto const limit = common::limit_threads(cfg);
    ASSERT_TRUE(limit.has_value());
    EXPECT_EQ(active_parallelism(), 3U);
  }
  EXPECT_EQ(active_parallelism(), before);
}

// How many different threads run the bodies of a par_for. The bodies sleep so that every thread
// TBB can give us gets a share of the range (64 sleeps each, about 0.3 s in total).
std::size_t distinct_threads_in_par_for(std::size_t threads) {
  std::mutex ids_mutex;
  std::set<std::thread::id> ids;
  common::par_for(threads * 64, 1, partitioner_kind::simple, [&](std::size_t, std::size_t) {
    std::this_thread::sleep_for(std::chrono::milliseconds{5});
    std::scoped_lock const lock{ids_mutex};
    ids.insert(std::this_thread::get_id());
  });
  return ids.size();
}

// tbb::global_control alone only lowers the cap: TBB still never starts more threads than the
// CPUs it sees. Asking for more (the 128 and 256 thread points) needs the arena in execute().
TEST(LimitThreads, ExecuteRunsOnMoreThreadsThanTheCpuCount) {
  auto const cpus           = static_cast<std::size_t>(tbb::this_task_arena::max_concurrency());
  std::size_t const threads = 2 * cpus;
  common::thread_limit limit{threads};
  std::size_t seen = 0;
  limit.execute([&] { seen = distinct_threads_in_par_for(threads); });
  EXPECT_GT(seen, cpus);
  EXPECT_LE(seen, threads);
}

TEST(LimitThreads, ExecuteNeverUsesMoreThreadsThanRequested) {
  common::thread_limit limit{2};
  std::size_t seen = 0;
  limit.execute([&] { seen = distinct_threads_in_par_for(8); });
  EXPECT_GE(seen, 1U);
  EXPECT_LE(seen, 2U);
}

// Every index must be visited exactly once, whatever the partitioner, grain or thread count
void expect_exact_cover(std::size_t n, std::size_t grain, partitioner_kind kind) {
  std::vector<std::atomic<int>> hits(n);
  common::par_for(n, grain, kind, [&](std::size_t begin, std::size_t end) {
    for (std::size_t i = begin; i < end; ++i) { hits.at(i).fetch_add(1); }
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
