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
