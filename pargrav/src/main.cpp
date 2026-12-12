#include "particle_system.hpp"

#include <particle_record.hpp>
#include <simulation.hpp>

#include <cstddef>
#include <span>
#include <vector>

int main(int argc, char ** argv) {
  // Same as pargrav-soa (the SOA sources are shared), but errors are reported as "pargrav:"
  return common::run_program(std::span{argv, static_cast<std::size_t>(argc)}, "pargrav",
                             [](std::vector<common::particle_record> const & records) { return soa::from_records(records); });
}
