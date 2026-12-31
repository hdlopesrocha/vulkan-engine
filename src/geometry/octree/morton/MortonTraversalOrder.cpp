#include "src/geometry/octree/morton/MortonTraversalOrder.hpp"

#include <array>
#include <cstdint>

namespace {

struct DigitBits {
    std::uint32_t x = 0;
    std::uint32_t y = 0;
    std::uint32_t z = 0;
};

DigitBits splitDigit(std::uint8_t digit) {
    const std::uint32_t value = digit & 7u;
    return DigitBits{(value >> 2) & 1u, (value >> 1) & 1u, value & 1u};
}

std::uint8_t packDigit(const DigitBits& bits) {
    return static_cast<std::uint8_t>((bits.x << 2) | (bits.y << 1) | bits.z);
}

std::uint32_t labelledDigit(const MortonCode& key, std::uint32_t level) {
    std::uint8_t octant = 0;
    (void)key.tryOctantAt(level, octant);
    return octant;
}

} // namespace

namespace {

constexpr std::array<std::uint8_t, 8> kGrayCycle = {0u, 1u, 3u, 2u,
                                                   6u, 7u, 5u, 4u};
constexpr std::array<std::uint8_t, 8> kGrayRank = {0u, 1u, 3u, 2u,
                                                  7u, 6u, 4u, 5u};

} // namespace

std::uint8_t MortonTraversalOrder::orderDigit(
    std::uint32_t depth, std::uint8_t spatialOctant) const {
    const std::uint32_t s = spatialOctant & 7u;
    if (order_ == MortonOrder::Canonical) return static_cast<std::uint8_t>(s);
    if (order_ == MortonOrder::CyclicGrayCode) return kGrayRank[s];
    const DigitBits bits = splitDigit(static_cast<std::uint8_t>(s));
    switch (depth % 3u) {
        case 0u: return packDigit(bits);                       // XYZ
        case 1u: return packDigit(DigitBits{bits.y, bits.z, bits.x}); // YZX
        default: return packDigit(DigitBits{bits.z, bits.x, bits.y}); // ZXY
    }
}

std::uint8_t MortonTraversalOrder::spatialDigit(
    std::uint32_t depth, std::uint8_t orderDigitValue) const {
    const std::uint32_t o = orderDigitValue & 7u;
    if (order_ == MortonOrder::Canonical) return static_cast<std::uint8_t>(o);
    if (order_ == MortonOrder::CyclicGrayCode) return kGrayCycle[o];
    const DigitBits bits = splitDigit(static_cast<std::uint8_t>(o));
    switch (depth % 3u) {
        case 0u: return packDigit(bits);                       // XYZ
        case 1u: return packDigit(DigitBits{bits.z, bits.x, bits.y}); // inverse YZX
        default: return packDigit(DigitBits{bits.y, bits.z, bits.x}); // inverse ZXY
    }
}

std::strong_ordering MortonTraversalOrder::compare(
    const MortonCode& a, const MortonCode& b) const {
    const std::uint32_t common =
        a.depth() < b.depth() ? a.depth() : b.depth();
    for (std::uint32_t level = 0; level < common; ++level) {
        std::uint8_t aOctant = 0;
        std::uint8_t bOctant = 0;
        (void)a.tryOctantAt(level, aOctant);
        (void)b.tryOctantAt(level, bOctant);
        const std::uint8_t aDigit = orderDigit(level, aOctant);
        const std::uint8_t bDigit = orderDigit(level, bOctant);
        if (aDigit < bDigit) return std::strong_ordering::less;
        if (aDigit > bDigit) return std::strong_ordering::greater;
    }
    if (a.depth() < b.depth()) return std::strong_ordering::less;
    if (a.depth() > b.depth()) return std::strong_ordering::greater;
    return std::strong_ordering::equal;
}

bool MortonTraversalOrder::tryOrderedCode(const MortonCode& key,
                                          std::uint32_t targetDepth,
                                          std::uint64_t& outCode) const {
    if (targetDepth < key.depth() ||
        targetDepth > MortonCode::kMaxDepth)
        return false;
    std::uint64_t code = 0;
    for (std::uint32_t level = 0; level < key.depth(); ++level) {
        const std::uint8_t spatial = static_cast<std::uint8_t>(
            labelledDigit(key, level));
        const std::uint8_t digit = orderDigit(level, spatial);
        code = (code << MortonCode::kBitsPerLevel) | digit;
    }
    code <<= MortonCode::kBitsPerLevel * (targetDepth - key.depth());
    outCode = code;
    return true;
}

bool MortonTraversalOrder::tryInterval(const MortonCode& key,
                                       std::uint32_t targetDepth,
                                       MortonInterval& out) const {
    if (targetDepth < key.depth() ||
        targetDepth > MortonCode::kMaxDepth)
        return false;
    std::uint64_t prefix = 0;
    for (std::uint32_t level = 0; level < key.depth(); ++level) {
        const std::uint8_t spatial = static_cast<std::uint8_t>(
            labelledDigit(key, level));
        prefix = (prefix << MortonCode::kBitsPerLevel) |
                 orderDigit(level, spatial);
    }
    const std::uint32_t remainingBits =
        MortonCode::kBitsPerLevel * (targetDepth - key.depth());
    const std::uint64_t span = std::uint64_t{1} << remainingBits;
    const std::uint64_t first = prefix << remainingBits;
    const std::uint64_t last = first + span - 1u;
    out = MortonInterval::fromInclusive(first, last);
    return true;
}

bool MortonTraversalOrder::tryParentInterval(const MortonCode& key,
                                             std::uint32_t targetDepth,
                                             MortonInterval& out) const {
    if (key.isRoot()) return false;
    MortonCode parent;
    if (!key.tryParent(parent)) return false;
    return tryInterval(parent, targetDepth, out);
}

bool MortonTraversalOrder::tryChildInterval(const MortonCode& parent,
                                            std::uint8_t spatialOctant,
                                            std::uint32_t targetDepth,
                                            MortonInterval& out) const {
    if (spatialOctant > 7u) return false;
    MortonCode child;
    if (!parent.tryChild(spatialOctant, child)) return false;
    return tryInterval(child, targetDepth, out);
}

bool MortonTraversalOrder::tryChildIntervals(
    const MortonCode& parent, std::uint32_t targetDepth,
    std::array<MortonInterval, 8>& out) const {
    if (parent.depth() >= MortonCode::kMaxDepth) return false;
    std::array<MortonInterval, 8> intervals{};
    for (std::uint8_t octant = 0; octant < 8u; ++octant) {
        if (!tryChildInterval(parent, octant, targetDepth,
                              intervals[octant]))
            return false;
    }
    out = intervals;
    return true;
}

bool MortonTraversalOrder::tryOrderedChildOctants(
    const MortonCode& parent, std::array<std::uint8_t, 8>& out) const {
    if (parent.depth() >= MortonCode::kMaxDepth) return false;
    std::array<std::uint8_t, 8> ordered{};
    for (std::uint8_t i = 0; i < 8u; ++i) ordered[i] = i;
    const std::uint32_t digitLevel = parent.depth();
    // Insertion sort by order digit (8 elements; deterministic).
    for (std::size_t i = 1; i < ordered.size(); ++i) {
        const std::uint8_t key = ordered[i];
        const std::uint8_t keyDigit = orderDigit(digitLevel, key);
        std::size_t j = i;
        while (j > 0 && orderDigit(digitLevel, ordered[j - 1]) > keyDigit) {
            ordered[j] = ordered[j - 1];
            --j;
        }
        ordered[j] = key;
    }
    out = ordered;
    return true;
}
