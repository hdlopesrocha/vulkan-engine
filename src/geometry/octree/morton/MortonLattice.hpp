#pragma once

#include <cstdint>
#include <optional>

#include <glm/glm.hpp>

#include "src/geometry/octree/morton/MortonCode.hpp"

class BoundingCube;

// World-space cubic integer lattice frame for Morton encoding.
//
// The root cube is [rootMin, rootMin + rootLength] and is subdivided into
// 2^maxDepth cells per axis. Local integer coordinates at depth d are
// non-negative [0, 2^d) and map to canonical MortonCode paths. World
// coordinates may be negative; only the root frame origin determines the
// world-space integer lattice. Float world queries use double arithmetic and
// a half-open [min, min+length) boundary convention; exact cube conversion
// accepts a tolerance and verifies the reconstructed bounds. All operations
// reject invalid/out-of-range input without truncating.
class MortonLattice {
public:
    MortonLattice() = default;

    static std::optional<MortonLattice> create(const glm::vec3& rootMin,
                                               float rootLength,
                                               std::uint32_t maxDepth);
    static std::optional<MortonLattice> fromBoundingCube(
        const BoundingCube& cube, std::uint32_t maxDepth);

    bool valid() const { return valid_; }
    glm::vec3 rootMin() const { return origin_; }
    float rootLength() const { return rootLength_; }
    std::uint32_t maxDepth() const { return maxDepth_; }

    // World edge length of a cell at `depth` (valid for depth <= maxDepth).
    double cellEdgeLength(std::uint32_t depth) const;

    // Canonical encode of a non-negative local integer coordinate at depth.
    bool tryEncodeLocal(const glm::i64vec3& localCoord, std::uint32_t depth,
                        MortonCode& out) const;

    // Encodes an octree-aligned cube (min corner + edge) at whatever depth in
    // this lattice has that edge length. `tolerance` is a world-unit
    // alignment tolerance scaled by max(1, rootLength). Rejects non-finite,
    // misaligned, out-of-root or non-power-of-two cubes.
    bool tryEncodeCube(const glm::vec3& cubeMin, float cubeLength,
                       MortonCode& out, double tolerance = 1e-4) const;

    // Decodes a key whose depth is <= maxDepth to world cell bounds.
    bool tryCellBounds(const MortonCode& key, glm::vec3& cubeMin,
                       float& cubeLength) const;
    bool tryCellBoundingCube(const MortonCode& key, BoundingCube& out) const;

    // Half-open floor lookup for a world point at depth (0..maxDepth).
    bool tryWorldPointCell(const glm::vec3& point, std::uint32_t depth,
                           MortonCode& out) const;

    // Doubles the root cube around the old root, placing the old root as
    // child `oldRootOctant` (CUBE_CORNERS index), matching Octree::expand's
    // cube geometry. Returns nullopt when invalid or maxDepth is already at
    // the 21-level representation limit.
    std::optional<MortonLattice> expandedRoot(std::uint8_t oldRootOctant) const;

private:
    bool valid_ = false;
    glm::vec3 origin_{0.0f};
    float rootLength_ = 1.0f;
    std::uint32_t maxDepth_ = 0;
};
