#pragma once

#include <cstddef>
#include <cstdint>

#include <glm/glm.hpp>

// GPU directory entry per material palette slot (set 0 binding 47).
struct SurfaceEffectStackGpu {
    glm::uvec4 header{0u}; // x=layerOffset, y=layerCount, z=geometryLayerCount, w=flags
    glm::vec4 geometryBounds{0.0f}; // x=maxBound, y=lipschitz, z=minWavelength, w=geometryActive
};
static_assert(sizeof(SurfaceEffectStackGpu) == 32,
              "SurfaceEffectStackGpu must match the GLSL std430 layout");
static_assert(offsetof(SurfaceEffectStackGpu, header) == 0,
              "SurfaceEffectStackGpu header offset");
static_assert(offsetof(SurfaceEffectStackGpu, geometryBounds) == 16,
              "SurfaceEffectStackGpu bounds offset");

// Compatibility upper bounds for the default packer. The runtime storage plan
// grows the GPU buffers in pages and additionally clamps to the device's
// maxStorageBufferRange; these values keep CPU pack calls deterministic and
// safely below typical Vulkan limits (65536 * 32 B = 2 MiB; 65536 * 352 B =
// 22 MiB, both far below the minimum 128 MiB storage buffer range).
inline constexpr uint32_t kSurfaceEffectPageStacks = 256u;
inline constexpr uint32_t kSurfaceEffectPageLayers = 1024u;
inline constexpr uint32_t kSurfaceEffectMaxMaterialStacks = 65536u;
inline constexpr uint32_t kSurfaceEffectMaxLayersGpu = 65536u;
inline constexpr uint32_t kSurfaceEffectPreviewBypassBit = 1u << 2u;
inline constexpr uint32_t kSurfaceEffectPreviewMaskOnlyBit = 1u << 1u;
