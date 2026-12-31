#include "src/geometry/octree/raymarch/progressive/ProgressiveTableBuilder.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <deque>
#include <limits>
#include <map>
#include <utility>
#include <vector>

#include "src/core/math/geometry/BoundingCube.hpp"
#include "src/core/types/BrushIndex.hpp"
#include "src/geometry/octree/raymarch/progressive/ParentFallbackPolicy.hpp"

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

using BrushMask = std::array<std::uint64_t, 8>;

void noteBrushIndices(BrushMask& proceduralMask, BrushMask& loadedMask,
                      std::int32_t brush) {
    if (!isValidBrush(brush)) return;
    const std::uint32_t base = static_cast<std::uint32_t>(brushBaseIndex(brush));
    if (base >= 512u) return;
    BrushMask& target = isProceduralBrush(brush) ? proceduralMask : loadedMask;
    target[base >> 6] |= std::uint64_t{1} << (base & 63u);
}

std::vector<std::uint32_t> proceduralBrushBases(const BrushMask& mask) {
    std::vector<std::uint32_t> result;
    for (std::uint32_t word = 0u; word < mask.size(); ++word) {
        std::uint64_t bits = mask[word];
        while (bits != 0u) {
            const std::uint32_t bit =
                static_cast<std::uint32_t>(std::countr_zero(bits));
            result.push_back(word * 64u + bit);
            bits &= bits - 1u;
        }
    }
    return result;
}

std::vector<std::int32_t> referencedBrushIndices(const BrushMask& procedural,
                                                 const BrushMask& loaded) {
    std::vector<std::int32_t> result;
    for (std::uint32_t word = 0u; word < procedural.size(); ++word) {
        std::uint64_t bits = procedural[word] | loaded[word];
        while (bits != 0u) {
            const std::uint32_t bit =
                static_cast<std::uint32_t>(std::countr_zero(bits));
            const std::uint32_t base = word * 64u + bit;
            const std::uint64_t bitMask = std::uint64_t{1} << bit;
            if ((loaded[word] & bitMask) != 0u)
                result.push_back(static_cast<std::int32_t>(base));
            if ((procedural[word] & bitMask) != 0u)
                result.push_back(makeProceduralBrush(static_cast<int>(base)));
            bits &= bits - 1u;
        }
    }
    std::sort(result.begin(), result.end());
    return result;
}

bool shouldBeLeaf(const ProgressiveNodeSet& set, const WorkIdentity& identity,
                  const ProgressiveNodeRecord& record) {
    if (record.sourceLeaf) return true;
    return set.findChildGroup(identity) == nullptr;
}

OctreeRaymarchNode makeTableRecord(const ProgressiveNodeRecord& record,
                                   bool leaf) {
    OctreeRaymarchNode result{};
    result.sdf0 = glm::vec4(record.sdf[0], record.sdf[1], record.sdf[2],
                            record.sdf[3]);
    result.sdf1 = glm::vec4(record.sdf[4], record.sdf[5], record.sdf[6],
                            record.sdf[7]);
    result.cubeMinSize =
        glm::vec4(record.cubeMin.x, record.cubeMin.y, record.cubeMin.z,
                  record.cubeSize);
    const std::int32_t resolved =
        record.payloadDerived && record.resolvedMaterialIndex >= 0
            ? record.resolvedMaterialIndex
            : static_cast<std::int32_t>(record.lod);
    std::int32_t flags = leaf ? static_cast<std::int32_t>(OctreeRaymarchTable::FLAG_LEAF)
                              : 0;
    if (record.payloadDerived)
        flags |= static_cast<std::int32_t>(OctreeRaymarchTable::FLAG_PAYLOAD);
    result.meta = glm::ivec4(resolved, 0, record.brushIndex, flags);
    result.hsv0 = glm::vec4(record.hsv, static_cast<float>(record.textureType));
    result.hsv1 = glm::vec4(record.uvData, record.inverseLipschitz, 0.0f);
    return result;
}

}  // namespace

ProgressiveStatus ProgressiveTableBuilder::build(
    const ProgressiveNodeSet& nodeSet, std::size_t maxNodes,
    std::size_t maxRoots, OctreeRaymarchTable& out,
    ProgressiveDiagnostic* diagnostic) {
    ProgressiveDiagnostic localDiagnostic;
    const ProgressiveStatus validateStatus =
        nodeSet.validate(diagnostic ? diagnostic : &localDiagnostic);
    if (validateStatus != ProgressiveStatus::Ok) return validateStatus;
    if (nodeSet.rootCount() > maxRoots) {
        setDiagnostic(diagnostic, ProgressiveStatus::RootCapExceeded);
        return ProgressiveStatus::RootCapExceeded;
    }
    if (nodeSet.nodeCount() > maxNodes ||
        nodeSet.nodeCount() >
            static_cast<std::size_t>(
                std::numeric_limits<std::uint32_t>::max())) {
        setDiagnostic(diagnostic, ProgressiveStatus::NodeCapExceeded);
        return ProgressiveStatus::NodeCapExceeded;
    }

    OctreeRaymarchTable table;
    table.nodes.reserve(nodeSet.nodeCount());
    table.layerRoots.reserve(nodeSet.rootCount());
    table.layerProceduralBrushes.reserve(nodeSet.rootCount());
    table.layerBrushIndices.reserve(nodeSet.rootCount());

    for (const ProgressiveLayerRoot& root : nodeSet.roots()) {
        const ProgressiveNode* rootNode = nodeSet.findNode(root.identity);
        if (!rootNode) {
            setDiagnostic(diagnostic, ProgressiveStatus::MissingNode,
                          root.identity);
            return ProgressiveStatus::MissingNode;
        }
        const uint32_t rootIndex = table.append(makeTableRecord(
            rootNode->record, shouldBeLeaf(nodeSet, root.identity,
                                           rootNode->record)));
        const OctreeRaymarchRoot layerRoot{
            rootIndex,
            root.layerId,
            root.rendererKind,
            0u,
            glm::vec4(0.0f),
            glm::vec4(0.0f)};
        table.layerRoots.push_back(layerRoot);

        BrushMask proceduralMask{};
        BrushMask loadedMask{};
        noteBrushIndices(proceduralMask, loadedMask,
                         rootNode->record.brushIndex);

        const BoundingCube rootCube(rootNode->record.cubeMin,
                                    rootNode->record.cubeSize);
        glm::vec3 surfaceMin(0.0f);
        glm::vec3 surfaceMax(0.0f);
        bool haveSurfaceCube = false;
        auto addSurfaceCube = [&](const BoundingCube& cube) {
            if (!haveSurfaceCube) {
                surfaceMin = cube.getMin();
                surfaceMax = cube.getMax();
                haveSurfaceCube = true;
            } else {
                surfaceMin = glm::min(surfaceMin, cube.getMin());
                surfaceMax = glm::max(surfaceMax, cube.getMax());
            }
        };

        std::map<WorkIdentity, uint32_t> tableIndex;
        tableIndex.emplace(root.identity, rootIndex);
        std::deque<WorkIdentity> queue;
        queue.push_back(root.identity);

        while (!queue.empty()) {
            const WorkIdentity parentId = queue.front();
            queue.pop_front();
            const auto tableIt = tableIndex.find(parentId);
            if (tableIt == tableIndex.end()) {
                setDiagnostic(diagnostic, ProgressiveStatus::TableBuildFailed,
                              parentId);
                return ProgressiveStatus::TableBuildFailed;
            }
            const uint32_t parentIndex = tableIt->second;
            const ProgressiveChildGroup* group =
                nodeSet.findChildGroup(parentId);
            if (!group) continue;
            const ProgressiveNode* parentNode = nodeSet.findNode(parentId);
            if (!parentNode) {
                setDiagnostic(diagnostic, ProgressiveStatus::MissingNode,
                              parentId);
                return ProgressiveStatus::MissingNode;
            }
            const BoundingCube parentCube(parentNode->record.cubeMin,
                                          parentNode->record.cubeSize);
            for (std::size_t slot = 0; slot < 8; ++slot) {
                const RefinementReadiness readiness =
                    group->slotReadiness[slot];
                const ParentFallbackDisposition disposition =
                    ParentFallbackPolicy::classify(readiness);
                if (disposition ==
                    ParentFallbackDisposition::StoreExactSurfaceChild) {
                    const WorkIdentity childId = *group->slotChild[slot];
                    const ProgressiveNode* childNode =
                        nodeSet.findNode(childId);
                    if (!childNode) {
                        setDiagnostic(diagnostic, ProgressiveStatus::MissingNode,
                                      childId, static_cast<std::int32_t>(slot));
                        return ProgressiveStatus::MissingNode;
                    }
                    const uint32_t childIndex = table.append(
                        makeTableRecord(childNode->record,
                                        shouldBeLeaf(nodeSet, childId,
                                                     childNode->record)));
                    tableIndex.emplace(childId, childIndex);
                    table.setChild(parentIndex, static_cast<int>(slot),
                                   static_cast<int32_t>(childIndex));
                    noteBrushIndices(proceduralMask, loadedMask,
                                     childNode->record.brushIndex);
                    addSurfaceCube(BoundingCube(childNode->record.cubeMin,
                                                childNode->record.cubeSize));
                    queue.push_back(childId);
                } else if (disposition ==
                           ParentFallbackDisposition::EncodeExactEmptyChild) {
                    table.setChildType(parentIndex, static_cast<int>(slot),
                                       static_cast<uint32_t>(SpaceType::Empty));
                } else if (disposition ==
                           ParentFallbackDisposition::EncodeExactSolidChild) {
                    table.setChildType(parentIndex, static_cast<int>(slot),
                                       static_cast<uint32_t>(SpaceType::Solid));
                } else if (disposition ==
                           ParentFallbackDisposition::
                               ParentFieldFallbackProgressiveUnavailable) {
                    // Existing table pruned-bit path: shader samples parent
                    // trilinear field over this child interval. Host delta
                    // diagnostics retain the progressive-unavailable reason
                    // distinct from node-cap pruning.
                    table.setPrunedChild(parentIndex, static_cast<int>(slot));
                    addSurfaceCube(parentCube.getChild(static_cast<int>(slot)));
                } else if (disposition ==
                           ParentFallbackDisposition::DeferLoading ||
                           disposition ==
                               ParentFallbackDisposition::DeferUnknown ||
                           disposition == ParentFallbackDisposition::RejectStale ||
                           disposition == ParentFallbackDisposition::RejectInvalid) {
                    setDiagnostic(diagnostic,
                                  ProgressiveStatus::IncompleteChildGroup,
                                  parentId, static_cast<std::int32_t>(slot));
                    return ProgressiveStatus::IncompleteChildGroup;
                } else {
                    setDiagnostic(diagnostic, ProgressiveStatus::TableBuildFailed,
                                  parentId, static_cast<std::int32_t>(slot));
                    return ProgressiveStatus::TableBuildFailed;
                }
            }
        }

        if (!haveSurfaceCube) {
            surfaceMin = rootCube.getMin();
            surfaceMax = rootCube.getMax();
        }
        OctreeRaymarchRoot& builtRoot = table.layerRoots.back();
        builtRoot.surfaceMin = glm::vec4(surfaceMin, 0.0f);
        builtRoot.surfaceMax = glm::vec4(surfaceMax, 0.0f);
        table.layerProceduralBrushes.push_back(
            proceduralBrushBases(proceduralMask));
        table.layerBrushIndices.push_back(
            referencedBrushIndices(proceduralMask, loadedMask));
    }
    table.rebuildActiveProceduralBrushes();
    table.incrementalSafe = false;
    table.layerSignature = 0u;
    table.version =
        octreeRaymarchTableHash(table) ^ nodeSet.version().secondary;
    out = std::move(table);
    setDiagnostic(diagnostic, ProgressiveStatus::Ok);
    return ProgressiveStatus::Ok;
}
