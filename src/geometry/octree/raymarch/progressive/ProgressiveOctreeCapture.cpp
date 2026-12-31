#include "src/geometry/octree/raymarch/progressive/ProgressiveOctreeCapture.hpp"

#include <memory>
#include <shared_mutex>
#include <utility>

#include "src/geometry/octree/OctreeAllocator.hpp"
#include "src/geometry/sdf/core/SDF.hpp"

namespace {

void setDiagnostic(ProgressiveDiagnostic* diagnostic, ProgressiveStatus status,
                   const WorkIdentity& identity = WorkIdentity{},
                   std::int32_t slot = -1) {
    if (!diagnostic) return;
    diagnostic->clear();
    diagnostic->status = status;
    diagnostic->identity = identity;
    diagnostic->slot = slot;
}

ProgressiveNodeRecord copyRecordUnlocked(const OctreeNode& node,
                                         const BoundingCube& cube) {
    ProgressiveNodeRecord record;
    record.cubeMin = cube.getMin();
    record.cubeSize = cube.getLengthX();
    const float* sdf = node.sdfData();
    for (std::size_t i = 0; i < 8; ++i) record.sdf[i] = sdf[i];
    record.brushIndex = static_cast<std::int32_t>(node.getBrush());
    record.textureType = static_cast<std::int32_t>(node.getTextureType());
    record.hsv = node.getHSV();
    record.uvData = node.getData();
    record.lod = node.getLod();
    record.chunkLod = node.getChunkLod();
    record.inverseLipschitz = 0.0f;
    record.resolvedMaterialIndex = -1;
    record.payloadDerived = false;
    record.sourceChunk = node.isChunk();
    record.sourceLeaf = node.isLeaf();
    record.sourceType = node.getType();
    return record;
}

struct CapturedSlot {
    bool present = false;
    SpaceType type = SpaceType::Empty;
    ProgressiveNodeRecord record;
};

ProgressiveStatus finishCapturedChildren(
    const WorkIdentity& parentIdentity, const BoundingCube& parentCube,
    const std::array<WorkIdentity, 8>& childIdentities,
    const std::array<CapturedSlot, 8>& captured,
    const std::array<float, 8>& parentSdf,
    ProgressiveChildGroup& outGroup,
    std::vector<ProgressiveNode>& outExactChildren,
    ProgressiveDiagnostic* diagnostic) {
    outGroup = ProgressiveChildGroup{};
    outGroup.parent = parentIdentity;
    outGroup.expanded = true;
    outExactChildren.clear();
    for (std::size_t slot = 0; slot < 8; ++slot) {
        const CapturedSlot& child = captured[slot];
        if (child.present) {
            if (child.type == SpaceType::Surface) {
                const WorkIdentity& childIdentity = childIdentities[slot];
                MortonCode expectedMorton;
                if (!childIdentity.valid() ||
                    !parentIdentity.mortonCode().tryChild(
                        static_cast<std::uint8_t>(slot), expectedMorton) ||
                    childIdentity.mortonCode() != expectedMorton ||
                    childIdentity.layerId() != parentIdentity.layerId()) {
                    setDiagnostic(diagnostic,
                                  ProgressiveStatus::InvalidChildMorton,
                                  childIdentity,
                                  static_cast<std::int32_t>(slot));
                    return ProgressiveStatus::InvalidChildMorton;
                }
                ProgressiveDiagnostic recordDiagnostic;
                const ProgressiveStatus recordStatus =
                    child.record.validate(&recordDiagnostic);
                if (recordStatus != ProgressiveStatus::Ok) {
                    if (diagnostic) *diagnostic = recordDiagnostic;
                    return recordStatus;
                }
                if (child.record.cubeSize !=
                    parentCube.getLengthX() * 0.5f) {
                    setDiagnostic(diagnostic,
                                  ProgressiveStatus::NonDyadicChildBounds,
                                  childIdentity,
                                  static_cast<std::int32_t>(slot));
                    return ProgressiveStatus::NonDyadicChildBounds;
                }
                outGroup.slotReadiness[slot] =
                    RefinementReadiness::ExactSurface;
                outGroup.slotChild[slot] = childIdentity;
                outExactChildren.push_back(
                    ProgressiveNode{childIdentity, child.record});
            } else if (child.type == SpaceType::Empty) {
                outGroup.slotReadiness[slot] =
                    RefinementReadiness::ExactNonSurfaceEmpty;
            } else if (child.type == SpaceType::Solid) {
                outGroup.slotReadiness[slot] =
                    RefinementReadiness::ExactNonSurfaceSolid;
            } else {
                setDiagnostic(diagnostic, ProgressiveStatus::InvalidChildData,
                              parentIdentity,
                              static_cast<std::int32_t>(slot));
                return ProgressiveStatus::InvalidChildData;
            }
            continue;
        }
        float childSdf[8] = {};
        SDF::getChildSDF(parentSdf.data(), static_cast<unsigned>(slot),
                         childSdf);
        const SpaceType derived = SDF::eval(childSdf);
        if (derived == SpaceType::Surface) {
            outGroup.slotReadiness[slot] =
                RefinementReadiness::KnownUnavailableSurface;
        } else if (derived == SpaceType::Solid) {
            outGroup.slotReadiness[slot] =
                RefinementReadiness::ExactNonSurfaceSolid;
        } else {
            outGroup.slotReadiness[slot] =
                RefinementReadiness::ExactNonSurfaceEmpty;
        }
    }
    setDiagnostic(diagnostic, ProgressiveStatus::Ok, parentIdentity);
    return ProgressiveStatus::Ok;
}

}  // namespace

ProgressiveStatus ProgressiveOctreeCapture::captureNodeRecord(
    const OctreeNode& node, const BoundingCube& cube,
    ProgressiveNodeRecord& out, ProgressiveDiagnostic* diagnostic) {
    out = copyRecordUnlocked(node, cube);
    return out.validate(diagnostic);
}

ProgressiveStatus ProgressiveOctreeCapture::captureInitialNodeSet(
    const Octree& tree, std::int32_t layerId, std::uint32_t rendererKind,
    const WorkIdentity& rootIdentity,
    const ProgressiveSourceIdentity& sourceIdentity,
    ProgressiveNodeSet& out, ProgressiveDiagnostic* diagnostic) {
    if (layerId < 0 || rendererKind > 1u || !rootIdentity.valid() ||
        !rootIdentity.mortonCode().isRoot() ||
        rootIdentity.layerId() != static_cast<std::uint32_t>(layerId)) {
        setDiagnostic(diagnostic, ProgressiveStatus::InvalidRoot,
                      rootIdentity);
        return ProgressiveStatus::InvalidRoot;
    }
    ProgressiveNodeRecord rootRecord;
    {
        std::shared_lock<std::shared_mutex> lock(tree.treeMutex);
        if (tree.structureGeneration() != sourceIdentity.treeGeneration) {
            setDiagnostic(diagnostic, ProgressiveStatus::StaleSource,
                          rootIdentity);
            return ProgressiveStatus::StaleSource;
        }
        if (tree.root == nullptr || tree.allocator == nullptr) {
            setDiagnostic(diagnostic, ProgressiveStatus::NoCurrentRepresentation,
                          rootIdentity);
            return ProgressiveStatus::NoCurrentRepresentation;
        }
        if (tree.root->getType() != SpaceType::Surface) {
            setDiagnostic(diagnostic, ProgressiveStatus::RootNotSurface,
                          rootIdentity);
            return ProgressiveStatus::RootNotSurface;
        }
        const BoundingCube& rootCube = static_cast<const BoundingCube&>(tree);
        rootRecord = copyRecordUnlocked(*tree.root, rootCube);
    }
    ProgressiveDiagnostic recordDiagnostic;
    const ProgressiveStatus recordStatus =
        rootRecord.validate(&recordDiagnostic);
    if (recordStatus != ProgressiveStatus::Ok) {
        if (diagnostic) *diagnostic = recordDiagnostic;
        return recordStatus;
    }
    std::vector<ProgressiveLayerRoot> roots;
    roots.push_back(ProgressiveLayerRoot{rootIdentity, layerId, rendererKind});
    std::vector<ProgressiveNode> nodes;
    nodes.push_back(ProgressiveNode{rootIdentity, rootRecord});
    return ProgressiveNodeSet::create(sourceIdentity, std::move(roots),
                                      std::move(nodes), {}, out, diagnostic);
}

ProgressiveStatus ProgressiveOctreeCapture::captureDirectChildren(
    const Octree& tree, const OctreeNode& parent, const BoundingCube& parentCube,
    const WorkIdentity& parentIdentity,
    const std::array<WorkIdentity, 8>& childIdentities,
    const ProgressiveSourceIdentity& expectedSource,
    ProgressiveChildGroup& outGroup,
    std::vector<ProgressiveNode>& outExactChildren,
    ProgressiveDiagnostic* diagnostic) {
    if (!parentIdentity.valid() || parentIdentity.mortonCode().depth() >=
                                       MortonCode::kMaxDepth) {
        setDiagnostic(diagnostic, ProgressiveStatus::ParentNotExpandable,
                      parentIdentity);
        return ProgressiveStatus::ParentNotExpandable;
    }
    std::array<CapturedSlot, 8> captured{};
    std::array<float, 8> parentSdf{};
    bool parentIsLeaf = false;
    {
        std::shared_lock<std::shared_mutex> lock(tree.treeMutex);
        if (tree.structureGeneration() != expectedSource.treeGeneration) {
            setDiagnostic(diagnostic, ProgressiveStatus::StaleSource,
                          parentIdentity);
            return ProgressiveStatus::StaleSource;
        }
        if (tree.allocator == nullptr) {
            setDiagnostic(diagnostic, ProgressiveStatus::StaleSource,
                          parentIdentity);
            return ProgressiveStatus::StaleSource;
        }
        parentIsLeaf = parent.isLeaf();
        if (parentIsLeaf) {
            setDiagnostic(diagnostic, ProgressiveStatus::ParentNotExpandable,
                          parentIdentity);
            return ProgressiveStatus::ParentNotExpandable;
        }
        const float* sdf = parent.sdfData();
        for (std::size_t i = 0; i < 8; ++i) parentSdf[i] = sdf[i];
        OctreeNode* children[8] = {};
        parent.getChildren(*tree.allocator, children);
        for (std::size_t slot = 0; slot < 8; ++slot) {
            OctreeNode* child = children[slot];
            if (child == nullptr) continue;
            captured[slot].present = true;
            captured[slot].type = child->getType();
            const BoundingCube childCube =
                parentCube.getChild(static_cast<int>(slot));
            captured[slot].record = copyRecordUnlocked(*child, childCube);
        }
    }

    // Copies above were made under a short shared lock; all remaining
    // classification/validation works only on copied values.
    return finishCapturedChildren(parentIdentity, parentCube, childIdentities,
                                  captured, parentSdf, outGroup,
                                  outExactChildren, diagnostic);
}

ProgressiveStatus ProgressiveOctreeCapture::captureDirectChildrenAtPath(
    const Octree& tree, const std::vector<std::uint8_t>& parentPath,
    const WorkIdentity& parentIdentity,
    const std::array<WorkIdentity, 8>& childIdentities,
    const ProgressiveSourceIdentity& expectedSource,
    ProgressiveChildGroup& outGroup,
    std::vector<ProgressiveNode>& outExactChildren,
    ProgressiveDiagnostic* diagnostic) {
    if (!parentIdentity.valid() || parentIdentity.mortonCode().depth() >=
                                       MortonCode::kMaxDepth) {
        setDiagnostic(diagnostic, ProgressiveStatus::ParentNotExpandable,
                      parentIdentity);
        return ProgressiveStatus::ParentNotExpandable;
    }
    std::array<CapturedSlot, 8> captured{};
    std::array<float, 8> parentSdf{};
    BoundingCube parentCube;
    {
        std::shared_lock<std::shared_mutex> lock(tree.treeMutex);
        if (tree.structureGeneration() != expectedSource.treeGeneration) {
            setDiagnostic(diagnostic, ProgressiveStatus::StaleSource,
                          parentIdentity);
            return ProgressiveStatus::StaleSource;
        }
        if (tree.root == nullptr || tree.allocator == nullptr) {
            setDiagnostic(diagnostic, ProgressiveStatus::StaleSource,
                          parentIdentity);
            return ProgressiveStatus::StaleSource;
        }
        parentCube = static_cast<const BoundingCube&>(tree);
        const OctreeNode* parent = tree.root;
        for (std::uint8_t slot : parentPath) {
            if (slot > 7u || parent == nullptr || parent->isLeaf()) {
                setDiagnostic(diagnostic, ProgressiveStatus::MissingNode,
                              parentIdentity);
                return ProgressiveStatus::MissingNode;
            }
            OctreeNode* children[8] = {};
            parent->getChildren(*tree.allocator, children);
            parent = children[slot];
            parentCube = parentCube.getChild(static_cast<int>(slot));
        }
        if (parent == nullptr) {
            setDiagnostic(diagnostic, ProgressiveStatus::MissingNode,
                          parentIdentity);
            return ProgressiveStatus::MissingNode;
        }
        if (parent->isLeaf()) {
            setDiagnostic(diagnostic, ProgressiveStatus::ParentNotExpandable,
                          parentIdentity);
            return ProgressiveStatus::ParentNotExpandable;
        }
        const float* sdf = parent->sdfData();
        for (std::size_t i = 0; i < 8; ++i) parentSdf[i] = sdf[i];
        OctreeNode* children[8] = {};
        parent->getChildren(*tree.allocator, children);
        for (std::size_t slot = 0; slot < 8; ++slot) {
            OctreeNode* child = children[slot];
            if (child == nullptr) continue;
            captured[slot].present = true;
            captured[slot].type = child->getType();
            const BoundingCube childCube =
                parentCube.getChild(static_cast<int>(slot));
            captured[slot].record = copyRecordUnlocked(*child, childCube);
        }
    }
    return finishCapturedChildren(parentIdentity, parentCube, childIdentities,
                                  captured, parentSdf, outGroup,
                                  outExactChildren, diagnostic);
}
