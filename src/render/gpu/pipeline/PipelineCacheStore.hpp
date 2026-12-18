#pragma once

#include "src/render/gpu/pipeline/PipelineCacheIdentity.hpp"

#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

// Device-specific persistent pipeline cache storage with header validation,
// checksum verification, corruption recovery and atomic replacement.
class PipelineCacheStore {
public:
    struct LoadResult {
        bool found = false;
        bool valid = false;
        bool loadedLegacy = false;
        std::string path;
        std::string error;
        std::vector<char> data;
    };

    static constexpr const char* kMagic = "VKPLCACH";
    static constexpr uint32_t kVersion = 1;

    PipelineCacheStore(PipelineCacheIdentity identity, std::string cacheDir,
                       std::string legacyPath = {});

    LoadResult load() const;
    bool save(const std::vector<char>& data, std::string* error = nullptr) const;

    const PipelineCacheIdentity& identity() const { return identity_; }
    const std::string& cacheDir() const { return cacheDir_; }
    const std::string& legacyPath() const { return legacyPath_; }
    std::string cacheFilePath() const;

    // Exposed for tests: header + payload validation.
    static std::vector<uint8_t> encodeBlob(const PipelineCacheIdentity& identity,
                                           const std::vector<char>& payload);
    static bool decodeBlob(const std::vector<uint8_t>& blob,
                           const PipelineCacheIdentity& identity,
                           std::vector<char>& outPayload, std::string* error);

private:
    PipelineCacheIdentity identity_;
    std::string cacheDir_;
    std::string legacyPath_;
    mutable std::mutex writeMutex_;
};
