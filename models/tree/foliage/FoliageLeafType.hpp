#pragma once

#include <cstdint>

// Leaf-card atlas cells. The three source leaf sets from AmbientCG are packed
// into one 4x2 atlas (2048x1024, 512 px cells); cells 0-5 are populated and
// 6-7 are padding. The renderer uploads the six populated cells as separate
// 2D-array layers, so an atlas cell is also the array layer index.
namespace foliage {

enum class LeafType : int {
    CorkBroadleaf = 0,        // Leaf001 left
    CorkBroadleafVariant = 1, // Leaf001 right
    Eucalyptus = 2,           // Leaf002 left
    EucalyptusVariant = 3,    // Leaf002 right
    PineCompound = 4,         // Leaf003 left
    PineCompoundVariant = 5,  // Leaf003 right
    Count = 6,
};

inline constexpr int kLeafTypeCount = static_cast<int>(LeafType::Count);
inline constexpr int kAtlasColumns = 4;
inline constexpr int kAtlasRows = 2;
inline constexpr int kAtlasCellSize = 512;
inline constexpr int kAtlasWidth = kAtlasColumns * kAtlasCellSize;
inline constexpr int kAtlasHeight = kAtlasRows * kAtlasCellSize;

// FoliageInstance::atlasCell packs the atlas array layer in the low three bits
// and a deterministic 0..15 card rank inside its cluster in the bits above it.
// The rank drives the per-card LOD in Foliage.vert: a cluster keeps all ranks
// while the card projects large, then drops the top half and finally the top
// three quarters as the projected size shrinks. The builder emits cards in its
// stochastic scatter order, so rank thinning is uniform over the cluster
// ellipsoid instead of removing one side. FoliageInstance.hpp and the card
// vertex shader (shaders/renderer/foliage/Foliage.vert) mirror this packing.
inline constexpr int kCardCellBits = 3;
inline constexpr int kCardRankBits = 4;
inline constexpr int kCardCellMask = (1 << kCardCellBits) - 1; // 0x7
inline constexpr int kCardRankShift = kCardCellBits;
inline constexpr int kCardRankCount = 1 << kCardRankBits; // 16
inline constexpr int kCardRankMask = kCardRankCount - 1; // 0xF

// Packs a valid leaf cell (0..5) plus the card's rank inside its cluster.
inline int packCardCellAndRank(int cell, int rank) {
    return (cell & kCardCellMask) |
           ((rank & kCardRankMask) << kCardRankShift);
}

inline int cardCellFromPacked(int packed) {
    return packed & kCardCellMask;
}

inline int cardRankFromPacked(int packed) {
    return (packed >> kCardRankShift) & kCardRankMask;
}

inline const char* leafTypeName(LeafType type) {
    switch (type) {
        case LeafType::CorkBroadleaf:        return "Cork leaf spray (left)";
        case LeafType::CorkBroadleafVariant: return "Cork leaf spray (right)";
        case LeafType::Eucalyptus:           return "Eucalyptus leaf spray (left)";
        case LeafType::EucalyptusVariant:    return "Eucalyptus leaf spray (right)";
        case LeafType::PineCompound:         return "Pine leaf spray (left)";
        case LeafType::PineCompoundVariant:  return "Pine leaf spray (right)";
        default:                             return "?";
    }
}

inline bool isValidLeafType(int cell) {
    return cell >= 0 && cell < kLeafTypeCount;
}

inline LeafType leafTypeFromCell(int cell) {
    return static_cast<LeafType>(cell >= 0 && cell < kLeafTypeCount
                                     ? cell
                                     : static_cast<int>(LeafType::CorkBroadleaf));
}

} // namespace foliage
