#pragma once

#include <cstdint>

class ModelDocument;
class TreeDocument;

namespace tree {

// Deterministic export/load statistics for one authored tree and its generated
// VK model. Counts, memory estimates, serialized size and content hash are
// deterministic for identical inputs; exportMs/loadMs are measured wall times
// supplied by tools/tests and never enter the serialized document.
struct TreeExportStats {
    int nodes = 0;
    int branches = 0;
    int deadwood = 0;
    int brokenStubs = 0;
    int trunkDetails = 0;
    int roots = 0;
    int rootNodes = 0;
    int foliageClusters = 0;
    int flowerFeatures = 0;
    int fruitFeatures = 0;
    int botanicalFeatures = 0;
    int cavities = 0;
    int sdfPrimitives = 0;
    int lodMediumBranches = 0;
    int lodMediumFoliage = 0;
    int lodCoarseBranches = 0;
    int lodCoarseFoliage = 0;
    int lodImpostorSolids = 0;
    double estimatedMemoryBytes = 0.0;
    double estimatedGpuBytes = 0.0;
    double serializedBytes = 0.0;
    double exportMs = 0.0;
    double loadMs = 0.0;
    std::uint64_t contentHash = 0;

    static TreeExportStats compute(const TreeDocument& document,
                                   const ModelDocument& model,
                                   double exportMs = 0.0,
                                   double loadMs = 0.0);
};

} // namespace tree
