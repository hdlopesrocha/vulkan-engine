#pragma once

#include "src/render/gpu/core/vulkan.hpp"
#include "src/render/gpu/resources/Buffer.hpp"
#include "src/core/types/MaterialProperties.hpp"
#include "src/core/types/BrushImage.hpp"
#include "src/render/gpu/ssbo/Material.hpp"
#include "src/geometry/materials/gpu_types/SurfaceEffectLayerGpu.hpp"
#include "src/geometry/materials/gpu_types/SurfaceEffectStackGpu.hpp"
#include <glm/glm.hpp>
#include <string>
#include <vector>

class VulkanApp;
struct SurfaceEffectStore;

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

    // ── Surface-effect sidecar (set 0 bindings 47/48) ────────────────────
    void allocateSurfaceEffects(size_t count, VulkanApp* app);
    bool syncSurfaceEffects(const SurfaceEffectStore& store, VulkanApp* app);
    Buffer& getSurfaceEffectStackBuffer() { return surfaceEffectStackBuffer; }
    Buffer& getSurfaceEffectLayerBuffer() { return surfaceEffectLayerBuffer; }
    size_t surfaceEffectStackBufferSize() const { return surfaceEffectStackByteSize; }
    size_t surfaceEffectLayerBufferSize() const { return surfaceEffectLayerByteSize; }
    size_t surfaceEffectMaterialStackCount() const { return surfaceEffectStackCount; }
    size_t surfaceEffectStackCapacity() const { return surfaceEffectStackCapacity_; }
    size_t surfaceEffectLayerCapacity() const { return surfaceEffectLayerCapacity_; }
    uint64_t surfaceEffectRevision() const { return surfaceEffectRevision_; }
    uint64_t surfaceEffectGeneration() const { return surfaceEffectGeneration_; }
    uint64_t surfaceEffectCommittedRevision() const { return lastCommittedRevision_; }
    uint64_t surfaceEffectRejectedRevision() const { return lastRejectedRevision_; }
    bool surfaceEffectHasRejectedState() const { return hasRejectedState_; }
    bool surfaceEffectBuffersDirty() const { return surfaceEffectBuffersDirty_; }
    void clearSurfaceEffectBuffersDirty() { surfaceEffectBuffersDirty_ = false; }
    uint32_t surfaceEffectActiveMaterialCount() const { return activeMaterialStacks_; }
    uint32_t surfaceEffectActiveLayerCount() const { return activeLayers_; }
    uint32_t surfaceEffectGeometryLayerCount() const { return geometryLayers_; }
    const std::string& surfaceEffectError() const { return surfaceEffectError_; }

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

    Buffer surfaceEffectStackBuffer{};
    Buffer surfaceEffectLayerBuffer{};
    size_t surfaceEffectStackCount = 0;
    size_t surfaceEffectStackCapacity_ = 0;
    size_t surfaceEffectLayerCapacity_ = 0;
    size_t surfaceEffectStackByteSize = 0;
    size_t surfaceEffectLayerByteSize = 0;
    std::vector<SurfaceEffectStackGpu> packedStacks_;
    std::vector<SurfaceEffectLayerGpu> packedLayers_;
    uint64_t lastCommittedRevision_ = UINT64_MAX;
    uint64_t lastCommittedHash_ = 0;
    uint64_t lastRejectedRevision_ = UINT64_MAX;
    uint64_t lastRejectedHash_ = 0;
    bool hasRejectedState_ = false;
    bool surfaceEffectBuffersDirty_ = false;
    uint64_t surfaceEffectGeneration_ = 0;
    uint64_t surfaceEffectRevision_ = 0;
    uint32_t activeMaterialStacks_ = 0;
    uint32_t activeLayers_ = 0;
    uint32_t geometryLayers_ = 0;
    std::string surfaceEffectError_;
};
