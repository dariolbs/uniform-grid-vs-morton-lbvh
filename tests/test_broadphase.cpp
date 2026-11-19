#include "collision/brute_force.hpp"
#include "collision/morton_bvh.hpp"
#include "collision/uniform_grid.hpp"

#include <cstdlib>
#include <iostream>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

using collision::Aabb;
using collision::Pair;
using collision::Pairs;

void require(bool condition, const std::string& message) {
    if (!condition) throw std::runtime_error(message);
}

void require_both_match(const std::vector<Aabb>& boxes, double cell_size,
                        const std::string& context) {
    const auto grid = [cell_size](const std::vector<Aabb>& input) {
        return collision::uniform_grid_pairs(input, cell_size);
    };
    require(collision::validate_broadphase(boxes, grid),
            context + ": uniform grid differs from brute force");
    require(collision::validate_broadphase(
                boxes, collision::morton_bvh_pairs),
            context + ": Morton BVH differs from brute force");
    for (const std::size_t threads : {1u, 2u, 4u, 8u, 16u}) {
        const auto parallel_grid = [cell_size, threads](
                                       const std::vector<Aabb>& input) {
            return collision::uniform_grid_pairs_parallel(input, cell_size,
                                                          threads);
        };
        require(collision::validate_broadphase(boxes, parallel_grid),
                context + ": parallel uniform grid differs from brute force");
    }
}

void test_empty_and_single_box() {
    require_both_match({}, 1.0, "empty scene");
    require_both_match({{{-1.0, -1.0}, {1.0, 1.0}}}, 0.5,
                       "single box");
}

void test_overlap_and_touching() {
    const std::vector<Aabb> boxes{
        {{0.0, 0.0}, {1.0, 1.0}},
        {{0.5, 0.5}, {2.0, 2.0}},
        {{1.0, 0.0}, {2.0, 1.0}}, // touches box 0
        {{3.0, 3.0}, {4.0, 4.0}},
    };
    require_both_match(boxes, 0.25, "overlap and boundary contact");
    require(collision::uniform_grid_pairs(boxes, 0.25) ==
                Pairs{{0, 1}, {0, 2}, {1, 2}},
            "touching boxes should count as overlapping");
    require(collision::brute_force_pairs(boxes) ==
                Pairs{{0, 1}, {0, 2}, {1, 2}},
            "brute force should report overlapping and touching pairs");
}

void test_validator_rejects_incorrect_output() {
    const std::vector<Aabb> boxes{
        {{0.0, 0.0}, {1.0, 1.0}},
        {{0.5, 0.5}, {2.0, 2.0}},
    };
    require(!collision::validate_broadphase(
                boxes, [](const std::vector<Aabb>&) { return Pairs{}; }),
            "validator should reject a missing pair");
    require(!collision::validate_broadphase(
                boxes, [](const std::vector<Aabb>&) {
                    return Pairs{{0, 1}, {0, 1}};
                }),
            "validator should reject duplicate pairs");
}

void test_negative_coordinates_and_duplicate_candidates() {
    const std::vector<Aabb> boxes{
        {{-2.2, -1.8}, {0.3, 0.4}},
        {{-0.4, -0.1}, {1.2, 1.3}},
        {{5.0, 5.0}, {5.1, 5.1}},
    };
    require_both_match(boxes, 0.5, "negative coordinates and multi-cell boxes");
}

void test_identical_morton_codes_and_centers() {
    const std::vector<Aabb> boxes{
        {{0.0, 0.0}, {2.0, 2.0}},
        {{0.0, 0.0}, {2.0, 2.0}},
        {{0.1, 0.1}, {1.9, 1.9}},
        {{10.0, 10.0}, {12.0, 12.0}},
    };
    require_both_match(boxes, 1.0, "duplicate Morton codes");

    const std::vector<Aabb> same_centers{
        {{-1.0, -2.0}, {1.0, 2.0}},
        {{-0.5, -1.0}, {0.5, 1.0}},
        {{-0.25, -0.5}, {0.25, 0.5}},
    };
    require_both_match(same_centers, 0.4, "all centers equal");
}

void test_invalid_inputs() {
    bool rejected_cell_size = false;
    try {
        (void)collision::uniform_grid_pairs({}, 0.0);
    } catch (const std::invalid_argument&) {
        rejected_cell_size = true;
    }
    require(rejected_cell_size, "zero cell size must be rejected");

    bool rejected_thread_count = false;
    try {
        (void)collision::uniform_grid_pairs_parallel({}, 1.0, 0);
    } catch (const std::invalid_argument&) {
        rejected_thread_count = true;
    }
    require(rejected_thread_count, "zero thread count must be rejected");

    const std::vector<Aabb> invalid{{{2.0, 0.0}, {1.0, 1.0}}};
    bool rejected_box = false;
    try {
        (void)collision::morton_bvh_pairs(invalid);
    } catch (const std::invalid_argument&) {
        rejected_box = true;
    }
    require(rejected_box, "inverted AABB bounds must be rejected");
}

void test_random_scenes_against_oracle() {
    std::mt19937_64 random(60241);
    std::uniform_real_distribution<double> position(-20.0, 20.0);
    std::uniform_real_distribution<double> extent(0.0, 3.0);

    for (int scene = 0; scene < 40; ++scene) {
        const std::size_t count = static_cast<std::size_t>(scene * 3);
        std::vector<Aabb> boxes;
        boxes.reserve(count);
        for (std::size_t i = 0; i < count; ++i) {
            const double x = position(random);
            const double y = position(random);
            boxes.push_back({{x, y}, {x + extent(random), y + extent(random)}});
        }
        require_both_match(boxes, 0.75 + (scene % 5) * 0.5,
                           "seeded random scene " + std::to_string(scene));
    }
}

} // namespace

int main() {
    try {
        test_empty_and_single_box();
        test_overlap_and_touching();
        test_validator_rejects_incorrect_output();
        test_negative_coordinates_and_duplicate_candidates();
        test_identical_morton_codes_and_centers();
        test_invalid_inputs();
        test_random_scenes_against_oracle();
    } catch (const std::exception& error) {
        std::cerr << "TEST FAILURE: " << error.what() << '\n';
        return EXIT_FAILURE;
    }

    std::cout << "All broadphase tests passed.\n";
    return EXIT_SUCCESS;
}
