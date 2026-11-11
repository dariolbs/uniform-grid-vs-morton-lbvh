#include "collision/brute_force.hpp"

namespace collision {

Pairs brute_force_pairs(const std::vector<Aabb>& boxes) {
    validate_boxes(boxes);

    Pairs pairs;
    for (std::size_t i = 0; i < boxes.size(); ++i) {
        for (std::size_t j = i + 1; j < boxes.size(); ++j) {
            if (boxes[i].overlaps(boxes[j])) pairs.emplace_back(i, j);
        }
    }
    return pairs;
}

bool matches_brute_force(const std::vector<Aabb>& boxes,
                         const Pairs& actual_pairs) {
    Pairs expected_pairs = brute_force_pairs(boxes);
    Pairs sorted_actual = actual_pairs;
    std::sort(sorted_actual.begin(), sorted_actual.end());
    return sorted_actual == expected_pairs;
}

} // namespace collision
