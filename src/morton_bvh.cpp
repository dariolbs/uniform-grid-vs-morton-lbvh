#include "collision/morton_bvh.hpp"

#include <algorithm>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <utility>
#include <vector>

namespace collision {
namespace {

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
    std::size_t box_index = no_node;

    bool is_leaf() const { return box_index != no_node; }
};

std::uint32_t quantize(double value, double min_value, double max_value) {
    if (min_value == max_value) return 0;
    const double normalized = std::clamp((value - min_value) /
                                             (max_value - min_value),
                                         0.0, 1.0);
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

} // namespace collision
