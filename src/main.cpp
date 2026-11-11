#include "collision/morton_bvh.hpp"
#include "collision/uniform_grid.hpp"

#include <iostream>
#include <vector>

namespace {

void print_pairs(const char* label, const collision::Pairs& pairs) {
    std::cout << label << " (" << pairs.size() << "):";
    for (const auto& pair : pairs) {
        std::cout << " (" << pair.first << ", " << pair.second << ")";
    }
    std::cout << '\n';
}

} // namespace

int main() {
    using collision::Aabb;
    const std::vector<Aabb> boxes{
        {{0.0, 0.0}, {1.0, 1.0}},
        {{0.5, 0.5}, {1.5, 1.5}},
        {{2.0, 0.0}, {3.0, 1.0}},
        {{3.0, 0.0}, {4.0, 1.0}},
    };

    print_pairs("Grelha uniforme", collision::uniform_grid_pairs(boxes, 1.0));
    print_pairs("BVH Morton", collision::morton_bvh_pairs(boxes));
}
