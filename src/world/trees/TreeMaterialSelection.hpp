#pragma once

#include <cstddef>
#include <limits>

#include "src/world/trees/TreeMaterialSlot.hpp"

namespace tree {

// Complete deterministic selection tuple returned by a TreeMaterialBrush
// query: globally nearest capsule (exact signed distance in octree units),
// fixed slot priority and canonical original segment index tie-break.
struct TreeMaterialSelection {
    TreeMaterialSlot slot = TreeMaterialSlot::Count;
    std::size_t segmentIndex = static_cast<std::size_t>(-1);
    float distance = std::numeric_limits<float>::infinity();
    int brush = -1;

    bool valid() const {
        return slot != TreeMaterialSlot::Count &&
               segmentIndex != static_cast<std::size_t>(-1) && brush != -1;
    }
    bool operator==(const TreeMaterialSelection&) const = default;
};

}  // namespace tree
