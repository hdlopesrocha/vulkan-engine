#include "src/render/gpu/pipeline/PipelineBinaryCache.hpp"

#include "src/render/gpu/pipeline/PipelineHash.hpp"

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <unistd.h>

namespace {
constexpr const char* kMagic = "VKPIPEBN";
constexpr uint32_t kFormatVersion = 1;
} // namespace

PipelineBinaryCache::FnTable PipelineBinaryCache::resolveFunctions(
    VkDevice device) {
    FnTable table;
    if (device == VK_NULL_HANDLE) return table;
    table.createPipelineBinaries =
        reinterpret_cast<PFN_vkCreatePipelineBinariesKHR>(
            vkGetDeviceProcAddr(device, "vkCreatePipelineBinariesKHR"));
    table.destroyPipelineBinary =
        reinterpret_cast<PFN_vkDestroyPipelineBinaryKHR>(
            vkGetDeviceProcAddr(device, "vkDestroyPipelineBinaryKHR"));
    table.getPipelineBinaryData =
        reinterpret_cast<PFN_vkGetPipelineBinaryDataKHR>(
            vkGetDeviceProcAddr(device, "vkGetPipelineBinaryDataKHR"));
    return table;
}

PipelineBinaryCache::PipelineBinaryCache(VkDevice device,
                                         PipelineCacheIdentity identity,
                                         bool supported,
                                         std::string directory)
    : device_(device),
      identity_(identity),
      directory_(std::move(directory)) {
    if (!supported || device == VK_NULL_HANDLE) return;
    fn_ = resolveFunctions(device);
    available_ = fn_.createPipelineBinaries && fn_.destroyPipelineBinary &&
                 fn_.getPipelineBinaryData;
}

bool PipelineBinaryCache::extract(VkPipeline pipeline, Blob& outBlob) const {
    if (!available_ || pipeline == VK_NULL_HANDLE) return false;
    VkPipelineBinaryCreateInfoKHR createInfo{};
    createInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_BINARY_CREATE_INFO_KHR;
    createInfo.pipeline = pipeline;

    VkPipelineBinaryHandlesInfoKHR handles{};
    handles.sType = VK_STRUCTURE_TYPE_PIPELINE_BINARY_HANDLES_INFO_KHR;
    VkResult result = fn_.createPipelineBinaries(device_, &createInfo, nullptr,
                                                 &handles);
    if (handles.pipelineBinaryCount == 0 ||
        (result != VK_SUCCESS && result != VK_INCOMPLETE)) {
        return false;
    }
    std::vector<VkPipelineBinaryKHR> binaries(handles.pipelineBinaryCount,
                                              VK_NULL_HANDLE);
    handles.pPipelineBinaries = binaries.data();
    result = fn_.createPipelineBinaries(device_, &createInfo, nullptr, &handles);
    if (result != VK_SUCCESS) return false;

    outBlob = Blob{};
    VkPipelineBinaryKeyKHR binaryKey{};
    binaryKey.sType = VK_STRUCTURE_TYPE_PIPELINE_BINARY_KEY_KHR;
    VkPipelineBinaryDataInfoKHR dataInfo{};
    dataInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_BINARY_DATA_INFO_KHR;
    dataInfo.pipelineBinary = binaries[0];
    size_t dataSize = 0;
    result = fn_.getPipelineBinaryData(device_, &dataInfo, &binaryKey, &dataSize,
                                       nullptr);
    if (result == VK_SUCCESS && dataSize > 0) {
        outBlob.data.resize(dataSize);
        result = fn_.getPipelineBinaryData(device_, &dataInfo, &binaryKey,
                                           &dataSize, outBlob.data.data());
        if (result == VK_SUCCESS) {
            outBlob.data.resize(dataSize);
            outBlob.key.assign(binaryKey.key,
                               binaryKey.key + binaryKey.keySize);
        } else {
            outBlob = Blob{};
        }
    }
    destroyBinaries(binaries);
    return outBlob.valid();
}

bool PipelineBinaryCache::restore(
    const Blob& blob, std::vector<VkPipelineBinaryKHR>& outBinaries) const {
    outBinaries.clear();
    if (!available_ || !blob.valid()) return false;
    VkPipelineBinaryKeyKHR key{};
    key.sType = VK_STRUCTURE_TYPE_PIPELINE_BINARY_KEY_KHR;
    key.keySize = static_cast<uint32_t>(
        std::min<size_t>(blob.key.size(), VK_MAX_PIPELINE_BINARY_KEY_SIZE_KHR));
    std::memcpy(key.key, blob.key.data(), key.keySize);
    VkPipelineBinaryDataKHR data{};
    data.dataSize = blob.data.size();
    data.pData = const_cast<uint8_t*>(blob.data.data());
    VkPipelineBinaryKeysAndDataKHR keysAndData{};
    keysAndData.binaryCount = 1;
    keysAndData.pPipelineBinaryKeys = &key;
    keysAndData.pPipelineBinaryData = &data;
    VkPipelineBinaryCreateInfoKHR createInfo{};
    createInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_BINARY_CREATE_INFO_KHR;
    createInfo.pKeysAndDataInfo = &keysAndData;

    VkPipelineBinaryHandlesInfoKHR handles{};
    handles.sType = VK_STRUCTURE_TYPE_PIPELINE_BINARY_HANDLES_INFO_KHR;
    VkResult result = fn_.createPipelineBinaries(device_, &createInfo, nullptr,
                                                 &handles);
    if (result != VK_SUCCESS || handles.pipelineBinaryCount == 0) return false;
    outBinaries.resize(handles.pipelineBinaryCount, VK_NULL_HANDLE);
    handles.pPipelineBinaries = outBinaries.data();
    result = fn_.createPipelineBinaries(device_, &createInfo, nullptr, &handles);
    if (result != VK_SUCCESS) {
        outBinaries.clear();
        return false;
    }
    return true;
}

void PipelineBinaryCache::destroyBinaries(
    std::vector<VkPipelineBinaryKHR>& binaries) const {
    if (available_) {
        for (VkPipelineBinaryKHR binary : binaries) {
            if (binary != VK_NULL_HANDLE)
                fn_.destroyPipelineBinary(device_, binary, nullptr);
        }
    }
    binaries.clear();
}

std::string PipelineBinaryCache::filePath(const std::string& pipelineKey) const {
    std::string safe;
    safe.reserve(pipelineKey.size());
    for (char c : pipelineKey) {
        if ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') ||
            (c >= 'A' && c <= 'Z') || c == '-' || c == '_')
            safe.push_back(c);
        else
            safe.push_back('_');
    }
    return (std::filesystem::path(directory_) / identity_.fileName() /
            (safe + ".bin"))
        .string();
}

bool PipelineBinaryCache::store(const std::string& pipelineKey,
                                const Blob& blob) const {
    if (!blob.valid()) return false;
    std::lock_guard<std::mutex> lock(mutex_);
    const std::string path = filePath(pipelineKey);
    std::error_code ec;
    std::filesystem::create_directories(
        std::filesystem::path(path).parent_path(), ec);

    std::vector<uint8_t> encoded;
    PipelineHash::appendBytes(encoded, kMagic, 8);
    PipelineHash::appendU32(encoded, kFormatVersion);
    const std::vector<uint8_t> identityBytes = identity_.serialize();
    PipelineHash::appendU32(encoded,
                            static_cast<uint32_t>(identityBytes.size()));
    PipelineHash::appendBytes(encoded, identityBytes.data(),
                              identityBytes.size());
    PipelineHash::appendU32(encoded, static_cast<uint32_t>(blob.key.size()));
    PipelineHash::appendBytes(encoded, blob.key.data(), blob.key.size());
    PipelineHash::appendU64(encoded, static_cast<uint64_t>(blob.data.size()));
    PipelineHash::appendU64(
        encoded, PipelineHash::fnv1a64(blob.data.data(), blob.data.size()));
    PipelineHash::appendBytes(encoded, blob.data.data(), blob.data.size());

    const std::string tmp = path + ".tmp." + std::to_string(::getpid());
    {
        std::ofstream file(tmp, std::ios::binary | std::ios::trunc);
        if (!file.is_open()) return false;
        file.write(reinterpret_cast<const char*>(encoded.data()),
                   static_cast<std::streamsize>(encoded.size()));
        file.flush();
        if (!file) {
            file.close();
            std::filesystem::remove(tmp, ec);
            return false;
        }
    }
    std::filesystem::rename(tmp, path, ec);
    if (ec) {
        std::filesystem::remove(tmp, ec);
        return false;
    }
    return true;
}

bool PipelineBinaryCache::load(const std::string& pipelineKey,
                               Blob& outBlob) const {
    outBlob = Blob{};
    std::lock_guard<std::mutex> lock(mutex_);
    std::ifstream file(filePath(pipelineKey), std::ios::binary | std::ios::ate);
    if (!file.is_open()) return false;
    const std::streamoff size = file.tellg();
    if (size <= 0) return false;
    file.seekg(0);
    std::vector<uint8_t> bytes(static_cast<size_t>(size));
    file.read(reinterpret_cast<char*>(bytes.data()),
              static_cast<std::streamsize>(size));
    if (!file) return false;

    size_t offset = 0;
    auto readU32 = [&](uint32_t& value) -> bool {
        if (offset + 4 > bytes.size()) return false;
        value = static_cast<uint32_t>(bytes[offset]) |
                (static_cast<uint32_t>(bytes[offset + 1]) << 8) |
                (static_cast<uint32_t>(bytes[offset + 2]) << 16) |
                (static_cast<uint32_t>(bytes[offset + 3]) << 24);
        offset += 4;
        return true;
    };
    auto readU64 = [&](uint64_t& value) -> bool {
        if (offset + 8 > bytes.size()) return false;
        value = 0;
        for (unsigned shift = 0; shift < 64; shift += 8)
            value |= static_cast<uint64_t>(bytes[offset++]) << shift;
        return true;
    };
    if (bytes.size() < 12 || std::memcmp(bytes.data(), kMagic, 8) != 0)
        return false;
    offset = 8;
    uint32_t version = 0;
    if (!readU32(version) || version != kFormatVersion) return false;
    uint32_t idSize = 0;
    if (!readU32(idSize) || offset + idSize > bytes.size()) return false;
    const std::vector<uint8_t> expected = identity_.serialize();
    if (idSize != expected.size() ||
        std::memcmp(bytes.data() + offset, expected.data(), idSize) != 0)
        return false;
    offset += idSize;
    uint32_t keySize = 0;
    if (!readU32(keySize) || offset + keySize > bytes.size()) return false;
    outBlob.key.assign(bytes.data() + offset, bytes.data() + offset + keySize);
    offset += keySize;
    uint64_t dataSize = 0;
    uint64_t dataHash = 0;
    if (!readU64(dataSize) || !readU64(dataHash)) return false;
    if (dataSize == 0 || dataSize != bytes.size() - offset) return false;
    if (PipelineHash::fnv1a64(bytes.data() + offset,
                              static_cast<size_t>(dataSize)) != dataHash)
        return false;
    outBlob.data.assign(bytes.data() + offset,
                        bytes.data() + offset + dataSize);
    return outBlob.valid();
}
