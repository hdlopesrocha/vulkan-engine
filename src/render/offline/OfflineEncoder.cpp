#include "src/render/offline/OfflineEncoder.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>

#include <stb/stb_image.h>
#include <stb/stb_image_write.h>

#include "src/render/offline/ExportRecovery.hpp"
#include "src/render/offline/Mp4Encoder.hpp"
#include "src/render/offline/OverlayCompositor.hpp"

namespace {

double nowSeconds() {
    return std::chrono::duration<double>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}

// sRGB 8-bit -> linear fixed-point [0, 65535].
uint16_t srgb8ToLinear16(uint8_t c) {
    const double s = static_cast<double>(c) / 255.0;
    const double lin = (s <= 0.04045) ? (s / 12.92)
                                      : std::pow((s + 0.055) / 1.055, 2.4);
    const double v = std::clamp(lin, 0.0, 1.0) * 65535.0;
    return static_cast<uint16_t>(std::lround(v));
}

uint8_t linear16ToSrgb8(uint16_t v) {
    const double lin = static_cast<double>(v) / 65535.0;
    const double s = (lin <= 0.0031308) ? (lin * 12.92)
                                        : (1.055 * std::pow(lin, 1.0 / 2.4) - 0.055);
    const double out = std::clamp(s, 0.0, 1.0) * 255.0;
    return static_cast<uint8_t>(std::lround(out));
}

// ── Minimal uncompressed half-float OpenEXR scanline writer ───────────────
// Layout: magic, version, header attributes (channels A/B/G/R HALF, data and
// display windows, lineOrder, pixelAspectRatio, screenWindowCenter/Width,
// compression none), line offset table, scanline blocks. Values are linearized
// from the sRGB 8-bit render output (documented limitation of the existing
// B8G8R8A8_SRGB scene targets).
uint16_t floatToHalf(float value) {
    uint32_t f = 0;
    std::memcpy(&f, &value, sizeof(f));
    const uint32_t sign = (f >> 16u) & 0x8000u;
    int32_t exp = static_cast<int32_t>((f >> 23u) & 0xffu) - 127 + 15;
    uint32_t mant = (f & 0x007fffffu);
    if (exp <= 0) {
        if (exp < -10) return static_cast<uint16_t>(sign);
        mant = (mant | 0x00800000u) >> (1 - exp);
        return static_cast<uint16_t>(sign | ((mant + 0x00001000u) >> 13u));
    }
    if (exp >= 31) return static_cast<uint16_t>(sign | 0x7c00u);
    mant = (mant + 0x00001000u) >> 13u;
    if (mant & 0x0400u) {
        mant = 0;
        ++exp;
    }
    if (exp >= 31) return static_cast<uint16_t>(sign | 0x7c00u);
    return static_cast<uint16_t>(sign | (static_cast<uint32_t>(exp) << 10u) | (mant & 0x03ffu));
}

void appendU32(std::vector<uint8_t>& out, uint32_t v) {
    out.push_back(static_cast<uint8_t>(v & 0xffu));
    out.push_back(static_cast<uint8_t>((v >> 8) & 0xffu));
    out.push_back(static_cast<uint8_t>((v >> 16) & 0xffu));
    out.push_back(static_cast<uint8_t>((v >> 24) & 0xffu));
}
void appendI32(std::vector<uint8_t>& out, int32_t v) {
    appendU32(out, static_cast<uint32_t>(v));
}
void appendU64(std::vector<uint8_t>& out, uint64_t v) {
    appendU32(out, static_cast<uint32_t>(v & 0xffffffffull));
    appendU32(out, static_cast<uint32_t>(v >> 32));
}
void appendF32(std::vector<uint8_t>& out, float v) {
    uint32_t u = 0;
    std::memcpy(&u, &v, sizeof(u));
    appendU32(out, u);
}
void appendCString(std::vector<uint8_t>& out, const char* s) {
    while (*s) out.push_back(static_cast<uint8_t>(*s++));
    out.push_back(0);
}

bool writeExr(const std::string& path, uint32_t width, uint32_t height,
              const std::vector<uint8_t>& rgba, std::string* error) {
    if (width == 0 || height == 0 || rgba.size() < static_cast<size_t>(width) * height * 4) {
        if (error) *error = "EXR writer received invalid image data";
        return false;
    }
    std::vector<uint8_t> out;
    out.reserve(1024 + static_cast<size_t>(width) * height * 8 + height * 16);
    appendU32(out, 0x01312f76u); // magic 0x76 0x2f 0x31 0x01
    appendU32(out, 2u);          // version 2, single-part scanline, flags 0

    // channels attribute
    appendCString(out, "channels");
    appendCString(out, "chlist");
    {
        std::vector<uint8_t> chlist;
        const char* names[] = {"A", "B", "G", "R"};
        for (const char* name : names) {
            appendCString(chlist, name);
            appendI32(chlist, 1); // HALF
            chlist.push_back(0);  // pLinear
            chlist.push_back(0); chlist.push_back(0); chlist.push_back(0);
            appendI32(chlist, 1); // xSampling
            appendI32(chlist, 1); // ySampling
        }
        chlist.push_back(0);
        appendI32(out, static_cast<int32_t>(chlist.size()));
        out.insert(out.end(), chlist.begin(), chlist.end());
    }
    // dataWindow
    appendCString(out, "dataWindow");
    appendCString(out, "box2i");
    appendI32(out, 16);
    appendI32(out, 0); appendI32(out, 0);
    appendI32(out, static_cast<int32_t>(width - 1));
    appendI32(out, static_cast<int32_t>(height - 1));
    // displayWindow
    appendCString(out, "displayWindow");
    appendCString(out, "box2i");
    appendI32(out, 16);
    appendI32(out, 0); appendI32(out, 0);
    appendI32(out, static_cast<int32_t>(width - 1));
    appendI32(out, static_cast<int32_t>(height - 1));
    // lineOrder
    appendCString(out, "lineOrder");
    appendCString(out, "lineOrder");
    appendI32(out, 1);
    out.push_back(0); // increasing Y
    // pixelAspectRatio
    appendCString(out, "pixelAspectRatio");
    appendCString(out, "float");
    appendI32(out, 4);
    appendF32(out, 1.0f);
    // screenWindowCenter
    appendCString(out, "screenWindowCenter");
    appendCString(out, "v2f");
    appendI32(out, 8);
    appendF32(out, 0.0f); appendF32(out, 0.0f);
    // screenWindowWidth
    appendCString(out, "screenWindowWidth");
    appendCString(out, "float");
    appendI32(out, 4);
    appendF32(out, 1.0f);
    // compression none
    appendCString(out, "compression");
    appendCString(out, "compression");
    appendI32(out, 1);
    out.push_back(0);
    out.push_back(0); // end of header

    const uint64_t headerEnd = out.size();
    const uint64_t offsetTableSize = static_cast<uint64_t>(height) * 8u;
    const uint64_t scanlineDataBytes = static_cast<uint64_t>(width) * 4u * 2u;
    const uint64_t scanlineBlockBytes = 8u + scanlineDataBytes;
    uint64_t offset = headerEnd + offsetTableSize;
    for (uint32_t y = 0; y < height; ++y) {
        appendU64(out, offset);
        offset += scanlineBlockBytes;
    }
    for (uint32_t y = 0; y < height; ++y) {
        appendI32(out, static_cast<int32_t>(y));
        appendI32(out, static_cast<int32_t>(scanlineDataBytes));
        const uint8_t* row = rgba.data() + static_cast<size_t>(y) * width * 4;
        // Channel order A, B, G, R. Linearize sRGB bytes to half floats.
        for (uint32_t x = 0; x < width; ++x) {
            const uint8_t r = row[x * 4 + 0];
            const uint8_t g = row[x * 4 + 1];
            const uint8_t b = row[x * 4 + 2];
            const uint8_t a = row[x * 4 + 3];
            auto halfFromSrgb = [](uint8_t c) {
                const double s = static_cast<double>(c) / 255.0;
                const double lin = (s <= 0.04045) ? (s / 12.92)
                                                  : std::pow((s + 0.055) / 1.055, 2.4);
                return floatToHalf(static_cast<float>(lin));
            };
            const uint16_t hs[4] = {
                floatToHalf(static_cast<float>(a) / 255.0f),
                halfFromSrgb(b), halfFromSrgb(g), halfFromSrgb(r)};
            for (uint16_t h : hs) {
                out.push_back(static_cast<uint8_t>(h & 0xffu));
                out.push_back(static_cast<uint8_t>(h >> 8u));
            }
        }
    }
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    if (!file) {
        if (error) *error = "cannot open EXR output '" + path + "'";
        return false;
    }
    file.write(reinterpret_cast<const char*>(out.data()),
               static_cast<std::streamsize>(out.size()));
    file.flush();
    if (!file) {
        if (error) *error = "EXR write failed for '" + path + "'";
        return false;
    }
    return true;
}

std::string frameFilename(int frameIndex, ImageFormat format) {
    char buf[64];
    std::snprintf(buf, sizeof(buf), "frame_%06d.%s", frameIndex,
                  format == ImageFormat::Exr ? "exr" : "png");
    return std::string(buf);
}

}  // namespace

struct OfflineEncoder::Mp4StreamState {
    Mp4Encoder encoder;
    bool open = false;
};

OfflineEncoder::OfflineEncoder() = default;
OfflineEncoder::~OfflineEncoder() { cancel(); }

RenderManifest OfflineEncoder::buildIdentity(const Config& config) {
    const RenderSettings& rs = config.settings;
    RenderManifest identity;
    identity.projectName = config.projectName;
    identity.sequenceName = config.sequenceName;
    identity.sequenceIndex = config.sequenceIndex;
    identity.sceneIdentity = config.sceneIdentity;
    identity.projectHash = config.projectHash;
    identity.settingsHash = config.settingsHash;
    identity.sceneVersion = config.sceneVersion;
    identity.frameRateNumerator = config.frameRateNumerator;
    identity.frameRateDenominator = config.frameRateDenominator;
    identity.width = rs.width;
    identity.height = rs.height;
    identity.outputFormat = imageFormatName(rs.imageFormat);
    identity.outputMode = outputModeName(rs.outputMode);
    identity.streamingEncode = rs.streamingEncode;
    identity.colorSpace = config.colorSpaceDescription;
    identity.qualityPreset = renderQualityPresetName(rs.qualityPreset);
    identity.temporalSamples = std::max(1, rs.temporalSamples);
    identity.motionBlur = rs.motionBlur;
    identity.shutterAngleDeg = rs.shutterAngleDeg;
    identity.startFrame = config.startFrame;
    identity.endFrame = config.endFrame;
    identity.videoPath = rs.videoPath;
    return identity;
}

bool OfflineEncoder::start(const Config& config, std::string* error) {
    cancel();
    config_ = config;
    lastError_.clear();
    cancelRequested_ = false;
    stopRequested_ = false;
    finishRequested_ = false;
    queue_.clear();
    accumOrdinal_ = 0;
    accumSampleCount_ = 0;
    accumReceived_ = 0;
    accumFrameIndex_ = 0;
    accumTimestamp_ = 0.0;
    accumRenderSeconds_ = 0.0;
    accumReadbackSeconds_ = 0.0;
    accumLinear_.clear();
    startTimeSeconds_ = nowSeconds();

    overlayCompositor_ = std::make_unique<OverlayCompositor>(config_.overlayLayers);
    if (!overlayCompositor_->prepare(error)) {
        overlayCompositor_.reset();
        return false;
    }

    const RenderSettings& rs = config_.settings;
    if (rs.outputMode == OutputMode::Mp4 && rs.streamingEncode) {
        if (!Mp4Encoder::ffmpegAvailable()) {
            if (error) *error = "FFmpeg is unavailable in this build; MP4 encoding is unavailable (image sequence export still works)";
            return false;
        }
        Mp4Encoder::Config mcfg;
        mcfg.outputPath = rs.videoPath;
        mcfg.width = rs.width;
        mcfg.height = rs.height;
        mcfg.frameRateNumerator = config_.frameRateNumerator;
        mcfg.frameRateDenominator = config_.frameRateDenominator;
        mcfg.codec = rs.videoCodec;
        mcfg.crf = rs.crf;
        mcfg.bitrateKbps = rs.bitrateKbps;
        mcfg.preset = rs.preset;
        mcfg.audioEnabled = rs.audioEnabled;
        mcfg.audioBitrateKbps = rs.audioBitrateKbps;
        mcfg.timelineStartSeconds = config_.timelineStartSeconds;
        mcfg.audioTracks = config_.audioTracks;
        mp4Stream_ = std::make_unique<Mp4StreamState>();
        std::string e;
        if (!mp4Stream_->encoder.begin(mcfg, &e)) {
            mp4Stream_.reset();
            if (error) *error = e;
            return false;
        }
        mp4Stream_->open = true;
    } else {
        // Image sequence or two-stage MP4 stage 1.
        try {
            if (!config_.sequenceDirectory.empty())
                std::filesystem::create_directories(config_.sequenceDirectory);
        } catch (const std::exception& e) {
            if (error) *error = std::string("cannot create output directory: ") + e.what();
            return false;
        }
        const RenderManifest identity = buildIdentity(config_);
        manifest_ = identity;
        std::string manifestPath = config_.manifestPath;
        if (manifestPath.empty())
            manifestPath = (std::filesystem::path(config_.sequenceDirectory) /
                            rs.manifestPath).string();
        config_.manifestPath = manifestPath;
        if (rs.resume && !rs.overwriteExisting && !manifestPath.empty()) {
            if (config_.hasResumeManifest &&
                config_.resumeManifest.sameIdentity(identity)) {
                manifest_ = config_.resumeManifest;
                manifest_.projectName = identity.projectName;
                manifest_.sceneIdentity = identity.sceneIdentity;
                manifest_.colorSpace = identity.colorSpace;
                manifest_.outputMode = identity.outputMode;
                manifest_.streamingEncode = identity.streamingEncode;
                manifest_.videoPath = identity.videoPath;
                manifest_.sequenceName = identity.sequenceName;
                manifest_.sequenceIndex = identity.sequenceIndex;
                manifest_.mp4EncodingComplete = false;
            } else {
                const ExportRecovery::Report report =
                    ExportRecovery::analyze(manifestPath, config_.sequenceDirectory,
                                            identity, true);
                if (report.manifestValid && report.identityMatches) {
                    manifest_ = report.manifest;
                    manifest_.projectName = identity.projectName;
                    manifest_.sceneIdentity = identity.sceneIdentity;
                    manifest_.colorSpace = identity.colorSpace;
                    manifest_.outputMode = identity.outputMode;
                    manifest_.streamingEncode = identity.streamingEncode;
                    manifest_.videoPath = identity.videoPath;
                    manifest_.sequenceName = identity.sequenceName;
                    manifest_.sequenceIndex = identity.sequenceIndex;
                    manifest_.mp4EncodingComplete = false;
                }
            }
        }
        // Establish/refresh the atomic manifest marker before any frame is
        // rendered so a crash at frame 0 is still detectable as an incomplete
        // export and never leaves a stale manifest from another configuration.
        if (!manifestPath.empty()) {
            std::string saveError;
            if (!manifest_.saveToFile(manifestPath, &saveError)) {
                if (error) *error = saveError;
                overlayCompositor_.reset();
                return false;
            }
        }
        ExportRecovery::removeStaleTempFiles(config_.sequenceDirectory,
                                             manifestPath, rs.videoPath);
    }

    {
        std::lock_guard<std::mutex> lk(mutex_);
        stats_ = Stats{};
        stats_.queueCapacity = static_cast<uint32_t>(std::max(1, rs.encoderQueueCapacity));
        stats_.totalExpectedFrames = static_cast<uint32_t>(std::max(0, config_.expectedFrames));
        stats_.streamingMp4 = mp4Stream_ && mp4Stream_->open;
        stats_.temporalSamples = std::max(1, rs.temporalSamples);
        stats_.running = true;
        workerRunning_ = true;
    }
    updateStatsFromManifest();
    worker_ = std::make_unique<std::thread>(&OfflineEncoder::workerMain, this);
    return true;
}

void OfflineEncoder::latchError(const std::string& error) {
    std::lock_guard<std::mutex> lk(mutex_);
    if (lastError_.empty()) lastError_ = error;
    stats_.failed = true;
    stats_.lastError = lastError_;
}

bool OfflineEncoder::submitFrame(OfflineFrameJob&& job, const std::function<bool()>& shouldCancel,
                                 std::string* error) {
    std::unique_lock<std::mutex> lk(mutex_);
    for (;;) {
        if (cancelRequested_ || stopRequested_) {
            lk.unlock();
            if (job.release) job.release();
            if (error) *error = "encoder cancelled";
            return false;
        }
        if (!lastError_.empty()) {
            lk.unlock();
            if (job.release) job.release();
            if (error) *error = lastError_;
            return false;
        }
        if (shouldCancel && shouldCancel()) {
            lk.unlock();
            if (job.release) job.release();
            if (error) *error = "cancelled";
            return false;
        }
        if (queue_.size() < stats_.queueCapacity) break;
        spaceCv_.wait_for(lk, std::chrono::milliseconds(4));
    }
    queue_.push_back(std::move(job));
    stats_.submittedFrames++;
    stats_.queueOccupancy = static_cast<uint32_t>(queue_.size());
    lk.unlock();
    cv_.notify_one();
    return true;
}

bool OfflineEncoder::finish(std::string* error) {
    {
        std::lock_guard<std::mutex> lk(mutex_);
        if (!workerRunning_) {
            if (!lastError_.empty()) {
                if (error) *error = lastError_;
                return false;
            }
            return true;
        }
        finishRequested_ = true;
    }
    cv_.notify_all();
    spaceCv_.notify_all();
    if (worker_ && worker_->joinable()) worker_->join();
    worker_.reset();
    {
        std::lock_guard<std::mutex> lk(mutex_);
        workerRunning_ = false;
        stats_.running = false;
        stats_.queueOccupancy = 0;
    }
    updateStatsFromManifest();
    auto saveManifest = [&]() -> bool {
        if (config_.manifestPath.empty() || stats_.streamingMp4) return true;
        std::lock_guard<std::mutex> lk(manifestMutex_);
        std::string e;
        if (!manifest_.saveToFile(config_.manifestPath, &e)) {
            if (error) *error = e;
            return false;
        }
        return true;
    };
    if (!lastError_.empty()) {
        if (mp4Stream_ && mp4Stream_->open) {
            mp4Stream_->encoder.abort();
            mp4Stream_->open = false;
        }
        saveManifest();
        if (error) *error = lastError_;
        return false;
    }
    if (mp4Stream_ && mp4Stream_->open) {
        std::string e;
        if (!mp4Stream_->encoder.finish(&e)) {
            latchError(e);
            saveManifest();
            if (error) *error = e;
            return false;
        }
        mp4Stream_->open = false;
    }
    return saveManifest();
}

void OfflineEncoder::cancel() {
    {
        std::lock_guard<std::mutex> lk(mutex_);
        cancelRequested_ = true;
        stopRequested_ = true;
    }
    cv_.notify_all();
    spaceCv_.notify_all();
    if (worker_ && worker_->joinable()) {
        if (worker_->get_id() != std::this_thread::get_id()) worker_->join();
        else worker_->detach();
    }
    worker_.reset();
    // Release any queued jobs that the worker did not process.
    std::deque<OfflineFrameJob> leftover;
    {
        std::lock_guard<std::mutex> lk(mutex_);
        leftover.swap(queue_);
        workerRunning_ = false;
        stats_.running = false;
        stats_.queueOccupancy = 0;
    }
    for (OfflineFrameJob& job : leftover) {
        if (job.release) job.release();
    }
    if (mp4Stream_) {
        if (mp4Stream_->open) mp4Stream_->encoder.abort();
        mp4Stream_.reset();
    }
    // Preserve every frame that was already marked complete before a
    // failure/cancellation tore the worker down.
    if (!config_.manifestPath.empty() && !stats_.streamingMp4) {
        std::lock_guard<std::mutex> lk(manifestMutex_);
        std::string e;
        manifest_.saveToFile(config_.manifestPath, &e);
    }
}

bool OfflineEncoder::active() const {
    std::lock_guard<std::mutex> lk(mutex_);
    return workerRunning_;
}

void OfflineEncoder::updateStatsFromManifest() {
    std::lock_guard<std::mutex> ml(manifestMutex_);
    std::lock_guard<std::mutex> lk(mutex_);
    stats_.completedManifestFrames = static_cast<uint32_t>(manifest_.completedCount());
}

OfflineEncoder::Stats OfflineEncoder::stats() const {
    std::lock_guard<std::mutex> lk(mutex_);
    Stats s = stats_;
    s.elapsedSeconds = std::max(0.0, nowSeconds() - startTimeSeconds_);
    return s;
}

RenderManifest OfflineEncoder::manifestSnapshot() const {
    std::lock_guard<std::mutex> lk(manifestMutex_);
    return manifest_;
}

bool OfflineEncoder::processFrame(OfflineFrameJob& job, std::string& error) {
    const double convStart = nowSeconds();
    const bool bgra = (job.format == VK_FORMAT_B8G8R8A8_SRGB ||
                       job.format == VK_FORMAT_B8G8R8A8_UNORM ||
                       job.format == VK_FORMAT_B8G8R8A8_SRGB);
    const bool rgba8 = (job.format == VK_FORMAT_R8G8B8A8_SRGB ||
                        job.format == VK_FORMAT_R8G8B8A8_UNORM);
    if (!bgra && !rgba8) {
        if (job.release) job.release();
        error = "unsupported readback pixel format";
        return false;
    }
    const size_t pixelCount = static_cast<size_t>(job.width) * job.height;
    if (!job.pixels || job.sizeBytes < pixelCount * 4) {
        if (job.release) job.release();
        error = "readback buffer too small";
        return false;
    }
    const uint32_t sampleCount = std::max<uint32_t>(1, job.sampleCount);
    const uint32_t sampleIndex = std::min(job.sampleIndex, sampleCount - 1);

    if (sampleCount == 1) {
        // Preserve the captured sRGB bytes exactly (only channel reorder).
        std::vector<uint8_t> rgba(pixelCount * 4);
        if (bgra) {
            const uint8_t* src = job.pixels;
            for (size_t i = 0; i < rgba.size(); i += 4) {
                rgba[i + 0] = src[i + 2];
                rgba[i + 1] = src[i + 1];
                rgba[i + 2] = src[i + 0];
                rgba[i + 3] = src[i + 3];
            }
        } else {
            std::memcpy(rgba.data(), job.pixels, rgba.size());
        }
        if (job.release) job.release();
        std::string overlayError;
        if (overlayCompositor_ &&
            !overlayCompositor_->composite(rgba, job.width, job.height,
                                           job.timestampSeconds, &overlayError)) {
            error = overlayError.empty() ? "overlay compositing failed" : overlayError;
            return false;
        }
        const double convSeconds = nowSeconds() - convStart;
        {
            std::lock_guard<std::mutex> lk(mutex_);
            stats_.lastConversionSeconds = convSeconds;
        }
        return emitOutputFrame(job.outputFrameIndex, job.timestampSeconds, rgba,
                               job.renderSeconds, job.readbackSeconds, error);
    }

    // Temporal accumulation: linear-light fixed-point running average.
    if (accumSampleCount_ != sampleCount || accumOrdinal_ != job.outputOrdinal ||
        accumLinear_.size() != pixelCount * 4) {
        accumOrdinal_ = job.outputOrdinal;
        accumSampleCount_ = sampleCount;
        accumReceived_ = 0;
        accumRenderSeconds_ = 0.0;
        accumReadbackSeconds_ = 0.0;
        accumLinear_.assign(pixelCount * 4, 0);
    }
    if (job.outputOrdinal == accumOrdinal_) {
        accumFrameIndex_ = job.outputFrameIndex;
        accumTimestamp_ = job.timestampSeconds;
        accumRenderSeconds_ += job.renderSeconds;
        accumReadbackSeconds_ += job.readbackSeconds;
        const uint8_t* src = job.pixels;
        const uint32_t k = accumReceived_;
        const uint32_t n = k + 1;
        for (size_t i = 0; i < pixelCount * 4; i += 4) {
            for (int c = 0; c < 3; ++c) {
                const uint8_t srgb = bgra ? src[i + (2 - c)] : src[i + c];
                const uint32_t lin = srgb8ToLinear16(srgb);
                const uint32_t prev = accumLinear_[i + c];
                accumLinear_[i + c] = static_cast<uint16_t>((prev * k + lin) / n);
            }
            const uint32_t alpha = rgba8 ? src[i + 3] : src[i + 3];
            accumLinear_[i + 3] = static_cast<uint16_t>(alpha * 257u);
        }
        ++accumReceived_;
    }
    if (job.release) job.release();
    const double convSeconds = nowSeconds() - convStart;
    {
        std::lock_guard<std::mutex> lk(mutex_);
        stats_.lastConversionSeconds = convSeconds;
    }
    if (sampleIndex + 1 < sampleCount) return true;

    std::vector<uint8_t> rgba(pixelCount * 4);
    for (size_t i = 0; i < pixelCount * 4; i += 4) {
        rgba[i + 0] = linear16ToSrgb8(accumLinear_[i + 0]);
        rgba[i + 1] = linear16ToSrgb8(accumLinear_[i + 1]);
        rgba[i + 2] = linear16ToSrgb8(accumLinear_[i + 2]);
        rgba[i + 3] = static_cast<uint8_t>(std::min<uint32_t>(255u,
            (static_cast<uint32_t>(accumLinear_[i + 3]) * 255u + 32767u) / 65535u));
    }
    const double renderAvg = accumRenderSeconds_ / std::max<uint32_t>(1, accumReceived_);
    const double readbackAvg = accumReadbackSeconds_ / std::max<uint32_t>(1, accumReceived_);
    const uint32_t frameIndex = accumFrameIndex_;
    const double timestamp = accumTimestamp_;
    accumReceived_ = 0;
    accumSampleCount_ = 0;
    accumLinear_.clear();
    std::string overlayError;
    if (overlayCompositor_ &&
        !overlayCompositor_->composite(rgba, job.width, job.height,
                                       timestamp, &overlayError)) {
        error = overlayError.empty() ? "overlay compositing failed" : overlayError;
        return false;
    }
    return emitOutputFrame(frameIndex, timestamp, rgba, renderAvg, readbackAvg, error);
}

bool OfflineEncoder::emitOutputFrame(uint32_t outputFrameIndex, double timestampSeconds,
                                     const std::vector<uint8_t>& rgba,
                                     double renderSeconds, double readbackSeconds,
                                     std::string& error) {
    const RenderSettings& rs = config_.settings;
    const double encodeStart = nowSeconds();

    if (mp4Stream_ && mp4Stream_->open) {
        std::string e;
        if (!mp4Stream_->encoder.addFrame(rgba.data(), &e)) {
            error = e;
            return false;
        }
        const double encodeSeconds = nowSeconds() - encodeStart;
        {
            std::lock_guard<std::mutex> lk(mutex_);
            stats_.encodedFrames++;
            stats_.lastRenderSeconds = renderSeconds;
            stats_.lastReadbackSeconds = readbackSeconds;
            stats_.lastEncodeSeconds = encodeSeconds;
            stats_.totalEncodeSeconds += encodeSeconds;
            stats_.currentFrameIndex = outputFrameIndex;
        }
        return true;
    }

    std::string filename = frameFilename(static_cast<int>(outputFrameIndex), rs.imageFormat);
    std::filesystem::path dir(config_.sequenceDirectory.empty()
        ? std::string(".") : config_.sequenceDirectory);
    std::filesystem::path finalPath = dir / filename;
    std::string tempPath = finalPath.string() + ".tmp";
    std::string writeError;
    bool writeOk = false;
    if (rs.imageFormat == ImageFormat::Exr) {
        writeOk = writeExr(tempPath, rs.width, rs.height, rgba, &writeError);
    } else {
        writeOk = stbi_write_png(tempPath.c_str(), static_cast<int>(rs.width),
                                 static_cast<int>(rs.height), 4, rgba.data(),
                                 static_cast<int>(rs.width * 4)) != 0;
        if (!writeOk) writeError = "PNG encoding failed for " + finalPath.string();
    }
    if (writeOk) {
        writeOk = ExportRecovery::finalizeAtomicFile(tempPath, finalPath.string(), &writeError);
    }
    uint64_t bytes = 0;
    uint64_t checksum = 0;
    if (writeOk) {
        // Never mark a frame complete before the finalized file is readable and
        // structurally valid; record its byte size and checksum for later
        // automatic resume validation.
        std::string validateError;
        writeOk = ExportRecovery::validateImageFile(
            finalPath.string(), imageFormatName(rs.imageFormat),
            rs.width, rs.height, 0, 0, &bytes, &checksum, &validateError);
        if (!writeOk) {
            writeError = validateError.empty()
                ? "image validation failed for " + finalPath.string()
                : validateError;
            std::error_code ec;
            std::filesystem::remove(finalPath, ec);
        }
    }
    if (!writeOk) {
        std::error_code ec;
        std::filesystem::remove(tempPath, ec);
        std::lock_guard<std::mutex> lk(manifestMutex_);
        manifest_.markFailed(static_cast<int>(outputFrameIndex), writeError);
        if (!config_.manifestPath.empty()) manifest_.saveToFile(config_.manifestPath, nullptr);
        error = writeError;
        return false;
    }
    const double encodeSeconds = nowSeconds() - encodeStart;
    {
        std::lock_guard<std::mutex> lk(manifestMutex_);
        RenderManifest::Entry& entry = manifest_.ensureEntry(
            static_cast<int>(outputFrameIndex), timestampSeconds, filename);
        entry.status = RenderManifest::Status::Complete;
        entry.renderSeconds = renderSeconds;
        entry.readbackSeconds = readbackSeconds;
        entry.encodeSeconds = encodeSeconds;
        entry.bytes = bytes;
        entry.checksum = checksum;
        entry.error.clear();
        if (!config_.manifestPath.empty()) {
            std::string saveError;
            if (!manifest_.saveToFile(config_.manifestPath, &saveError)) {
                error = saveError;
                return false;
            }
        }
    }
    {
        std::lock_guard<std::mutex> lk(mutex_);
        stats_.encodedFrames++;
        stats_.bytesWritten += bytes;
        stats_.lastRenderSeconds = renderSeconds;
        stats_.lastReadbackSeconds = readbackSeconds;
        stats_.lastEncodeSeconds = encodeSeconds;
        stats_.totalEncodeSeconds += encodeSeconds;
        stats_.currentFrameIndex = outputFrameIndex;
    }
    updateStatsFromManifest();
    return true;
}

void OfflineEncoder::workerMain() {
    for (;;) {
        OfflineFrameJob job;
        {
            std::unique_lock<std::mutex> lk(mutex_);
            cv_.wait(lk, [&]() {
                return stopRequested_ || cancelRequested_ || !queue_.empty() ||
                       (finishRequested_ && queue_.empty());
            });
            if (cancelRequested_ || stopRequested_) break;
            if (queue_.empty()) {
                if (finishRequested_) break;
                continue;
            }
            job = std::move(queue_.front());
            queue_.pop_front();
            stats_.queueOccupancy = static_cast<uint32_t>(queue_.size());
            spaceCv_.notify_all();
        }
        if (cancelRequested_) {
            if (job.release) job.release();
            break;
        }
        std::string error;
        if (!processFrame(job, error)) {
            if (error != "cancelled") {
                latchError(error);
                {
                    std::lock_guard<std::mutex> lk(mutex_);
                    stats_.failedFrames++;
                }
                // Release remaining queued slots without processing.
                std::deque<OfflineFrameJob> leftover;
                {
                    std::lock_guard<std::mutex> lk(mutex_);
                    leftover.swap(queue_);
                    stats_.queueOccupancy = 0;
                }
                for (OfflineFrameJob& j : leftover)
                    if (j.release) j.release();
                return;
            }
        }
    }
    // Drain and release anything still queued on cancellation/shutdown.
    std::deque<OfflineFrameJob> leftover;
    {
        std::lock_guard<std::mutex> lk(mutex_);
        leftover.swap(queue_);
        stats_.queueOccupancy = 0;
    }
    for (OfflineFrameJob& job : leftover)
        if (job.release) job.release();
}
