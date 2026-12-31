#pragma once

#include <cstdint>

// Traversal-order kind for the canonical Morton hierarchy. Canonical is the
// default stable spatial ordering. CyclicDepth is an optional, explicit,
// session-constant per-depth axis rotation of the 3-bit octant digit, and
// CyclicGrayCode is an optional fixed face-adjacent octant-order permutation
// (0->1->3->2->6->7->5->4->0). Neither changes the canonical spatial Morton
// code or accepts camera/position dependent rotation.
enum class MortonOrder : std::uint8_t {
    Canonical = 0,
    CyclicDepth = 1,
    CyclicGrayCode = 2
};

inline constexpr const char* mortonOrderName(MortonOrder order) {
    switch (order) {
        case MortonOrder::Canonical: return "Canonical";
        case MortonOrder::CyclicDepth: return "CyclicDepth";
        case MortonOrder::CyclicGrayCode: return "CyclicGrayCode";
    }
    return "Unknown";
}
