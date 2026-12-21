#include "src/geometry/materials/SurfaceEffectStoragePlan.hpp"

#include <algorithm>

namespace {

size_t roundUpPages(size_t required, uint32_t pageSize,
                    uint32_t minPages, size_t maxEntries) {
    if (required > maxEntries) return 0;
    size_t pages = (required + pageSize - 1u) / pageSize;
    pages = std::max<size_t>(pages, minPages);
    const size_t capacity = pages * pageSize;
    if (capacity < required || capacity > maxEntries) {
        // fit a partial last page only when the page-rounded capacity cannot fit
        const size_t maxPages = maxEntries / pageSize;
        if (maxPages < 1u) return required;
        return maxPages * pageSize;
    }
    return capacity;
}

} // namespace

SurfaceEffectStoragePlan SurfaceEffectStoragePlan::initial(
        size_t minStacks, size_t maxRangeBytes) {
    SurfaceEffectStoragePlan p;
    const size_t maxStacks = maxRangeBytes /
        std::max<size_t>(sizeof(SurfaceEffectStackGpu), 1u);
    const size_t maxLayers = maxRangeBytes /
        std::max<size_t>(sizeof(SurfaceEffectLayerGpu), 1u);
    p.stackCapacity = roundUpPages(minStacks, kStackPageSize,
                                   kInitialStackPages, maxStacks);
    p.layerCapacity = roundUpPages(0u, kLayerPageSize,
                                   kInitialLayerPages, maxLayers);
    p.stackGrowth = true;
    p.layerGrowth = true;
    return p;
}

bool SurfaceEffectStoragePlan::planGrowth(
        size_t currentStacks, size_t currentLayers,
        size_t requiredStacks, size_t requiredLayers,
        size_t maxRangeBytes, uint64_t generation,
        SurfaceEffectStoragePlan& out, std::string* error) {
    const size_t maxStacks = maxRangeBytes /
        std::max<size_t>(sizeof(SurfaceEffectStackGpu), 1u);
    const size_t maxLayers = maxRangeBytes /
        std::max<size_t>(sizeof(SurfaceEffectLayerGpu), 1u);
    if (requiredStacks > maxStacks || requiredLayers > maxLayers) {
        if (error) *error = "surface effect sidecar exceeds device storage buffer range";
        return false;
    }
    SurfaceEffectStoragePlan p;
    p.generation = generation;
    p.stackCapacity = std::max(currentStacks,
        roundUpPages(requiredStacks, kStackPageSize, kInitialStackPages, maxStacks));
    p.layerCapacity = std::max(currentLayers,
        roundUpPages(requiredLayers, kLayerPageSize, kInitialLayerPages, maxLayers));
    p.stackGrowth = p.stackCapacity > currentStacks;
    p.layerGrowth = p.layerCapacity > currentLayers;
    out = p;
    if (error) error->clear();
    return true;
}
