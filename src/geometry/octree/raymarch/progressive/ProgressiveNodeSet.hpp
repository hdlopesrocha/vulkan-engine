#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "src/geometry/octree/raymarch/progressive/ProgressiveChildExpansion.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveChildGroup.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveDiagnostic.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveLayerRoot.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveNode.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveSourceIdentity.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveStatus.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveVersion.hpp"
#include "src/geometry/octree/traversal/WorkIdentity.hpp"

// Immutable value representation of a complete progressive node set: canonical
// sorted roots, represented exact node records and complete direct-child
// groups. All identities are stable WorkIdentity values (Task A canonical
// Morton + layer + work ID); no OctreeNode*/allocator pointer escapes. A node
// without a group is a coarse parent-field fallback region. Versions are
// deterministic content-derived hashes over canonical normalized content.
class ProgressiveNodeSet {
public:
    ProgressiveNodeSet() = default;

    static ProgressiveStatus create(
        const ProgressiveSourceIdentity& sourceIdentity,
        std::vector<ProgressiveLayerRoot> roots,
        std::vector<ProgressiveNode> nodes,
        std::vector<ProgressiveChildGroup> groups,
        ProgressiveNodeSet& out,
        ProgressiveDiagnostic* diagnostic = nullptr);

    // Builds a candidate representation by replacing one coarse parent with a
    // complete direct-child group and exact surface child records. Base and all
    // prior snapshots remain immutable.
    static ProgressiveStatus expandParentChildren(
        const ProgressiveNodeSet& base,
        const WorkIdentity& parent,
        const ProgressiveChildGroup& group,
        const std::vector<ProgressiveNode>& directChildRecords,
        ProgressiveNodeSet& out,
        ProgressiveDiagnostic* diagnostic = nullptr);

    // Deterministic batched variant: validates all expansions against the
    // immutable base in canonical parent order (ancestors before descendants),
    // applies them atomically, then creates one immutable candidate. Equivalent
    // to repeated single-parent expansion in canonical parent order; any
    // failure leaves base and out untouched.
    static ProgressiveStatus expandParentChildrenBatch(
        const ProgressiveNodeSet& base,
        const std::vector<ProgressiveChildExpansion>& expansions,
        ProgressiveNodeSet& out,
        ProgressiveDiagnostic* diagnostic = nullptr);

    bool initialized() const { return initialized_; }
    const ProgressiveSourceIdentity& sourceIdentity() const { return source_; }
    const ProgressiveVersion& version() const { return version_; }
    const std::vector<ProgressiveLayerRoot>& roots() const { return roots_; }
    const std::vector<ProgressiveNode>& nodes() const { return nodes_; }
    const std::vector<ProgressiveChildGroup>& childGroups() const { return groups_; }

    std::size_t rootCount() const { return roots_.size(); }
    std::size_t nodeCount() const { return nodes_.size(); }
    std::size_t childGroupCount() const { return groups_.size(); }

    const ProgressiveNode* findNode(const WorkIdentity& identity) const;
    const ProgressiveChildGroup* findChildGroup(
        const WorkIdentity& parent) const;
    const ProgressiveLayerRoot* findLayerRoot(std::int32_t layerId) const;

    bool verifyVersion() const;
    ProgressiveStatus validate(ProgressiveDiagnostic* diagnostic = nullptr) const;
    bool sameContent(const ProgressiveNodeSet& other) const;

    bool operator==(const ProgressiveNodeSet&) const = default;
    bool operator!=(const ProgressiveNodeSet&) const = default;

private:
    friend class NodeSetDelta;
    friend class ProgressiveRepresentationController;
    friend class ProgressiveTableBuilder;

    bool initialized_ = false;
    ProgressiveSourceIdentity source_;
    ProgressiveVersion version_;
    std::vector<ProgressiveLayerRoot> roots_;
    std::vector<ProgressiveNode> nodes_;
    std::vector<ProgressiveChildGroup> groups_;
};
