#pragma once

#include <array>
#include <compare>
#include <cstdint>
#include <span>

#include <glm/glm.hpp>

// Canonical hierarchical Morton spatial key for one octree cell.
//
// The code stores the octree path from the root as 3-bit octant digits. The
// digit of a cell is (x_bit << 2) | (y_bit << 1) | z_bit, matching the
// existing CUBE_CORNERS / BoundingCube::getChildIndex convention. A depth-d
// coordinate has d bits per axis, so the code uses 3*d bits (right-aligned)
// and a 64-bit code supports at most kMaxDepth = 21 levels. The code is a
// camera-independent spatial identity; traversal ordering (including the
// optional fixed cyclic permutation) is a separate MortonTraversalOrder
// concern. All operations reject overflow instead of truncating.
class MortonCode {
public:
    static constexpr std::uint32_t kMaxDepth = 21;
    static constexpr std::uint32_t kBitsPerLevel = 3;
    static constexpr std::uint64_t kMaxFixedCode =
        (std::uint64_t{1} << (kBitsPerLevel * kMaxDepth)) - 1u;

    MortonCode() = default;

    // Root cell at depth 0.
    static MortonCode root() { return MortonCode(); }

    // Coordinates are non-negative local lattice indices in [0, 2^depth).
    // `out` is untouched on failure.
    static bool tryFromLocal(const glm::i64vec3& localCoord,
                             std::uint32_t depth, MortonCode& out);

    // Octant digits from root to leaf in canonical spatial order; every span
    // element must be in [0, 7] and the path length must be <= kMaxDepth.
    static bool tryFromOctants(std::span<const std::uint8_t> octants,
                               MortonCode& out);

    std::uint32_t depth() const { return depth_; }
    std::uint64_t canonicalCode() const { return code_; }
    bool isRoot() const { return depth_ == 0; }

    // Level 0 is the root's first octant digit.
    bool tryOctantAt(std::uint32_t level, std::uint8_t& outOctant) const;
    std::array<std::uint8_t, kMaxDepth> octantPath(std::uint32_t& count) const;

    // Decodes the local non-negative integer cube coordinate at depth().
    bool tryLocal(glm::i64vec3& localCoord) const;

    // Pads the canonical code with zero low bits to targetDepth. Fails when
    // targetDepth < depth() or targetDepth > kMaxDepth.
    bool tryFixedCode(std::uint32_t targetDepth, std::uint64_t& out) const;

    // Truncates the path to ancestorDepth. Returns the same key when equal;
    // fails when ancestorDepth > depth().
    bool tryAncestorAt(std::uint32_t ancestorDepth, MortonCode& out) const;
    bool tryParent(MortonCode& out) const;

    // Appends one canonical spatial octant digit. Fails at kMaxDepth or when
    // octant > 7.
    bool tryChild(std::uint8_t octant, MortonCode& out) const;

    bool isAncestorOf(const MortonCode& other) const;
    bool isPrefixOf(const MortonCode& other) const;

    // Hierarchical deterministic path order: a prefix precedes all of its
    // descendants; otherwise the first differing canonical spatial octant
    // decides. Equal codes compare equal.
    std::strong_ordering compareSpatial(const MortonCode& other) const;
    bool operator==(const MortonCode& other) const {
        return depth_ == other.depth_ && code_ == other.code_;
    }
    bool operator!=(const MortonCode& other) const { return !(*this == other); }
    bool operator<(const MortonCode& other) const {
        return compareSpatial(other) == std::strong_ordering::less;
    }
    bool operator>(const MortonCode& other) const { return other < *this; }
    bool operator<=(const MortonCode& other) const { return !(other < *this); }
    bool operator>=(const MortonCode& other) const { return !(*this < other); }

private:
    std::uint8_t depth_ = 0;
    std::uint64_t code_ = 0;

    friend class MortonTraversalOrder;
};
