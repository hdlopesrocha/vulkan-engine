#pragma once

#include <cstddef>
#include <cstdint>

#include "src/world/trees/TreeSegmentKind.hpp"

namespace tree {

// Material organ slot for one tree segment. Count sizes the six-slot arrays
// and is never a valid classification result.
enum class TreeMaterialSlot : std::uint8_t {
    TrunkBark = 0,
    BranchBark,
    RootBark,
    ExposedRoot,
    Deadwood,
    DetailWood,
    Count
};

inline constexpr std::size_t kTreeMaterialSlotCount = 6u;

// Exhaustive mapping from every existing TreeSegmentKind; invalid/unknown
// kinds return Count rather than silently becoming BranchBark.
TreeMaterialSlot treeMaterialSlotFor(TreeSegmentKind kind);

// Stable diagnostic/binding field name, or "unknown" for invalid slots.
const char* treeMaterialSlotName(TreeMaterialSlot slot);

}  // namespace tree
