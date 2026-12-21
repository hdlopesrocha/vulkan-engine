#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include "src/geometry/materials/gpu_types/SurfaceEffectStackGpu.hpp"
#include "src/geometry/materials/gpu_types/SurfaceEffectLayerGpu.hpp"

// Page-granular planning for the dynamic Surface Effects sidecar generations.
// Capacities grow in whole pages and are bounded by the Vulkan descriptor
// storage-buffer range supplied by the caller. This is a pure CPU planning
// object so transactional capacity decisions can be unit-tested without a
// Vulkan device.
struct SurfaceEffectStoragePlan {
    static constexpr uint32_t kStackPageSize = 256u;
    static constexpr uint32_t kLayerPageSize = 1024u;
    static constexpr uint32_t kInitialStackPages = 2u;
    static constexpr uint32_t kInitialLayerPages = 1u;

    size_t stackCapacity = 0;
    size_t layerCapacity = 0;
    bool stackGrowth = false;
    bool layerGrowth = false;
    uint64_t generation = 0;

    static SurfaceEffectStoragePlan initial(size_t minStacks,
                                            size_t maxRangeBytes);
    static bool planGrowth(size_t currentStacks, size_t currentLayers,
                           size_t requiredStacks, size_t requiredLayers,
                           size_t maxRangeBytes, uint64_t generation,
                           SurfaceEffectStoragePlan& out,
                           std::string* error = nullptr);
    bool buffersDiffer(const SurfaceEffectStoragePlan& other) const {
        return stackCapacity != other.stackCapacity ||
               layerCapacity != other.layerCapacity;
    }
    size_t stackBytes() const { return stackCapacity * sizeof(SurfaceEffectStackGpu); }
    size_t layerBytes() const { return layerCapacity * sizeof(SurfaceEffectLayerGpu); }
};
