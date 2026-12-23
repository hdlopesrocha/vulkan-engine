#pragma once

#include "src/core/types/WaterSettings.hpp"
#include "src/render/gpu/ssbo/WaterParams.hpp"

// CPU-side packing of one WaterSettings layer into the GPU WaterParams
// record. Kept Vulkan-free (only glm + plain types) so the CPU contract tests
// can verify exact offsets, period/scale conversions and default values
// without linking the renderer.
class WaterParamsPacking {
public:
    // Pack authored WaterSettings into the GPU record; periods are still in
    // authored units (call convertPeriodsToScales before upload).
    static WaterParams pack(const WaterSettings& settings);

    // Convert authored periods to shader spatial scales exactly once at the
    // upload boundary. shoreWaveFade stays in metres (it is a depth, not a
    // period); this fixes the legacy 1/depth packing bug.
    static void convertPeriodsToScales(WaterParams& gpu);
};
