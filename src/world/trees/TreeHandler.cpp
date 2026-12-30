#include "src/world/trees/TreeHandler.hpp"

#include <algorithm>
#include <cmath>
#include <optional>
#include <span>
#include <string_view>

#include "src/core/types/BrushIndex.hpp"
#include "src/geometry/brushes/brush/SimpleBrush.hpp"
#include "src/geometry/brushes/textureCoordinates/TriplanarMappingPainter.hpp"
#include "src/geometry/sdf/operations/AddSignedDistanceOperation.hpp"
#include "src/world/botanical/BotanicalMaterialCatalog.hpp"
#include "src/world/trees/TreeMaterialBrush.hpp"
#include "src/world/trees/TreeMaterialSlot.hpp"

namespace tree {

namespace {

// Keep knife-thin tips representable at coarse leaf sizes: a branch thinner
// than ~half a leaf can fall between SDF corner samples and visually
// disconnect. This only raises radii, never lowers them.
float radiusFloorFor(const Transformation& model, float meshMinSize) {
    const float minSize = std::max(0.01f, meshMinSize);
    const float maxScale = std::max(
        {std::abs(model.scale.x), std::abs(model.scale.y),
         std::abs(model.scale.z), 1e-4f});
    return (minSize * 0.5f) / maxScale;
}

std::vector<TreeSegment> collectAllSegments(const TreeHandler& handler) {
    std::vector<TreeSegment> all = handler.segments();
    const std::vector<TreeSegment> roots = handler.rootSegments();
    all.insert(all.end(), roots.begin(), roots.end());
    const std::vector<TreeSegment>& details = handler.generator.detailSegments;
    all.insert(all.end(), details.begin(), details.end());
    return all;
}

const std::string& bindingKeyForSlot(const BotanicalMaterialBinding& binding,
                                     TreeMaterialSlot slot) {
    switch (slot) {
        case TreeMaterialSlot::TrunkBark:   return binding.trunkBark;
        case TreeMaterialSlot::BranchBark:  return binding.branchBark;
        case TreeMaterialSlot::RootBark:    return binding.rootBark;
        case TreeMaterialSlot::ExposedRoot: return binding.exposedRoot;
        case TreeMaterialSlot::Deadwood:    return binding.deadwood;
        case TreeMaterialSlot::DetailWood:  return binding.detailWood;
        default:                            return binding.trunkBark;
    }
}

std::string_view expectedOrganForSlot(TreeMaterialSlot slot) {
    switch (slot) {
        case TreeMaterialSlot::TrunkBark:
        case TreeMaterialSlot::BranchBark:
            return "bark";
        case TreeMaterialSlot::RootBark:
            return "root-bark";
        case TreeMaterialSlot::ExposedRoot:
        case TreeMaterialSlot::Deadwood:
        case TreeMaterialSlot::DetailWood:
            return "wood";
        default:
            return "";
    }
}

void appendPreflightError(std::string& errors, const std::string& error) {
    if (!errors.empty()) errors += " | ";
    errors += error;
}

// Runs the complete semantic preflight and collects every invalid/unavailable
// slot error before returning. Nothing is stamped here.
bool preflightBinding(
    const BotanicalMaterialBinding& binding,
    std::array<BotanicalMaterialResolution, kTreeMaterialSlotCount>&
        outResolutions,
    std::array<int, kTreeMaterialSlotCount>& outBrushes,
    std::string* error) {
    outResolutions = {};
    outBrushes.fill(DISCARD_BRUSH_INDEX);
    if (binding.empty()) {
        if (error) {
            *error =
                "tree stamp preflight failed: binding is empty; semantic stamp "
                "requires all six slots";
        }
        return false;
    }

    std::string errors;
    for (std::size_t i = 0; i < kTreeMaterialSlotCount; ++i) {
        const auto slot = static_cast<TreeMaterialSlot>(i);
        const std::string slotName = treeMaterialSlotName(slot);
        const std::string& key = bindingKeyForSlot(binding, slot);
        if (key.empty()) {
            appendPreflightError(
                errors, "slot '" + slotName + "': missing semantic key");
            continue;
        }
        std::string keyError;
        if (!BotanicalMaterialCatalog::isCanonicalId(key, &keyError)) {
            const std::size_t dot = key.find('.');
            const std::string species =
                dot == std::string::npos ? std::string("unknown")
                                         : key.substr(dot + 1);
            appendPreflightError(
                errors, "slot '" + slotName + "', key '" + key +
                             "' (species '" + species + "'): " + keyError);
            continue;
        }
        const std::size_t dot = key.find('.');
        const std::string_view organ(key.data(), dot);
        const std::string species(key.substr(dot + 1));
        const std::string_view expectedOrgan = expectedOrganForSlot(slot);
        if (organ != expectedOrgan) {
            appendPreflightError(
                errors, "slot '" + slotName + "', key '" + key +
                             "' (species '" + species +
                             "'): expected organ '" +
                             std::string(expectedOrgan) + "', got '" +
                             std::string(organ) + "'");
            continue;
        }
        BotanicalMaterialResolution resolution;
        std::string resolveError;
        if (!BotanicalMaterialCatalog::resolve(key, resolution, &resolveError)) {
            appendPreflightError(
                errors, "slot '" + slotName + "', key '" + key +
                             "' (species '" + species + "'): " + resolveError);
            continue;
        }
        if (!resolution.available()) {
            appendPreflightError(
                errors, "slot '" + slotName + "', key '" + key +
                             "', species '" + species + "': " +
                             resolution.unavailableReason);
            continue;
        }
        int brush = DISCARD_BRUSH_INDEX;
        std::string brushError;
        if (!BotanicalMaterialCatalog::toOctreeBrush(resolution, brush,
                                                     &brushError)) {
            appendPreflightError(
                errors, "slot '" + slotName + "', key '" + key +
                             "' (species '" + species + "'): " + brushError);
            continue;
        }
        outResolutions[i] = std::move(resolution);
        outBrushes[i] = brush;
    }
    if (!errors.empty()) {
        if (error) *error = "tree stamp preflight failed: " + errors;
        return false;
    }
    return true;
}

// Shared geometry preparation and single stamp for validated six-slot brushes.
// Exactly one TreeGeometry/union/AABB and exactly one Octree::apply site.
bool stampWithValidatedBrushes(
    const TreeHandler& handler, Octree& octree,
    Octree::OctreeNodeDataHandler& updateHandler,
    Octree::OctreeNodeDataHandler& deleteHandler, const Transformation& model,
    const std::array<int, kTreeMaterialSlotCount>& brushes,
    const Simplifier& simplifier, glm::vec2 uvScale, std::string* error) {
    const std::vector<TreeSegment> all = collectAllSegments(handler);
    const float radiusFloor = radiusFloorFor(model, handler.params.meshMinSize);
    const float minSize = std::max(0.01f, handler.params.meshMinSize);
    const TreeGeometry geometry(all, model, radiusFloor);
    if (geometry.shapeCount() == 0) return true;

    bool allEqual = true;
    for (std::size_t i = 1; i < brushes.size(); ++i) {
        if (brushes[i] != brushes[0]) {
            allEqual = false;
            break;
        }
    }

    std::optional<SimpleBrush> simpleBrush;
    std::optional<TreeMaterialBrush> materialBrush;
    const BrushPainter* painter = nullptr;
    if (allEqual) {
        simpleBrush.emplace(brushes[0]);
        painter = &*simpleBrush;
    } else {
        materialBrush.emplace(all, model, radiusFloor, brushes, minSize);
        if (!materialBrush->valid()) {
            if (error) {
                *error = "tree stamp failed: " +
                         materialBrush->validationError();
            }
            return false;
        }
        painter = &*materialBrush;
    }
    octree.apply(AddSignedDistanceOperation(), geometry.sdf(), *painter,
                 TriplanarMappingPainter(uvScale), minSize, simplifier,
                 updateHandler, deleteHandler);
    return true;
}

}  // namespace

TreeGeometry TreeHandler::buildGeometry(const Transformation& model) const {
    const std::vector<TreeSegment> all = collectAllSegments(*this);
    return TreeGeometry(all, model,
                        radiusFloorFor(model, params.meshMinSize));
}

void TreeHandler::applyToOctree(Octree& octree,
                                Octree::OctreeNodeDataHandler& updateHandler,
                                Octree::OctreeNodeDataHandler& deleteHandler,
                                const Transformation& model,
                                int materialIndex,
                                const Simplifier& simplifier,
                                glm::vec2 uvScale) const {
    const TreeGeometry geometry = buildGeometry(model);
    if (geometry.shapeCount() == 0) return;
    const float minSize = std::max(0.01f, params.meshMinSize);
    // One apply for the complete tree. The union's own AABB/BVH bound the
    // traversal and its distance queries, so the octree never evaluates every
    // branch at every voxel.
    octree.apply(AddSignedDistanceOperation(), geometry.sdf(),
                 SimpleBrush(materialIndex), TriplanarMappingPainter(uvScale),
                 minSize, simplifier, updateHandler, deleteHandler);
}

bool TreeHandler::resolveMaterialBinding(
    const BotanicalMaterialBinding& binding,
    std::array<BotanicalMaterialResolution, kTreeMaterialSlotCount>& out,
    std::string* error) {
    if (error) error->clear();
    std::array<int, kTreeMaterialSlotCount> brushes{};
    return preflightBinding(binding, out, brushes, error);
}

bool TreeHandler::applyToOctree(
    Octree& octree, Octree::OctreeNodeDataHandler& updateHandler,
    Octree::OctreeNodeDataHandler& deleteHandler, const Transformation& model,
    const BotanicalMaterialBinding& binding, const Simplifier& simplifier,
    glm::vec2 uvScale, std::string* error) const {
    if (error) error->clear();
    std::array<BotanicalMaterialResolution, kTreeMaterialSlotCount>
        resolutions{};
    std::array<int, kTreeMaterialSlotCount> brushes{};
    if (!preflightBinding(binding, resolutions, brushes, error)) return false;
    return stampWithValidatedBrushes(*this, octree, updateHandler,
                                     deleteHandler, model, brushes, simplifier,
                                     uvScale, error);
}

#ifdef TREE_MATERIAL_STAMP_TEST_SEAM
bool TreeHandler::applyToOctreeWithPrevalidatedBrushesForTest(
    Octree& octree, Octree::OctreeNodeDataHandler& updateHandler,
    Octree::OctreeNodeDataHandler& deleteHandler, const Transformation& model,
    const std::array<int, kTreeMaterialSlotCount>& brushes,
    const Simplifier& simplifier, glm::vec2 uvScale, std::string* error) const {
    if (error) error->clear();
    for (std::size_t i = 0; i < brushes.size(); ++i) {
        if (!isValidBrush(brushes[i])) {
            if (error) {
                *error = "tree stamp test seam: invalid brush for slot '" +
                         std::string(treeMaterialSlotName(
                             static_cast<TreeMaterialSlot>(i))) +
                         "'";
            }
            return false;
        }
    }
    return stampWithValidatedBrushes(*this, octree, updateHandler,
                                     deleteHandler, model, brushes, simplifier,
                                     uvScale, error);
}
#endif

}  // namespace tree