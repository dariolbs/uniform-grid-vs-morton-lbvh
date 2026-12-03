#pragma once

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <vector>

namespace collision {

struct Vec2 {
    double x{};
    double y{};
};

struct Aabb {
    Vec2 min;
    Vec2 max;

    bool is_valid() const {
        return std::isfinite(min.x) && std::isfinite(min.y) &&
               std::isfinite(max.x) && std::isfinite(max.y) &&
               min.x <= max.x && min.y <= max.y;
    }

    Vec2 center() const {
        // Halve before adding so valid, finite endpoints near DBL_MAX do not
        // overflow while computing their midpoint.
        return {min.x * 0.5 + max.x * 0.5,
                min.y * 0.5 + max.y * 0.5};
    }

    bool overlaps(const Aabb& other) const {
        // Contact at an edge or point counts as an overlap.
        return min.x <= other.max.x && max.x >= other.min.x &&
               min.y <= other.max.y && max.y >= other.min.y;
    }
};

inline Aabb combine(const Aabb& a, const Aabb& b) {
    return {{std::min(a.min.x, b.min.x), std::min(a.min.y, b.min.y)},
            {std::max(a.max.x, b.max.x), std::max(a.max.y, b.max.y)}};
}

inline void validate_boxes(const std::vector<Aabb>& boxes) {
    for (const Aabb& box : boxes) {
        if (!box.is_valid()) {
            throw std::invalid_argument("AABBs must have finite, ordered bounds");
        }
    }
}

} // namespace collision
