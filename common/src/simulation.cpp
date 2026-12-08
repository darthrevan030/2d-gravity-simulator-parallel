#include "simulation.hpp"

#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <vector>

#include "config_writer.hpp"
#include "enclosure.hpp"
#include "input_parser.hpp"
#include "particle_record.hpp"

namespace common {

  std::vector<particle_record> read_input_file(enclosure const & box) {
    std::ifstream input{"input/input.txt"};
    if (not input) { throw std::runtime_error{"cannot open input/input.txt"}; }
    return parse_input_stream(input, box);
  }

  void write_output_file(std::filesystem::path const & path,
                         std::vector<particle_record> const & records, run_settings const & run) {
    if (not write_config(path, records, run.box, run.dt)) {
      throw std::runtime_error{"cannot write " + path.string()};
    }
  }

}  // namespace common
