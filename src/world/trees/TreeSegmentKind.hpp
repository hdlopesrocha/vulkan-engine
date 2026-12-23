#pragma once

namespace tree {

// Role of a generated SDF segment for document/export grouping.
enum class TreeSegmentKind {
    Branch = 0,
    Trunk,
    DeadBranch,
    BrokenStub,
    Buttress,
    Knot,
    Root,
    ExposedRoot
};

inline const char* treeSegmentKindName(TreeSegmentKind kind) {
    switch (kind) {
        case TreeSegmentKind::Branch:      return "branch";
        case TreeSegmentKind::Trunk:       return "trunk";
        case TreeSegmentKind::DeadBranch:  return "deadBranch";
        case TreeSegmentKind::BrokenStub:  return "brokenStub";
        case TreeSegmentKind::Buttress:    return "buttress";
        case TreeSegmentKind::Knot:        return "knot";
        case TreeSegmentKind::Root:        return "root";
        case TreeSegmentKind::ExposedRoot: return "exposedRoot";
        default:                           return "branch";
    }
}

} // namespace tree
