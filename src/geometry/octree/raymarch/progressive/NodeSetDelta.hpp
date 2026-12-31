#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "src/geometry/octree/raymarch/progressive/ProgressiveChildGroup.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveDeltaOperation.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveDiagnostic.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveNode.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveNodeRecord.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveNodeSet.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveSourceIdentity.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveStatus.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveVersion.hpp"
#include "src/geometry/octree/traversal/WorkIdentity.hpp"

// Immutable change set replacing one coarse parent with its exact complete
// direct-child group and exact surface child records. It never mutates a
// published ProgressiveNodeSet. Applying/validating requires the expected base
// version/source/parent record; stale bases are rejected. Masks/types are
// diagnostic metadata matching the existing table encoding (progressive
// fallback and node-cap pruning share the pruned bit at the table boundary).
class NodeSetDelta {
public:
    NodeSetDelta() = default;

    static ProgressiveStatus create(const ProgressiveNodeSet& base,
                                    const ProgressiveNodeSet& candidate,
                                    const WorkIdentity& parent,
                                    NodeSetDelta& out,
                                    ProgressiveDiagnostic* diagnostic = nullptr);

    bool initialized() const { return initialized_; }
    const ProgressiveSourceIdentity& sourceIdentity() const { return source_; }
    const ProgressiveVersion& previousVersion() const { return previousVersion_; }
    const ProgressiveVersion& newVersion() const { return newVersion_; }
    const WorkIdentity& parent() const { return parent_; }
    const ProgressiveNodeRecord& parentRecord() const { return parentRecord_; }
    const ProgressiveChildGroup& childGroup() const { return childGroup_; }
    const std::vector<ProgressiveNode>& changedNodes() const { return changedNodes_; }
    const std::vector<ProgressiveDeltaOperation>& operations() const {
        return operations_;
    }
    std::uint8_t surfaceChildMask() const { return surfaceChildMask_; }
    std::uint8_t fallbackMask() const { return fallbackMask_; }
    std::uint8_t prunedMask() const { return fallbackMask_; }
    const std::array<std::uint8_t, 8>& nonSurfaceTypeCodes() const {
        return nonSurfaceTypeCodes_;
    }
    std::size_t baseNodeCount() const { return baseNodeCount_; }
    std::size_t baseRootCount() const { return baseRootCount_; }

    ProgressiveStatus validateAgainst(const ProgressiveNodeSet& base,
                                      const ProgressiveNodeSet* candidate = nullptr,
                                      ProgressiveDiagnostic* diagnostic = nullptr) const;
    ProgressiveStatus apply(const ProgressiveNodeSet& base,
                            ProgressiveNodeSet& out,
                            ProgressiveDiagnostic* diagnostic = nullptr) const;

    bool operator==(const NodeSetDelta&) const = default;
    bool operator!=(const NodeSetDelta&) const = default;

private:
    bool initialized_ = false;
    ProgressiveSourceIdentity source_;
    ProgressiveVersion previousVersion_;
    ProgressiveVersion newVersion_;
    WorkIdentity parent_;
    ProgressiveNodeRecord parentRecord_;
    ProgressiveChildGroup childGroup_;
    std::vector<ProgressiveNode> changedNodes_;
    std::vector<ProgressiveDeltaOperation> operations_;
    std::uint8_t surfaceChildMask_ = 0u;
    std::uint8_t fallbackMask_ = 0u;
    std::array<std::uint8_t, 8> nonSurfaceTypeCodes_{};
    std::size_t baseNodeCount_ = 0u;
    std::size_t baseRootCount_ = 0u;
};
