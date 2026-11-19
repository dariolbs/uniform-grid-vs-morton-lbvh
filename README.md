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
The parallel grid is checked against brute force. The benchmark compares
sequential and parallel grid timings on seeded uniform scenes, including
per-phase medians for validation, insertion, map merging, pair generation, and
cleanup. Pass a `UniformGridTimings` pointer to either grid function to collect
the optional phase breakdown for a single call. Benchmark thread counts are
selected from `std::thread::hardware_concurrency()`: the sequential baseline
plus up to the three largest powers of two supported by the reported
concurrency. The tests cover this selection rule and compare the parallel
Morton LBVH against brute force, including repeated Morton codes and larger
seeded scenes.
