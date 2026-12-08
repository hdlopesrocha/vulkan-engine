#pragma once

#include <cstddef>
#include <vector>

#include "services/NoiseTextureLibrary.hpp"
#include "materials/MaterialMixLibrary.hpp"
#include "vulkan/resources/Buffer.hpp"
#include "vulkan/ssbo/MaterialGroupGpu.hpp"
#include "vulkan/ssbo/MaterialMixRefGpu.hpp"
#include "vulkan/ssbo/TerrainMixerGpu.hpp"
#include "vulkan/ssbo/TextureMixerGpu.hpp"

class VulkanApp;

// GPU-side owner of the material-mixing data:
//   * the material-group records (level-1 mixer + variations),
//   * the terrain group mixer records (level-2 mixer + group entries),
//   * the per-brush resolution table (16 bytes of state per brush, not per
//     vertex),
//   * the shared precomputed noise texture array.
//
// All records live in host-visible storage buffers and are re-uploaded only
// when MaterialMixLibrary's revision changes. The octree is never touched by an
// update: brush indices stay valid and only the small tables change.
class MaterialMixManager {
public:
    MaterialMixManager() = default;
    ~MaterialMixManager() = default;

    // Allocate the buffers/noise texture from the current library contents.
    // `library` must outlive the manager (MyApp owns both).
    void initialize(VulkanApp* app, const MaterialMixLibrary& library);

    // Rebuild the GPU records when the library revision changed. Cheap no-op
    // otherwise (the steady state performs zero writes).
    void uploadIfDirty(VulkanApp* app, const MaterialMixLibrary& library);

    [[nodiscard]] bool ready() const { return ready_; }

    [[nodiscard]] Buffer& groupBuffer() { return groupBuffer_; }
    [[nodiscard]] Buffer& terrainMixerBuffer() { return terrainMixerBuffer_; }
    [[nodiscard]] Buffer& mixRefBuffer() { return mixRefBuffer_; }
    [[nodiscard]] Buffer& textureMixerBuffer() { return textureMixerBuffer_; }
    [[nodiscard]] size_t groupBufferSize() const { return groupBufferSize_; }
    [[nodiscard]] size_t terrainMixerBufferSize() const { return terrainMixerBufferSize_; }
    [[nodiscard]] size_t mixRefBufferSize() const { return mixRefBufferSize_; }
    [[nodiscard]] size_t textureMixerBufferSize() const { return textureMixerBufferSize_; }

    [[nodiscard]] NoiseTextureLibrary& noise() { return noise_; }
    [[nodiscard]] const NoiseTextureLibrary& noise() const { return noise_; }

    [[nodiscard]] size_t groupCount() const { return groupCount_; }
    [[nodiscard]] size_t terrainMixerCount() const { return terrainMixerCount_; }
    [[nodiscard]] size_t mixRefCount() const { return mixRefCount_; }
    [[nodiscard]] size_t textureMixerCount() const { return textureMixerCount_; }
    [[nodiscard]] uint64_t uploadedRevision() const { return uploadedRevision_; }

private:
    void ensureCapacity(VulkanApp* app, size_t groups, size_t terrainMixers,
                        size_t refs, size_t textureMixers);
    void buildAndUpload(VulkanApp* app, const MaterialMixLibrary& library);

    Buffer groupBuffer_{};
    Buffer terrainMixerBuffer_{};
    Buffer mixRefBuffer_{};
    Buffer textureMixerBuffer_{};
    size_t groupBufferSize_ = 0;
    size_t terrainMixerBufferSize_ = 0;
    size_t mixRefBufferSize_ = 0;
    size_t textureMixerBufferSize_ = 0;

    size_t groupCount_ = 0;
    size_t terrainMixerCount_ = 0;
    size_t mixRefCount_ = 0;
    size_t textureMixerCount_ = 0;

    NoiseTextureLibrary noise_{};
    uint64_t uploadedRevision_ = 0;
    bool ready_ = false;
};
