#include "particle_system.hpp"

#include <particle_record.hpp>
#include <simulation.hpp>

#include <cstddef>
#include <span>
#include <vector>

int main(int argc, char ** argv) {
  // common::run_program does everything; SOA only builds its system from the parsed records
  return common::run_program(std::span{argv, static_cast<std::size_t>(argc)}, "pargrav-soa",
                             [](std::vector<common::particle_record> const & records) { return soa::from_records(records); });
}
