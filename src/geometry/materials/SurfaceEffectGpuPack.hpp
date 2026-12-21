#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "src/geometry/materials/SurfaceEffectStore.hpp"
#include "src/geometry/materials/gpu_types/SurfaceEffectLayerGpu.hpp"
#include "src/geometry/materials/gpu_types/SurfaceEffectStackGpu.hpp"

// Deterministic CPU -> GPU packer for SurfaceEffectStore. Disabled layers are
// omitted; transient editor preview flags filter the packed output; geometry
// bounds are computed conservatively from the packed geometric layers.
struct SurfaceEffectPackLimits {
    size_t maxStacks = kSurfaceEffectMaxMaterialStacks;
    size_t maxLayers = kSurfaceEffectMaxLayersGpu;
};

class SurfaceEffectGpuPack {
public:
    static bool packLayer(const SurfaceEffectLayer& layer,
                          SurfaceEffectLayerGpu& out,
                          std::string* error = nullptr);
    static bool packAll(const SurfaceEffectStore& store,
                        size_t materialCount,
                        size_t definitionGraphCount,
                        size_t entryGraphCount,
                        std::vector<SurfaceEffectStackGpu>& outStacks,
                        std::vector<SurfaceEffectLayerGpu>& outLayers,
                        std::string* error = nullptr,
                        const SurfaceEffectPackLimits& limits = {});
};
