#include "collision/benchmark_config.hpp"
#include "collision/uniform_grid.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <random>
#include <stdexcept>
#include <thread>
#include <vector>

namespace {

using Clock = std::chrono::steady_clock;
using collision::Aabb;
using collision::Pairs;

constexpr double cell_size = 1.0;
constexpr std::size_t repetitions = 11;
constexpr std::size_t phase_count = 8;
using RepetitionSamples = std::array<double, repetitions>;
using PhaseSamples = std::array<RepetitionSamples, phase_count>;

std::vector<Aabb> make_scene(std::size_t count, std::uint64_t seed) {
    std::mt19937_64 random(seed);
    std::uniform_real_distribution<double> position(-500.0, 500.0);
    std::uniform_real_distribution<double> extent(0.1, 0.9);

    std::vector<Aabb> boxes;
    boxes.reserve(count);
    for (std::size_t i = 0; i < count; ++i) {
        const double x = position(random);
        const double y = position(random);
        boxes.push_back(
            {{x, y}, {x + extent(random), y + extent(random)}});
    }
    return boxes;
}

double quantile(const std::array<double, repetitions>& sorted,
                std::size_t numerator) {
    return sorted[numerator];
}

struct Summary {
    double q1;
    double median;
    double q3;
};

Summary summarize(std::array<double, repetitions> values) {
    std::sort(values.begin(), values.end());
    return {quantile(values, 2), quantile(values, 5), quantile(values, 8)};
}

Pairs run_grid(const std::vector<Aabb>& boxes, std::size_t threads,
              collision::UniformGridTimings* timings = nullptr) {
    if (threads == 1) {
        return collision::uniform_grid_pairs(boxes, cell_size, timings);
    }
    return collision::uniform_grid_pairs_parallel(boxes, cell_size, threads,
                                                  timings);
}

std::array<double, phase_count> phase_values(
    const collision::UniformGridTimings& timings) {
    return {timings.validation_ms, timings.range_precompute_ms,
            timings.insertion_ms, timings.merge_ms,
            timings.worker_map_cleanup_ms, timings.pair_generation_ms,
            timings.finalization_ms, timings.cleanup_ms};
}

} // namespace

int main() {
    try {
        const unsigned int hardware_threads =
            std::thread::hardware_concurrency();
        const std::vector<std::size_t> thread_counts =
            collision::benchmark::thread_counts_for_hardware(
                hardware_threads);
        std::cout << "n,threads,total_q1_ms,total_median_ms,total_q3_ms,speedup,"
                     "profiled_total_ms,validation_ms,range_precompute_ms,"
                     "insertion_ms,merge_ms,worker_map_cleanup_ms,"
                     "pair_generation_ms,finalization_ms,cleanup_ms\n";
        for (const std::size_t count : {10000u, 40000u, 80000u}) {
            const std::vector<Aabb> boxes = make_scene(count, 60241 + count);
            const Pairs expected = collision::uniform_grid_pairs(boxes,
                                                                 cell_size);
            std::vector<RepetitionSamples> samples(thread_counts.size());
            std::vector<RepetitionSamples> profiled_total(thread_counts.size());
            std::vector<PhaseSamples> phase_samples(thread_counts.size());

            // Warm every implementation before collecting measurements.
            for (const std::size_t threads : thread_counts) {
                const Pairs actual = run_grid(boxes, threads);
                if (actual != expected) {
                    throw std::runtime_error(
                        "grid differs from sequential grid");
                }
                collision::UniformGridTimings ignored_timings;
                const Pairs profiled =
                    run_grid(boxes, threads, &ignored_timings);
                if (profiled != expected) {
                    throw std::runtime_error(
                        "profiled grid differs from sequential grid");
                }
            }

            // Rotate execution order across repetitions to reduce systematic
            // bias from always timing the same configuration first.
            for (std::size_t repetition = 0; repetition < repetitions;
                 ++repetition) {
                for (std::size_t offset = 0; offset < thread_counts.size();
                     ++offset) {
                    const std::size_t configuration =
                        (repetition + offset) % thread_counts.size();
                    const std::size_t threads = thread_counts[configuration];
                    const auto start = Clock::now();
                    const Pairs actual = run_grid(boxes, threads);
                    const auto stop = Clock::now();
                    if (actual != expected) {
                        throw std::runtime_error(
                            "output changed during benchmark repetitions");
                    }
                    samples[configuration][repetition] =
                        std::chrono::duration<double, std::milli>(stop - start)
                            .count();
                }
            }

            // Collect a separate profiled pass: the normal total-time samples
            // above remain free of phase-timing instrumentation.
            for (std::size_t repetition = 0; repetition < repetitions;
                 ++repetition) {
                for (std::size_t offset = 0; offset < thread_counts.size();
                     ++offset) {
                    const std::size_t configuration =
                        (repetition + offset) % thread_counts.size();
                    const std::size_t threads = thread_counts[configuration];
                    collision::UniformGridTimings timings;
                    const auto start = Clock::now();
                    const Pairs actual =
                        run_grid(boxes, threads, &timings);
                    const auto stop = Clock::now();
                    if (actual != expected) {
                        throw std::runtime_error(
                            "profiled output differs from the reference");
                    }
                    profiled_total[configuration][repetition] =
                        std::chrono::duration<double, std::milli>(stop - start)
                            .count();
                    const auto values = phase_values(timings);
                    for (std::size_t phase = 0; phase < phase_count; ++phase) {
                        phase_samples[configuration][phase][repetition] =
                            values[phase];
                    }
                }
            }

            const Summary sequential = summarize(samples[0]);
            for (std::size_t configuration = 0;
                 configuration < thread_counts.size(); ++configuration) {
                const Summary summary = summarize(samples[configuration]);
                const Summary profiled =
                    summarize(profiled_total[configuration]);
                const double speedup = sequential.median / summary.median;
                std::cout << count << ',' << thread_counts[configuration] << ','
                          << std::fixed << std::setprecision(3) << summary.q1
                          << ',' << summary.median << ',' << summary.q3 << ','
                          << speedup << ',' << profiled.median;
                for (std::size_t phase = 0; phase < phase_count; ++phase) {
                    std::array<double, repetitions> phase_values_for_config{};
                    for (std::size_t repetition = 0;
                         repetition < repetitions; ++repetition) {
                        phase_values_for_config[repetition] =
                            phase_samples[configuration][phase][repetition];
                    }
                    std::cout << ','
                              << summarize(phase_values_for_config).median;
                }
                std::cout << '\n';
            }
        }
    } catch (const std::exception& error) {
        std::cerr << "BENCHMARK FAILURE: " << error.what() << '\n';
        return 1;
    }
}
