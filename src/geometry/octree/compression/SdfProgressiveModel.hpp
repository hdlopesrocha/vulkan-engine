#pragma once

#include <vector>

#include "src/geometry/octree/compression/SdfResidualLayer.hpp"
#include "src/geometry/octree/compression/SdfVolume.hpp"

// Progressive SDF representation: SDF_n = SDF_base + R1 + ... + Rn.
// Level 0 is the independently evaluable coarse base; each residual layer adds
// one finer quantized detail band.
struct SdfProgressiveModel {
    int targetResolution = 0;
    int levels = 0;
    SdfVolume base;
    std::vector<SdfResidualLayer> residualLayers;

    bool valid() const {
        return base.valid() && targetResolution >= 2 &&
               static_cast<int>(residualLayers.size()) == levels;
    }
    uint64_t memoryBytes() const {
        uint64_t bytes = base.memoryBytes() + 16u;
        for (const SdfResidualLayer& layer : residualLayers) bytes += layer.memoryBytes();
        return bytes;
    }
};
