# `src/geometry/octree/morton/`

Vulkan-free canonical Morton spatial index and deterministic traversal-order
helpers for Phase 6B Task A. The module is a derived spatial view over the
existing octree and chunk lattice: it never stores Morton values in
`OctreeNode`, changes `ChunkKey`/manifest serialization, modifies persistent
bytes or touches the raymarch node record.

**API reference:** [API.md](API.md)  
**Contract:** [`docs/specs/morton_spatial_index.md`](../../../../docs/specs/morton_spatial_index.md)

## Contents

| File | Purpose |
|---|---|
| `MortonOrder.hpp` | Traversal-order enum: default `Canonical`, optional explicit `CyclicDepth` (fixed per-level XYZ→YZX→ZXY axis-bit rotation) and `CyclicGrayCode` (fixed face-adjacent octant cycle `0→1→3→2→6→7→5→4→0`), plus name helper. No camera-relative/adaptive rotation. |
| `MortonInterval.hpp` | Inclusive fixed-depth ordering-code interval `[first, last]` with validity, count and containment helpers. |
| `MortonCode.hpp/.cpp` | Canonical hierarchical Morton key: 3-bit octant digits in `CUBE_CORNERS` x/y/z bit order, depth 0..21 in one 64-bit code; encode/decode local integer coordinates and octant paths, parent/child/ancestor/prefix operations, fixed-depth code, deterministic path comparator and overflow rejection. |
| `MortonTraversalOrder.hpp/.cpp` | Session-constant ordering policy over canonical keys: canonical/default and optional fixed cyclic permutations; hierarchical comparator (ancestor-first, order-digit divergence), ordered code, prefix interval, parent/child interval queries and ordered child octants. |
| `MortonLattice.hpp/.cpp` | World-space cubic integer lattice frame (root min/edge/maxDepth): local integer coordinate encode, octree-aligned cube conversion with tolerance and bounds verification, cell world bounds decoding, negative-world half-open point floor lookup and root-expansion frame transformation matching `Octree::expand`. |
| `ChunkMortonMapping.hpp/.cpp` | Derived mapping between existing `ChunkKey`/`ChunkStoreManifest` lattice and `MortonCode` without serialized-format changes: centered signed default window, dyadic `windowBits + chunkLevel` / fixed `windowBits` depths, encode/decode round-trip, bounds and manifest validation; no changes to `ChunkKey`, manifest bytes, store paths or files. |

## Canonical identity and optional orders

- **Canonical Morton is the stable spatial identity and default order.**
  Coordinates are local non-negative lattice indices `[0, 2^depth)`; each
  octant digit is `(x_bit << 2) | (y_bit << 1) | z_bit`, matching
  `CUBE_CORNERS`/`BoundingCube::getChildIndex`. Depth `d` uses `3*d` bits;
  depths 0..21 are supported in one `uint64_t` and deeper requests fail
  explicitly (no truncation).
- **Camera priority is not part of this module.** `MortonTraversalOrder`
  contains no camera, position or direction input.
- **Optional fixed cyclic orders are default-off and session-constant.**
  `CyclicDepth` applies a fixed per-bit-group level rotation
  `XYZ→YZX→ZXY→XYZ` to the three axis bits; `CyclicGrayCode` applies a fixed
  face-adjacent octant permutation. Both are bijections per digit and preserve
  hierarchical prefix contiguity when the same explicit order object is used
  consistently. They are never enabled by default and change traversal order
  only; canonical `MortonCode` remains unchanged. Full 3D Hilbert traversal
  with recursive orientation/reversal state is **not implemented** (see the
  spec/report risks and deferred status).
- **Chunk/manifest mapping uses a signed centered window.** By default a
  dyadic manifest uses 9 window bits × 4096 half-width per level so
  `chunkLevel 0..12` maps to Morton depth 9..21; fixed manifests use 12 bits
  at level 0. Callers may supply an explicit window width and signed
  `gridOrigin`. Keys outside the window or invalid for the manifest are
  rejected; persisted bytes are unchanged.

## Verification

`scripts/test_morton_spatial_index.sh` runs the standalone CPU suite
(`tests/morton_spatial_index_test.cpp`): canonical bijection/octant-path
round-trips, exhaustive small-depth and sampled depth-21 bijections, boundary/
negative/overflow rejection, prefix interval contiguity/partitioning for all
three orders, insertion-order determinism, `ChunkKey`/manifest round-trips,
negative grid coordinates, serialization-byte invariance, aligned cube/root
expansion checks and Gray-cycle face adjacency.

`scripts/bench_morton_spatial_index.sh` writes measured wall-clock costs and
dense 64³ traversal locality metrics (canonical vs cyclic depth vs cyclic
Gray-cycle) to `logs/camera-prioritized-morton/task-a/morton_benchmark.json`.
No cyclic order is enabled by these measurements; the benchmark is evidence
for future optional policy only.
