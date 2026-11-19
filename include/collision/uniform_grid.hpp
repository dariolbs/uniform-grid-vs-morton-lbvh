#pragma once

#include "collision/aabb.hpp"
#include "collision/pairs.hpp"

#include <cstddef>

namespace collision {

// Optional phase measurements. Values are milliseconds; fields that do not
// apply to an implementation (e.g. map merging in the sequential grid) are 0.
struct UniformGridTimings {
    double validation_ms{};
    double range_precompute_ms{};
    double insertion_ms{};
    double merge_ms{};
    double worker_map_cleanup_ms{};
    double pair_generation_ms{};
    double finalization_ms{};
    double cleanup_ms{};
};

// Inserts each AABB into every cell it intersects. Cell size is in world units.
Pairs uniform_grid_pairs(const std::vector<Aabb>& boxes, double cell_size,
                         UniformGridTimings* timings = nullptr);

// Parallel version. Uses per-worker cell maps and pair buffers to avoid shared
// writes; thread_count must be positive. Output has the same ordering and
// duplicate-free semantics as uniform_grid_pairs.
Pairs uniform_grid_pairs_parallel(const std::vector<Aabb>& boxes,
                                  double cell_size,
                                  std::size_t thread_count,
                                  UniformGridTimings* timings = nullptr);

} // namespace collision
