#include "particle_system.hpp" // everything in soa::

#include <config_writer.hpp> // common::write_config: writes init_config.txt and final_config.txt
#include <enclosure.hpp> // common::enclosure: box width and height together
#include <input_parser.hpp> // common::parse_input_stream: reads input lines into particle records
#include <par_config.hpp> // common::par_config_from_env, limit_threads: PARGRAV_* settings and thread cap
#include <progargs.hpp> // professor's argument checker (common::program_arguments)

#include <cstdlib> // EXIT_SUCCESS, EXIT_FAILURE
#include <exception> // std::exception
#include <fstream> // std::ifstream (read a file), std::ofstream (write a file)
#include <iostream> // std::cerr (error output)
#include <span> // std::span
#include <stdexcept> // std::runtime_error
#include <string> // std::string
#include <vector> // std::vector

int main(int argc, char ** argv) try { // try: any error jumps to catch below
  std::span const spnargs{argv, static_cast<std::size_t>(argc)}; // professor's code: wrap argv safely
  std::vector<std::string> const vecargs{spnargs.begin(), spnargs.end()}; // turn the arguments into strings
  common::program_arguments const progargs{vecargs}; // check all 4 (throws if anything is wrong)
  common::enclosure const box{progargs.width(), progargs.height()}; // box as common parser and writer want it

  auto const par = common::par_config_from_env(); // PARGRAV_* variables (throws on a bad value)
  auto const thread_limit = common::limit_threads(par); // thread cap, held until main returns

  soa::simulation_settings settings; // the 4 command-line values plus the parallel settings, in one struct
  settings.iterations = progargs.num_iterations();
  settings.width = progargs.width();
  settings.height = progargs.height();
  settings.time_step = progargs.time_step();
  settings.par = par; // hand the PARGRAV_* settings (partitioner, grain sizes) to the simulation

  std::ifstream input_file{"input/input.txt"};  // open the input, relative to where the program is run
  if (not input_file) { 
    throw std::runtime_error{"cannot open input/input.txt"}; 
  }  // missing file -> error
  soa::particle_system system = soa::from_records(common::parse_input_stream(input_file, box));

  soa::resolve_collisions(system, settings.par); // collisions ONCE before the simulation starts, with the PARGRAV_* settings
  if (not common::write_config("init_config.txt", soa::to_records(system), box, settings.time_step)) {
    throw std::runtime_error{"cannot write init_config.txt"}; // same as aos's throw
  }

  soa::run_simulation(system, settings); // all the iterations
  if (not common::write_config("final_config.txt", soa::to_records(system), box, settings.time_step)){
    throw std::runtime_error{"cannot write final_config.txt"};
  }
  return EXIT_SUCCESS; // 0 = everything went fine

} catch (std::exception const & e) { // any error: message on stderr, prefixed with the program name
  std::cerr << "pargrav-soa: " << e.what() << '\n';
  return EXIT_FAILURE; // non-zero = something went wrong

} catch (...) { // anything that isn't a std::exception (shouldn't happen)
  std::cerr << "pargrav-soa: Unknown exception" << '\n';
  return EXIT_FAILURE;
}