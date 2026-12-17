#include "ProceduralTextureLabGpu.hpp"

#include <chrono>
#include <cstring>

#include "../lab/LabGpuPack.hpp"
#include "../vulkan/core/VulkanApp.hpp"

namespace app {

bool ProceduralTextureLabGpu::initialize(VulkanApp* app) {
    if (!app) return false;
    if (ready()) return true;
    size_ = static_cast<VkDeviceSize>(sizeof(ProceduralLabGpuTable));
    VkBufferUsageFlags usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
    if (app->useDescriptorBuffer())
        usage |= VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;
    buffer_ = app->createBuffer(
        size_, usage,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
        true);
    if (buffer_.buffer == VK_NULL_HANDLE || buffer_.mappedData == nullptr) {
        app->destroyBuffer(buffer_);
        size_ = 0;
        return false;
    }
    table_ = ProceduralLabGpuTable{};
    uploaded_ = ProceduralLabGpuTable{};
    hasUploaded_ = false;
    uploadCount_ = 0;
    uploadedBytes_ = 0;
    lastRevision_ = 0;
    // Publish a valid zero/background table immediately so binding 46 never
    // contains uninitialized bytes even before the first lab edit.
    std::memcpy(buffer_.mappedData, &table_, sizeof(table_));
    uploaded_ = table_;
    hasUploaded_ = true;
    lastUploadBytes_ = sizeof(table_);
    uploadedBytes_ += sizeof(table_);
    uploadCount_ = 1;
    lastRevision_ = 0;
    return true;
}

void ProceduralTextureLabGpu::shutdown(VulkanApp* app) {
    if (app && buffer_.buffer != VK_NULL_HANDLE)
        app->destroyBuffer(buffer_);
    buffer_ = Buffer{};
    size_ = 0;
    hasUploaded_ = false;
    table_ = ProceduralLabGpuTable{};
    uploaded_ = ProceduralLabGpuTable{};
}

bool ProceduralTextureLabGpu::uploadIfChanged(
    VulkanApp* app, const ProceduralTextureLabState& state,
    const ProceduralSdfSettings* quality, float* cpuPackMs, float* uploadMs) {
    if (!ready() || !app) return false;
    if (hasUploaded_ && state.revision == lastRevision_) {
        if (cpuPackMs) *cpuPackMs = 0.0f;
        if (uploadMs) *uploadMs = 0.0f;
        return false;
    }
    const auto packStart = std::chrono::steady_clock::now();
    const ProceduralLabGpuTable next = packProceduralLabGpuTable(state, quality);
    const double packMs = std::chrono::duration<double, std::milli>(
                              std::chrono::steady_clock::now() - packStart)
                              .count();

    const auto uploadStart = std::chrono::steady_clock::now();
    auto* dst = static_cast<uint8_t*>(buffer_.mappedData);
    uint64_t bytes = 0;
    uint64_t changedEntries = 0;
    constexpr size_t headerBytes = offsetof(ProceduralLabGpuTable, entries);
    if (!hasUploaded_ ||
        std::memcmp(&uploaded_, &next, headerBytes) != 0) {
        std::memcpy(dst, &next, headerBytes);
        std::memcpy(&uploaded_, &next, headerBytes);
        bytes += headerBytes;
    }
    size_t changed = 0;
    for (size_t i = 0; i < next.entries.size(); ++i) {
        if (!hasUploaded_ ||
            std::memcmp(&uploaded_.entries[i], &next.entries[i],
                        sizeof(ProceduralLabEntryGpu)) != 0) {
            const size_t offset = offsetof(ProceduralLabGpuTable, entries) +
                                  i * sizeof(ProceduralLabEntryGpu);
            std::memcpy(dst + offset, &next.entries[i],
                        sizeof(ProceduralLabEntryGpu));
            std::memcpy(&uploaded_.entries[i], &next.entries[i],
                        sizeof(ProceduralLabEntryGpu));
            bytes += sizeof(ProceduralLabEntryGpu);
            ++changed;
            ++changedEntries;
        }
    }
    const double copyMs = std::chrono::duration<double, std::milli>(
                              std::chrono::steady_clock::now() - uploadStart)
                              .count();
    table_ = next;
    hasUploaded_ = true;
    lastRevision_ = state.revision;
    lastPackMs_ = packMs;
    lastUploadMs_ = copyMs;
    lastUploadBytes_ = bytes;
    lastChangedEntries_ = changedEntries;
    if (bytes > 0 || changed > 0) {
        uploadedBytes_ += bytes;
        ++uploadCount_;
    }
    if (cpuPackMs) *cpuPackMs = static_cast<float>(lastPackMs_);
    if (uploadMs) *uploadMs = static_cast<float>(copyMs);
    return bytes > 0 || changed > 0;
}

}  // namespace app
