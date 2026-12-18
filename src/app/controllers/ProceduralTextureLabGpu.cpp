#include "src/app/controllers/ProceduralTextureLabGpu.hpp"

#include <chrono>
#include <cstring>

#include "src/geometry/procedural/lab/LabGpuPack.hpp"
#include "src/render/gpu/core/VulkanApp.hpp"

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
    // Keep hasUploaded_ false so the first upload publishes the header,
    // entry records, definitionGraphs[113] and entryGraphs[8] as one coherent
    // table; the buffer is zero-initialised immediately to stay valid meanwhile.
    hasUploaded_ = false;
    uploadCount_ = 0;
    uploadedBytes_ = 0;
    lastRevision_ = 0;
    std::memcpy(buffer_.mappedData, &table_, sizeof(table_));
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
        std::memcpy(static_cast<void*>(&uploaded_), &next, headerBytes);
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
    // Definition graphs are static catalogue data; copy the block when the
    // buffer is first populated. Entry graphs are diffed per entry so a live
    // node edit uploads only its 1760-byte graph record.
    const size_t definitionOffset =
        offsetof(ProceduralLabGpuTable, definitionGraphs);
    const size_t definitionBytes =
        sizeof(ProceduralLabGpuTable::definitionGraphs);
    if (!hasUploaded_ ||
        std::memcmp(&uploaded_.definitionGraphs, &next.definitionGraphs,
                    definitionBytes) != 0) {
        std::memcpy(dst + definitionOffset, &next.definitionGraphs,
                    definitionBytes);
        std::memcpy(&uploaded_.definitionGraphs, &next.definitionGraphs,
                    definitionBytes);
        bytes += definitionBytes;
    }
    for (size_t i = 0; i < next.entryGraphs.size(); ++i) {
        if (!hasUploaded_ ||
            std::memcmp(&uploaded_.entryGraphs[i], &next.entryGraphs[i],
                        sizeof(ProceduralSdfGraphGpu)) != 0) {
            const size_t offset = offsetof(ProceduralLabGpuTable, entryGraphs) +
                                  i * sizeof(ProceduralSdfGraphGpu);
            std::memcpy(dst + offset, &next.entryGraphs[i],
                        sizeof(ProceduralSdfGraphGpu));
            std::memcpy(&uploaded_.entryGraphs[i], &next.entryGraphs[i],
                        sizeof(ProceduralSdfGraphGpu));
            bytes += sizeof(ProceduralSdfGraphGpu);
            ++changed;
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
