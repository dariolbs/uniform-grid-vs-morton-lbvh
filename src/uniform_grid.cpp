#include "collision/uniform_grid.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <exception>
#include <iterator>
#include <limits>
#include <stdexcept>
#include <thread>
#include <unordered_map>
#include <utility>
#include <chrono>

namespace collision {
namespace {

using Clock = std::chrono::steady_clock;

double elapsed_ms(Clock::time_point start) {
    return std::chrono::duration<double, std::milli>(Clock::now() - start)
        .count();
}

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

struct CellRange {
    Cell first;
    Cell last;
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

void validate_grid_input(const std::vector<Aabb>& boxes, double cell_size) {
    validate_boxes(boxes);
    if (!std::isfinite(cell_size) || cell_size <= 0.0) {
        throw std::invalid_argument("Grid cell size must be finite and positive");
    }
}

std::pair<std::size_t, std::size_t> partition(std::size_t count,
                                             std::size_t workers,
                                             std::size_t worker) {
    const std::size_t base = count / workers;
    const std::size_t remainder = count % workers;
    const std::size_t begin = worker * base + std::min(worker, remainder);
    return {begin, begin + base + (worker < remainder ? 1 : 0)};
}

template <typename Function>
void parallel_for(std::size_t count, std::size_t max_workers,
                  Function&& function) {
    const std::size_t worker_count = std::min(count, max_workers);
    if (worker_count == 0) return;
    if (worker_count == 1) {
        function(0, count, 0);
        return;
    }

    std::vector<std::thread> workers;
    std::vector<std::exception_ptr> errors(worker_count);
    workers.reserve(worker_count);
    try {
        for (std::size_t worker = 0; worker < worker_count; ++worker) {
            workers.emplace_back([&, worker] {
                try {
                    const auto bounds = partition(count, worker_count, worker);
                    function(bounds.first, bounds.second, worker);
                } catch (...) {
                    errors[worker] = std::current_exception();
                }
            });
        }
    } catch (...) {
        for (std::thread& worker : workers) worker.join();
        throw;
    }
    for (std::thread& worker : workers) worker.join();
    for (const std::exception_ptr& error : errors) {
        if (error) std::rethrow_exception(error);
    }
}

template <typename Container>
void release_storage(Container& container) {
    Container empty;
    container.swap(empty);
}

void insert_box(std::unordered_map<Cell, std::vector<std::size_t>, CellHash>& cells,
                const CellRange& range, std::size_t box_index) {
    // Inclusive bounds intentionally preserve touching-as-overlap semantics.
    for (std::int64_t x = range.first.x;; ++x) {
        for (std::int64_t y = range.first.y;; ++y) {
            cells[{x, y}].push_back(box_index);
            if (y == range.last.y) break;
        }
        if (x == range.last.x) break;
    }
}

} // namespace

Pairs uniform_grid_pairs(const std::vector<Aabb>& boxes, double cell_size,
                         UniformGridTimings* timings) {
    if (timings) *timings = {};
    const Clock::time_point validation_start =
        timings ? Clock::now() : Clock::time_point{};
    validate_grid_input(boxes, cell_size);
    if (timings) timings->validation_ms = elapsed_ms(validation_start);

    const Clock::time_point insertion_start =
        timings ? Clock::now() : Clock::time_point{};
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
    if (timings) timings->insertion_ms = elapsed_ms(insertion_start);

    const Clock::time_point pair_generation_start =
        timings ? Clock::now() : Clock::time_point{};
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
    if (timings) {
        timings->pair_generation_ms = elapsed_ms(pair_generation_start);
    }

    const Clock::time_point finalization_start =
        timings ? Clock::now() : Clock::time_point{};
    sort_and_unique(pairs);
    if (timings) timings->finalization_ms = elapsed_ms(finalization_start);

    const Clock::time_point cleanup_start =
        timings ? Clock::now() : Clock::time_point{};
    release_storage(cells);
    if (timings) timings->cleanup_ms = elapsed_ms(cleanup_start);
    return pairs;
}

Pairs uniform_grid_pairs_parallel(const std::vector<Aabb>& boxes,
                                  double cell_size,
                                  std::size_t thread_count,
                                  UniformGridTimings* timings) {
    if (timings) *timings = {};
    const Clock::time_point validation_start =
        timings ? Clock::now() : Clock::time_point{};
    validate_grid_input(boxes, cell_size);
    if (thread_count == 0) {
        throw std::invalid_argument("Thread count must be positive");
    }
    if (timings) timings->validation_ms = elapsed_ms(validation_start);
    if (boxes.empty()) return {};

    const std::size_t worker_count = std::min(thread_count, boxes.size());
    const Clock::time_point range_precompute_start =
        timings ? Clock::now() : Clock::time_point{};
    std::vector<CellRange> ranges;
    ranges.reserve(boxes.size());
    for (const Aabb& box : boxes) {
        ranges.push_back({
            {cell_coordinate(box.min.x, cell_size),
             cell_coordinate(box.min.y, cell_size)},
            {cell_coordinate(box.max.x, cell_size),
             cell_coordinate(box.max.y, cell_size)},
        });
    }
    if (timings) {
        timings->range_precompute_ms = elapsed_ms(range_precompute_start);
    }

    // Each worker owns its map, so cell insertion needs no locks. The maps are
    // merged before the read-only pair-generation phase.
    const Clock::time_point insertion_start =
        timings ? Clock::now() : Clock::time_point{};
    std::vector<std::unordered_map<Cell, std::vector<std::size_t>, CellHash>>
        worker_cells(worker_count);
    parallel_for(boxes.size(), worker_count,
                 [&](std::size_t begin, std::size_t end,
                     std::size_t worker) {
                     auto& cells = worker_cells[worker];
                     for (std::size_t i = begin; i < end; ++i) {
                         insert_box(cells, ranges[i], i);
                     }
                 });
    if (timings) timings->insertion_ms = elapsed_ms(insertion_start);

    const Clock::time_point merge_start =
        timings ? Clock::now() : Clock::time_point{};
    std::unordered_map<Cell, std::vector<std::size_t>, CellHash> cells;
    std::size_t unique_cell_count = 0;
    for (const auto& worker_map : worker_cells) {
        unique_cell_count += worker_map.size();
    }
    cells.reserve(unique_cell_count);
    for (auto& worker_map : worker_cells) {
        for (auto& entry : worker_map) {
            auto& occupants = cells[entry.first];
            occupants.insert(occupants.end(),
                             std::make_move_iterator(entry.second.begin()),
                             std::make_move_iterator(entry.second.end()));
        }
    }

    std::vector<const std::vector<std::size_t>*> cell_occupants;
    cell_occupants.reserve(cells.size());
    for (const auto& entry : cells) cell_occupants.push_back(&entry.second);
    if (timings) timings->merge_ms = elapsed_ms(merge_start);

    // The local maps are no longer needed once their contents are consolidated.
    const Clock::time_point worker_map_cleanup_start =
        timings ? Clock::now() : Clock::time_point{};
    release_storage(worker_cells);
    if (timings) {
        timings->worker_map_cleanup_ms = elapsed_ms(worker_map_cleanup_start);
    }

    const Clock::time_point pair_generation_start =
        timings ? Clock::now() : Clock::time_point{};
    std::vector<Pairs> worker_pairs(worker_count);
    parallel_for(cell_occupants.size(), worker_count,
                 [&](std::size_t begin, std::size_t end,
                     std::size_t worker) {
                     Pairs& pairs = worker_pairs[worker];
                     for (std::size_t cell = begin; cell < end; ++cell) {
                         const auto& occupants = *cell_occupants[cell];
                         for (std::size_t i = 0; i < occupants.size(); ++i) {
                             for (std::size_t j = i + 1; j < occupants.size();
                                  ++j) {
                                 const std::size_t a = occupants[i];
                                 const std::size_t b = occupants[j];
                                 if (boxes[a].overlaps(boxes[b])) {
                                     pairs.push_back(make_pair(a, b));
                                 }
                             }
                          }
                      }
                 });
    if (timings) {
        timings->pair_generation_ms = elapsed_ms(pair_generation_start);
    }

    const Clock::time_point finalization_start =
        timings ? Clock::now() : Clock::time_point{};
    Pairs pairs;
    std::size_t pair_count = 0;
    for (const Pairs& local_pairs : worker_pairs) {
        pair_count += local_pairs.size();
    }
    pairs.reserve(pair_count);
    for (Pairs& local_pairs : worker_pairs) {
        pairs.insert(pairs.end(),
                     std::make_move_iterator(local_pairs.begin()),
                     std::make_move_iterator(local_pairs.end()));
    }
    sort_and_unique(pairs);
    if (timings) timings->finalization_ms = elapsed_ms(finalization_start);

    const Clock::time_point cleanup_start =
        timings ? Clock::now() : Clock::time_point{};
    release_storage(ranges);
    release_storage(worker_pairs);
    release_storage(cell_occupants);
    release_storage(cells);
    if (timings) timings->cleanup_ms = elapsed_ms(cleanup_start);
    return pairs;
}

} // namespace collision
