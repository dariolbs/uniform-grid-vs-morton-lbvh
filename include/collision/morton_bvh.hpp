#pragma once

#include "collision/aabb.hpp"
#include "collision/pairs.hpp"

namespace collision {

// Builds a BVH over the AABBs, ordering leaves by 32-bit Morton codes of
// their centers. This sequential baseline uses common Morton prefixes to
// split ranges; equal-code ranges are split at their midpoint.
Pairs morton_bvh_pairs(const std::vector<Aabb>& boxes);

} // namespace collision
