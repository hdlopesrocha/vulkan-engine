#pragma once

#include <cstdint>
#include <vector>

#include <vulkan/vulkan.h>

#include "src/core/math/TileablePerlinNoise.hpp"
#include "src/render/gpu/resources/TextureImage.hpp"

class VulkanApp;

// Owns the precomputed, seamless noise texture array sampled by both mixing
// levels. One R8 2D array keeps the bandwidth minimal; every Material Group and
// Terrain Group Mixer references a slice by index, so groups that want the same
// field share it instead of allocating their own image.
//
// The slices are generated on the CPU at bring-up (deterministic per seed) and
// uploaded once. Nothing is regenerated per frame or per chunk.
class NoiseTextureLibrary {
public:
    static constexpr uint32_t kDefaultResolution = 256;
    static constexpr uint32_t kDefaultSliceCount = 8;

    NoiseTextureLibrary() = default;
    ~NoiseTextureLibrary() = default;

    NoiseTextureLibrary(const NoiseTextureLibrary&) = delete;
    NoiseTextureLibrary& operator=(const NoiseTextureLibrary&) = delete;

    // Generate the slices and create the GPU image. Must be called on the
    // render thread. Safe to call again to replace the image.
    void init(VulkanApp* app,
              uint32_t resolution = kDefaultResolution,
              uint32_t sliceCount = kDefaultSliceCount,
              uint32_t seed = 1u);

    [[nodiscard]] bool valid() const { return image_.image != VK_NULL_HANDLE; }
    [[nodiscard]] VkImageView view() const { return image_.view; }
    [[nodiscard]] VkSampler sampler() const { return sampler_; }
    [[nodiscard]] uint32_t resolution() const { return resolution_; }
    [[nodiscard]] uint32_t sliceCount() const { return sliceCount_; }
    [[nodiscard]] VkImage image() const { return image_.image; }

    // Per-slice generation settings, exposed for the debug UI.
    [[nodiscard]] const std::vector<TileablePerlinNoiseSettings>& sliceSettings() const {
        return sliceSettings_;
    }

private:
    void release(VulkanApp* app);

    TextureImage image_{};
    VkSampler sampler_ = VK_NULL_HANDLE;
    uint32_t resolution_ = 0;
    uint32_t sliceCount_ = 0;
    std::vector<TileablePerlinNoiseSettings> sliceSettings_;
    std::vector<std::vector<uint8_t>> slices_;
};
