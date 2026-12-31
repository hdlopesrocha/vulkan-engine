# `src/geometry/octree/morton/` API

Signature-level reference for the Vulkan-free canonical/optional-cyclic Morton
spatial index introduced by Phase 6B Task A. See [README.md](README.md) for the
scope and invariant summary.

## Enums

### `MortonOrder` (`MortonOrder.hpp`)
```cpp
enum class MortonOrder : std::uint8_t {
    Canonical = 0,
    CyclicDepth = 1,
    CyclicGrayCode = 2
};
inline constexpr const char* mortonOrderName(MortonOrder order);
```
Default identity and ordering are `Canonical`. `CyclicDepth` rotates the
3-bit axis mapping by `level % 3`: `XYZ`, `YZX`, `ZXY`. `CyclicGrayCode`
permutes spatial octants in the face-adjacent cycle `0,1,3,2,6,7,5,4`.
Neither is auto-enabled; no camera-relative input exists.

## Values

### `MortonInterval` (`MortonInterval.hpp`)
Inclusive ordering-code interval at a fixed-depth code space. Default value is
invalid/empty (`first = 1, last = 0`).
- `constexpr MortonInterval()`
- `static constexpr MortonInterval fromInclusive(std::uint64_t first, std::uint64_t last)`
- `static constexpr MortonInterval empty()`
- `constexpr std::uint64_t first() const`, `last() const`
- `constexpr bool valid() const` — `first <= last`
- `constexpr bool contains(std::uint64_t code) const`
- `constexpr std::uint64_t count() const` — 0 for empty, else `last-first+1`
- defaulted `operator==`, `operator<=>`.

## Classes

### `MortonCode` (`MortonCode.hpp/.cpp`)
One canonical hierarchical spatial key (depth + right-aligned canonical octant
code). Canonical identity is independent of traversal order and camera.
- `static constexpr std::uint32_t kMaxDepth = 21`, `kBitsPerLevel = 3`
- `static constexpr std::uint64_t kMaxFixedCode = (1ULL << 63) - 1`
- `MortonCode()` — root cell, depth 0, code 0
- `static MortonCode root()`
- `static bool tryFromLocal(const glm::i64vec3& localCoord, std::uint32_t depth, MortonCode& out)` — non-negative local integer coordinates in `[0, 2^depth)`; depth `0..21`; rejects negatives/overflow and leaves `out` untouched on failure
- `static bool tryFromOctants(std::span<const std::uint8_t> octants, MortonCode& out)` — each octant `0..7`, length `<= 21`
- `std::uint32_t depth() const`, `std::uint64_t canonicalCode() const`, `bool isRoot() const`
- `bool tryOctantAt(std::uint32_t level, std::uint8_t& outOctant) const` — level 0 is root-first digit
- `std::array<std::uint8_t, kMaxDepth> octantPath(std::uint32_t& count) const`
- `bool tryLocal(glm::i64vec3& localCoord) const` — decode local integer coordinate at `depth()`
- `bool tryFixedCode(std::uint32_t targetDepth, std::uint64_t& out) const` — zero-pads low bits to `targetDepth`; requires `depth() <= targetDepth <= 21`
- `bool tryAncestorAt(std::uint32_t ancestorDepth, MortonCode& out) const`, `bool tryParent(MortonCode& out) const`
- `bool tryChild(std::uint8_t octant, MortonCode& out) const` — appends canonical spatial octant; fails at depth 21 or octant `> 7`
- `bool isAncestorOf(const MortonCode& other) const`, `bool isPrefixOf(const MortonCode& other) const`
- `std::strong_ordering compareSpatial(const MortonCode& other) const` — ancestor-first hierarchical path order, then canonical octant digit at first divergence
- `operator==`, `operator!=`, `<`, `>`, `<=`, `>=` consistent with `compareSpatial`.

### `MortonTraversalOrder` (`MortonTraversalOrder.hpp/.cpp`)
Explicit, immutable traversal ordering over canonical `MortonCode` values.
Default construction is canonical. Store an explicit instance for a session;
there is no global or camera-controlled switch.
- `MortonTraversalOrder()` — canonical; `explicit MortonTraversalOrder(MortonOrder order)`
- `static MortonTraversalOrder canonical()`, `cyclicDepth()`, `cyclicGrayCode()`
- `MortonOrder order() const`, `bool isCanonical() const`
- `std::uint8_t orderDigit(std::uint32_t depth, std::uint8_t spatialOctant) const` — level-indexed digit bijection (root-first bit-group level; Gray-code is fixed across levels)
- `std::uint8_t spatialDigit(std::uint32_t depth, std::uint8_t orderDigit) const`
- `std::strong_ordering compare(const MortonCode& a, const MortonCode& b) const` — deterministic hierarchical order: ancestor first, then first differing ordered digit; avoids ancestor/first-child fixed-code collision
- `bool tryOrderedCode(const MortonCode& key, std::uint32_t targetDepth, std::uint64_t& outCode) const`
- `bool tryInterval(const MortonCode& key, std::uint32_t targetDepth, MortonInterval& out) const` — inclusive contiguous prefix interval; requires `key.depth() <= targetDepth <= 21`
- `bool tryParentInterval(const MortonCode& key, std::uint32_t targetDepth, MortonInterval& out) const` — false for root
- `bool tryChildInterval(const MortonCode& parent, std::uint8_t spatialOctant, std::uint32_t targetDepth, MortonInterval& out) const`
- `bool tryChildIntervals(const MortonCode& parent, std::uint32_t targetDepth, std::array<MortonInterval, 8>& out) const` — indexed by canonical spatial octant
- `bool tryOrderedChildOctants(const MortonCode& parent, std::array<std::uint8_t, 8>& out) const` — spatial octants sorted by ascending order digit at bit-group level `parent.depth()`.

### `MortonLattice` (`MortonLattice.hpp/.cpp`)
World-space cubic integer lattice frame with root min, edge length and maximum
depth (`<= 21`). Default construction is invalid; construct through the
factories.
- `static std::optional<MortonLattice> create(const glm::vec3& rootMin, float rootLength, std::uint32_t maxDepth)`
- `static std::optional<MortonLattice> fromBoundingCube(const BoundingCube& cube, std::uint32_t maxDepth)`
- `bool valid() const`, `glm::vec3 rootMin() const`, `float rootLength() const`, `std::uint32_t maxDepth() const`
- `double cellEdgeLength(std::uint32_t depth) const`
- `bool tryEncodeLocal(const glm::i64vec3& localCoord, std::uint32_t depth, MortonCode& out) const`
- `bool tryEncodeCube(const glm::vec3& cubeMin, float cubeLength, MortonCode& out, double tolerance = 1e-4) const` — verifies dyadic edge, alignment and rebuilt bounds within relative world tolerance
- `bool tryCellBounds(const MortonCode& key, glm::vec3& cubeMin, float& cubeLength) const`
- `bool tryCellBoundingCube(const MortonCode& key, BoundingCube& out) const`
- `bool tryWorldPointCell(const glm::vec3& point, std::uint32_t depth, MortonCode& out) const` — half-open root-frustum floor lookup; negative world coordinates supported via root frame origin
- `std::optional<MortonLattice> expandedRoot(std::uint8_t oldRootOctant) const` — doubled root placing old root in child octant (`CUBE_CORNERS`), matching `Octree::expand` geometry; nullopt at depth limit/invalid octant.

### `ChunkMortonMapping` (`ChunkMortonMapping.hpp/.cpp`)
Derived mapping over an existing `ChunkStoreManifest`/`ChunkKey`; no
serialization or persistent-format changes.
- `static constexpr std::uint32_t kDefaultDyadicWindowBits = 9`, `kDefaultFixedWindowBits = 12`
- `static std::optional<ChunkMortonMapping> create(const ChunkStoreManifest& manifest, std::uint32_t windowBits = 0, std::optional<glm::i64vec3> gridOrigin = std::nullopt)` — `windowBits == 0` picks the policy default; absent `gridOrigin` centers the signed window at `-2^(windowBits-1)` on each axis; rejects invalid manifests/windows/non-finite world frames/unsafe origins
- `const ChunkStoreManifest& manifest() const`, `std::uint32_t windowBits() const`, `glm::i64vec3 gridOrigin() const`, `std::uint32_t maxDepth() const`, `const MortonLattice& lattice() const`
- `bool tryEncodeKey(const ChunkKey& key, MortonCode& out, std::string* error = nullptr) const` — validates through `manifest.validateKey`; dyadic `chunkLevel L` maps to depth `windowBits + L`, fixed to depth `windowBits`; rejects out-of-window keys
- `bool tryDecodeKey(const MortonCode& key, std::uint32_t layerId, ChunkKey& out, std::string* error = nullptr) const` — reconstructs `worldIdHash`/`layerId`/grid/chunkLevel and validates against the manifest
- `bool tryWorldBounds(const MortonCode& key, glm::vec3& cubeMin, float& cubeLength) const` — delegates to the internal `MortonLattice`.

## Verification entry points
- `scripts/test_morton_spatial_index.sh` → `tests/morton_spatial_index_test.cpp`
- `scripts/bench_morton_spatial_index.sh` → `tests/morton_spatial_index_bench.cpp` (writes `morton_benchmark.json` under the log directory)
