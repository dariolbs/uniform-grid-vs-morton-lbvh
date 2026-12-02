#include "collision/benchmark_config.hpp"
#include "collision/morton_bvh.hpp"
#include "collision/uniform_grid.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <random>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace {

using Clock = std::chrono::steady_clock;
using collision::Aabb;
using collision::Pairs;

constexpr double cell_size = 1.0;
constexpr std::size_t default_repetitions = 11;
constexpr std::size_t phase_count = 13;

enum class SceneKind { uniform, clustered, variable_size };
enum class ImplementationKind {
    uniform_grid,
    morton_lbvh,
    morton_bvh_sequential
};

struct SceneConfig {
    SceneKind kind;
    const char* name;
};

struct BenchmarkConfig {
    ImplementationKind kind;
    const char* name;
    std::size_t threads;
};

struct Timings {
    double validation{};
    double center_bounds{};
    double code_generation{};
    double sorting{};
    double topology{};
    double bounds{};
    double range_precompute{};
    double insertion{};
    double merge{};
    double worker_map_cleanup{};
    double pair_generation{};
    double finalization{};
    double cleanup{};

    std::array<double, phase_count> values() const {
        return {validation,
                center_bounds,
                code_generation,
                sorting,
                topology,
                bounds,
                range_precompute,
                insertion,
                merge,
                worker_map_cleanup,
                pair_generation,
                finalization,
                cleanup};
    }
};

struct Sample {
    double total_ms{};
    double profiled_total_ms{};
    Timings timings;
};

struct Options {
    std::size_t repetitions = default_repetitions;
    std::vector<std::size_t> sizes{10000, 40000, 80000};
    std::vector<SceneConfig> scenes{
        {SceneKind::uniform, "uniform"},
        {SceneKind::clustered, "clustered"},
        {SceneKind::variable_size, "variable_size"}};
    std::string output_path;
};

double elapsed_ms(Clock::time_point start, Clock::time_point stop) {
    return std::chrono::duration<double, std::milli>(stop - start).count();
}

std::size_t parse_positive_size(const std::string& value,
                                const char* option_name) {
    std::size_t parsed{};
    const char* begin = value.data();
    const char* end = begin + value.size();
    const auto result = std::from_chars(begin, end, parsed);
    if (result.ec != std::errc{} || result.ptr != end || parsed == 0) {
        throw std::invalid_argument(std::string("Invalid value for ") +
                                    option_name + ": " + value);
    }
    return parsed;
}

std::vector<std::string> split_csv_values(const std::string& value) {
    std::vector<std::string> result;
    std::istringstream input(value);
    std::string item;
    while (std::getline(input, item, ',')) {
        if (item.empty()) {
            throw std::invalid_argument("Empty value in comma-separated list");
        }
        result.push_back(item);
    }
    return result;
}

SceneConfig parse_scene(const std::string& value) {
    if (value == "uniform") return {SceneKind::uniform, "uniform"};
    if (value == "clustered") return {SceneKind::clustered, "clustered"};
    if (value == "variable_size") {
        return {SceneKind::variable_size, "variable_size"};
    }
    throw std::invalid_argument("Unknown scene: " + value);
}

Options parse_options(int argc, char** argv) {
    Options options;
    for (int i = 1; i < argc; ++i) {
        const std::string argument = argv[i];
        if (argument == "--help" || argument == "-h") {
            std::cout
                << "Usage: broadphase_benchmark [options]\n"
                   "  --output PATH          Write CSV to PATH (default: stdout)\n"
                   "  --repetitions N        Timed repetitions per configuration "
                   "(default: 11)\n"
                   "  --sizes N[,N...]       Object counts "
                   "(default: 10000,40000,80000)\n"
                   "  --scenes NAME[,NAME...] Scene types: uniform, clustered, "
                   "variable_size\n";
            std::exit(0);
        }

        if (argument == "--output" || argument == "--repetitions" ||
            argument == "--sizes" || argument == "--scenes") {
            if (i + 1 >= argc) {
                throw std::invalid_argument("Missing value for " + argument);
            }
            const std::string value = argv[++i];
            if (argument == "--output") {
                options.output_path = value;
            } else if (argument == "--repetitions") {
                options.repetitions =
                    parse_positive_size(value, "--repetitions");
            } else if (argument == "--sizes") {
                options.sizes.clear();
                for (const std::string& size : split_csv_values(value)) {
                    options.sizes.push_back(parse_positive_size(size, "--sizes"));
                }
            } else {
                options.scenes.clear();
                for (const std::string& scene : split_csv_values(value)) {
                    options.scenes.push_back(parse_scene(scene));
                }
            }
        } else {
            throw std::invalid_argument("Unknown argument: " + argument);
        }
    }
    return options;
}

std::vector<Aabb> make_scene(std::size_t count, const SceneConfig& config,
                             std::uint64_t seed) {
    std::mt19937_64 random(seed);
    std::uniform_real_distribution<double> uniform_position(-500.0, 500.0);
    std::uniform_real_distribution<double> extent(0.1, 0.9);
    std::uniform_real_distribution<double> variable_extent(0.1, 3.0);
    std::normal_distribution<double> cluster_offset(0.0, 35.0);
    constexpr std::array<std::pair<double, double>, 4> cluster_centers{{
        {-150.0, -150.0}, {-150.0, 150.0}, {150.0, -150.0}, {150.0, 150.0}}};

    std::vector<Aabb> boxes;
    boxes.reserve(count);
    for (std::size_t i = 0; i < count; ++i) {
        double x{};
        double y{};
        double width{};
        double height{};
        switch (config.kind) {
        case SceneKind::uniform:
            x = uniform_position(random);
            y = uniform_position(random);
            width = extent(random);
            height = extent(random);
            break;
        case SceneKind::clustered: {
            const std::size_t cluster = i % cluster_centers.size();
            x = cluster_centers[cluster].first + cluster_offset(random);
            y = cluster_centers[cluster].second + cluster_offset(random);
            width = extent(random);
            height = extent(random);
            break;
        }
        case SceneKind::variable_size:
            x = uniform_position(random);
            y = uniform_position(random);
            width = variable_extent(random);
            height = variable_extent(random);
            break;
        }
        boxes.push_back({{x, y}, {x + width, y + height}});
    }
    return boxes;
}

std::vector<BenchmarkConfig>
make_configurations(const std::vector<std::size_t>& thread_counts) {
    std::vector<BenchmarkConfig> configurations;
    configurations.reserve(thread_counts.size() * 2 + 1);
    for (const std::size_t threads : thread_counts) {
        configurations.push_back(
            {ImplementationKind::uniform_grid, "uniform_grid", threads});
        configurations.push_back(
            {ImplementationKind::morton_lbvh, "morton_lbvh", threads});
    }
    configurations.push_back({ImplementationKind::morton_bvh_sequential,
                              "morton_bvh_sequential", 1});
    return configurations;
}

Pairs run(const BenchmarkConfig& config, const std::vector<Aabb>& boxes,
          collision::UniformGridTimings* grid_timings,
          collision::MortonBvhTimings* bvh_timings) {
    if (config.kind == ImplementationKind::uniform_grid) {
        if (config.threads == 1) {
            return collision::uniform_grid_pairs(boxes, cell_size, grid_timings);
        }
        return collision::uniform_grid_pairs_parallel(
            boxes, cell_size, config.threads, grid_timings);
    }
    if (config.kind == ImplementationKind::morton_lbvh) {
        return collision::morton_bvh_pairs_parallel(boxes, config.threads,
                                                    bvh_timings);
    }
    return collision::morton_bvh_pairs(boxes);
}

Timings collect_timings(const BenchmarkConfig& config,
                        const collision::UniformGridTimings& grid,
                        const collision::MortonBvhTimings& bvh) {
    Timings result;
    if (config.kind == ImplementationKind::uniform_grid) {
        result.validation = grid.validation_ms;
        result.range_precompute = grid.range_precompute_ms;
        result.insertion = grid.insertion_ms;
        result.merge = grid.merge_ms;
        result.worker_map_cleanup = grid.worker_map_cleanup_ms;
        result.pair_generation = grid.pair_generation_ms;
        result.finalization = grid.finalization_ms;
        result.cleanup = grid.cleanup_ms;
    } else {
        result.validation = bvh.validation_ms;
        result.center_bounds = bvh.center_bounds_ms;
        result.code_generation = bvh.code_generation_ms;
        result.sorting = bvh.sorting_ms;
        result.topology = bvh.topology_ms;
        result.bounds = bvh.bounds_ms;
        result.pair_generation = bvh.pair_generation_ms;
        result.finalization = bvh.finalization_ms;
        result.cleanup = bvh.cleanup_ms;
    }
    return result;
}

void verify_result(const Pairs& actual, const Pairs& expected,
                   const BenchmarkConfig& config) {
    if (actual != expected) {
        throw std::runtime_error(std::string(config.name) +
                                 " differs from the sequential grid oracle");
    }
}

void write_header(std::ostream& output) {
    output << "scene,n,implementation,threads,hardware_threads,repetition,"
              "seed,cell_size,"
              "pair_count,total_ms,profiled_total_ms,validation_ms,"
              "center_bounds_ms,code_generation_ms,sorting_ms,topology_ms,"
              "bounds_ms,range_precompute_ms,insertion_ms,merge_ms,"
              "worker_map_cleanup_ms,pair_generation_ms,finalization_ms,"
              "cleanup_ms\n";
}

void write_sample(std::ostream& output, const SceneConfig& scene,
                  std::size_t count, const BenchmarkConfig& config,
                  unsigned int hardware_threads, std::size_t repetition,
                  std::uint64_t seed,
                  std::size_t pair_count, const Sample& sample) {
    output << scene.name << ',' << count << ',' << config.name << ','
           << config.threads << ',' << hardware_threads << ',' << repetition
           << ',' << seed << ','
           << std::fixed << std::setprecision(3) << cell_size << ','
           << pair_count << ',' << sample.total_ms << ','
           << sample.profiled_total_ms;
    for (const double value : sample.timings.values()) {
        output << ',' << value;
    }
    output << '\n';
}

void benchmark_scene(std::ostream& output, const SceneConfig& scene,
                     std::size_t count, std::size_t repetitions,
                     const std::vector<BenchmarkConfig>& configurations,
                     std::uint64_t seed, unsigned int hardware_threads) {
    const std::vector<Aabb> boxes = make_scene(count, scene, seed);
    const Pairs expected = collision::uniform_grid_pairs(boxes, cell_size);

    // Warm up both uninstrumented and instrumented calls before recording data.
    for (const BenchmarkConfig& config : configurations) {
        verify_result(run(config, boxes, nullptr, nullptr), expected, config);
        collision::UniformGridTimings grid_timings;
        collision::MortonBvhTimings bvh_timings;
        verify_result(run(config, boxes, &grid_timings, &bvh_timings), expected,
                      config);
    }

    std::vector<std::vector<Sample>> samples(
        configurations.size(), std::vector<Sample>(repetitions));

    // Rotate configuration order on each repetition to reduce order bias.
    for (std::size_t repetition = 0; repetition < repetitions; ++repetition) {
        for (std::size_t offset = 0; offset < configurations.size(); ++offset) {
            const std::size_t index =
                (repetition + offset) % configurations.size();
            const BenchmarkConfig& config = configurations[index];
            const auto start = Clock::now();
            const Pairs actual = run(config, boxes, nullptr, nullptr);
            const auto stop = Clock::now();
            verify_result(actual, expected, config);
            samples[index][repetition].total_ms = elapsed_ms(start, stop);
        }
    }

    // Collect phase timings separately so instrumentation does not contaminate
    // the primary end-to-end timing samples.
    for (std::size_t repetition = 0; repetition < repetitions; ++repetition) {
        for (std::size_t offset = 0; offset < configurations.size(); ++offset) {
            const std::size_t index =
                (repetition + offset) % configurations.size();
            const BenchmarkConfig& config = configurations[index];
            collision::UniformGridTimings grid_timings;
            collision::MortonBvhTimings bvh_timings;
            const auto start = Clock::now();
            const Pairs actual =
                run(config, boxes, &grid_timings, &bvh_timings);
            const auto stop = Clock::now();
            verify_result(actual, expected, config);
            Sample& sample = samples[index][repetition];
            sample.profiled_total_ms = elapsed_ms(start, stop);
            sample.timings =
                collect_timings(config, grid_timings, bvh_timings);
        }
    }

    for (std::size_t config_index = 0;
         config_index < configurations.size(); ++config_index) {
        for (std::size_t repetition = 0; repetition < repetitions; ++repetition) {
            write_sample(output, scene, count, configurations[config_index],
                         hardware_threads, repetition, seed, expected.size(),
                         samples[config_index][repetition]);
        }
    }
}

} // namespace

int main(int argc, char** argv) {
    try {
        const Options options = parse_options(argc, argv);
        std::ofstream file_output;
        std::ostream* output = &std::cout;
        if (!options.output_path.empty()) {
            file_output.open(options.output_path);
            if (!file_output) {
                throw std::runtime_error("Cannot open output file: " +
                                         options.output_path);
            }
            output = &file_output;
        }

        const unsigned int hardware_threads =
            std::thread::hardware_concurrency();
        const std::vector<std::size_t> thread_counts =
            collision::benchmark::thread_counts_for_hardware(hardware_threads);
        const std::vector<BenchmarkConfig> configurations =
            make_configurations(thread_counts);

        write_header(*output);
        for (const SceneConfig& scene : options.scenes) {
            for (const std::size_t count : options.sizes) {
                const std::uint64_t seed =
                    60241u + static_cast<std::uint64_t>(count) * 17u +
                    static_cast<std::uint64_t>(scene.kind);
                benchmark_scene(*output, scene, count, options.repetitions,
                                configurations, seed, hardware_threads);
            }
        }
    } catch (const std::exception& error) {
        std::cerr << "BENCHMARK FAILURE: " << error.what() << '\n';
        return 1;
    }
    return 0;
}
