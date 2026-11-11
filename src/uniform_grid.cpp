#include "collision/uniform_grid.hpp"

#include <cmath>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <unordered_map>

namespace collision {
namespace {

struct Cell {
    std::int64_t x;
    std::int64_t y;

    bool operator==(const Cell& other) const {
        return x == other.x && y == other.y;
    }
};

struct CellHash {
    std::size_t operator()(const Cell& cell) const {
        std::size_t seed = std::hash<std::int64_t>{}(cell.x);
        const auto mix = [&seed](std::int64_t value) {
            seed ^= std::hash<std::int64_t>{}(value) +
                    static_cast<std::size_t>(0x9e3779b9) + (seed << 6) +
                    (seed >> 2);
        };
        mix(cell.y);
        return seed;
    }
};

std::int64_t cell_coordinate(double value, double cell_size) {
    const double coordinate = std::floor(value / cell_size);
    const double low = static_cast<double>(std::numeric_limits<std::int64_t>::min());
    const double high = static_cast<double>(std::numeric_limits<std::int64_t>::max());
    if (!std::isfinite(coordinate) || coordinate < low || coordinate >= high) {
        throw std::overflow_error("AABB coordinate is outside the grid index range");
    }
    return static_cast<std::int64_t>(coordinate);
}

} // namespace

Pairs uniform_grid_pairs(const std::vector<Aabb>& boxes, double cell_size) {
    validate_boxes(boxes);
    if (!std::isfinite(cell_size) || cell_size <= 0.0) {
        throw std::invalid_argument("Grid cell size must be finite and positive");
    }

    std::unordered_map<Cell, std::vector<std::size_t>, CellHash> cells;
    for (std::size_t i = 0; i < boxes.size(); ++i) {
        const Aabb& box = boxes[i];
        const Cell first{cell_coordinate(box.min.x, cell_size),
                         cell_coordinate(box.min.y, cell_size)};
        const Cell last{cell_coordinate(box.max.x, cell_size),
                        cell_coordinate(box.max.y, cell_size)};

        // Inclusive bounds intentionally put a box touching a cell boundary
        // into both adjacent cells, preserving touching-as-overlap semantics.
        for (std::int64_t x = first.x;; ++x) {
            for (std::int64_t y = first.y;; ++y) {
                cells[{x, y}].push_back(i);
                if (y == last.y) break;
            }
            if (x == last.x) break;
        }
    }

    Pairs pairs;
    for (const auto& entry : cells) {
        const std::vector<std::size_t>& occupants = entry.second;
        for (std::size_t i = 0; i < occupants.size(); ++i) {
            for (std::size_t j = i + 1; j < occupants.size(); ++j) {
                const std::size_t a = occupants[i];
                const std::size_t b = occupants[j];
                if (boxes[a].overlaps(boxes[b])) {
                    pairs.push_back(make_pair(a, b));
                }
            }
        }
    }

    sort_and_unique(pairs);
    return pairs;
}

} // namespace collision
