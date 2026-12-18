#include "src/render/gpu/pipeline/PipelineCacheIdentity.hpp"

#include "src/render/gpu/pipeline/PipelineHash.hpp"

#include <cstdio>
#include <cstring>

namespace {
std::string hexBytes(const uint8_t* bytes, size_t count) {
    std::string out;
    out.reserve(count * 2);
    char buffer[3];
    for (size_t i = 0; i < count; ++i) {
        std::snprintf(buffer, sizeof(buffer), "%02x", bytes[i]);
        out += buffer;
    }
    return out;
}
} // namespace

PipelineCacheIdentity PipelineCacheIdentity::fromVulkan(
    VkPhysicalDevice physicalDevice) {
    PipelineCacheIdentity identity;
    VkPhysicalDeviceProperties props{};
    vkGetPhysicalDeviceProperties(physicalDevice, &props);
    identity.vendorId = props.vendorID;
    identity.deviceId = props.deviceID;
    identity.driverVersion = props.driverVersion;
    identity.apiVersion = props.apiVersion;
    std::memcpy(identity.pipelineCacheUUID.data(), props.pipelineCacheUUID,
                VK_UUID_SIZE);

    VkPhysicalDeviceIDProperties idProps{};
    idProps.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ID_PROPERTIES;
    VkPhysicalDeviceProperties2 props2{};
    props2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2;
    props2.pNext = &idProps;
    vkGetPhysicalDeviceProperties2(physicalDevice, &props2);
    std::memcpy(identity.deviceUUID.data(), idProps.deviceUUID, VK_UUID_SIZE);
    std::memcpy(identity.driverUUID.data(), idProps.driverUUID, VK_UUID_SIZE);
    identity.hasDeviceUUID = false;
    identity.hasDriverUUID = false;
    for (uint8_t b : identity.deviceUUID)
        if (b != 0) identity.hasDeviceUUID = true;
    for (uint8_t b : identity.driverUUID)
        if (b != 0) identity.hasDriverUUID = true;
    return identity;
}

std::vector<uint8_t> PipelineCacheIdentity::serialize() const {
    std::vector<uint8_t> out;
    PipelineHash::appendU32(out, vendorId);
    PipelineHash::appendU32(out, deviceId);
    PipelineHash::appendU32(out, driverVersion);
    PipelineHash::appendU32(out, apiVersion);
    PipelineHash::appendU32(out, formatVersion);
    PipelineHash::appendU8(out, hasDeviceUUID ? 1u : 0u);
    PipelineHash::appendU8(out, hasDriverUUID ? 1u : 0u);
    PipelineHash::appendBytes(out, pipelineCacheUUID.data(), VK_UUID_SIZE);
    PipelineHash::appendBytes(out, deviceUUID.data(), VK_UUID_SIZE);
    PipelineHash::appendBytes(out, driverUUID.data(), VK_UUID_SIZE);
    return out;
}

std::string PipelineCacheIdentity::toString() const {
    char buffer[256];
    std::snprintf(buffer, sizeof(buffer),
                  "ven_%04x-dev_%04x-drv_%08x-api_%u.%u.%u-fmt_%u-pc_%s-dev_%s-drv_%s",
                  vendorId, deviceId, driverVersion,
                  VK_VERSION_MAJOR(apiVersion), VK_VERSION_MINOR(apiVersion),
                  VK_VERSION_PATCH(apiVersion), formatVersion,
                  hexBytes(pipelineCacheUUID.data(), VK_UUID_SIZE).c_str(),
                  hexBytes(deviceUUID.data(), VK_UUID_SIZE).c_str(),
                  hexBytes(driverUUID.data(), VK_UUID_SIZE).c_str());
    return std::string(buffer);
}

std::string PipelineCacheIdentity::fileName() const {
    std::string name = toString();
    // Compact but still unique: keep the full identity string. File systems
    // accept it; replace path separators defensively.
    for (char& c : name) {
        if (c == '/' || c == '\\' || c == ':') c = '_';
    }
    return name + ".bin";
}
