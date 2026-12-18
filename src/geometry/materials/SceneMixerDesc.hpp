#pragma once

#include <cstdint>

// Legacy CPU/export blend descriptor for one mixer slot: a Perlin-noise blend
// of the primary and secondary source layers. Runtime rendering no longer
// generates this combined layer; the slot resolves to a Terrain Group Mixer
// (src/world/scenes/SceneMaterialGroups) evaluated on the GPU. Kept for the offline
// exporter, which approximates the pair blend without a device.
struct SceneMixerDesc {
    uint32_t target = 0;
    uint32_t primary = 0;
    uint32_t secondary = 0;
    float perlinScale = 8.0f;
    float perlinOctaves = 4.0f;
    float perlinPersistence = 0.5f;
    float perlinLacunarity = 2.0f;
    float perlinBrightness = 0.0f;
    float perlinContrast = 5.0f;
    uint32_t perlinSeed = 12345;
    float perlinTime = 0.0f;
};
