#pragma once

#include "collision/aabb.hpp"
#include "collision/pairs.hpp"

#include <cstddef>

namespace collision {

// Optional phase measurements for the parallel Morton LBVH.
struct MortonBvhTimings {
    double validation_ms{};
    double center_bounds_ms{};
    double code_generation_ms{};
    double sorting_ms{};
    double topology_ms{};
    double bounds_ms{};
    double pair_generation_ms{};
    double finalization_ms{};
    double cleanup_ms{};
};

// Builds a BVH over the AABBs, ordering leaves by 32-bit Morton codes of
// their centers. This sequential baseline uses common Morton prefixes to
// split ranges; equal-code ranges are split at their midpoint.
Pairs morton_bvh_pairs(const std::vector<Aabb>& boxes);

// Parallel LBVH. Morton-code generation, radix-tree topology construction,
// bottom-up bounds propagation, and per-box queries are parallel. Sorting and
// final pair ordering/deduplication remain sequential.
// thread_count must be positive.
Pairs morton_bvh_pairs_parallel(const std::vector<Aabb>& boxes,
                                std::size_t thread_count,
                                MortonBvhTimings* timings = nullptr);

} // namespace collision
