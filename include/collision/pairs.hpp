#pragma once

#include <algorithm>
#include <cstddef>
#include <utility>
#include <vector>

namespace collision {

using Pair = std::pair<std::size_t, std::size_t>;
using Pairs = std::vector<Pair>;

inline Pair make_pair(std::size_t a, std::size_t b) {
    return a < b ? Pair{a, b} : Pair{b, a};
}

inline void sort_and_unique(Pairs& pairs) {
    std::sort(pairs.begin(), pairs.end());
    pairs.erase(std::unique(pairs.begin(), pairs.end()), pairs.end());
}

} // namespace collision
