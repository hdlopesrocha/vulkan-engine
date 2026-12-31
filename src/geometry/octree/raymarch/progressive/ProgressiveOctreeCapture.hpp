#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "src/geometry/octree/Octree.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveChildGroup.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveDiagnostic.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveNode.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveNodeRecord.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveNodeSet.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveSourceIdentity.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveStatus.hpp"
#include "src/geometry/octree/traversal/WorkIdentity.hpp"

// Exact immutable capture adapter from existing CPU octree data. A shared
// Octree::treeMutex read lock is held only while values are copied; no
// OctreeNode*/ChildBlock*/allocator reference or lock outlives the call. The
// returned progressive values contain copied values only. Child identities are
// assigned by the caller (stable WorkIdentity for each CUBE_CORNERS slot) and
// validated against canonical Task A Morton child paths.
class ProgressiveOctreeCapture {
public:
    static ProgressiveStatus captureNodeRecord(
        const OctreeNode& node, const BoundingCube& cube,
        ProgressiveNodeRecord& out, ProgressiveDiagnostic* diagnostic = nullptr);

    static ProgressiveStatus captureInitialNodeSet(
        const Octree& tree, std::int32_t layerId, std::uint32_t rendererKind,
        const WorkIdentity& rootIdentity,
        const ProgressiveSourceIdentity& sourceIdentity,
        ProgressiveNodeSet& out, ProgressiveDiagnostic* diagnostic = nullptr);

    static ProgressiveStatus captureDirectChildren(
        const Octree& tree, const OctreeNode& parent,
        const BoundingCube& parentCube, const WorkIdentity& parentIdentity,
        const std::array<WorkIdentity, 8>& childIdentities,
        const ProgressiveSourceIdentity& expectedSource,
        ProgressiveChildGroup& outGroup,
        std::vector<ProgressiveNode>& outExactChildren,
        ProgressiveDiagnostic* diagnostic = nullptr);

    // Path-based capture under one short shared tree lock: walks parentPath
    // (CUBE_CORNERS child slots from the tree root) and captures the parent's
    // direct children without retaining any tree/node pointer across the lock.
    static ProgressiveStatus captureDirectChildrenAtPath(
        const Octree& tree, const std::vector<std::uint8_t>& parentPath,
        const WorkIdentity& parentIdentity,
        const std::array<WorkIdentity, 8>& childIdentities,
        const ProgressiveSourceIdentity& expectedSource,
        ProgressiveChildGroup& outGroup,
        std::vector<ProgressiveNode>& outExactChildren,
        ProgressiveDiagnostic* diagnostic = nullptr);
};
