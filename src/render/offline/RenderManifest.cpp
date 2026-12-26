#include "src/render/offline/RenderManifest.hpp"

#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>

#include <fcntl.h>
#include <unistd.h>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/core/io/JsonWriter.hpp"

namespace {

const char* statusName(RenderManifest::Status s) {
    switch (s) {
        case RenderManifest::Status::Pending: return "pending";
        case RenderManifest::Status::Complete: return "complete";
        case RenderManifest::Status::Failed: return "failed";
    }
    return "pending";
}

RenderManifest::Status statusFromName(const std::string& name) {
    if (name == "complete") return RenderManifest::Status::Complete;
    if (name == "failed") return RenderManifest::Status::Failed;
    return RenderManifest::Status::Pending;
}

}  // namespace

void RenderManifest::sortEntries() {
    std::stable_sort(entries.begin(), entries.end(),
                     [](const Entry& a, const Entry& b) {
                         return a.frameIndex < b.frameIndex;
                     });
}

RenderManifest::Entry* RenderManifest::find(int frameIndex) {
    for (Entry& e : entries)
        if (e.frameIndex == frameIndex) return &e;
    return nullptr;
}

const RenderManifest::Entry* RenderManifest::find(int frameIndex) const {
    for (const Entry& e : entries)
        if (e.frameIndex == frameIndex) return &e;
    return nullptr;
}

RenderManifest::Entry& RenderManifest::ensureEntry(int frameIndex, double timestampSeconds,
                                                   const std::string& filename) {
    if (Entry* existing = find(frameIndex)) {
        existing->timestampSeconds = timestampSeconds;
        if (!filename.empty()) existing->filename = filename;
        return *existing;
    }
    Entry e;
    e.frameIndex = frameIndex;
    e.timestampSeconds = timestampSeconds;
    e.filename = filename;
    entries.push_back(std::move(e));
    sortEntries();
    return *find(frameIndex);
}

bool RenderManifest::isComplete(int frameIndex) const {
    const Entry* e = find(frameIndex);
    return e && e->status == Status::Complete;
}

int RenderManifest::completedCount() const {
    int count = 0;
    for (const Entry& e : entries)
        if (e.status == Status::Complete) ++count;
    return count;
}

int RenderManifest::failedCount() const {
    int count = 0;
    for (const Entry& e : entries)
        if (e.status == Status::Failed) ++count;
    return count;
}

std::vector<int> RenderManifest::missingFrames() const {
    std::vector<int> missing;
    if (endFrame < startFrame) return missing;
    std::vector<uint8_t> complete(static_cast<size_t>(endFrame - startFrame + 1), 0);
    for (const Entry& e : entries) {
        if (e.status != Status::Complete) continue;
        if (e.frameIndex < startFrame || e.frameIndex > endFrame) continue;
        complete[static_cast<size_t>(e.frameIndex - startFrame)] = 1;
    }
    for (int f = startFrame; f <= endFrame; ++f) {
        if (!complete[static_cast<size_t>(f - startFrame)]) missing.push_back(f);
    }
    return missing;
}

void RenderManifest::markComplete(int frameIndex, double renderSeconds,
                                  double readbackSeconds, double encodeSeconds,
                                  uint64_t bytes, uint64_t checksum) {
    Entry& e = ensureEntry(frameIndex, 0.0, "");
    e.status = Status::Complete;
    e.renderSeconds = renderSeconds;
    e.readbackSeconds = readbackSeconds;
    e.encodeSeconds = encodeSeconds;
    e.bytes = bytes;
    e.checksum = checksum;
    e.error.clear();
}

void RenderManifest::markFailed(int frameIndex, const std::string& error) {
    Entry& e = ensureEntry(frameIndex, 0.0, "");
    e.status = Status::Failed;
    e.error = error;
}

bool RenderManifest::sameIdentity(const RenderManifest& other) const {
    return projectName == other.projectName &&
           sequenceName == other.sequenceName &&
           sequenceIndex == other.sequenceIndex &&
           sceneIdentity == other.sceneIdentity &&
           projectHash == other.projectHash &&
           settingsHash == other.settingsHash &&
           sceneVersion == other.sceneVersion &&
           width == other.width && height == other.height &&
           outputFormat == other.outputFormat &&
           outputMode == other.outputMode &&
           streamingEncode == other.streamingEncode &&
           videoPath == other.videoPath &&
           colorSpace == other.colorSpace &&
           frameRateNumerator == other.frameRateNumerator &&
           frameRateDenominator == other.frameRateDenominator &&
           temporalSamples == other.temporalSamples &&
           motionBlur == other.motionBlur &&
           std::fabs(shutterAngleDeg - other.shutterAngleDeg) < 1e-4f &&
           startFrame == other.startFrame && endFrame == other.endFrame &&
           qualityPreset == other.qualityPreset;
}

std::string RenderManifest::serialize() const {
    JsonWriter w;
    w.beginObject();
    w.key("format"); w.string("vulkan-engine-render-manifest");
    w.key("version"); w.integer(kVersion);
    w.key("projectName"); w.string(projectName);
    w.key("sequence");
    w.beginObject();
    w.key("name"); w.string(sequenceName);
    w.key("index"); w.integer(sequenceIndex);
    w.endObject();
    w.key("sceneIdentity"); w.string(sceneIdentity);
    // Hashes are serialized as decimal strings so 64-bit values survive JSON's
    // double-precision number model without losing low bits.
    w.key("projectHash"); w.string(std::to_string(projectHash));
    w.key("settingsHash"); w.string(std::to_string(settingsHash));
    w.key("sceneVersion"); w.string(std::to_string(sceneVersion));
    w.key("frameRate");
    w.beginObject();
    w.key("numerator"); w.integer(static_cast<long long>(frameRateNumerator));
    w.key("denominator"); w.integer(static_cast<long long>(frameRateDenominator));
    w.key("value"); w.number(static_cast<double>(frameRateNumerator) /
                              static_cast<double>(frameRateDenominator));
    w.endObject();
    w.key("resolution");
    w.beginObject();
    w.key("width"); w.integer(width);
    w.key("height"); w.integer(height);
    w.endObject();
    w.key("outputFormat"); w.string(outputFormat);
    w.key("outputMode"); w.string(outputMode);
    w.key("streamingEncode"); w.boolean(streamingEncode);
    w.key("colorSpace"); w.string(colorSpace);
    w.key("qualityPreset"); w.string(qualityPreset);
    w.key("temporalSamples"); w.integer(temporalSamples);
    w.key("motionBlur"); w.boolean(motionBlur);
    w.key("shutterAngleDeg"); w.number(shutterAngleDeg);
    w.key("startFrame"); w.integer(startFrame);
    w.key("endFrame"); w.integer(endFrame);
    w.key("mp4EncodingComplete"); w.boolean(mp4EncodingComplete);
    if (!videoPath.empty()) { w.key("videoPath"); w.string(videoPath); }
    const std::vector<int> missing = missingFrames();
    w.key("completedFrames"); w.integer(completedCount());
    w.key("remainingFrames"); w.integer(static_cast<long long>(missing.size()));
    w.key("missingFrames");
    w.beginArray();
    for (int f : missing) w.integer(f);
    w.endArray();
    w.key("totalEntries"); w.integer(static_cast<long long>(entries.size()));
    w.key("frames");
    w.beginArray();
    for (const Entry& e : entries) {
        w.beginObject();
        w.key("frame"); w.integer(e.frameIndex);
        w.key("timestamp"); w.number(e.timestampSeconds);
        w.key("filename"); w.string(e.filename);
        w.key("status"); w.string(statusName(e.status));
        w.key("renderSeconds"); w.number(e.renderSeconds);
        w.key("readbackSeconds"); w.number(e.readbackSeconds);
        w.key("encodeSeconds"); w.number(e.encodeSeconds);
        w.key("bytes"); w.integer(static_cast<long long>(e.bytes));
        w.key("checksum"); w.string(std::to_string(e.checksum));
        if (!e.error.empty()) { w.key("error"); w.string(e.error); }
        w.endObject();
    }
    w.endArray();
    w.endObject();
    return w.str();
}

bool RenderManifest::deserialize(const std::string& json, std::string* error) {
    geojson::Value root;
    std::string parseError;
    if (!geojson::parse(json, root, parseError)) {
        if (error) *error = "manifest JSON parse error: " + parseError;
        return false;
    }
    if (!root.isObject()) {
        if (error) *error = "manifest root must be an object";
        return false;
    }
    RenderManifest loaded;
    if (const auto* v = root.find("format");
        v && v->type == geojson::Value::Type::String &&
        v->string != "vulkan-engine-render-manifest") {
        if (error) *error = "unrecognized manifest format: " + v->string;
        return false;
    }
    if (const auto* v = root.find("version"); v && v->type == geojson::Value::Type::Number)
        if (static_cast<int>(std::llround(v->number)) > kVersion) {
            if (error) *error = "manifest version is newer than supported";
            return false;
        }
    auto getStr = [&](const char* key, std::string& out) {
        if (const auto* v = root.find(key); v && v->type == geojson::Value::Type::String)
            out = v->string;
    };
    getStr("projectName", loaded.projectName);
    if (const auto* seq = root.find("sequence"); seq && seq->isObject()) {
        if (const auto* v = seq->find("name"); v && v->type == geojson::Value::Type::String)
            loaded.sequenceName = v->string;
        if (const auto* v = seq->find("index"); v && v->type == geojson::Value::Type::Number)
            loaded.sequenceIndex = static_cast<int>(std::llround(v->number));
    }
    getStr("sceneIdentity", loaded.sceneIdentity);
    getStr("outputFormat", loaded.outputFormat);
    getStr("outputMode", loaded.outputMode);
    getStr("colorSpace", loaded.colorSpace);
    getStr("qualityPreset", loaded.qualityPreset);
    getStr("videoPath", loaded.videoPath);
    auto readHash = [&](const char* key, uint64_t fallback) -> uint64_t {
        const auto* v = root.find(key);
        if (!v) return fallback;
        if (v->type == geojson::Value::Type::String) {
            try { return static_cast<uint64_t>(std::stoull(v->string)); }
            catch (...) { return fallback; }
        }
        if (v->type == geojson::Value::Type::Number)
            return static_cast<uint64_t>(std::max(0.0, v->number));
        return fallback;
    };
    loaded.projectHash = readHash("projectHash", 0);
    loaded.settingsHash = readHash("settingsHash", 0);
    loaded.sceneVersion = readHash("sceneVersion", 0);
    if (const auto* v = root.find("streamingEncode"); v && v->type == geojson::Value::Type::Bool)
        loaded.streamingEncode = v->boolean;
    if (const auto* v = root.find("mp4EncodingComplete"); v && v->type == geojson::Value::Type::Bool)
        loaded.mp4EncodingComplete = v->boolean;
    if (const auto* fr = root.find("frameRate"); fr && fr->isObject()) {
        if (const auto* v = fr->find("numerator"); v && v->type == geojson::Value::Type::Number)
            loaded.frameRateNumerator = std::llround(v->number);
        if (const auto* v = fr->find("denominator"); v && v->type == geojson::Value::Type::Number)
            loaded.frameRateDenominator = std::llround(v->number);
    }
    if (const auto* res = root.find("resolution"); res && res->isObject()) {
        if (const auto* v = res->find("width"); v && v->type == geojson::Value::Type::Number)
            loaded.width = static_cast<uint32_t>(std::max<long long>(1, std::llround(v->number)));
        if (const auto* v = res->find("height"); v && v->type == geojson::Value::Type::Number)
            loaded.height = static_cast<uint32_t>(std::max<long long>(1, std::llround(v->number)));
    }
    if (const auto* v = root.find("temporalSamples"); v && v->type == geojson::Value::Type::Number)
        loaded.temporalSamples = static_cast<int>(std::max<long long>(1, std::llround(v->number)));
    if (const auto* v = root.find("motionBlur"); v && v->type == geojson::Value::Type::Bool)
        loaded.motionBlur = v->boolean;
    if (const auto* v = root.find("shutterAngleDeg"); v && v->type == geojson::Value::Type::Number)
        loaded.shutterAngleDeg = static_cast<float>(v->number);
    if (const auto* v = root.find("startFrame"); v && v->type == geojson::Value::Type::Number)
        loaded.startFrame = static_cast<int>(std::llround(v->number));
    if (const auto* v = root.find("endFrame"); v && v->type == geojson::Value::Type::Number)
        loaded.endFrame = static_cast<int>(std::llround(v->number));
    if (const auto* frames = root.find("frames"); frames && frames->isArray()) {
        for (const geojson::Value& fn : frames->array) {
            if (!fn.isObject()) continue;
            Entry e;
            if (const auto* v = fn.find("frame"); v && v->type == geojson::Value::Type::Number)
                e.frameIndex = static_cast<int>(std::llround(v->number));
            if (const auto* v = fn.find("timestamp"); v && v->type == geojson::Value::Type::Number)
                e.timestampSeconds = v->number;
            if (const auto* v = fn.find("filename"); v && v->type == geojson::Value::Type::String)
                e.filename = v->string;
            if (const auto* v = fn.find("status"); v && v->type == geojson::Value::Type::String)
                e.status = statusFromName(v->string);
            if (const auto* v = fn.find("renderSeconds"); v && v->type == geojson::Value::Type::Number)
                e.renderSeconds = v->number;
            if (const auto* v = fn.find("readbackSeconds"); v && v->type == geojson::Value::Type::Number)
                e.readbackSeconds = v->number;
            if (const auto* v = fn.find("encodeSeconds"); v && v->type == geojson::Value::Type::Number)
                e.encodeSeconds = v->number;
            if (const auto* v = fn.find("bytes"); v && v->type == geojson::Value::Type::Number)
                e.bytes = static_cast<uint64_t>(std::max(0.0, v->number));
            if (const auto* v = fn.find("checksum")) {
                if (v->type == geojson::Value::Type::String) {
                    try { e.checksum = static_cast<uint64_t>(std::stoull(v->string)); }
                    catch (...) { e.checksum = 0; }
                } else if (v->type == geojson::Value::Type::Number) {
                    e.checksum = static_cast<uint64_t>(std::max(0.0, v->number));
                }
            }
            if (const auto* v = fn.find("error"); v && v->type == geojson::Value::Type::String)
                e.error = v->string;
            loaded.entries.push_back(std::move(e));
        }
    }
    loaded.sortEntries();
    *this = std::move(loaded);
    return true;
}

bool RenderManifest::loadFromFile(const std::string& path, std::string* error) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        if (error) *error = "cannot open manifest: " + path;
        return false;
    }
    std::ostringstream ss;
    ss << in.rdbuf();
    return deserialize(ss.str(), error);
}

bool RenderManifest::saveToFile(const std::string& path, std::string* error) const {
    try {
        const std::filesystem::path p(path);
        if (p.has_parent_path()) std::filesystem::create_directories(p.parent_path());
        const std::string text = serialize();
        const std::string tmp = path + ".tmp";
        const int fd = ::open(tmp.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (fd < 0) {
            if (error) *error = "cannot write manifest: " + path + " (" + std::strerror(errno) + ")";
            return false;
        }
        size_t offset = 0;
        bool ok = true;
        int savedErrno = 0;
        while (offset < text.size()) {
            const ssize_t n = ::write(fd, text.data() + offset, text.size() - offset);
            if (n < 0) {
                if (errno == EINTR) continue;
                ok = false;
                savedErrno = errno;
                break;
            }
            offset += static_cast<size_t>(n);
        }
        if (ok && ::fsync(fd) != 0) {
            ok = false;
            savedErrno = errno;
        }
        if (::close(fd) != 0 && ok) {
            ok = false;
            savedErrno = errno;
        }
        if (!ok) {
            std::error_code ec;
            std::filesystem::remove(tmp, ec);
            if (error) *error = "manifest write failed: " + path + " (" + std::strerror(savedErrno) + ")";
            return false;
        }
        if (::rename(tmp.c_str(), path.c_str()) != 0) {
            const int renameErrno = errno;
            std::error_code ec;
            std::filesystem::remove(tmp, ec);
            if (error) *error = "manifest rename failed: " + std::string(std::strerror(renameErrno));
            return false;
        }
        // Persist the directory entry as well so a power loss cannot leave the
        // old manifest or a missing link after the rename.
        const std::string parent = p.has_parent_path() ? p.parent_path().string() : ".";
        const int dfd = ::open(parent.c_str(), O_RDONLY | O_DIRECTORY);
        if (dfd >= 0) {
            ::fsync(dfd);
            ::close(dfd);
        }
        return true;
    } catch (const std::exception& e) {
        if (error) *error = e.what();
        return false;
    }
}
