#pragma once

#include "src/render/gpu/core/vulkan.hpp"
#include "src/render/gpu/resources/Buffer.hpp"
#include "src/core/types/MaterialProperties.hpp"
#include "src/core/types/BrushImage.hpp"
#include "src/render/gpu/ssbo/Material.hpp"
#include <glm/glm.hpp>

class VulkanApp;

class MaterialManager {
public:
    MaterialManager() = default;
    ~MaterialManager() = default;

    // Allocate GPU storage for `count` materials using provided VulkanApp.
    void allocate(size_t count, VulkanApp* app);

    // Update a single material at `index` from CPU-side MaterialProperties.
    void update(size_t index, const MaterialProperties& mat, VulkanApp* app);

    // ── Brush map ───────────────────────────────────────────────────────────
    // Per-brush image source table (src/core/types/ImageType.hpp). One uvec2 {type,index}
    // per brush, read by the shaders to resolve which array/layer a brush samples.
    void allocateBrushMap(size_t count, VulkanApp* app);
    void updateBrushMap(size_t index, const BrushImage& image, VulkanApp* app);
    Buffer& getBrushMapBuffer() { return brushMapBuffer; }
    size_t brushMapEntryCount() const { return brushMapCount; }
    // Byte size of the brush-map storage buffer (vkGetDescriptorEXT forbids
    // VK_WHOLE_SIZE). 0 when not allocated.
    size_t brushMapBufferSize() const { return brushMapByteSize; }

    // Access underlying storage buffer (for descriptor binding)
    Buffer& getBuffer() { return materialBuffer; }
    // Byte size of the storage buffer (for vkGetDescriptorEXT, which forbids
    // VK_WHOLE_SIZE ranges). 0 when not allocated.
    size_t bufferSize() const { return materialBufferSize; }

private:
    Buffer materialBuffer{};
    size_t materialCount = 0;
    size_t materialBufferSize = 0;
    Buffer brushMapBuffer{};
    size_t brushMapCount = 0;
    size_t brushMapByteSize = 0;
};
