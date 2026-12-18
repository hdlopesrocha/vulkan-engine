#include "src/render/gpu/pipeline/PipelineCacheStore.hpp"

#include "src/render/gpu/pipeline/PipelineHash.hpp"

#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <random>
#include <sstream>
#include <thread>
#include <unistd.h>

namespace {
constexpr size_t kHeaderIdentityOffset = 8 + 4; // magic + version

bool readBinaryFile(const std::string& path, std::vector<char>& out) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file.is_open()) return false;
    const std::streamoff size = file.tellg();
    if (size < 0) return false;
    file.seekg(0);
    out.resize(static_cast<size_t>(size));
    if (size > 0) {
        file.read(out.data(), static_cast<std::streamsize>(size));
        if (!file) return false;
    }
    return true;
}

bool writeFileAtomic(const std::string& path, const void* data, size_t size,
                     std::string* error) {
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path target(path);
    if (target.has_parent_path()) {
        fs::create_directories(target.parent_path(), ec);
    }
    const auto stamp = std::chrono::steady_clock::now()
                           .time_since_epoch()
                           .count();
    std::random_device rd;
    std::ostringstream tmpName;
    tmpName << path << ".tmp." << static_cast<long>(::getpid()) << "."
            << stamp << "." << rd();
    const std::string tmp = tmpName.str();

    {
        std::ofstream file(tmp, std::ios::binary | std::ios::trunc);
        if (!file.is_open()) {
            if (error) *error = "cannot open temporary cache file " + tmp;
            return false;
        }
        if (size > 0)
            file.write(static_cast<const char*>(data),
                       static_cast<std::streamsize>(size));
        file.flush();
        if (!file) {
            if (error) *error = "failed writing temporary cache file " + tmp;
            file.close();
            fs::remove(tmp, ec);
            return false;
        }
    }
    fs::rename(tmp, target, ec);
    if (ec) {
        // rename on the same filesystem should be atomic; remove any temp.
        fs::remove(tmp, ec);
        if (error) *error = "atomic rename failed for " + path;
        return false;
    }
    return true;
}
} // namespace

PipelineCacheStore::PipelineCacheStore(PipelineCacheIdentity identity,
                                       std::string cacheDir,
                                       std::string legacyPath)
    : identity_(identity),
      cacheDir_(std::move(cacheDir)),
      legacyPath_(std::move(legacyPath)) {}

std::string PipelineCacheStore::cacheFilePath() const {
    return (std::filesystem::path(cacheDir_) / identity_.fileName()).string();
}

std::vector<uint8_t> PipelineCacheStore::encodeBlob(
    const PipelineCacheIdentity& identity, const std::vector<char>& payload) {
    std::vector<uint8_t> out;
    PipelineHash::appendBytes(out, kMagic, 8);
    PipelineHash::appendU32(out, kVersion);
    const std::vector<uint8_t> idBytes = identity.serialize();
    PipelineHash::appendU32(out, static_cast<uint32_t>(idBytes.size()));
    PipelineHash::appendBytes(out, idBytes.data(), idBytes.size());
    PipelineHash::appendU64(out, static_cast<uint64_t>(payload.size()));
    PipelineHash::appendU64(
        out, PipelineHash::fnv1a64(payload.data(), payload.size()));
    PipelineHash::appendBytes(out, payload.data(), payload.size());
    return out;
}

bool PipelineCacheStore::decodeBlob(const std::vector<uint8_t>& blob,
                                    const PipelineCacheIdentity& identity,
                                    std::vector<char>& outPayload,
                                    std::string* error) {
    size_t offset = 0;
    auto fail = [&](const char* message) {
        if (error) *error = message;
        return false;
    };
    auto readU32 = [&](uint32_t& value) -> bool {
        if (offset + 4 > blob.size()) return false;
        value = static_cast<uint32_t>(blob[offset]) |
                (static_cast<uint32_t>(blob[offset + 1]) << 8) |
                (static_cast<uint32_t>(blob[offset + 2]) << 16) |
                (static_cast<uint32_t>(blob[offset + 3]) << 24);
        offset += 4;
        return true;
    };
    auto readU64 = [&](uint64_t& value) -> bool {
        if (offset + 8 > blob.size()) return false;
        value = 0;
        for (unsigned shift = 0; shift < 64; shift += 8)
            value |= static_cast<uint64_t>(blob[offset++]) << shift;
        return true;
    };

    if (blob.size() < 12) return fail("cache file too small");
    if (std::memcmp(blob.data(), kMagic, 8) != 0)
        return fail("bad pipeline cache magic");
    offset = 8;
    uint32_t version = 0;
    if (!readU32(version)) return fail("truncated cache version");
    if (version != kVersion) return fail("unsupported pipeline cache version");

    uint32_t idSize = 0;
    if (!readU32(idSize) || offset + idSize > blob.size())
        return fail("truncated cache identity");
    const std::vector<uint8_t> expected = identity.serialize();
    if (idSize != expected.size() ||
        std::memcmp(blob.data() + offset, expected.data(), expected.size()) != 0)
        return fail("cache identity mismatch (device/driver/format)");
    offset += idSize;

    uint64_t payloadSize = 0;
    uint64_t payloadHash = 0;
    if (!readU64(payloadSize) || !readU64(payloadHash))
        return fail("truncated cache payload header");
    if (payloadSize > blob.size() - offset)
        return fail("cache payload size exceeds file size");
    if (payloadSize != blob.size() - offset)
        return fail("cache payload trailing bytes");
    if (PipelineHash::fnv1a64(blob.data() + offset,
                              static_cast<size_t>(payloadSize)) != payloadHash)
        return fail("cache payload checksum mismatch");
    outPayload.resize(static_cast<size_t>(payloadSize));
    if (payloadSize > 0) {
        std::memcpy(outPayload.data(), blob.data() + offset,
                    static_cast<size_t>(payloadSize));
    }
    return true;
}

PipelineCacheStore::LoadResult PipelineCacheStore::load() const {
    LoadResult result;
    const std::string path = cacheFilePath();
    result.path = path;

    std::vector<char> raw;
    if (readBinaryFile(path, raw)) {
        result.found = true;
        if (raw.empty()) {
            result.error = "pipeline cache file is empty";
            return result;
        }
        std::vector<uint8_t> blob(raw.begin(), raw.end());
        std::string error;
        if (!decodeBlob(blob, identity_, result.data, &error)) {
            result.error = error;
            result.data.clear();
            return result;
        }
        result.valid = true;
        return result;
    }

    // Legacy raw VkPipelineCache data (written by older builds and consumed
    // by scripts/pipeline_cache_snapshot.sh) is accepted as a warm start.
    if (!legacyPath_.empty() && readBinaryFile(legacyPath_, raw) &&
        !raw.empty()) {
        result.found = true;
        result.valid = true;
        result.loadedLegacy = true;
        result.path = legacyPath_;
        result.data = std::move(raw);
        return result;
    }
    return result;
}

bool PipelineCacheStore::save(const std::vector<char>& data,
                              std::string* error) const {
    if (data.empty()) {
        if (error) *error = "refusing to save empty pipeline cache";
        return false;
    }
    std::lock_guard<std::mutex> lock(writeMutex_);
    const std::vector<uint8_t> blob = encodeBlob(identity_, data);
    std::string localError;
    if (!writeFileAtomic(cacheFilePath(), blob.data(), blob.size(),
                         &localError)) {
        if (error) *error = localError;
        return false;
    }
    if (!legacyPath_.empty()) {
        // Maintain the legacy raw cache path for snapshot tooling. Failure to
        // write the compatibility mirror does not invalidate the primary file.
        std::string legacyError;
        writeFileAtomic(legacyPath_, data.data(), data.size(), &legacyError);
    }
    return true;
}
