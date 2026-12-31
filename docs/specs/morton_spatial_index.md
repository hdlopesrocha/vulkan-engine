# Canonical Morton spatial index (Phase 6B Task A)

Status: **Task A implemented** for Phase 6B. This module is a derived,
Vulkan-free spatial index. It does not store Morton values in `OctreeNode`,
does not modify `ChunkKey`/manifest serialization or persistent formats, does
not touch Phase 5B files, and is not yet used by camera traversal or streaming
(Tasks B+). Automatic/default-on paging remains disabled.

Architecture contract: `docs/camera_prioritized_morton_progressive_sdf_rendering_architecture.tex` (Phase 6A).
Task A implementation report: `docs/camera_prioritized_morton_task_a_implementation.tex`.

## Canonical identity

- A cell path is a sequence of canonical 3-bit octant digits from the octree
  root, `(x_bit << 2) | (y_bit << 1) | z_bit`, matching `CUBE_CORNERS` and
  `BoundingCube::getChildIndex`.
- A depth-`d` cell has `d` bits per axis (`3*d` code bits). `MortonCode`
  supports depths `0..21` in one `uint64_t` (63 bits); deeper/out-of-range
  requests fail explicitly and never truncate.
- The canonical code is camera-independent spatial identity. Priority and
  scheduling are separate concerns and do not modify the code.
- Local lattice coordinates are non-negative `[0, 2^depth)` within a
  `MortonLattice` frame. World coordinates may be negative through the frame
  origin; half-open floor lookup uses double arithmetic.
- Octree cube conversion verifies dyadic edge length, alignment and rebuilt
  bounds within a relative world tolerance. Root expansion matches
  `Octree::expand`: doubling the root places the old root in child octant
  `oldRootOctant` and prepends that canonical digit to every old path,
  preserving world bounds while depth increases by one.

## Hierarchical prefix and interval operations

For an explicit `MortonTraversalOrder` and `targetDepth >= key.depth()`:

- `tryOrderedCode` pads the ordered digit sequence with zero low bits.
- `tryInterval` returns the inclusive contiguous interval
  `[prefix << remainingBits, (prefix + 1) << remainingBits - 1]` of all
  fixed-depth codes sharing the key prefix.
- Child intervals partition the parent interval exactly; `tryParentInterval`
  returns the parent interval; `tryOrderedChildOctants` reports traversal
  order of canonical spatial children at the parent's bit-group level.
- `compare` orders prefix ancestors before descendants and by first differing
  ordered digit otherwise, avoiding the ancestor/first-child fixed-code
  collision.
- Deterministic ordering is independent of insertion order and container
  iteration.

## Optional fixed cyclic traversal orders

- `CyclicDepth` rotates the three axis bits per bit-group level:
  `XYZ → YZX → ZXY → XYZ` (period 3, keyed only by level).
- `CyclicGrayCode` maps spatial octants to the fixed face-adjacent cycle
  `0 → 1 → 3 → 2 → 6 → 7 → 5 → 4 → 0` (each consecutive pair, including
  last→first, shares a cube face).
- Both are explicit, default-off, session-constant `MortonTraversalOrder`
  instances. Canonical remains the default. They preserve digit bijectivity
  and hierarchical prefix contiguity for a fixed uniform permutation per
  level. They change traversal ordering only, never canonical `MortonCode`,
  chunk identity or storage.
- Camera-relative/adaptive rotation is forbidden (non-deterministic across
  frames/passes and breaks simple prefix intervals/stable identity).
- Full 3D Hilbert traversal (including recursive direction/orientation
  reversal per octant) is **not implemented** and deferred; risks are
  orientation state, prefix/range complexity, encode/decode cost and
  allocator/residency compatibility. Any revisit requires measured
  locality/jump/encode/range benchmarks and review.

## `ChunkKey`/manifest lattice integration

`ChunkMortonMapping` consumes `ChunkStoreManifest` and maps existing signed
integer `gridX/Y/Z`/`chunkLevel` keys without changing manifest bytes, key
hash/ordering, store paths, headers or payloads.

- Root window: `windowBits` chunkLevel-0 cells per axis around a signed
  `gridOrigin` (default centered at `-2^(windowBits-1)` per axis, supporting
  negative grid coordinates). Root world min is
  `latticeOrigin + gridOrigin * chunkSize`; root edge is
  `chunkSize * 2^windowBits`.
- Defaults: dyadic `windowBits = 9` so chunk levels `0..12` map to Morton
  depths `9..21`; fixed policy `windowBits = 12` (all chunk cells at depth
  12). Explicit window bits must keep maximum depth `<= 21`.
- Dyadic level `L` maps depth `windowBits + L`; local coordinate is
  `grid - gridOrigin * 2^L`. Fixed maps level 0 at depth `windowBits`; local
  coordinate is `grid - gridOrigin`.
- Encode validates via `manifest.validateKey`, rejects out-of-window keys and
  reports a diagnostic. Decode reconstructs the key with the caller-supplied
  layer id and validates through the manifest. Morton world bounds match
  `ChunkStoreManifest::boundsForKey` within float tolerance.
- Existing anchor spacing and parse-time validation remain unchanged.

## Verification and measured benchmark

- `scripts/test_morton_spatial_index.sh` runs 74,112 CPU checks:
  bijections (exhaustive to depth 4, sampled to depth 21), octant path/cube
  alignment, negative/overflow/depth-limit rejection, prefix contiguity and
  child-partition checks exhaustively at target depth 3 for canonical and both
  optional cyclic orders, depth-21 max code, Gray-cycle face adjacency,
  deterministic ordering under shuffled insertion, `MortonLattice` negative
  world/point/bounds/root expansion for all 8 octants, and dyadic/fixed
  `ChunkMortonMapping` round-trip/negative-grid/window/manifest-byte
  invariance for all 13 dyadic levels.
- `scripts/bench_morton_spatial_index.sh` measures canonical vs optional
  cyclic orders on an identical dense 64³ leaf lattice and writes raw JSON to
  `logs/camera-prioritized-morton/task-a/morton_benchmark.json`. The report
  records host-dependent measured values and notes that benchmark timing
  alone does not select a default; canonical remains the default.
