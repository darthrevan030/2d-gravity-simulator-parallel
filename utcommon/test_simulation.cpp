#include <gtest/gtest.h>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "par_config.hpp"
#include "particle_record.hpp"
#include "simulation.hpp"

namespace {
namespace fake {

  // A layout that only records which phases ran, to test the order common:: calls them in
  struct system {
    std::vector<common::particle_record> records;
    std::vector<std::string> * log;  // owned by the test
  };

  void compute_accelerations(system & s, common::par_config const & /*par*/) {
    s.log->emplace_back("gravity");
  }

  void move_and_bounce(system & s, common::run_settings const & /*run*/) {
    s.log->emplace_back("move");
  }

  void resolve_collisions(system & s, common::par_config const & /*par*/) {
    s.log->emplace_back("collide");
  }

  [[nodiscard]] std::vector<common::particle_record> to_records(system const & s) {
    return s.records;
  }

}  // namespace fake
}  // namespace

static_assert(common::simulation_layout<fake::system>);

namespace {

  using log_t = std::vector<std::string>;

  // Runs `body` with the working directory set to a fresh temporary one, then restores it
  template <class Body>
  void in_temp_dir(Body const & body) {
    auto const old_dir = std::filesystem::current_path();
    auto const dir     = std::filesystem::temp_directory_path() /
                     (std::string{"pargrav_"} +
                      testing::UnitTest::GetInstance()->current_test_info()->name());
    std::filesystem::create_directories(dir / "input");
    std::filesystem::current_path(dir);
    body();
    std::filesystem::current_path(old_dir);
    std::filesystem::remove_all(dir);
  }

  [[nodiscard]] int run_fake_program(std::vector<std::string> args, log_t & log) {
    std::vector<char *> argv;
    argv.reserve(args.size());
    for (auto & arg : args) { argv.push_back(arg.data()); }
    return common::run_program(std::span{argv}, "fake",
                               [&log](std::vector<common::particle_record> records) {
                                 log.emplace_back("make");
                                 return fake::system{std::move(records), &log};
                               });
  }

}  // namespace

TEST(RunSteps, OneStepIsGravityThenMoveThenCollide) {
  log_t log;
  fake::system s{{}, &log};
  common::run_step(s, common::run_settings{});
  EXPECT_EQ(log, (log_t{"gravity", "move", "collide"}));
}

TEST(RunSteps, RunsTheStepOncePerIteration) {
  log_t log;
  fake::system s{{}, &log};
  common::run_settings run;
  run.iterations = 2;
  common::run_steps(s, run);
  EXPECT_EQ(log, (log_t{"gravity", "move", "collide", "gravity", "move", "collide"}));
}

TEST(RunSteps, ZeroIterationsDoNothing) {
  log_t log;
  fake::system s{{}, &log};
  common::run_steps(s, common::run_settings{});
  EXPECT_TRUE(log.empty());
}

TEST(RunProgram, BadArgumentsFailWithThePrefixedMessage) {
  log_t log;
  testing::internal::CaptureStderr();
  int const code = run_fake_program({"fake", "2", "10"}, log);
  std::string const err = testing::internal::GetCapturedStderr();
  EXPECT_EQ(code, EXIT_FAILURE);
  EXPECT_EQ(err.rfind("fake: ", 0), 0U) << err;
  EXPECT_TRUE(log.empty());  // nothing was built
}

TEST(RunProgram, MissingInputFails) {
  in_temp_dir([] {
    log_t log;
    testing::internal::CaptureStderr();
    int const code = run_fake_program({"fake", "1", "50", "50", "0.5"}, log);
    std::string const err = testing::internal::GetCapturedStderr();
    EXPECT_EQ(code, EXIT_FAILURE);
    EXPECT_EQ(err, "fake: cannot open input/input.txt\n");
    EXPECT_TRUE(log.empty());
  });
}

TEST(RunProgram, MergesFirstThenWritesBothFiles) {
  in_temp_dir([] {
    std::ofstream{"input/input.txt"} << "10.0 5.0 20.0 20.0 0.0 0.0\n";
    log_t log;
    int const code = run_fake_program({"fake", "2", "50", "50", "0.5"}, log);
    EXPECT_EQ(code, EXIT_SUCCESS);
    // build, merge the initial overlaps, then 2 steps
    EXPECT_EQ(log, (log_t{"make", "collide", "gravity", "move", "collide", "gravity", "move",
                          "collide"}));
    EXPECT_TRUE(std::filesystem::exists("init_config.txt"));
    EXPECT_TRUE(std::filesystem::exists("final_config.txt"));
  });
}
