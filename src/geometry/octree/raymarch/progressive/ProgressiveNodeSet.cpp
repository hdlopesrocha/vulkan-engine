#include "src/geometry/octree/raymarch/progressive/ProgressiveNodeSet.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstring>
#include <map>
#include <set>
#include <unordered_map>  // lookup only; never iterated for deterministic output
#include <unordered_set>
#include <utility>

#include "src/core/math/geometry/BoundingCube.hpp"
#include "src/geometry/octree/morton/MortonCode.hpp"

namespace {

struct WorkIdentityHash {
    std::size_t operator()(const WorkIdentity& identity) const noexcept {
        std::uint64_t h = identity.mortonCode().canonicalCode();
        h ^= static_cast<std::uint64_t>(identity.mortonCode().depth()) *
             0x9e3779b97f4a7c15ull;
        h ^= static_cast<std::uint64_t>(identity.layerId()) *
             0xbf58476d1ce4e5b9ull;
        h ^= identity.workId() * 0x94d049bb133111ebull;
        h ^= h >> 30;
        h *= 0xbf58476d1ce4e5b9ull;
        h ^= h >> 27;
        h *= 0x94d049bb133111ebull;
        h ^= h >> 31;
        return static_cast<std::size_t>(h);
    }
};

void setDiagnostic(ProgressiveDiagnostic* diagnostic, ProgressiveStatus status,
                   const WorkIdentity& identity = WorkIdentity{},
                   std::int32_t slot = -1) {
    if (!diagnostic) return;
    diagnostic->clear();
    diagnostic->status = status;
    diagnostic->identity = identity;
    diagnostic->slot = slot;
}

struct HashPair {
    std::uint64_t primary;
    std::uint64_t secondary;
};

void mixByte(HashPair& h, std::uint8_t byte) {
    constexpr std::uint64_t kPrimeA = 1099511628211ull;
    constexpr std::uint64_t kPrimeB = 14029467366897019727ull;
    h.primary ^= byte;
    h.primary *= kPrimeA;
    h.secondary ^= byte;
    h.secondary *= kPrimeB;
}

void mixBytes(HashPair& h, const void* data, std::size_t size) {
    const auto* bytes = static_cast<const std::uint8_t*>(data);
    for (std::size_t i = 0; i < size; ++i) mixByte(h, bytes[i]);
}

void mixU32(HashPair& h, std::uint32_t value) {
    for (int i = 0; i < 4; ++i)
        mixByte(h, static_cast<std::uint8_t>((value >> (8 * i)) & 0xFFu));
}

void mixU64(HashPair& h, std::uint64_t value) {
    for (int i = 0; i < 8; ++i)
        mixByte(h, static_cast<std::uint8_t>((value >> (8 * i)) & 0xFFu));
}

std::uint32_t normalizedFloatBits(float value) {
    // Caller has validated the record; -0.0 and +0.0 canonicalize identically.
    if (value == 0.0f) return 0u;
    std::uint32_t bits = 0u;
    std::memcpy(&bits, &value, sizeof(bits));
    return bits;
}

void mixFloat(HashPair& h, float value) {
    mixU32(h, normalizedFloatBits(value));
}

void mixIdentity(HashPair& h, const WorkIdentity& identity) {
    mixU64(h, identity.mortonCode().canonicalCode());
    mixU32(h, identity.mortonCode().depth());
    mixU32(h, identity.layerId());
    mixU64(h, identity.workId());
}

void mixSource(HashPair& h, const ProgressiveSourceIdentity& source) {
    mixU64(h, source.contentEpoch);
    mixU64(h, source.treeGeneration);
    mixU64(h, source.sourceRevision);
    mixU64(h, source.sourceSnapshotId);
}

HashPair computeNodeSetHash(const ProgressiveSourceIdentity& source,
                            const std::vector<ProgressiveLayerRoot>& roots,
                            const std::vector<ProgressiveNode>& nodes,
                            const std::vector<ProgressiveChildGroup>& groups) {
    HashPair h{1469598103934665603ull, 0xCBF29CE484222325ull};
    static constexpr char kDomainA[] = "P6B-TASKD-NODESET-PRIMARY-v1";
    static constexpr char kDomainB[] = "P6B-TASKD-NODESET-SECONDARY-v1";
    mixBytes(h, kDomainA, sizeof(kDomainA) - 1u);
    mixBytes(h, kDomainB, sizeof(kDomainB) - 1u);
    mixSource(h, source);
    mixU64(h, roots.size());
    for (const ProgressiveLayerRoot& root : roots) {
        mixIdentity(h, root.identity);
        mixU32(h, static_cast<std::uint32_t>(root.layerId));
        mixU32(h, root.rendererKind);
    }
    mixU64(h, nodes.size());
    for (const ProgressiveNode& node : nodes) {
        mixIdentity(h, node.identity);
        const ProgressiveNodeRecord& r = node.record;
        mixFloat(h, r.cubeMin.x);
        mixFloat(h, r.cubeMin.y);
        mixFloat(h, r.cubeMin.z);
        mixFloat(h, r.cubeSize);
        for (float value : r.sdf) mixFloat(h, value);
        mixU32(h, static_cast<std::uint32_t>(r.brushIndex));
        mixU32(h, static_cast<std::uint32_t>(r.textureType));
        mixFloat(h, r.hsv.x);
        mixFloat(h, r.hsv.y);
        mixFloat(h, r.hsv.z);
        mixFloat(h, r.uvData.x);
        mixFloat(h, r.uvData.y);
        mixU32(h, r.lod);
        mixU32(h, r.chunkLod);
        mixFloat(h, r.inverseLipschitz);
        mixU32(h, static_cast<std::uint32_t>(r.resolvedMaterialIndex));
        mixU32(h, r.payloadDerived ? 1u : 0u);
        mixU32(h, r.sourceChunk ? 1u : 0u);
        mixU32(h, r.sourceLeaf ? 1u : 0u);
        mixU32(h, static_cast<std::uint32_t>(r.sourceType));
    }
    mixU64(h, groups.size());
    for (const ProgressiveChildGroup& group : groups) {
        mixIdentity(h, group.parent);
        mixU32(h, group.expanded ? 1u : 0u);
        for (std::size_t slot = 0; slot < 8; ++slot) {
            mixU32(h, static_cast<std::uint32_t>(group.slotReadiness[slot]));
            const bool present = group.slotChild[slot].has_value();
            mixU32(h, present ? 1u : 0u);
            if (present) mixIdentity(h, *group.slotChild[slot]);
        }
    }
    return h;
}

ProgressiveStatus validateSortedSet(
    const ProgressiveSourceIdentity& source,
    const std::vector<ProgressiveLayerRoot>& roots,
    const std::vector<ProgressiveNode>& nodes,
    const std::vector<ProgressiveChildGroup>& groups,
    ProgressiveDiagnostic* diagnostic) {
    (void)source;
    if (roots.empty()) {
        setDiagnostic(diagnostic, ProgressiveStatus::MissingRoot);
        return ProgressiveStatus::MissingRoot;
    }
    if (nodes.empty()) {
        setDiagnostic(diagnostic, ProgressiveStatus::MissingNode);
        return ProgressiveStatus::MissingNode;
    }

    std::map<std::uint32_t, WorkIdentity> layerRoots;
    std::set<WorkIdentity> rootIdentities;
    for (const ProgressiveLayerRoot& root : roots) {
        if (!root.identity.valid() || !root.identity.mortonCode().isRoot() ||
            root.layerId < 0 ||
            root.identity.layerId() != static_cast<std::uint32_t>(root.layerId) ||
            root.rendererKind > 1u) {
            setDiagnostic(diagnostic, ProgressiveStatus::InvalidRoot,
                          root.identity);
            return ProgressiveStatus::InvalidRoot;
        }
        if (layerRoots.find(static_cast<std::uint32_t>(root.layerId)) !=
            layerRoots.end()) {
            setDiagnostic(diagnostic, ProgressiveStatus::DuplicateRoot,
                          root.identity);
            return ProgressiveStatus::DuplicateRoot;
        }
        if (!rootIdentities.insert(root.identity).second) {
            setDiagnostic(diagnostic, ProgressiveStatus::DuplicateRoot,
                          root.identity);
            return ProgressiveStatus::DuplicateRoot;
        }
        layerRoots.emplace(static_cast<std::uint32_t>(root.layerId),
                           root.identity);
    }

    std::unordered_map<WorkIdentity, std::size_t, WorkIdentityHash> nodeIndex;
    nodeIndex.reserve(nodes.size());
    for (std::size_t i = 0; i < nodes.size(); ++i) {
        const ProgressiveNode& node = nodes[i];
        if (!node.identity.valid()) {
            setDiagnostic(diagnostic, ProgressiveStatus::InvalidIdentity);
            return ProgressiveStatus::InvalidIdentity;
        }
        if (!nodeIndex.emplace(node.identity, i).second) {
            setDiagnostic(diagnostic, ProgressiveStatus::DuplicateNode,
                          node.identity);
            return ProgressiveStatus::DuplicateNode;
        }
        const ProgressiveStatus recordStatus = node.record.validate(diagnostic);
        if (recordStatus != ProgressiveStatus::Ok) {
            if (diagnostic && diagnostic->status == recordStatus)
                diagnostic->identity = node.identity;
            return recordStatus;
        }
        if (layerRoots.find(node.identity.layerId()) == layerRoots.end()) {
            setDiagnostic(diagnostic, ProgressiveStatus::MissingRoot,
                          node.identity);
            return ProgressiveStatus::MissingRoot;
        }
    }

    for (const auto& [layer, rootIdentity] : layerRoots) {
        (void)layer;
        auto it = nodeIndex.find(rootIdentity);
        if (it == nodeIndex.end()) {
            setDiagnostic(diagnostic, ProgressiveStatus::MissingRoot,
                          rootIdentity);
            return ProgressiveStatus::MissingRoot;
        }
        if (nodes[it->second].record.sourceType != SpaceType::Surface) {
            setDiagnostic(diagnostic, ProgressiveStatus::RootNotSurface,
                          rootIdentity);
            return ProgressiveStatus::RootNotSurface;
        }
    }

    std::unordered_map<WorkIdentity, const ProgressiveChildGroup*,
                       WorkIdentityHash>
        groupByParent;
    groupByParent.reserve(groups.size());
    std::unordered_map<WorkIdentity, WorkIdentity, WorkIdentityHash> childParent;
    childParent.reserve(nodes.size());

    for (const ProgressiveChildGroup& group : groups) {
        const ProgressiveStatus structureStatus =
            group.validateStructure(diagnostic);
        if (structureStatus != ProgressiveStatus::Ok) {
            if (diagnostic) diagnostic->identity = group.parent;
            return structureStatus;
        }
        if (!groupByParent.emplace(group.parent, &group).second) {
            setDiagnostic(diagnostic, ProgressiveStatus::InvalidChildGroup,
                          group.parent);
            return ProgressiveStatus::InvalidChildGroup;
        }
        auto parentNodeIt = nodeIndex.find(group.parent);
        if (parentNodeIt == nodeIndex.end()) {
            setDiagnostic(diagnostic, ProgressiveStatus::MissingNode,
                          group.parent);
            return ProgressiveStatus::MissingNode;
        }
        const ProgressiveNodeRecord& parentRecord =
            nodes[parentNodeIt->second].record;
        if (parentRecord.sourceLeaf) {
            setDiagnostic(diagnostic, ProgressiveStatus::ParentNotExpandable,
                          group.parent);
            return ProgressiveStatus::ParentNotExpandable;
        }
        const BoundingCube parentCube(parentRecord.cubeMin,
                                      parentRecord.cubeSize);
        const float expectedSize = parentRecord.cubeSize * 0.5f;
        for (std::size_t slot = 0; slot < 8; ++slot) {
            if (group.slotReadiness[slot] !=
                RefinementReadiness::ExactSurface)
                continue;
            const WorkIdentity& childIdentity = *group.slotChild[slot];
            MortonCode expectedMorton;
            if (!group.parent.mortonCode().tryChild(
                    static_cast<std::uint8_t>(slot), expectedMorton)) {
                setDiagnostic(diagnostic, ProgressiveStatus::InvalidChildMorton,
                              group.parent, static_cast<std::int32_t>(slot));
                return ProgressiveStatus::InvalidChildMorton;
            }
            if (childIdentity.mortonCode() != expectedMorton ||
                childIdentity.layerId() != group.parent.layerId()) {
                setDiagnostic(diagnostic, ProgressiveStatus::InvalidChildMorton,
                              childIdentity, static_cast<std::int32_t>(slot));
                return ProgressiveStatus::InvalidChildMorton;
            }
            if (rootIdentities.find(childIdentity) != rootIdentities.end()) {
                setDiagnostic(diagnostic, ProgressiveStatus::InvalidChildMorton,
                              childIdentity, static_cast<std::int32_t>(slot));
                return ProgressiveStatus::InvalidChildMorton;
            }
            if (!childParent.emplace(childIdentity, group.parent).second) {
                setDiagnostic(diagnostic,
                              ProgressiveStatus::DuplicateChildReference,
                              childIdentity, static_cast<std::int32_t>(slot));
                return ProgressiveStatus::DuplicateChildReference;
            }
            auto childIt = nodeIndex.find(childIdentity);
            if (childIt == nodeIndex.end()) {
                setDiagnostic(diagnostic, ProgressiveStatus::MissingNode,
                              childIdentity, static_cast<std::int32_t>(slot));
                return ProgressiveStatus::MissingNode;
            }
            const ProgressiveNodeRecord& childRecord =
                nodes[childIt->second].record;
            if (childRecord.cubeSize != expectedSize) {
                setDiagnostic(diagnostic,
                              ProgressiveStatus::NonDyadicChildBounds,
                              childIdentity, static_cast<std::int32_t>(slot));
                return ProgressiveStatus::NonDyadicChildBounds;
            }
            const BoundingCube expectedCube = parentCube.getChild(
                static_cast<int>(slot));
            if (childRecord.cubeMin != expectedCube.getMin()) {
                setDiagnostic(diagnostic, ProgressiveStatus::InvalidChildBounds,
                              childIdentity, static_cast<std::int32_t>(slot));
                return ProgressiveStatus::InvalidChildBounds;
            }
        }
    }

    // Connectivity/reachability from roots via complete groups.
    std::unordered_set<WorkIdentity, WorkIdentityHash> reachable;
    std::vector<WorkIdentity> queue;
    queue.reserve(nodes.size());
    for (const ProgressiveLayerRoot& root : roots) {
        if (reachable.insert(root.identity).second)
            queue.push_back(root.identity);
    }
    for (std::size_t cursor = 0; cursor < queue.size(); ++cursor) {
        const WorkIdentity parent = queue[cursor];
        auto groupIt = groupByParent.find(parent);
        if (groupIt == groupByParent.end()) continue;
        const ProgressiveChildGroup* group = groupIt->second;
        for (std::size_t slot = 0; slot < 8; ++slot) {
            if (group->slotReadiness[slot] !=
                RefinementReadiness::ExactSurface)
                continue;
            const WorkIdentity& child = *group->slotChild[slot];
            if (reachable.insert(child).second) queue.push_back(child);
        }
    }
    if (reachable.size() != nodes.size()) {
        for (const ProgressiveNode& node : nodes) {
            if (reachable.find(node.identity) == reachable.end()) {
                setDiagnostic(diagnostic, ProgressiveStatus::UnreachableNode,
                              node.identity);
                return ProgressiveStatus::UnreachableNode;
            }
        }
        setDiagnostic(diagnostic, ProgressiveStatus::UnreachableNode);
        return ProgressiveStatus::UnreachableNode;
    }
    setDiagnostic(diagnostic, ProgressiveStatus::Ok);
    return ProgressiveStatus::Ok;
}

}  // namespace

ProgressiveStatus ProgressiveNodeSet::create(
    const ProgressiveSourceIdentity& sourceIdentity,
    std::vector<ProgressiveLayerRoot> roots,
    std::vector<ProgressiveNode> nodes,
    std::vector<ProgressiveChildGroup> groups,
    ProgressiveNodeSet& out,
    ProgressiveDiagnostic* diagnostic) {
    std::sort(roots.begin(), roots.end(),
              [](const ProgressiveLayerRoot& a, const ProgressiveLayerRoot& b) {
                  if (a.layerId != b.layerId) return a.layerId < b.layerId;
                  return a.identity < b.identity;
              });
    std::sort(nodes.begin(), nodes.end(),
              [](const ProgressiveNode& a, const ProgressiveNode& b) {
                  return a.identity < b.identity;
              });
    std::sort(groups.begin(), groups.end(),
              [](const ProgressiveChildGroup& a,
                 const ProgressiveChildGroup& b) {
                  return a.parent < b.parent;
              });
    const ProgressiveStatus status =
        validateSortedSet(sourceIdentity, roots, nodes, groups, diagnostic);
    if (status != ProgressiveStatus::Ok) return status;

    ProgressiveNodeSet result;
    result.initialized_ = true;
    result.source_ = sourceIdentity;
    result.roots_ = std::move(roots);
    result.nodes_ = std::move(nodes);
    result.groups_ = std::move(groups);
    const HashPair hash = computeNodeSetHash(result.source_, result.roots_,
                                             result.nodes_, result.groups_);
    result.version_ = ProgressiveVersion{hash.primary, hash.secondary};
    out = std::move(result);
    setDiagnostic(diagnostic, ProgressiveStatus::Ok);
    return ProgressiveStatus::Ok;
}

ProgressiveStatus ProgressiveNodeSet::expandParentChildren(
    const ProgressiveNodeSet& base,
    const WorkIdentity& parent,
    const ProgressiveChildGroup& group,
    const std::vector<ProgressiveNode>& directChildRecords,
    ProgressiveNodeSet& out,
    ProgressiveDiagnostic* diagnostic) {
    if (!base.initialized_) {
        setDiagnostic(diagnostic, ProgressiveStatus::NoCurrentRepresentation);
        return ProgressiveStatus::NoCurrentRepresentation;
    }
    const ProgressiveStatus baseStatus = base.validate(diagnostic);
    if (baseStatus != ProgressiveStatus::Ok) return baseStatus;
    const ProgressiveNode* parentNode = base.findNode(parent);
    if (!parentNode) {
        setDiagnostic(diagnostic, ProgressiveStatus::MissingNode, parent);
        return ProgressiveStatus::MissingNode;
    }
    if (base.findChildGroup(parent) != nullptr) {
        setDiagnostic(diagnostic, ProgressiveStatus::ParentAlreadyExpanded,
                      parent);
        return ProgressiveStatus::ParentAlreadyExpanded;
    }
    if (parentNode->record.sourceLeaf) {
        setDiagnostic(diagnostic, ProgressiveStatus::ParentNotExpandable,
                      parent);
        return ProgressiveStatus::ParentNotExpandable;
    }
    if (group.parent != parent) {
        setDiagnostic(diagnostic, ProgressiveStatus::InvalidParent, parent);
        return ProgressiveStatus::InvalidParent;
    }
    const ProgressiveStatus groupStatus = group.validateStructure(diagnostic);
    if (groupStatus != ProgressiveStatus::Ok) {
        if (diagnostic) diagnostic->identity = parent;
        return groupStatus;
    }

    const BoundingCube parentCube(parentNode->record.cubeMin,
                                  parentNode->record.cubeSize);
    const float expectedChildSize = parentNode->record.cubeSize * 0.5f;
    std::map<WorkIdentity, const ProgressiveNode*> supplied;
    for (const ProgressiveNode& record : directChildRecords) {
        if (!record.identity.valid()) {
            setDiagnostic(diagnostic, ProgressiveStatus::InvalidIdentity,
                          record.identity);
            return ProgressiveStatus::InvalidIdentity;
        }
        const ProgressiveStatus recordStatus = record.record.validate(diagnostic);
        if (recordStatus != ProgressiveStatus::Ok) {
            if (diagnostic) diagnostic->identity = record.identity;
            return recordStatus;
        }
        if (!supplied.emplace(record.identity, &record).second) {
            setDiagnostic(diagnostic, ProgressiveStatus::DuplicateNode,
                          record.identity);
            return ProgressiveStatus::DuplicateNode;
        }
        if (base.findNode(record.identity) != nullptr) {
            setDiagnostic(diagnostic, ProgressiveStatus::DuplicateNode,
                          record.identity);
            return ProgressiveStatus::DuplicateNode;
        }
    }

    std::size_t expectedChildCount = 0u;
    std::vector<ProgressiveNode> children;
    children.reserve(directChildRecords.size());
    for (std::size_t slot = 0; slot < 8; ++slot) {
        if (group.slotReadiness[slot] != RefinementReadiness::ExactSurface)
            continue;
        ++expectedChildCount;
        const WorkIdentity& childIdentity = *group.slotChild[slot];
        auto it = supplied.find(childIdentity);
        if (it == supplied.end()) {
            setDiagnostic(diagnostic, ProgressiveStatus::MissingChildRecord,
                          childIdentity, static_cast<std::int32_t>(slot));
            return ProgressiveStatus::MissingChildRecord;
        }
        MortonCode expectedMorton;
        if (!parent.mortonCode().tryChild(static_cast<std::uint8_t>(slot),
                                          expectedMorton) ||
            childIdentity.mortonCode() != expectedMorton) {
            setDiagnostic(diagnostic, ProgressiveStatus::InvalidChildMorton,
                          childIdentity, static_cast<std::int32_t>(slot));
            return ProgressiveStatus::InvalidChildMorton;
        }
        const ProgressiveNodeRecord& record = it->second->record;
        if (record.cubeSize != expectedChildSize) {
            setDiagnostic(diagnostic, ProgressiveStatus::NonDyadicChildBounds,
                          childIdentity, static_cast<std::int32_t>(slot));
            return ProgressiveStatus::NonDyadicChildBounds;
        }
        const BoundingCube expectedCube =
            parentCube.getChild(static_cast<int>(slot));
        if (record.cubeMin != expectedCube.getMin()) {
            setDiagnostic(diagnostic, ProgressiveStatus::InvalidChildBounds,
                          childIdentity, static_cast<std::int32_t>(slot));
            return ProgressiveStatus::InvalidChildBounds;
        }
        children.push_back(*it->second);
    }
    if (supplied.size() != expectedChildCount) {
        for (const auto& [identity, record] : supplied) {
            (void)record;
            if (std::none_of(children.begin(), children.end(),
                             [&](const ProgressiveNode& node) {
                                 return node.identity == identity;
                             })) {
                setDiagnostic(diagnostic,
                              ProgressiveStatus::UnexpectedChildRecord,
                              identity);
                return ProgressiveStatus::UnexpectedChildRecord;
            }
        }
    }

    std::vector<ProgressiveLayerRoot> roots = base.roots_;
    std::vector<ProgressiveNode> nodes = base.nodes_;
    std::vector<ProgressiveChildGroup> groups = base.groups_;
    nodes.insert(nodes.end(), children.begin(), children.end());
    groups.push_back(group);
    return create(base.source_, std::move(roots), std::move(nodes),
                  std::move(groups), out, diagnostic);
}


ProgressiveStatus ProgressiveNodeSet::expandParentChildrenBatch(
    const ProgressiveNodeSet& base,
    const std::vector<ProgressiveChildExpansion>& expansions,
    ProgressiveNodeSet& out,
    ProgressiveDiagnostic* diagnostic) {
    if (!base.initialized_) {
        setDiagnostic(diagnostic, ProgressiveStatus::NoCurrentRepresentation);
        return ProgressiveStatus::NoCurrentRepresentation;
    }
    if (expansions.empty()) {
        setDiagnostic(diagnostic, ProgressiveStatus::InvalidArgument);
        return ProgressiveStatus::InvalidArgument;
    }
    const ProgressiveStatus baseStatus = base.validate(diagnostic);
    if (baseStatus != ProgressiveStatus::Ok) return baseStatus;

    // Canonical parent order makes ancestor-before-descendant batches valid
    // regardless of capture order and makes failure diagnostics deterministic.
    std::vector<const ProgressiveChildExpansion*> ordered;
    ordered.reserve(expansions.size());
    for (const ProgressiveChildExpansion& expansion : expansions)
        ordered.push_back(&expansion);
    std::stable_sort(ordered.begin(), ordered.end(),
                     [](const ProgressiveChildExpansion* a,
                        const ProgressiveChildExpansion* b) {
                         return a->group.parent < b->group.parent;
                     });

    std::vector<ProgressiveLayerRoot> roots = base.roots_;
    std::vector<ProgressiveNode> nodes = base.nodes_;
    std::vector<ProgressiveChildGroup> groups = base.groups_;
    std::size_t addedNodes = 0u;
    for (const ProgressiveChildExpansion* expansion : ordered)
        addedNodes += expansion->directChildRecords.size();
    nodes.reserve(nodes.size() + addedNodes);
    groups.reserve(groups.size() + ordered.size());

    std::unordered_map<WorkIdentity, std::size_t, WorkIdentityHash> nodeIndex;
    nodeIndex.reserve(nodes.size() + addedNodes);
    for (std::size_t i = 0u; i < base.nodes_.size(); ++i)
        nodeIndex.emplace(base.nodes_[i].identity, i);
    std::unordered_set<WorkIdentity, WorkIdentityHash> expandedParents;
    expandedParents.reserve(base.groups_.size() + ordered.size());
    for (const ProgressiveChildGroup& group : base.groups_)
        expandedParents.insert(group.parent);

    for (const ProgressiveChildExpansion* expansion : ordered) {
        const ProgressiveChildGroup& group = expansion->group;
        const WorkIdentity& parent = group.parent;
        const auto parentIt = nodeIndex.find(parent);
        if (parentIt == nodeIndex.end()) {
            setDiagnostic(diagnostic, ProgressiveStatus::MissingNode, parent);
            return ProgressiveStatus::MissingNode;
        }
        if (expandedParents.find(parent) != expandedParents.end()) {
            setDiagnostic(diagnostic, ProgressiveStatus::ParentAlreadyExpanded,
                          parent);
            return ProgressiveStatus::ParentAlreadyExpanded;
        }
        const ProgressiveNodeRecord parentRecord =
            nodes[parentIt->second].record;
        if (parentRecord.sourceLeaf) {
            setDiagnostic(diagnostic, ProgressiveStatus::ParentNotExpandable,
                          parent);
            return ProgressiveStatus::ParentNotExpandable;
        }
        const ProgressiveStatus groupStatus =
            group.validateStructure(diagnostic);
        if (groupStatus != ProgressiveStatus::Ok) {
            if (diagnostic) diagnostic->identity = parent;
            return groupStatus;
        }

        const BoundingCube parentCube(parentRecord.cubeMin,
                                      parentRecord.cubeSize);
        const float expectedChildSize = parentRecord.cubeSize * 0.5f;
        std::map<WorkIdentity, const ProgressiveNode*> supplied;
        for (const ProgressiveNode& record :
             expansion->directChildRecords) {
            if (!record.identity.valid()) {
                setDiagnostic(diagnostic, ProgressiveStatus::InvalidIdentity,
                              record.identity);
                return ProgressiveStatus::InvalidIdentity;
            }
            const ProgressiveStatus recordStatus =
                record.record.validate(diagnostic);
            if (recordStatus != ProgressiveStatus::Ok) {
                if (diagnostic) diagnostic->identity = record.identity;
                return recordStatus;
            }
            if (!supplied.emplace(record.identity, &record).second) {
                setDiagnostic(diagnostic, ProgressiveStatus::DuplicateNode,
                              record.identity);
                return ProgressiveStatus::DuplicateNode;
            }
            if (nodeIndex.find(record.identity) != nodeIndex.end()) {
                setDiagnostic(diagnostic, ProgressiveStatus::DuplicateNode,
                              record.identity);
                return ProgressiveStatus::DuplicateNode;
            }
        }

        std::size_t expectedChildCount = 0u;
        std::vector<ProgressiveNode> children;
        children.reserve(expansion->directChildRecords.size());
        for (std::size_t slot = 0u; slot < 8u; ++slot) {
            if (group.slotReadiness[slot] !=
                RefinementReadiness::ExactSurface)
                continue;
            ++expectedChildCount;
            const WorkIdentity& childIdentity = *group.slotChild[slot];
            const auto it = supplied.find(childIdentity);
            if (it == supplied.end()) {
                setDiagnostic(diagnostic, ProgressiveStatus::MissingChildRecord,
                              childIdentity, static_cast<std::int32_t>(slot));
                return ProgressiveStatus::MissingChildRecord;
            }
            MortonCode expectedMorton;
            if (!parent.mortonCode().tryChild(
                    static_cast<std::uint8_t>(slot), expectedMorton) ||
                childIdentity.mortonCode() != expectedMorton) {
                setDiagnostic(diagnostic,
                              ProgressiveStatus::InvalidChildMorton,
                              childIdentity, static_cast<std::int32_t>(slot));
                return ProgressiveStatus::InvalidChildMorton;
            }
            const ProgressiveNodeRecord& record = it->second->record;
            if (record.cubeSize != expectedChildSize) {
                setDiagnostic(diagnostic,
                              ProgressiveStatus::NonDyadicChildBounds,
                              childIdentity, static_cast<std::int32_t>(slot));
                return ProgressiveStatus::NonDyadicChildBounds;
            }
            const BoundingCube expectedCube =
                parentCube.getChild(static_cast<int>(slot));
            if (record.cubeMin != expectedCube.getMin()) {
                setDiagnostic(diagnostic,
                              ProgressiveStatus::InvalidChildBounds,
                              childIdentity, static_cast<std::int32_t>(slot));
                return ProgressiveStatus::InvalidChildBounds;
            }
            children.push_back(*it->second);
        }
        if (supplied.size() != expectedChildCount) {
            for (const auto& [identity, record] : supplied) {
                (void)record;
                if (std::none_of(children.begin(), children.end(),
                                 [&](const ProgressiveNode& node) {
                                     return node.identity == identity;
                                 })) {
                    setDiagnostic(diagnostic,
                                  ProgressiveStatus::UnexpectedChildRecord,
                                  identity);
                    return ProgressiveStatus::UnexpectedChildRecord;
                }
            }
        }

        for (const ProgressiveNode& child : children) {
            const std::size_t index = nodes.size();
            nodes.push_back(child);
            nodeIndex.emplace(child.identity, index);
        }
        groups.push_back(group);
        expandedParents.insert(parent);
    }
    return create(base.source_, std::move(roots), std::move(nodes),
                  std::move(groups), out, diagnostic);
}

const ProgressiveNode* ProgressiveNodeSet::findNode(
    const WorkIdentity& identity) const {
    const auto it = std::lower_bound(
        nodes_.begin(), nodes_.end(), identity,
        [](const ProgressiveNode& node, const WorkIdentity& value) {
            return node.identity < value;
        });
    if (it == nodes_.end() || !(it->identity == identity)) return nullptr;
    return &*it;
}

const ProgressiveChildGroup* ProgressiveNodeSet::findChildGroup(
    const WorkIdentity& parent) const {
    const auto it = std::lower_bound(
        groups_.begin(), groups_.end(), parent,
        [](const ProgressiveChildGroup& group, const WorkIdentity& value) {
            return group.parent < value;
        });
    if (it == groups_.end() || !(it->parent == parent)) return nullptr;
    return &*it;
}

const ProgressiveLayerRoot* ProgressiveNodeSet::findLayerRoot(
    std::int32_t layerId) const {
    for (const ProgressiveLayerRoot& root : roots_) {
        if (root.layerId == layerId) return &root;
    }
    return nullptr;
}

bool ProgressiveNodeSet::verifyVersion() const {
    if (!initialized_) return false;
    const HashPair hash = computeNodeSetHash(source_, roots_, nodes_, groups_);
    return version_.primary == hash.primary &&
           version_.secondary == hash.secondary;
}

ProgressiveStatus ProgressiveNodeSet::validate(
    ProgressiveDiagnostic* diagnostic) const {
    if (!initialized_) {
        setDiagnostic(diagnostic, ProgressiveStatus::NoCurrentRepresentation);
        return ProgressiveStatus::NoCurrentRepresentation;
    }
    for (std::size_t i = 1; i < roots_.size(); ++i) {
        const bool outOfOrder =
            roots_[i].layerId < roots_[i - 1].layerId ||
            (roots_[i].layerId == roots_[i - 1].layerId &&
             roots_[i].identity < roots_[i - 1].identity);
        if (outOfOrder) {
            setDiagnostic(diagnostic, ProgressiveStatus::InvalidRoot);
            return ProgressiveStatus::InvalidRoot;
        }
    }
    for (std::size_t i = 1; i < nodes_.size(); ++i) {
        if (nodes_[i].identity < nodes_[i - 1].identity) {
            setDiagnostic(diagnostic, ProgressiveStatus::InvalidRecord,
                          nodes_[i].identity);
            return ProgressiveStatus::InvalidRecord;
        }
    }
    for (std::size_t i = 1; i < groups_.size(); ++i) {
        if (groups_[i].parent < groups_[i - 1].parent) {
            setDiagnostic(diagnostic, ProgressiveStatus::InvalidChildGroup,
                          groups_[i].parent);
            return ProgressiveStatus::InvalidChildGroup;
        }
    }
    const ProgressiveStatus status =
        validateSortedSet(source_, roots_, nodes_, groups_, diagnostic);
    if (status != ProgressiveStatus::Ok) return status;
    if (!verifyVersion()) {
        setDiagnostic(diagnostic, ProgressiveStatus::InvalidRecord);
        return ProgressiveStatus::InvalidRecord;
    }
    return ProgressiveStatus::Ok;
}

bool ProgressiveNodeSet::sameContent(const ProgressiveNodeSet& other) const {
    return initialized_ == other.initialized_ && source_ == other.source_ &&
           version_ == other.version_ && roots_ == other.roots_ &&
           nodes_ == other.nodes_ && groups_ == other.groups_;
}
