#include "particle_system.hpp" // everything in soa::

#include <particle_record.hpp> // common::particle_record: one particle as the common parser reads it
#include <simulation.hpp> // common::run_program: arguments, PARGRAV_*, input, initial merge, steps, output, errors (shared with AOS)

#include <cstddef> // std::size_t
#include <span> // std::span
#include <vector> // std::vector

int main(int argc, char ** argv) {
  // the same program as pargrav-soa (the SOA sources are shared), reporting errors as "pargrav:"
  return common::run_program(std::span{argv, static_cast<std::size_t>(argc)}, "pargrav",
                             [](std::vector<common::particle_record> const & records) { return soa::from_records(records); });
}
