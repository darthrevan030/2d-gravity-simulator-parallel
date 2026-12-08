#ifndef COMMON_COLLISION_GRID_HPP
#define COMMON_COLLISION_GRID_HPP

#include <algorithm>
#include <cstddef>
#include <span>
#include <utility>
#include <vector>

#include "par_config.hpp"
#include "point.hpp"

namespace common {

  // Uniform grid over the particle centres, used to find collision candidates without checking
  // every pair. Two particles can only overlap if their centres are closer than r_i + r_j, which
  // is at most twice the largest radius, so with cells at least that big every overlapping pair
  // lies in the same cell or in neighbouring ones.
  class collision_grid {
  public:
    collision_grid(std::span<point const> centres, double max_radius);

    // Calls `visit(j)` for every particle j > i in i's cell or the 8 around it, in no particular
    // order. This includes every later particle that can overlap i (and some that don't). Nothing
    // is copied or allocated, so it is the one to use in hot loops.
    template <class Visit>
    void for_each_later_neighbour(std::size_t i, Visit const & visit) const;

    // The same particles written into `out`, in ascending order.
    void later_neighbours(std::size_t i, std::vector<std::size_t> & out) const;

  private:
    [[nodiscard]] std::size_t cell_index(point const & p) const;

    double min_x_     = 0.0;
    double min_y_     = 0.0;
    double cell_      = 1.0;
    std::size_t cols_ = 1;
    std::size_t rows_ = 1;
    std::vector<std::size_t>
        start_;  // cell c holds members_[start_[c]] .. members_[start_[c + 1] - 1]
    std::vector<std::size_t> members_;  // particle indices sorted by cell, ascending inside a cell
    std::vector<std::size_t> cell_of_;  // cell of each particle
  };

  template <class Visit>
  void collision_grid::for_each_later_neighbour(std::size_t i, Visit const & visit) const {
    std::size_t const row      = cell_of_.at(i) / cols_;
    std::size_t const col      = cell_of_.at(i) % cols_;
    std::size_t const first_c  = (col == 0) ? 0 : col - 1;
    std::size_t const last_c   = std::min(col + 1, cols_ - 1);
    std::size_t const last_row = std::min(row + 1, rows_ - 1);
    for (std::size_t r = (row == 0) ? 0 : row - 1; r <= last_row; ++r) {
      // cells (r, first_c) .. (r, last_c) are stored one after another, so one run covers them
      std::size_t const begin = start_.at(r * cols_ + first_c);
      std::size_t const end   = start_.at(r * cols_ + last_c + 1);
      for (std::size_t const j : std::span{members_}.subspan(begin, end - begin)) {
        if (j > i) { visit(j); }
      }
    }
  }

  [[nodiscard]] std::vector<std::pair<std::size_t, std::size_t>> find_overlapping_pairs(
      std::span<point const> centres, std::span<double const> radii, par_config const & par);

}  // namespace common

#endif
