#include "collision/morton_bvh.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <exception>
#include <iterator>
#include <limits>
#include <memory>
#include <stdexcept>
#include <thread>
#include <utility>
#include <vector>

namespace collision {
namespace {

using Clock = std::chrono::steady_clock;

constexpr std::size_t no_node = std::numeric_limits<std::size_t>::max();
constexpr std::uint32_t morton_axis_max = (1u << 16) - 1;

struct MortonEntry {
    std::uint32_t code;
    std::size_t box_index;
};

struct Node {
    Aabb bounds;
    std::size_t left = no_node;
    std::size_t right = no_node;
    std::size_t parent = no_node;
    std::size_t box_index = no_node;

    bool is_leaf() const { return box_index != no_node; }
};

double elapsed_ms(Clock::time_point start) {
    return std::chrono::duration<double, std::milli>(Clock::now() - start)
        .count();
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

std::uint32_t quantize(double value, double min_value, double max_value) {
    if (min_value == max_value) return 0;
    // Subtracting opposite-sign, extreme finite endpoints can overflow.
    // Halving all operands first preserves the ratio while keeping the
    // intermediate values finite.
    const bool spans_zero = min_value < 0.0 && max_value > 0.0;
    const double numerator =
        spans_zero ? value * 0.5 - min_value * 0.5 : value - min_value;
    const double denominator =
        spans_zero ? max_value * 0.5 - min_value * 0.5
                   : max_value - min_value;
    const double ratio = numerator / denominator;
    if (!std::isfinite(ratio)) {
        throw std::overflow_error("Morton coordinate cannot be quantized");
    }
    const double normalized = std::clamp(ratio, 0.0, 1.0);
    return static_cast<std::uint32_t>(normalized * morton_axis_max);
}

std::uint32_t spread_bits(std::uint32_t value) {
    value &= 0x0000ffffu;
    value = (value | (value << 8)) & 0x00FF00FFu;
    value = (value | (value << 4)) & 0x0F0F0F0Fu;
    value = (value | (value << 2)) & 0x33333333u;
    value = (value | (value << 1)) & 0x55555555u;
    return value;
}

std::uint32_t morton_code(const Vec2& point, const Aabb& center_bounds) {
    const std::uint32_t x = quantize(point.x, center_bounds.min.x,
                                    center_bounds.max.x);
    const std::uint32_t y = quantize(point.y, center_bounds.min.y,
                                    center_bounds.max.y);
    return (spread_bits(x) << 1) | spread_bits(y);
}

unsigned common_prefix(std::uint32_t a, std::uint32_t b) {
    const std::uint32_t difference = a ^ b;
    if (difference == 0) return 32;
    unsigned count = 0;
    for (std::uint32_t mask = 1u << 31; (difference & mask) == 0;
         mask >>= 1) {
        ++count;
    }
    return count;
}

unsigned common_prefix(std::size_t a, std::size_t b) {
    const std::size_t difference = a ^ b;
    if (difference == 0) {
        return static_cast<unsigned>(std::numeric_limits<std::size_t>::digits);
    }
    unsigned count = 0;
    for (std::size_t mask =
             std::size_t{1} << (std::numeric_limits<std::size_t>::digits - 1);
         (difference & mask) == 0; mask >>= 1) {
        ++count;
    }
    return count;
}

class Builder {
public:
    explicit Builder(const std::vector<Aabb>& boxes) : boxes_(boxes) {
        nodes_.reserve(boxes.size() * 2);
    }

    std::vector<Node> build(const std::vector<MortonEntry>& entries) {
        if (!entries.empty()) build_range(entries, 0, entries.size());
        return std::move(nodes_);
    }

private:
    std::size_t build_range(const std::vector<MortonEntry>& entries,
                            std::size_t begin, std::size_t end) {
        const std::size_t node_index = nodes_.size();
        nodes_.emplace_back();

        if (end - begin == 1) {
            const std::size_t box_index = entries[begin].box_index;
            nodes_[node_index].bounds = boxes_[box_index];
            nodes_[node_index].box_index = box_index;
            return node_index;
        }

        const std::uint32_t first_code = entries[begin].code;
        const std::uint32_t last_code = entries[end - 1].code;
        std::size_t split;
        if (first_code == last_code) {
            // Morton quantization can map many different centers to one code.
            split = begin + (end - begin) / 2;
        } else {
            const unsigned prefix = common_prefix(first_code, last_code);
            std::size_t low = begin + 1;
            std::size_t high = end - 1;
            while (low < high) {
                const std::size_t middle = low + (high - low) / 2;
                if (common_prefix(first_code, entries[middle].code) > prefix) {
                    low = middle + 1;
                } else {
                    high = middle;
                }
            }
            split = low;
        }

        const std::size_t left = build_range(entries, begin, split);
        const std::size_t right = build_range(entries, split, end);
        nodes_[node_index].left = left;
        nodes_[node_index].right = right;
        nodes_[node_index].bounds =
            combine(nodes_[left].bounds, nodes_[right].bounds);
        return node_index;
    }

    const std::vector<Aabb>& boxes_;
    std::vector<Node> nodes_;
};

void query(const std::vector<Node>& nodes, std::size_t node_index,
           const Aabb& box, std::size_t box_index, Pairs& pairs) {
    const Node& node = nodes[node_index];
    if (!node.bounds.overlaps(box)) return;
    if (node.is_leaf()) {
        if (node.box_index > box_index) {
            pairs.push_back({box_index, node.box_index});
        }
        return;
    }
    query(nodes, node.left, box, box_index, pairs);
    query(nodes, node.right, box, box_index, pairs);
}

} // namespace

Pairs morton_bvh_pairs(const std::vector<Aabb>& boxes) {
    validate_boxes(boxes);
    if (boxes.empty()) return {};

    Aabb center_bounds{boxes.front().center(), boxes.front().center()};
    for (const Aabb& box : boxes) {
        const Vec2 center = box.center();
        center_bounds.min.x = std::min(center_bounds.min.x, center.x);
        center_bounds.min.y = std::min(center_bounds.min.y, center.y);
        center_bounds.max.x = std::max(center_bounds.max.x, center.x);
        center_bounds.max.y = std::max(center_bounds.max.y, center.y);
    }

    std::vector<MortonEntry> entries;
    entries.reserve(boxes.size());
    for (std::size_t i = 0; i < boxes.size(); ++i) {
        entries.push_back({morton_code(boxes[i].center(), center_bounds), i});
    }
    std::sort(entries.begin(), entries.end(), [](const MortonEntry& a,
                                                  const MortonEntry& b) {
        if (a.code != b.code) return a.code < b.code;
        return a.box_index < b.box_index;
    });

    const std::vector<Node> nodes = Builder(boxes).build(entries);
    Pairs pairs;
    for (std::size_t i = 0; i < boxes.size(); ++i) {
        query(nodes, 0, boxes[i], i, pairs);
    }
    sort_and_unique(pairs);
    return pairs;
}

Pairs morton_bvh_pairs_parallel(const std::vector<Aabb>& boxes,
                                std::size_t thread_count,
                                MortonBvhTimings* timings) {
    if (timings) *timings = {};

    const Clock::time_point validation_start =
        timings ? Clock::now() : Clock::time_point{};
    validate_boxes(boxes);
    if (thread_count == 0) {
        throw std::invalid_argument("Thread count must be positive");
    }
    if (timings) timings->validation_ms = elapsed_ms(validation_start);
    if (boxes.empty()) return {};

    const std::size_t box_count = boxes.size();
    if (box_count >
            static_cast<std::size_t>(
                std::numeric_limits<std::ptrdiff_t>::max()) ||
        box_count > std::numeric_limits<std::size_t>::max() / 2 + 1) {
        throw std::length_error("Too many AABBs for Morton LBVH indices");
    }
    const std::ptrdiff_t signed_box_count =
        static_cast<std::ptrdiff_t>(box_count);

    const Clock::time_point center_bounds_start =
        timings ? Clock::now() : Clock::time_point{};
    Aabb center_bounds{boxes.front().center(), boxes.front().center()};
    for (const Aabb& box : boxes) {
        const Vec2 center = box.center();
        center_bounds.min.x = std::min(center_bounds.min.x, center.x);
        center_bounds.min.y = std::min(center_bounds.min.y, center.y);
        center_bounds.max.x = std::max(center_bounds.max.x, center.x);
        center_bounds.max.y = std::max(center_bounds.max.y, center.y);
    }
    if (timings) {
        timings->center_bounds_ms = elapsed_ms(center_bounds_start);
    }

    const Clock::time_point code_generation_start =
        timings ? Clock::now() : Clock::time_point{};
    std::vector<MortonEntry> entries(box_count);
    parallel_for(box_count, thread_count,
                 [&](std::size_t begin, std::size_t end, std::size_t) {
                     for (std::size_t i = begin; i < end; ++i) {
                         entries[i] = {
                             morton_code(boxes[i].center(), center_bounds), i};
                     }
                 });
    if (timings) {
        timings->code_generation_ms = elapsed_ms(code_generation_start);
    }

    const Clock::time_point sorting_start =
        timings ? Clock::now() : Clock::time_point{};
    std::sort(entries.begin(), entries.end(),
              [](const MortonEntry& a, const MortonEntry& b) {
                  if (a.code != b.code) return a.code < b.code;
                  return a.box_index < b.box_index;
              });
    if (timings) timings->sorting_ms = elapsed_ms(sorting_start);

    const std::size_t leaf_base = box_count - 1;
    const std::size_t node_count = box_count * 2 - 1;
    const std::size_t internal_count = box_count - 1;
    const Clock::time_point topology_start =
        timings ? Clock::now() : Clock::time_point{};
    std::vector<Node> nodes(node_count);
    for (std::size_t i = 0; i < box_count; ++i) {
        Node& leaf = nodes[leaf_base + i];
        leaf.bounds = boxes[entries[i].box_index];
        leaf.box_index = entries[i].box_index;
    }

    const auto delta = [&entries, signed_box_count](std::ptrdiff_t i,
                                                    std::ptrdiff_t j) {
        if (j < 0 || j >= signed_box_count) return -1;
        const std::uint32_t code_difference =
            entries[static_cast<std::size_t>(i)].code ^
            entries[static_cast<std::size_t>(j)].code;
        if (code_difference != 0) {
            return static_cast<int>(common_prefix(
                entries[static_cast<std::size_t>(i)].code,
                entries[static_cast<std::size_t>(j)].code));
        }

        // Morton codes can repeat. The sorted position is a unique tie-breaker,
        // extending the prefix so the radix tree remains well-defined.
        return 32 + static_cast<int>(
                        common_prefix(static_cast<std::size_t>(i),
                                      static_cast<std::size_t>(j)));
    };

    parallel_for(internal_count, thread_count,
                 [&](std::size_t begin, std::size_t end, std::size_t) {
                     for (std::size_t internal = begin; internal < end;
                          ++internal) {
                         const std::ptrdiff_t i =
                             static_cast<std::ptrdiff_t>(internal);
                         const int prefix_next = delta(i, i + 1);
                         const int prefix_previous = delta(i, i - 1);
                         const std::ptrdiff_t direction =
                             prefix_next >= prefix_previous ? 1 : -1;
                         const int minimum_prefix = static_cast<int>(
                             delta(i, i - direction));

                         std::ptrdiff_t max_length = 2;
                         while (delta(i, i + max_length * direction) >
                                minimum_prefix) {
                             if (max_length >
                                 std::numeric_limits<std::ptrdiff_t>::max() /
                                     2) {
                                 throw std::length_error(
                                     "Morton LBVH range is too large");
                             }
                             max_length *= 2;
                         }

                         std::ptrdiff_t length = 0;
                         for (std::ptrdiff_t step = max_length / 2; step >= 1;
                              step /= 2) {
                             if (delta(i, i + (length + step) * direction) >
                                 minimum_prefix) {
                                 length += step;
                             }
                         }

                         const std::ptrdiff_t j = i + length * direction;
                         const int node_prefix = delta(i, j);
                         std::ptrdiff_t split_offset = 0;
                         for (std::ptrdiff_t step = (length + 1) / 2;
                              step > 0;) {
                             const std::ptrdiff_t candidate =
                                 split_offset + step;
                             if (candidate < length &&
                                 delta(i, i + candidate * direction) >
                                     node_prefix) {
                                 split_offset = candidate;
                             }
                             if (step == 1) break;
                             step = (step + 1) / 2;
                         }

                         const std::ptrdiff_t split =
                             i + split_offset * direction +
                             std::min<std::ptrdiff_t>(direction, 0);
                         const std::ptrdiff_t first = std::min(i, j);
                         const std::ptrdiff_t last = std::max(i, j);
                         const std::size_t left =
                             split == first
                                 ? leaf_base +
                                       static_cast<std::size_t>(split)
                                 : static_cast<std::size_t>(split);
                         const std::size_t right =
                             split + 1 == last
                                 ? leaf_base +
                                       static_cast<std::size_t>(split + 1)
                                 : static_cast<std::size_t>(split + 1);

                         nodes[internal].left = left;
                         nodes[internal].right = right;
                         nodes[left].parent = internal;
                         nodes[right].parent = internal;
                     }
                 });

    std::size_t root = leaf_base;
    if (internal_count != 0) {
        bool found_root = false;
        for (std::size_t i = 0; i < internal_count; ++i) {
            if (nodes[i].parent == no_node) {
                root = i;
                found_root = true;
                break;
            }
        }
        if (!found_root) {
            throw std::logic_error("Failed to find Morton LBVH root");
        }
    }
    if (timings) timings->topology_ms = elapsed_ms(topology_start);

    const Clock::time_point bounds_start =
        timings ? Clock::now() : Clock::time_point{};
    if (internal_count != 0) {
        auto arrivals =
            std::make_unique<std::atomic<unsigned char>[]>(internal_count);
        for (std::size_t i = 0; i < internal_count; ++i) {
            arrivals[i].store(0, std::memory_order_relaxed);
        }

        parallel_for(box_count, thread_count,
                     [&](std::size_t begin, std::size_t end, std::size_t) {
                         for (std::size_t leaf_index = begin;
                              leaf_index < end; ++leaf_index) {
                             std::size_t node = leaf_base + leaf_index;
                             std::size_t parent = nodes[node].parent;
                             while (parent != no_node) {
                                 const unsigned char previous =
                                     arrivals[parent].fetch_add(
                                         1, std::memory_order_acq_rel);
                                 if (previous == 0) break;
                                 if (previous != 1) {
                                     throw std::logic_error(
                                         "Invalid Morton LBVH parent count");
                                 }
                                 nodes[parent].bounds =
                                     combine(nodes[nodes[parent].left].bounds,
                                             nodes[nodes[parent].right].bounds);
                                 node = parent;
                                 parent = nodes[node].parent;
                             }
                         }
                     });
    }
    if (timings) timings->bounds_ms = elapsed_ms(bounds_start);

    const Clock::time_point pair_generation_start =
        timings ? Clock::now() : Clock::time_point{};
    const std::size_t worker_count = std::min(box_count, thread_count);
    std::vector<Pairs> worker_pairs(worker_count);
    parallel_for(box_count, worker_count,
                 [&](std::size_t begin, std::size_t end, std::size_t worker) {
                     Pairs& pairs = worker_pairs[worker];
                     for (std::size_t i = begin; i < end; ++i) {
                         query(nodes, root, boxes[i], i, pairs);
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
    if (timings) {
        timings->finalization_ms = elapsed_ms(finalization_start);
    }

    const Clock::time_point cleanup_start =
        timings ? Clock::now() : Clock::time_point{};
    std::vector<MortonEntry>().swap(entries);
    std::vector<Node>().swap(nodes);
    std::vector<Pairs>().swap(worker_pairs);
    if (timings) timings->cleanup_ms = elapsed_ms(cleanup_start);
    return pairs;
}

} // namespace collision
