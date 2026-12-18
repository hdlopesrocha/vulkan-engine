#pragma once

#include <vulkan/vulkan.h>

#include <array>
#include <cstdint>
#include <string>
#include <vector>

// Device/driver identity for persistent pipeline cache files. Incompatible
// devices, drivers or cache formats never share a file.
struct PipelineCacheIdentity {
    uint32_t vendorId = 0;
    uint32_t deviceId = 0;
    uint32_t driverVersion = 0;
    uint32_t apiVersion = 0;
    uint32_t formatVersion = 1;
    std::array<uint8_t, VK_UUID_SIZE> pipelineCacheUUID{};
    std::array<uint8_t, VK_UUID_SIZE> deviceUUID{};
    std::array<uint8_t, VK_UUID_SIZE> driverUUID{};
    bool hasDeviceUUID = false;
    bool hasDriverUUID = false;

    static PipelineCacheIdentity fromVulkan(VkPhysicalDevice physicalDevice);

    bool operator==(const PipelineCacheIdentity& other) const = default;

    std::vector<uint8_t> serialize() const;
    std::string toString() const;
    std::string fileName() const;
};
