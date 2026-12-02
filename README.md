# Collision broad-phase baselines

Small C++17 implementations for studying broad-phase collision detection. The
input objects are 2D axis-aligned bounding boxes (AABBs); a pair is reported
when the two boxes overlap. Edge and point contact count as overlap.

## Implementations

- **Uniform grid** (`src/uniform_grid.cpp`): inserts every AABB into every
  grid cell it touches. Pairs sharing a cell are tested for AABB overlap, then
  sorted and deduplicated. The cell size is an input parameter: small cells
  increase the number of cells visited by large boxes; large cells increase
  the number of occupants and pair tests.
- **Parallel uniform grid**: `uniform_grid_pairs_parallel` uses worker-local
  cell maps and pair buffers. Map merging and final sorting/deduplication are
  still sequential; this is an initial correctness/performance prototype.
- **Morton BVH** (`src/morton_bvh.cpp`): computes a 32-bit Morton code (16 bits
  per axis) for each box center, sorts by `(code, input index)`, and builds a
  binary hierarchy by recursively splitting at common Morton prefixes. Equal
  codes are split at the midpoint. This is the sequential Morton-prefix
  baseline. Each box queries the hierarchy, and only higher-index matches are
  emitted.
- **Parallel Morton LBVH** (`morton_bvh_pairs_parallel`): generates Morton
  codes in parallel, sorts them, constructs the binary radix-tree topology in
  parallel, propagates bounds bottom-up, and queries the tree in parallel.
  Duplicate Morton codes are disambiguated by sorted position. Sorting and
  final pair ordering/deduplication remain sequential. Optional timings report
  validation, center bounds, code generation, sorting, topology, bounds,
  pair generation, finalization, and cleanup separately.
- **Brute force** (`src/brute_force.cpp`): the reference checks all
  `n(n-1)/2` pairs. `validate_broadphase` runs a broadphase implementation and
  compares its result with this oracle; the tests use it for both the grid and
  the BVH.

## Build, test, run

```sh
make
make test
make benchmark
./build/broadphase_demo
```

Use `make clean` to remove compiled files. The only build dependency is a
C++17 compiler and GNU Make.

The tests cover empty/single-object scenes, overlap and contact, negative
coordinates, duplicate Morton codes, invalid inputs, and seeded random scenes.
The parallel grid and Morton LBVH are checked against brute force.

`make benchmark` builds and runs a comparative benchmark for the sequential and
parallel uniform grid, the sequential Morton BVH, and the parallel Morton LBVH.
It uses the same seeded scenes for all implementations: uniform positions,
clustered positions, and uniform positions with variable object sizes. By
default it tests 10k, 40k, and 80k AABBs with 11 repetitions and the sequential
baseline plus up to the three largest supported power-of-two thread counts.
The cell size is 1.0. Uniform scenes use positions in `[-500, 500]` and
extents in `[0.1, 0.9]`; clustered scenes use four Gaussian clusters centered
at `(±150, ±150)` with standard deviation 35 and the same extents; variable-size
scenes use uniform positions and extents in `[0.1, 3.0]`. Seeds are derived
deterministically from the scene kind and object count.
The benchmark verifies every result against the sequential grid oracle, warms
each configuration, rotates execution order between repetitions, and writes
one raw CSV row per repetition. End-to-end samples are collected separately
from instrumented phase timings. Phase columns that are not available for a
given implementation are zero. Save results without replacing the existing
grid-only data with:

```sh
make -s benchmark > benchmark-results/broadphase_benchmark.csv
```

For a short smoke run, the executable accepts `--repetitions`, `--sizes`, and
`--scenes`; for example:

```sh
./build/broadphase_benchmark --repetitions 1 --sizes 500 --scenes uniform
```

The previous grid-only benchmark remains available as `make benchmark-grid`.
