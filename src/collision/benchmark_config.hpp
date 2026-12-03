#pragma once

#include <algorithm>
#include <cstddef>
#include <vector>

namespace collision {
namespace benchmark {

// Return the sequential baseline followed by up to the three largest
// power-of-two worker counts that fit the available hardware concurrency.
// A value of zero (hardware_concurrency() may not be available) keeps only
// the sequential baseline.
inline std::vector<std::size_t>
thread_counts_for_hardware(std::size_t available_threads) {
    std::size_t largest_power_of_two = 1;
    while (largest_power_of_two <= available_threads / 2) {
        largest_power_of_two *= 2;
    }

    std::vector<std::size_t> parallel_counts;
    for (std::size_t count = largest_power_of_two;
         count >= 2 && parallel_counts.size() < 3; count /= 2) {
        parallel_counts.push_back(count);
        if (count == 2) break;
    }
    std::reverse(parallel_counts.begin(), parallel_counts.end());

    std::vector<std::size_t> result{1};
    result.insert(result.end(), parallel_counts.begin(), parallel_counts.end());
    return result;
}

} // namespace benchmark
} // namespace collision
