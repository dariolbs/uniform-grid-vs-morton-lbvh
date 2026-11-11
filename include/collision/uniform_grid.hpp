#pragma once

#include "collision/aabb.hpp"
#include "collision/pairs.hpp"

namespace collision {

// Inserts each AABB into every cell it intersects. Cell size is in world units.
Pairs uniform_grid_pairs(const std::vector<Aabb>& boxes, double cell_size);

} // namespace collision
