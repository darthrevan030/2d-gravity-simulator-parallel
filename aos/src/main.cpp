#include <cstddef>
#include <span>
#include <utility>
#include <vector>

#include <particle_record.hpp>
#include <simulation.hpp>

#include "particle_system.hpp"

int main(int argc, char ** argv) {
  return common::run_program(std::span{argv, static_cast<std::size_t>(argc)}, "pargrav-aos",
                             [](std::vector<common::particle_record> records) {
                               return aos::particle_system{std::move(records)};
                             });
}
