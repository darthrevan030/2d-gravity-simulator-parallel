#include "profile.hpp"

#include <array>
#include <chrono>
#include <cstddef>
#include <exception>
#include <format>
#include <iostream>
#include <ostream>
#include <string_view>

namespace common::profile {

  namespace {

    constexpr std::array<std::string_view, phase_count> phase_names{
      "gravity", "move", "grid", "detection", "merge", "compaction"};

    // Holds the run's totals and prints them when static objects are destroyed at exit.
    struct printed_at_exit {
      totals data;

      printed_at_exit()                                    = default;
      printed_at_exit(printed_at_exit const &)             = delete;
      printed_at_exit & operator=(printed_at_exit const &) = delete;
      printed_at_exit(printed_at_exit &&)                  = delete;
      printed_at_exit & operator=(printed_at_exit &&)      = delete;

      ~printed_at_exit() {
        try {
          data.print(std::cerr);
          // NOLINTNEXTLINE(bugprone-empty-catch): the program is exiting, nowhere left to report it
        } catch (std::exception const &) {
        }
      }
    };

  }  // namespace

  void totals::add(phase which, std::chrono::nanoseconds elapsed) noexcept {
    auto const k = static_cast<std::size_t>(which);
    time_.at(k)  += elapsed;
    ++calls_.at(k);
  }

  void totals::print(std::ostream & out) const {
    for (std::size_t k = 0; k < phase_count; ++k) {
      if (calls_.at(k) == 0) { continue; }
      std::chrono::duration<double> const seconds = time_.at(k);
      out << std::format("profile {} {:.6f} {}\n", phase_names.at(k), seconds.count(),
                         calls_.at(k));
    }
  }

  totals & run_totals() {
    static printed_at_exit instance;
    return instance.data;
  }

}  // namespace common::profile
