#pragma once

#include <vulkan/vulkan.h>
#include <cstdint>

// Snapshot of every scene-static descriptor source. Compared by
// updateTextureDescriptorSet() so redundant allocation-listener callbacks are
// a no-op.
struct StaticTextureSignature {
    VkSampler samplers[5] = {};
    VkImageView views[5] = {};
    VkBuffer materials = VK_NULL_HANDLE;
    VkBuffer waterParams = VK_NULL_HANDLE;
    VkBuffer brushMap = VK_NULL_HANDLE;
    // Hierarchical material mixing sources (bindings 14-18).
    VkSampler mixNoiseSampler = VK_NULL_HANDLE;
    VkImageView mixNoiseView = VK_NULL_HANDLE;
    VkBuffer materialGroups = VK_NULL_HANDLE;
    VkBuffer terrainMixers = VK_NULL_HANDLE;
    VkBuffer materialMixRefs = VK_NULL_HANDLE;
    VkBuffer textureMixers = VK_NULL_HANDLE;
    // Surface texture mapping tables (bindings 42..44).
    VkBuffer mappingData = VK_NULL_HANDLE;
    VkBuffer mappingGrid = VK_NULL_HANDLE;
    VkBuffer mappingStats = VK_NULL_HANDLE;
    // Scene-wide procedural material profile table (binding 45).
    VkBuffer proceduralParams = VK_NULL_HANDLE;
    // Lab composition table (binding 46).
    VkBuffer proceduralLab = VK_NULL_HANDLE;
    // Surface-effect sidecar (bindings 47/48).
    VkBuffer surfaceEffectStacks = VK_NULL_HANDLE;
    VkBuffer surfaceEffectLayers = VK_NULL_HANDLE;
    // Bumped by TextureArrayManager::allocate()/destroy(). Included so a
    // (re)allocation always forces the descriptor refresh even if the
    // driver recycles image/sampler handles to the previous values
    // (perf report 23 C1 follow-up).
    uint32_t textureVersion = 0;
    bool valid = false;
    bool matches(const StaticTextureSignature& o) const {
        for (int i = 0; i < 5; ++i)
            if (samplers[i] != o.samplers[i] || views[i] != o.views[i]) return false;
        return materials == o.materials && waterParams == o.waterParams &&
               brushMap == o.brushMap &&
               mixNoiseSampler == o.mixNoiseSampler &&
               mixNoiseView == o.mixNoiseView &&
               materialGroups == o.materialGroups &&
               terrainMixers == o.terrainMixers &&
               materialMixRefs == o.materialMixRefs &&
               textureMixers == o.textureMixers &&
               mappingData == o.mappingData &&
               mappingGrid == o.mappingGrid &&
               mappingStats == o.mappingStats &&
               proceduralParams == o.proceduralParams &&
               proceduralLab == o.proceduralLab &&
               surfaceEffectStacks == o.surfaceEffectStacks &&
               surfaceEffectLayers == o.surfaceEffectLayers &&
               textureVersion == o.textureVersion;
    }
};
