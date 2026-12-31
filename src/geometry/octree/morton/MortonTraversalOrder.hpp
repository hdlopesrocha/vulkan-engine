#pragma once

#include <array>
#include <compare>
#include <cstdint>

#include "src/geometry/octree/morton/MortonCode.hpp"
#include "src/geometry/octree/morton/MortonInterval.hpp"
#include "src/geometry/octree/morton/MortonOrder.hpp"

// Deterministic traversal ordering over canonical Morton spatial keys.
//
// Canonical (default) uses the natural octant digit order. CyclicDepth is an
// optional fixed per-depth permutation period: depth % 3 rotations
// XYZ -> YZX -> ZXY -> XYZ applied to the three axis bits of the digit.
// CyclicGrayCode is an optional fixed face-adjacent octant cycle
// (spatial octants 0->1->3->2->6->7->5->4->0). Both depend only on depth (or
// fixed constant state), never on camera, position, direction or mutable
// state, so an explicit instance is session-constant and preserves
// hierarchical prefix contiguity. They change traversal order only; the
// MortonCode canonical identity is untouched. There is no global switch:
// callers opt in by holding an explicit instance.
class MortonTraversalOrder {
public:
    MortonTraversalOrder() = default;
    explicit MortonTraversalOrder(MortonOrder order) : order_(order) {}

    static MortonTraversalOrder canonical() {
        return MortonTraversalOrder(MortonOrder::Canonical);
    }
    static MortonTraversalOrder cyclicDepth() {
        return MortonTraversalOrder(MortonOrder::CyclicDepth);
    }
    static MortonTraversalOrder cyclicGrayCode() {
        return MortonTraversalOrder(MortonOrder::CyclicGrayCode);
    }

    MortonOrder order() const { return order_; }
    bool isCanonical() const { return order_ == MortonOrder::Canonical; }

    // Bijection between canonical spatial octant (CUBE_CORNERS index, 0..7)
    // and the order digit at bit-group level `depth` (0 = root's child digit,
    // matching the most significant octant path digit). Values outside 0..7
    // are masked to 3 bits.
    std::uint8_t orderDigit(std::uint32_t depth,
                            std::uint8_t spatialOctant) const;
    std::uint8_t spatialDigit(std::uint32_t depth,
                              std::uint8_t orderDigit) const;

    // Deterministic hierarchical order under this traversal ordering: a
    // prefix precedes all descendants; otherwise the first differing ordered
    // digit at a common level decides. Unlike a fixed-depth padded code this
    // never conflates an ancestor with its first ordered descendant.
    std::strong_ordering compare(const MortonCode& a,
                                 const MortonCode& b) const;

    // Ordered code of `key` padded to targetDepth (targetDepth >= key.depth()).
    bool tryOrderedCode(const MortonCode& key, std::uint32_t targetDepth,
                        std::uint64_t& outCode) const;

    // Inclusive interval of all codes at targetDepth sharing key's prefix.
    bool tryInterval(const MortonCode& key, std::uint32_t targetDepth,
                     MortonInterval& out) const;

    // Parent and child interval queries in this ordering at targetDepth.
    bool tryParentInterval(const MortonCode& key, std::uint32_t targetDepth,
                           MortonInterval& out) const;
    bool tryChildInterval(const MortonCode& parent,
                          std::uint8_t spatialOctant,
                          std::uint32_t targetDepth,
                          MortonInterval& out) const;
    // Indexed by canonical spatial octant (CUBE_CORNERS index).
    bool tryChildIntervals(const MortonCode& parent,
                           std::uint32_t targetDepth,
                           std::array<MortonInterval, 8>& out) const;

    // Fills canonical spatial octants of the parent's children in ascending
    // order-digit order at bit-group level parent.depth().
    bool tryOrderedChildOctants(const MortonCode& parent,
                                std::array<std::uint8_t, 8>& out) const;

private:
    MortonOrder order_ = MortonOrder::Canonical;
};
