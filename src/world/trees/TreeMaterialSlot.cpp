#include "src/world/trees/TreeMaterialSlot.hpp"

namespace tree {

TreeMaterialSlot treeMaterialSlotFor(TreeSegmentKind kind) {
    switch (kind) {
        case TreeSegmentKind::Trunk:       return TreeMaterialSlot::TrunkBark;
        case TreeSegmentKind::Branch:      return TreeMaterialSlot::BranchBark;
        case TreeSegmentKind::Root:        return TreeMaterialSlot::RootBark;
        case TreeSegmentKind::ExposedRoot: return TreeMaterialSlot::ExposedRoot;
        case TreeSegmentKind::DeadBranch:  return TreeMaterialSlot::Deadwood;
        case TreeSegmentKind::BrokenStub:  return TreeMaterialSlot::Deadwood;
        case TreeSegmentKind::Buttress:    return TreeMaterialSlot::DetailWood;
        case TreeSegmentKind::Knot:        return TreeMaterialSlot::DetailWood;
    }
    return TreeMaterialSlot::Count;
}

const char* treeMaterialSlotName(TreeMaterialSlot slot) {
    switch (slot) {
        case TreeMaterialSlot::TrunkBark:   return "trunkBark";
        case TreeMaterialSlot::BranchBark:  return "branchBark";
        case TreeMaterialSlot::RootBark:    return "rootBark";
        case TreeMaterialSlot::ExposedRoot: return "exposedRoot";
        case TreeMaterialSlot::Deadwood:    return "deadwood";
        case TreeMaterialSlot::DetailWood:  return "detailWood";
        default:                            return "unknown";
    }
}

}  // namespace tree
