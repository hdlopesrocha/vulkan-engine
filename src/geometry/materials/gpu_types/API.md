# `src/geometry/materials/gpu_types/` API

Include the owning header directly. All layouts are `std430`-compatible and
asserted with `static_assert`.

## `SurfaceEffectStackGpu` (`SurfaceEffectStackGpu.hpp`)

```cpp
struct SurfaceEffectStackGpu {
    glm::uvec4 header{0u};          // layerOffset, layerCount, geometryLayerCount, flags
    glm::vec4 geometryBounds{0.0f}; // maxBound, lipschitz, minWavelength, geometryActive
};
static_assert(sizeof(SurfaceEffectStackGpu) == 32);
inline constexpr uint32_t kSurfaceEffectMaxMaterialStacks = 4096u;
inline constexpr uint32_t kSurfaceEffectMaxLayersGpu = 1024u;
inline constexpr uint32_t kSurfaceEffectPreviewMaskOnlyBit = 1u << 1u;
inline constexpr uint32_t kSurfaceEffectPreviewBypassBit = 1u << 2u;
```

Offsets: `header` 0, `geometryBounds` 16. Matches binding 47
`surfaceEffectStacks[]`.

## `SurfaceEffectLayerGpu` (`SurfaceEffectLayerGpu.hpp`)

```cpp
struct SurfaceEffectLayerGpu {
    glm::uvec4 info;        // type, mode, seed, flags
    glm::vec4 spatial;      // xyz scale (m), w frequency
    glm::vec4 params;       // intensity, threshold, edgeWidth, blendAmount
    glm::vec4 direction;    // xyz direction, w variation
    glm::vec4 orientation;  // xyz orientation, w warp
    glm::vec4 maskShape;    // radius, length, width, height
    glm::vec4 maskParams;   // repeat, density, threshold, edge
    glm::vec4 maskExtra;    // variation, warp, lodScale, lodBias
    glm::vec4 sources;      // materialIndex, graphIndex, maskGraphIndex, reserved
    glm::vec4 geometry;     // depth, maxBound, wavelength, lipschitz
    glm::vec4 geometry2;    // smoothness, heightScale, reserved, reserved
    glm::vec4 channelsA;    // albedo, normal, roughness, metallic intensity
    glm::vec4 channelsB;    // ao, height, emissive, wetness intensity
    glm::vec4 coverageA;    // albedo, normal, roughness, metallic coverage
    glm::vec4 coverageB;    // ao, height, emissive, wetness coverage
    glm::vec4 scaleA;       // albedo, normal, roughness, metallic scale
    glm::vec4 scaleB;       // ao, height, emissive, wetness scale
    glm::uvec4 channelBlend; // x enable mask, y packed 4-bit blend modes
    glm::uvec4 channelMatA;  // per-channel material overrides (0xFFFFFFFF = -1)
    glm::uvec4 channelMatB;  // per-channel material overrides (0xFFFFFFFF = -1)
    glm::vec4 tint;          // rgb tint, w reserved
    glm::vec4 emissiveColor; // rgb emissive, w reserved
};
static_assert(sizeof(SurfaceEffectLayerGpu) == 352);
```

Offsets: `info` 0, `spatial` 16, `params` 32, `direction` 48, `orientation` 64,
`maskShape` 80, `maskParams` 96, `maskExtra` 112, `sources` 128, `geometry`
144, `geometry2` 160, `channelsA` 176, `channelsB` 192, `coverageA` 208,
`coverageB` 224, `scaleA` 240, `scaleB` 256, `channelBlend` 272,
`channelMatA` 288, `channelMatB` 304, `tint` 320, `emissiveColor` 336. Matches
binding 48 `surfaceEffectLayers[]`.
