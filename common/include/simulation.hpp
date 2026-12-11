#ifndef COMMON_SIMULATION_HPP
#define COMMON_SIMULATION_HPP

#include <concepts>
#include <cstddef>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <iostream>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include "enclosure.hpp"
#include "par_config.hpp"
#include "particle_record.hpp"
#include "profile.hpp"
#include "progargs.hpp"

// The parts of a run that do not depend on the memory layout: the order of the phases in a step,
// and the program around the simulation (arguments, settings, input, output, errors).
namespace common {

  // Everything a run needs besides the particles
  struct run_settings {
    std::size_t iterations = 0;
    double dt              = 0.0;
    enclosure box{};
    par_config par{};
  };

  // What a layout provides, as free functions in its own namespace (found by argument-dependent
  // lookup). Each runs one phase over the layout's storage; when they run is decided here.
  template <class System>
  concept simulation_layout =
      requires(System & system, System const & csystem, run_settings const & run) {
        compute_accelerations(system, run.par);  // gravity: every particle's acceleration
        move_and_bounce(system, run);            // velocity, position, then the walls
        resolve_collisions(system, run.par);     // merge every overlapping pair
        { to_records(csystem) } -> std::same_as<std::vector<particle_record>>;
      };

  // One step: gravity, then velocity, position and walls, then merges.
  template <simulation_layout System>
  void run_step(System & system, run_settings const & run) {
    compute_accelerations(system, run.par);
    move_and_bounce(system, run);
    resolve_collisions(system, run.par);
  }

  // `run.iterations` steps. The initial merge pass is not part of this: run_program does it
  // before writing init_config.txt.
  template <simulation_layout System>
  void run_steps(System & system, run_settings const & run) {
    for (std::size_t step = 0; step < run.iterations; ++step) { run_step(system, run); }
  }

  // The particles in input/input.txt (relative to the working directory). Throws if the file
  // cannot be opened or holds no valid particle data.
  [[nodiscard]] std::vector<particle_record> read_input_file(enclosure const & box);

  // Writes `records` to `path` in the output format. Throws if the file cannot be written.
  void write_output_file(std::filesystem::path const & path,
                         std::vector<particle_record> const & records, run_settings const & run);

  // The whole program for one layout: check the arguments, read PARGRAV_* and input/input.txt,
  // merge the initial overlaps, write init_config.txt, run the steps, write final_config.txt.
  // `make_system` turns the parsed records into the layout's system. Any error is printed to
  // stderr as "<name>: <message>" and gives EXIT_FAILURE. In a profiling build the per-phase
  // totals are printed to stderr at the end of a successful run.
  template <class MakeSystem>
    requires simulation_layout<
        std::invoke_result_t<MakeSystem const &, std::vector<particle_record>>>
  [[nodiscard]] int run_program(std::span<char * const> argv, std::string_view name,
                                MakeSystem const & make_system) {
    try {
      std::vector<std::string> const args{argv.begin(), argv.end()};
      program_arguments const progargs{args};
      run_settings run{progargs.num_iterations(), progargs.time_step(),
                       enclosure{progargs.width(), progargs.height()}, par_config_from_env()};
      // read before the limit is set: an unset PARGRAV_THREADS depends on the number of objects
      auto records = read_input_file(run.box);
      run.par      = resolve_threads(run.par, records.size());
      auto limit   = limit_threads(run.par);  // the thread count holds until we return

      auto const simulate = [&] {
        auto system = make_system(std::move(records));
        resolve_collisions(system, run.par);  // particles that overlap at the start merge first
        write_output_file("init_config.txt", to_records(system), run);
        run_steps(system, run);
        write_output_file("final_config.txt", to_records(system), run);
        if constexpr (profile::enabled) { profile::run_totals().print(std::cerr); }
      };
      // inside the limit's arena so that a count above the number of CPUs really gives that many threads
      if (limit) { limit->execute(simulate); } else { simulate(); }
      return EXIT_SUCCESS;
    } catch (std::exception const & e) {
      std::cerr << name << ": " << e.what() << '\n';
    } catch (...) {
      std::cerr << name << ": Unknown exception" << '\n';
    }
    return EXIT_FAILURE;
  }

}  // namespace common

#endif  // COMMON_SIMULATION_HPP
