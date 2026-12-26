#include "src/render/offline/ExportRecovery.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cerrno>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <set>

#include <fcntl.h>
#include <unistd.h>

namespace {

constexpr uint64_t kFnvOffset = 1469598103934665603ull;
constexpr uint64_t kFnvPrime = 1099511628211ull;

std::string lowercase(std::string text) {
    for (char& c : text)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return text;
}

std::string resolveFramePath(const std::string& sequenceDirectory,
                             const std::string& filename) {
    if (filename.empty()) return {};
    const std::filesystem::path p(filename);
    if (p.is_absolute() || sequenceDirectory.empty()) return p.string();
    return (std::filesystem::path(sequenceDirectory) / p).string();
}

bool fileExistsNonEmpty(const std::string& path) {
    if (path.empty()) return false;
    std::error_code ec;
    return std::filesystem::exists(path, ec) &&
           std::filesystem::is_regular_file(path, ec) &&
           std::filesystem::file_size(path, ec) > 0;
}

uint32_t readBigU32(const unsigned char* p) {
    return (static_cast<uint32_t>(p[0]) << 24u) |
           (static_cast<uint32_t>(p[1]) << 16u) |
           (static_cast<uint32_t>(p[2]) << 8u) |
           static_cast<uint32_t>(p[3]);
}

uint32_t readLittleU32(const unsigned char* p) {
    return static_cast<uint32_t>(p[0]) |
           (static_cast<uint32_t>(p[1]) << 8u) |
           (static_cast<uint32_t>(p[2]) << 16u) |
           (static_cast<uint32_t>(p[3]) << 24u);
}

uint64_t readLittleU64(const unsigned char* p) {
    return static_cast<uint64_t>(readLittleU32(p)) |
           (static_cast<uint64_t>(readLittleU32(p + 4)) << 32u);
}

bool validatePngStructure(std::ifstream& in, uint64_t fileSize,
                          uint32_t expectedWidth, uint32_t expectedHeight,
                          std::string* error) {
    unsigned char sig[8] = {};
    in.seekg(0);
    if (!in.read(reinterpret_cast<char*>(sig), 8)) {
        if (error) *error = "PNG header truncated";
        return false;
    }
    static const unsigned char kPngSig[8] = {0x89, 'P', 'N', 'G', 0x0d, 0x0a, 0x1a, 0x0a};
    if (std::memcmp(sig, kPngSig, 8) != 0) {
        if (error) *error = "invalid PNG signature";
        return false;
    }
    uint64_t offset = 8;
    bool sawIhdr = false;
    bool sawIend = false;
    while (offset + 12 <= fileSize) {
        unsigned char head[8] = {};
        in.seekg(static_cast<std::streamoff>(offset));
        if (!in.read(reinterpret_cast<char*>(head), 8)) {
            if (error) *error = "PNG chunk header truncated";
            return false;
        }
        const uint32_t length = readBigU32(head);
        const std::string type(reinterpret_cast<const char*>(head + 4), 4);
        const uint64_t dataStart = offset + 8;
        const uint64_t dataEnd = dataStart + static_cast<uint64_t>(length);
        if (dataEnd + 4 > fileSize) {
            if (error) *error = "PNG chunk exceeds file size";
            return false;
        }
        if (type == "IHDR") {
            if (length != 13) {
                if (error) *error = "invalid PNG IHDR chunk length";
                return false;
            }
            unsigned char ihdr[13] = {};
            in.read(reinterpret_cast<char*>(ihdr), 13);
            const uint32_t w = readBigU32(ihdr);
            const uint32_t h = readBigU32(ihdr + 4);
            if (expectedWidth != 0 && w != expectedWidth) {
                if (error) *error = "PNG width mismatch: got " + std::to_string(w) +
                    " expected " + std::to_string(expectedWidth);
                return false;
            }
            if (expectedHeight != 0 && h != expectedHeight) {
                if (error) *error = "PNG height mismatch: got " + std::to_string(h) +
                    " expected " + std::to_string(expectedHeight);
                return false;
            }
            sawIhdr = true;
        } else if (type == "IEND") {
            if (length != 0) {
                if (error) *error = "invalid PNG IEND chunk length";
                return false;
            }
            if (dataEnd + 4 != fileSize) {
                if (error) *error = "PNG data after IEND";
                return false;
            }
            sawIend = true;
            break;
        }
        offset = dataEnd + 4; // skip chunk data and CRC
    }
    if (!sawIhdr) {
        if (error) *error = "PNG is missing IHDR";
        return false;
    }
    if (!sawIend) {
        if (error) *error = "PNG is missing IEND (truncated file)";
        return false;
    }
    return true;
}

bool validateExrStructure(std::ifstream& in, uint64_t fileSize,
                          uint32_t expectedWidth, uint32_t expectedHeight,
                          std::string* error) {
    unsigned char head[8] = {};
    in.seekg(0);
    if (!in.read(reinterpret_cast<char*>(head), 8)) {
        if (error) *error = "EXR header truncated";
        return false;
    }
    if (readLittleU32(head) != 0x01312f76u) {
        if (error) *error = "invalid EXR magic";
        return false;
    }
    const uint32_t version = readLittleU32(head + 4);
    if ((version & 0xffu) != 2u) {
        if (error) *error = "unsupported EXR version";
        return false;
    }
    int width = 0;
    int height = 0;
    int compression = -1;
    uint64_t bytesPerPixel = 0;
    bool sawChannels = false;
    bool sawDataWindow = false;
    auto readCString = [&](std::string& out) -> bool {
        out.clear();
        for (;;) {
            char c = 0;
            if (!in.get(c)) return false;
            if (c == '\0') return true;
            out.push_back(c);
            if (out.size() > 4096) return false;
        }
    };
    for (;;) {
        std::string name;
        if (!readCString(name)) {
            if (error) *error = "truncated EXR header";
            return false;
        }
        if (name.empty()) break;
        std::string type;
        if (!readCString(type)) {
            if (error) *error = "truncated EXR attribute type";
            return false;
        }
        unsigned char sizeBytes[4] = {};
        if (!in.read(reinterpret_cast<char*>(sizeBytes), 4)) {
            if (error) *error = "truncated EXR attribute size";
            return false;
        }
        const int32_t size = static_cast<int32_t>(readLittleU32(sizeBytes));
        if (size < 0) {
            if (error) *error = "negative EXR attribute size";
            return false;
        }
        const std::streampos attrStart = in.tellg();
        if (attrStart < 0 ||
            static_cast<uint64_t>(attrStart) + static_cast<uint64_t>(size) > fileSize) {
            if (error) *error = "EXR attribute exceeds file size";
            return false;
        }
        const std::streampos attrEnd = attrStart + static_cast<std::streamoff>(size);
        if (name == "channels" && type == "chlist") {
            sawChannels = true;
            bytesPerPixel = 0;
            std::streampos pos = attrStart;
            while (pos < attrEnd) {
                in.seekg(pos);
                char c = 0;
                if (!in.get(c)) return false;
                if (c == '\0') break;
                std::string chName(1, c);
                bool terminated = false;
                while (in.get(c)) {
                    if (c == '\0') { terminated = true; break; }
                    chName.push_back(c);
                    if (chName.size() > 4096) return false;
                }
                if (!terminated) {
                    if (error) *error = "truncated EXR channel list";
                    return false;
                }
                unsigned char chMeta[16] = {};
                if (!in.read(reinterpret_cast<char*>(chMeta), 16)) {
                    if (error) *error = "truncated EXR channel metadata";
                    return false;
                }
                const int32_t pixelType = static_cast<int32_t>(readLittleU32(chMeta));
                if (pixelType != 1 && pixelType != 2) {
                    if (error) *error = "unsupported EXR channel pixel type";
                    return false;
                }
                bytesPerPixel += pixelType == 1 ? 2u : 4u;
                pos = in.tellg();
            }
        } else if (name == "dataWindow" && type == "box2i" && size >= 16) {
            unsigned char dw[16] = {};
            in.read(reinterpret_cast<char*>(dw), 16);
            const int32_t x0 = static_cast<int32_t>(readLittleU32(dw));
            const int32_t y0 = static_cast<int32_t>(readLittleU32(dw + 4));
            const int32_t x1 = static_cast<int32_t>(readLittleU32(dw + 8));
            const int32_t y1 = static_cast<int32_t>(readLittleU32(dw + 12));
            width = x1 - x0 + 1;
            height = y1 - y0 + 1;
            sawDataWindow = true;
        } else if (name == "compression" && type == "compression" && size >= 1) {
            unsigned char c = 0;
            in.read(reinterpret_cast<char*>(&c), 1);
            compression = c;
        }
        in.seekg(attrEnd);
    }
    if (!sawDataWindow || width <= 0 || height <= 0) {
        if (error) *error = "EXR is missing a valid dataWindow";
        return false;
    }
    if (expectedWidth != 0 && static_cast<uint32_t>(width) != expectedWidth) {
        if (error) *error = "EXR width mismatch";
        return false;
    }
    if (expectedHeight != 0 && static_cast<uint32_t>(height) != expectedHeight) {
        if (error) *error = "EXR height mismatch";
        return false;
    }
    if (!sawChannels || bytesPerPixel == 0) {
        if (error) *error = "EXR has no channels";
        return false;
    }
    if (compression != 0) {
        if (error) *error = "unsupported compressed EXR layout";
        return false;
    }
    const uint64_t offsetTablePos = static_cast<uint64_t>(in.tellg());
    const uint64_t offsetTableBytes = static_cast<uint64_t>(height) * 8u;
    if (offsetTablePos + offsetTableBytes > fileSize) {
        if (error) *error = "EXR offset table truncated";
        return false;
    }
    const uint64_t scanlineBytes = static_cast<uint64_t>(width) * bytesPerPixel;
    for (int y = 0; y < height; ++y) {
        unsigned char entry[8] = {};
        in.seekg(static_cast<std::streamoff>(offsetTablePos +
                                            static_cast<uint64_t>(y) * 8u));
        if (!in.read(reinterpret_cast<char*>(entry), 8)) {
            if (error) *error = "EXR offset table read failed";
            return false;
        }
        const uint64_t offset = readLittleU64(entry);
        if (offset + 8u + scanlineBytes > fileSize) {
            if (error) *error = "EXR scanline data truncated";
            return false;
        }
    }
    return true;
}

}  // namespace

uint64_t ExportRecovery::checksumBytes(const uint8_t* data, size_t size) {
    uint64_t hash = kFnvOffset;
    for (size_t i = 0; i < size; ++i) {
        hash ^= data[i];
        hash *= kFnvPrime;
    }
    return hash;
}

uint64_t ExportRecovery::checksumFile(const std::string& path, uint64_t* sizeOut,
                                      std::string* error) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        if (error) *error = "cannot open file for checksum: " + path;
        return 0;
    }
    uint64_t hash = kFnvOffset;
    uint64_t total = 0;
    std::array<char, 65536> buffer{};
    while (in) {
        in.read(buffer.data(), static_cast<std::streamsize>(buffer.size()));
        const std::streamsize n = in.gcount();
        if (n <= 0) break;
        for (std::streamsize i = 0; i < n; ++i) {
            hash ^= static_cast<uint8_t>(buffer[static_cast<size_t>(i)]);
            hash *= kFnvPrime;
        }
        total += static_cast<uint64_t>(n);
    }
    if (!in.eof() && in.fail()) {
        if (error) *error = "checksum read failed: " + path;
        return 0;
    }
    if (sizeOut) *sizeOut = total;
    return hash;
}

bool ExportRecovery::inspectImageFile(const std::string& path,
                                      const std::string& format,
                                      uint32_t width, uint32_t height,
                                      uint64_t* bytesOut, uint64_t* checksumOut,
                                      std::string* error) {
    std::error_code ec;
    const uint64_t fileSize = std::filesystem::file_size(path, ec);
    if (ec || !std::filesystem::is_regular_file(path, ec)) {
        if (error) *error = "image file missing or unreadable: " + path;
        return false;
    }
    if (fileSize == 0) {
        if (error) *error = "image file is empty: " + path;
        return false;
    }
    std::string fmt = lowercase(format);
    if (fmt.empty()) fmt = lowercase(std::filesystem::path(path).extension().string());
    if (!fmt.empty() && fmt[0] == '.') fmt.erase(fmt.begin());
    if (fmt != "png" && fmt != "exr") {
        if (error) *error = "unsupported image format '" + format + "' for " + path;
        return false;
    }
    {
        std::ifstream in(path, std::ios::binary);
        if (!in) {
            if (error) *error = "cannot open image file: " + path;
            return false;
        }
        const bool ok = fmt == "png"
            ? validatePngStructure(in, fileSize, width, height, error)
            : validateExrStructure(in, fileSize, width, height, error);
        if (!ok) {
            if (error && error->find(path) == std::string::npos)
                *error = path + ": " + *error;
            return false;
        }
    }
    uint64_t size = 0;
    uint64_t checksum = 0;
    std::string hashError;
    checksum = checksumFile(path, &size, &hashError);
    if (!hashError.empty()) {
        if (error) *error = hashError;
        return false;
    }
    if (size != fileSize) {
        if (error) *error = "image changed while validating: " + path;
        return false;
    }
    if (bytesOut) *bytesOut = size;
    if (checksumOut) *checksumOut = checksum;
    return true;
}

bool ExportRecovery::validateImageFile(const std::string& path,
                                       const std::string& format,
                                       uint32_t width, uint32_t height,
                                       uint64_t expectedBytes,
                                       uint64_t expectedChecksum,
                                       uint64_t* bytesOut, uint64_t* checksumOut,
                                       std::string* error) {
    uint64_t bytes = 0;
    uint64_t checksum = 0;
    if (!inspectImageFile(path, format, width, height, &bytes, &checksum, error))
        return false;
    if (expectedBytes != 0 && bytes != expectedBytes) {
        if (error) *error = "image size mismatch at " + path + ": got " +
            std::to_string(bytes) + " expected " + std::to_string(expectedBytes);
        return false;
    }
    if (expectedChecksum != 0 && checksum != expectedChecksum) {
        if (error) *error = "image checksum mismatch at " + path;
        return false;
    }
    if (bytesOut) *bytesOut = bytes;
    if (checksumOut) *checksumOut = checksum;
    return true;
}

bool ExportRecovery::finalizeAtomicFile(const std::string& tempPath,
                                        const std::string& finalPath,
                                        std::string* error) {
    if (tempPath == finalPath) {
        const int fd = ::open(finalPath.c_str(), O_RDONLY);
        if (fd >= 0) {
            ::fsync(fd);
            ::close(fd);
        }
        return true;
    }
    const int fd = ::open(tempPath.c_str(), O_RDONLY);
    if (fd < 0) {
        if (error) *error = "cannot open temporary file '" + tempPath + "': " +
            std::strerror(errno);
        return false;
    }
    const int syncResult = ::fsync(fd);
    const int syncErrno = errno;
    ::close(fd);
    if (syncResult != 0) {
        if (error) *error = "fsync failed for '" + tempPath + "': " +
            std::strerror(syncErrno);
        return false;
    }
    if (::rename(tempPath.c_str(), finalPath.c_str()) != 0) {
        if (error) *error = "atomic rename failed for '" + finalPath + "': " +
            std::strerror(errno);
        return false;
    }
    const std::filesystem::path parent = std::filesystem::path(finalPath).parent_path();
    const int dfd = ::open(parent.empty() ? "." : parent.string().c_str(),
                           O_RDONLY | O_DIRECTORY);
    if (dfd >= 0) {
        ::fsync(dfd);
        ::close(dfd);
    }
    return true;
}

std::string ExportRecovery::describeIdentityMismatch(const RenderManifest& stored,
                                                     const RenderManifest& current) {
    std::vector<std::string> diffs;
    auto add = [&](const char* label) { diffs.emplace_back(label); };
    if (stored.projectName != current.projectName) add("animation/project name");
    if (stored.sequenceName != current.sequenceName ||
        stored.sequenceIndex != current.sequenceIndex) add("sequence");
    if (stored.sceneIdentity != current.sceneIdentity) add("scene identity");
    if (stored.projectHash != current.projectHash) add("project content hash");
    if (stored.settingsHash != current.settingsHash) add("render settings");
    if (stored.sceneVersion != current.sceneVersion) add("scene version");
    if (stored.width != current.width || stored.height != current.height) add("resolution");
    if (stored.outputFormat != current.outputFormat) add("image format");
    if (stored.outputMode != current.outputMode) add("output mode");
    if (stored.streamingEncode != current.streamingEncode) add("streaming encode mode");
    if (stored.videoPath != current.videoPath) add("video output path");
    if (stored.frameRateNumerator != current.frameRateNumerator ||
        stored.frameRateDenominator != current.frameRateDenominator)
        add("frame rate");
    if (stored.qualityPreset != current.qualityPreset) add("quality preset");
    if (stored.temporalSamples != current.temporalSamples) add("temporal sampling");
    if (stored.motionBlur != current.motionBlur) add("motion blur");
    if (std::fabs(stored.shutterAngleDeg - current.shutterAngleDeg) >= 1e-4f)
        add("shutter angle");
    if (stored.startFrame != current.startFrame ||
        stored.endFrame != current.endFrame) add("frame range");
    if (stored.colorSpace != current.colorSpace) add("color space");

    std::string reason;
    for (size_t i = 0; i < diffs.size(); ++i) {
        if (i) reason += ", ";
        reason += diffs[i];
    }
    if (reason.empty()) reason = "manifest identity differs";
    return reason;
}

ExportRecovery::Report ExportRecovery::analyze(const std::string& manifestPath,
                                               const std::string& sequenceDirectory,
                                               const RenderManifest& identity,
                                               bool validateFiles,
                                               bool allowMp4CompleteShortcut) {
    Report report;
    std::error_code ec;
    const bool finalExists = !manifestPath.empty() &&
        std::filesystem::exists(manifestPath, ec);
    ec.clear();
    const std::string tempManifestPath = manifestPath + ".tmp";
    const bool tempExists = !manifestPath.empty() &&
        std::filesystem::exists(tempManifestPath, ec);
    report.manifestExists = finalExists || tempExists;
    if (!report.manifestExists) {
        report.totalFrames = identity.endFrame >= identity.startFrame
            ? identity.endFrame - identity.startFrame + 1 : 0;
        return report;
    }

    RenderManifest loaded;
    std::string finalError;
    bool finalOk = !manifestPath.empty() && loaded.loadFromFile(manifestPath, &finalError);
    if (!finalOk && tempExists) {
        RenderManifest tempLoaded;
        std::string tempError;
        if (tempLoaded.loadFromFile(tempManifestPath, &tempError)) {
            loaded = std::move(tempLoaded);
            report.recoveredFromTemp = true;
            finalOk = true;
        } else if (finalError.empty()) {
            finalError = tempError;
        }
    }
    if (!finalOk) {
        report.manifestValid = false;
        report.loadError = finalError.empty() ? "cannot read export manifest" : finalError;
        report.totalFrames = identity.endFrame >= identity.startFrame
            ? identity.endFrame - identity.startFrame + 1 : 0;
        return report;
    }

    report.manifestValid = true;
    if (!loaded.sameIdentity(identity)) {
        report.identityMatches = false;
        report.manifest = loaded;
        report.mismatchReason = describeIdentityMismatch(loaded, identity);
        report.totalFrames = loaded.endFrame >= loaded.startFrame
            ? loaded.endFrame - loaded.startFrame + 1
            : (identity.endFrame >= identity.startFrame
                   ? identity.endFrame - identity.startFrame + 1 : 0);
        report.completedFrames = std::min(report.totalFrames, loaded.completedCount());
        report.remainingFrames = std::max(0, report.totalFrames - report.completedFrames);
        report.missingFrames = loaded.missingFrames();
        report.firstMissingFrame = report.missingFrames.empty() ? -1 : report.missingFrames.front();
        report.mp4EncodingComplete = loaded.mp4EncodingComplete;
        report.stage = Stage::None;
        report.recoverable = false;
        report.complete = false;
        return report;
    }

    report.identityMatches = true;
    report.manifest = loaded;
    const int start = identity.startFrame;
    const int end = identity.endFrame;
    report.totalFrames = end >= start ? end - start + 1 : 0;

    const bool twoStageMp4 = identity.outputMode == "mp4" && !identity.streamingEncode;
    std::string video = identity.videoPath.empty() ? loaded.videoPath : identity.videoPath;
    const bool mp4Done = twoStageMp4 && loaded.mp4EncodingComplete &&
                         fileExistsNonEmpty(video);
    report.mp4EncodingComplete = mp4Done;
    if (mp4Done && allowMp4CompleteShortcut) {
        // The MP4 is the finished deliverable. Even when keepImageSequence was
        // false and the frames were cleaned, there is no work left to resume.
        report.complete = true;
        report.recoverable = false;
        report.stage = Stage::None;
        report.completedFrames = report.totalFrames;
        report.remainingFrames = 0;
        report.firstMissingFrame = -1;
        report.manifest = loaded;
        return report;
    }

    RenderManifest sanitized = loaded;
    sanitized.mp4EncodingComplete = mp4Done;
    int completed = 0;
    for (int f = start; f <= end; ++f) {
        RenderManifest::Entry* entry = sanitized.find(f);
        if (!entry || entry->status != RenderManifest::Status::Complete) {
            report.missingFrames.push_back(f);
            continue;
        }
        bool valid = true;
        std::string why;
        if (entry->filename.empty()) {
            valid = false;
            why = "entry has no filename";
        } else if (validateFiles) {
            const std::string path = resolveFramePath(sequenceDirectory, entry->filename);
            valid = validateImageFile(path, identity.outputFormat,
                                      identity.width, identity.height,
                                      entry->bytes, entry->checksum,
                                      nullptr, nullptr, &why);
        }
        if (!valid) {
            entry->status = RenderManifest::Status::Pending;
            entry->error = "resume validation failed: " + why;
            entry->bytes = 0;
            entry->checksum = 0;
            report.invalidFrames.push_back(f);
            report.missingFrames.push_back(f);
            ++report.demotedFrames;
            continue;
        }
        ++completed;
    }
    report.manifest = std::move(sanitized);
    report.completedFrames = completed;
    report.remainingFrames = std::max(0, report.totalFrames - completed);
    report.firstMissingFrame = report.missingFrames.empty()
        ? -1 : report.missingFrames.front();

    if (report.remainingFrames > 0) {
        report.stage = Stage::RenderFrames;
        report.recoverable = true;
        report.complete = false;
    } else if (twoStageMp4) {
        report.stage = Stage::EncodeMp4;
        report.recoverable = true;
        report.complete = false;
    } else {
        report.stage = Stage::None;
        report.recoverable = false;
        report.complete = true;
    }
    return report;
}

int ExportRecovery::removeStaleTempFiles(const std::string& sequenceDirectory,
                                         const std::string& manifestPath,
                                         const std::string& videoPath) {
    int removed = 0;
    std::set<std::string> candidates;
    if (!manifestPath.empty()) candidates.insert(manifestPath + ".tmp");
    if (!videoPath.empty()) {
        candidates.insert(videoPath + ".tmp");
        candidates.insert(videoPath + ".tmp.mp4");
    }
    if (!sequenceDirectory.empty()) {
        std::error_code ec;
        for (const auto& entry : std::filesystem::directory_iterator(sequenceDirectory, ec)) {
            if (ec) break;
            if (!entry.is_regular_file(ec)) continue;
            const std::string name = entry.path().filename().string();
            if (name.rfind("frame_", 0) == 0 &&
                name.size() >= 4 &&
                name.compare(name.size() - 4, 4, ".tmp") == 0) {
                candidates.insert(entry.path().string());
            }
        }
    }
    for (const std::string& path : candidates) {
        std::error_code ec;
        if (std::filesystem::exists(path, ec) &&
            std::filesystem::remove(path, ec)) {
            ++removed;
        }
    }
    return removed;
}

int ExportRecovery::discardProgress(const std::string& manifestPath,
                                    const std::string& sequenceDirectory,
                                    const std::string& videoPath,
                                    const RenderManifest* manifest,
                                    std::string* error) {
    int removed = 0;
    std::set<std::string> candidates;
    auto add = [&](const std::string& path) {
        if (!path.empty()) candidates.insert(path);
    };
    add(manifestPath);
    if (!manifestPath.empty()) add(manifestPath + ".tmp");
    if (!videoPath.empty()) {
        add(videoPath);
        add(videoPath + ".tmp");
        add(videoPath + ".tmp.mp4");
    }
    if (manifest) {
        for (const RenderManifest::Entry& e : manifest->entries) {
            if (!e.filename.empty())
                add(resolveFramePath(sequenceDirectory, e.filename));
        }
    }
    if (!sequenceDirectory.empty()) {
        std::error_code ec;
        for (const auto& entry : std::filesystem::directory_iterator(sequenceDirectory, ec)) {
            if (ec) break;
            if (!entry.is_regular_file(ec)) continue;
            const std::string name = entry.path().filename().string();
            if (name.rfind("frame_", 0) != 0) continue;
            const std::string ext = lowercase(entry.path().extension().string());
            if (ext == ".png" || ext == ".exr" || ext == ".tmp")
                add(entry.path().string());
        }
    }
    for (const std::string& path : candidates) {
        std::error_code ec;
        if (!std::filesystem::exists(path, ec)) continue;
        if (std::filesystem::remove(path, ec)) {
            ++removed;
        } else if (error && error->empty()) {
            *error = "cannot remove export progress file '" + path + "': " + ec.message();
        }
    }
    return removed;
}
