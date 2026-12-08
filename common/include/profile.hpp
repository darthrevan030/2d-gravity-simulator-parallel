#ifndef COMMON_PROFILE_HPP
#define COMMON_PROFILE_HPP

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <iosfwd>

// Per-phase timers for the Amdahl analysis. Built only with -DPARGRAV_PROFILE (CMake option
// PARGRAV_PROFILE=ON); otherwise `scoped_timer` does nothing and nothing is printed.
// common::run_program prints the totals to stderr when the run has finished.
namespace common::profile {

#ifdef PARGRAV_PROFILE
  inline constexpr bool enabled = true;
#else
  inline constexpr bool enabled = false;
#endif

  // The parts of a step that are timed. `grid` also covers copying the centres for it.
  enum class phase : std::uint8_t { gravity, move, grid, detection, merge, compaction };

  inline constexpr std::size_t phase_count = 6;

  // Total time and number of calls per phase.
  class totals {
  public:
    void add(phase which, std::chrono::nanoseconds elapsed) noexcept;

    // One line per phase that ran: "profile <phase> <seconds> <calls>", in phase order.
    void print(std::ostream & out) const;

  private:
    std::array<std::chrono::nanoseconds, phase_count> time_{};
    std::array<std::size_t, phase_count> calls_{};
  };

  // The totals for the whole run.
  // Not thread-safe: time only code that runs on the main thread (around a whole par_for).
  [[nodiscard]] totals & run_totals();

  // Adds the time from construction to destruction to `which` in run_totals().
  class scoped_timer {
  public:
    explicit scoped_timer(phase which) noexcept : which_{which} {
      if constexpr (enabled) { start_ = std::chrono::steady_clock::now(); }
    }

    scoped_timer(scoped_timer const &)             = delete;
    scoped_timer & operator=(scoped_timer const &) = delete;
    scoped_timer(scoped_timer &&)                  = delete;
    scoped_timer & operator=(scoped_timer &&)      = delete;

    ~scoped_timer() {
      if constexpr (enabled) {
        run_totals().add(which_, std::chrono::steady_clock::now() - start_);
      }
    }

  private:
    phase which_;
    std::chrono::steady_clock::time_point start_;  // its default constructor sets it to zero
  };

}  // namespace common::profile

#endif  // COMMON_PROFILE_HPP
