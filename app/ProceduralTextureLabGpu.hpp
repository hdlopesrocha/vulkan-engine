#pragma once

#include <cstdint>

#include <vulkan/vulkan.h>

#include "../lab/ProceduralTextureLabState.hpp"
#include "../vulkan/resources/Buffer.hpp"
#include "../vulkan/ssbo/ProceduralLabGpuTable.hpp"

class VulkanApp;

namespace app {

// Owns the fixed-size host-coherent GPU composition table (set 0 binding 46)
// for the Procedural Texture Lab. Uploads are revision-gated and copy only the
// changed fixed-table regions (112-byte header and modified 320-byte entry
// records) into the persistent mapping, so material edits never allocate or
// rebuild descriptors.
class ProceduralTextureLabGpu {
public:
    ProceduralTextureLabGpu() = default;
    ~ProceduralTextureLabGpu() = default;
    ProceduralTextureLabGpu(const ProceduralTextureLabGpu&) = delete;
    ProceduralTextureLabGpu& operator=(const ProceduralTextureLabGpu&) = delete;

    bool initialize(VulkanApp* app);
    void shutdown(VulkanApp* app);

    [[nodiscard]] bool ready() const {
        return buffer_.buffer != VK_NULL_HANDLE && buffer_.mappedData != nullptr;
    }
    [[nodiscard]] const Buffer& buffer() const { return buffer_; }
    [[nodiscard]] VkDeviceSize size() const { return size_; }
    [[nodiscard]] const ProceduralLabGpuTable& table() const { return table_; }

    // Returns true when the GPU table changed. `cpuPackMs` / `uploadMs` report
    // wall time for the packing and persistent-mapping copy steps.
    bool uploadIfChanged(VulkanApp* app, const ProceduralTextureLabState& state,
                         const ProceduralSdfSettings* quality,
                         float* cpuPackMs = nullptr, float* uploadMs = nullptr);

    [[nodiscard]] uint32_t activeEntryCount() const {
        return static_cast<uint32_t>(table_.header.x);
    }
    [[nodiscard]] float maxReliefMeters() const { return table_.mapping.w; }
    [[nodiscard]] float maxBoundLq() const { return table_.mapping.z; }
    [[nodiscard]] uint64_t uploadCount() const { return uploadCount_; }
    [[nodiscard]] uint64_t uploadedBytes() const { return uploadedBytes_; }
    [[nodiscard]] uint64_t lastUploadedRevision() const { return lastRevision_; }
    [[nodiscard]] uint64_t lastUploadBytes() const { return lastUploadBytes_; }
    [[nodiscard]] uint64_t lastChangedEntries() const { return lastChangedEntries_; }
    [[nodiscard]] double lastPackMs() const { return lastPackMs_; }
    [[nodiscard]] double lastUploadMs() const { return lastUploadMs_; }

private:
    Buffer buffer_{};
    VkDeviceSize size_ = 0;
    ProceduralLabGpuTable table_{};
    ProceduralLabGpuTable uploaded_{};
    bool hasUploaded_ = false;
    uint64_t uploadCount_ = 0;
    uint64_t uploadedBytes_ = 0;
    uint64_t lastUploadBytes_ = 0;
    uint64_t lastChangedEntries_ = 0;
    uint64_t lastRevision_ = 0;
    double lastPackMs_ = 0.0;
    double lastUploadMs_ = 0.0;
};

}  // namespace app
