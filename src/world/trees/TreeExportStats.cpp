#include "src/world/trees/TreeExportStats.hpp"

#include <cmath>

#include "src/core/io/DocumentJson.hpp"
#include "src/world/landmarks/document/ModelDocument.hpp"
#include "src/world/trees/document/TreeDocument.hpp"

namespace tree {

TreeExportStats TreeExportStats::compute(const TreeDocument& document,
                                         const ModelDocument& model,
                                         double exportMs, double loadMs) {
    TreeExportStats stats;
    stats.nodes = static_cast<int>(document.nodes.size());
    stats.branches = static_cast<int>(model.dimension("branchCapsules", 0.0));
    stats.deadwood = static_cast<int>(model.dimension("deadwoodSegments", 0.0));
    stats.brokenStubs = static_cast<int>(model.dimension("brokenStubs", 0.0));
    stats.trunkDetails = static_cast<int>(
        model.dimension("trunkDetailSegments", 0.0));
    stats.roots = static_cast<int>(model.dimension("rootSegments", 0.0));
    stats.rootNodes = static_cast<int>(model.dimension("rootNodes", 0.0));
    stats.foliageClusters = static_cast<int>(
        model.dimension("foliageClusters", 0.0));
    stats.flowerFeatures = static_cast<int>(model.dimension("flowers", 0.0));
    stats.fruitFeatures = static_cast<int>(model.dimension("fruits", 0.0));
    stats.botanicalFeatures = static_cast<int>(
        model.dimension("botanicalFeatures", 0.0));
    stats.cavities = static_cast<int>(model.dimension("cavities", 0.0));
    stats.sdfPrimitives = static_cast<int>(
        model.dimension("sdfPrimitives", 0.0));
    stats.lodMediumBranches = static_cast<int>(
        model.dimension("lodMediumBranches", 0.0));
    stats.lodMediumFoliage = static_cast<int>(
        model.dimension("lodMediumFoliage", 0.0));
    stats.lodCoarseBranches = static_cast<int>(
        model.dimension("lodCoarseBranches", 0.0));
    stats.lodCoarseFoliage = static_cast<int>(
        model.dimension("lodCoarseFoliage", 0.0));
    if (const geojson::Value* solids =
            documentJsonMember(model.impostor, "solids");
        solids && solids->isArray()) {
        stats.lodImpostorSolids = static_cast<int>(solids->array.size());
    }
    stats.estimatedMemoryBytes = model.dimension("estimatedMemoryBytes", 0.0);
    stats.estimatedGpuBytes = model.dimension("estimatedGpuBytes", 0.0);
    stats.serializedBytes = static_cast<double>(model.serialize().size());
    stats.exportMs = std::isfinite(exportMs) ? exportMs : 0.0;
    stats.loadMs = std::isfinite(loadMs) ? loadMs : 0.0;
    stats.contentHash = model.contentHash();
    return stats;
}

} // namespace tree
