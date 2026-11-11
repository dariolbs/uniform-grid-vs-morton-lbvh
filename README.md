# Collision broad-phase baselines

Small, sequential C++17 implementations for studying broad-phase collision
detection. The input objects are 2D axis-aligned bounding boxes (AABBs); a
pair is reported when the two boxes overlap. Edge and point contact count as
overlap.

This is a correctness/learning baseline, not yet the parallel implementation
described in the project proposal.

## Implementations

- **Uniform grid** (`src/uniform_grid.cpp`): inserts every AABB into every
  grid cell it touches. Pairs sharing a cell are tested for AABB overlap, then
  sorted and deduplicated. The cell size is an input parameter: small cells
  increase the number of cells visited by large boxes; large cells increase
  the number of occupants and pair tests.
- **Morton BVH** (`src/morton_bvh.cpp`): computes a 32-bit Morton code (16 bits
  per axis) for each box center, sorts by `(code, input index)`, and builds a
  binary hierarchy by recursively splitting at common Morton prefixes. Equal
  codes are split at the midpoint. This keeps the code approachable; it is a
  sequential Morton-prefix baseline rather than a parallel Karras LBVH builder.
  Each box queries the hierarchy, and only higher-index matches are emitted.
- **Brute force** (`src/brute_force.cpp`): the reference checks all
  `n(n-1)/2` pairs. `validate_broadphase` runs a broadphase implementation and
  compares its result with this oracle; the tests use it for both the grid and
  the BVH.

## Build, test, run

```sh
make
make test
./build/broadphase_demo
```

Use `make clean` to remove compiled files. The only build dependency is a
C++17 compiler and GNU Make.

The tests cover empty/single-object scenes, overlap and contact, negative
coordinates, duplicate Morton codes, invalid inputs, and seeded random scenes.
