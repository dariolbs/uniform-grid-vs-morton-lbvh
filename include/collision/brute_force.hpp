#pragma once

#include "collision/aabb.hpp"
#include "collision/pairs.hpp"

#include <algorithm>
#include <utility>
#include <vector>

namespace collision {

// Reference broadphase: tests every unordered pair of AABBs in O(n^2) time.
Pairs brute_force_pairs(const std::vector<Aabb>& boxes);

// Compares a broadphase result with the brute-force reference. Pair ordering
// does not matter, but duplicates and non-canonical pairs are rejected.
bool matches_brute_force(const std::vector<Aabb>& boxes,
                         const Pairs& actual_pairs);

// Runs a broadphase callable (for example, a lambda wrapping a uniform grid
// with a chosen cell size) and checks its result against the reference.
template <typename Broadphase>
bool validate_broadphase(const std::vector<Aabb>& boxes,
                         Broadphase&& broadphase) {
    return matches_brute_force(
        boxes, std::forward<Broadphase>(broadphase)(boxes));
}

} // namespace collision
