#include "par_config.hpp"

#include <charconv>
#include <cstdlib>
#include <format>
#include <memory>
#include <stdexcept>
#include <system_error>
#include <utility>

namespace common {

  namespace {

    // A count of at least 1: digits only, so no sign, spaces or trailing characters
    std::size_t parse_count(std::string const & name, std::string const & str) {
      std::size_t value  = 0;
      auto const * const first = std::to_address(str.begin());
      auto const * const last  = std::to_address(str.end());
      auto const [end, err] = std::from_chars(first, last, value);
      if (err != std::errc{} or end != last or value == 0) {
        throw std::invalid_argument{
            std::format("Invalid value for {}: '{}' (expected a whole number >= 1)", name, str)};
      }
      return value;
    }

    partitioner_kind parse_partitioner(std::string const & str) {
      if (str == "simple") { return partitioner_kind::simple; }
      if (str == "static") { return partitioner_kind::static_; }
      if (str == "auto") { return partitioner_kind::auto_; }
      throw std::invalid_argument{std::format(
          "Invalid value for PARGRAV_PARTITIONER: '{}' (expected simple, static or auto)", str)};
    }

    // The variable's count if it is set, `fallback` if not
    std::size_t count_or(env_lookup const & lookup, std::string const & name,
                         std::size_t fallback) {
      auto const value = lookup(name);
      return value ? parse_count(name, *value) : fallback;
    }

  }  // namespace

  par_config par_config_from_env(env_lookup const & lookup) {
    par_config cfg;
    cfg.threads = count_or(lookup, "PARGRAV_THREADS", cfg.threads);
    if (auto const part = lookup("PARGRAV_PARTITIONER")) {
      cfg.partitioner = parse_partitioner(*part);
    }
    cfg.grain_force   = count_or(lookup, "PARGRAV_GRAIN_FORCE", cfg.grain_force);
    cfg.grain_move    = count_or(lookup, "PARGRAV_GRAIN_MOVE", cfg.grain_move);
    cfg.grain_collide = count_or(lookup, "PARGRAV_GRAIN_COLLIDE", cfg.grain_collide);
    return cfg;
  }

  par_config par_config_from_env() {
    return par_config_from_env([](std::string const & name) -> std::optional<std::string> {
      // NOLINTNEXTLINE(concurrency-mt-unsafe): read once in main, before TBB starts any thread
      char const * const value = std::getenv(name.c_str());
      if (value == nullptr) { return std::nullopt; }
      return std::string{value};
    });
  }

  std::optional<tbb::global_control> limit_threads(par_config const & cfg) {
    if (cfg.threads == 0) { return std::nullopt; }
    return std::optional<tbb::global_control>{
        std::in_place, tbb::global_control::max_allowed_parallelism, cfg.threads};
  }

}  // namespace common
