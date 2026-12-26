#pragma once

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "src/core/animation/AnimationProject.hpp"
#include "src/core/animation/OverlayLayer.hpp"
#include "src/core/animation/AudioTrack.hpp"
#include "src/core/animation/RenderSettings.hpp"
#include "src/render/offline/OfflineFrameJob.hpp"
#include "src/render/offline/RenderManifest.hpp"

// Ordered encoder worker: receives OfflineFrameJob readbacks on the render
// thread (bounded queue + backpressure, never dropping frames), performs
// channel conversion/temporal accumulation on its own thread, and writes the
// PNG/EXR image sequence + manifest or feeds the streaming FFmpeg MP4 encoder.
class OverlayCompositor;

class OfflineEncoder {
public:
    struct Config {
        RenderSettings settings;
        std::string projectName;
        std::string sequenceName;
        int sequenceIndex = -1;
        std::string sceneIdentity;
        uint64_t projectHash = 0;
        uint64_t settingsHash = 0;
        uint64_t sceneVersion = 0;
        int64_t frameRateNumerator = 30;
        int64_t frameRateDenominator = 1;
        int startFrame = 0;
        int endFrame = -1;
        int expectedFrames = 0;
        std::string sequenceDirectory;
        std::string manifestPath;
        std::string colorSpaceDescription = "sRGB";
        std::vector<AudioTrack> audioTracks;
        double timelineStartSeconds = 0.0;
        // 2D overlay layers composited over each final output frame.
        std::vector<OverlayLayer> overlayLayers;
        // Pre-validated resume manifest supplied by the controller (invalid or
        // missing frames already demoted to Pending). When absent the encoder
        // loads and validates the manifest itself via ExportRecovery.
        bool hasResumeManifest = false;
        RenderManifest resumeManifest;
    };

    struct Stats {
        uint64_t submittedFrames = 0;
        uint64_t encodedFrames = 0;
        uint64_t failedFrames = 0;
        uint64_t skippedCompletedFrames = 0;
        uint64_t bytesWritten = 0;
        uint32_t queueOccupancy = 0;
        uint32_t queueCapacity = 1;
        uint32_t totalExpectedFrames = 0;
        uint32_t completedManifestFrames = 0;
        double lastRenderSeconds = 0.0;
        double lastReadbackSeconds = 0.0;
        double lastEncodeSeconds = 0.0;
        double lastConversionSeconds = 0.0;
        double totalEncodeSeconds = 0.0;
        double elapsedSeconds = 0.0;
        bool running = false;
        bool failed = false;
        std::string lastError;
        uint32_t currentFrameIndex = 0;
        bool streamingMp4 = false;
        int temporalSamples = 1;
    };

    OfflineEncoder();
    ~OfflineEncoder();

    OfflineEncoder(const OfflineEncoder&) = delete;
    OfflineEncoder& operator=(const OfflineEncoder&) = delete;

    // Builds the manifest identity described by a config (project/sequence/
    // scene hashes, resolution, format, mode, frame rate, temporal settings,
    // quality preset and frame range).
    static RenderManifest buildIdentity(const Config& config);

    // Starts the worker thread and opens/loads the manifest or streaming MP4.
    bool start(const Config& config, std::string* error);
    // Enqueues one completed readback. Blocks with backpressure while the
    // bounded queue is full; returns false on cancellation/error.
    bool submitFrame(OfflineFrameJob&& job, const std::function<bool()>& shouldCancel,
                     std::string* error);
    // Drains queued jobs, joins the worker and saves the manifest. Returns
    // false with the latched worker error when a frame failed.
    bool finish(std::string* error);
    // Cancels pending work, releases queued staging slots and joins the worker.
    void cancel();
    bool active() const;
    Stats stats() const;
    RenderManifest manifestSnapshot() const;
    const std::string& sequenceDirectory() const { return config_.sequenceDirectory; }
    const RenderSettings& settings() const { return config_.settings; }

private:
    void workerMain();
    bool processFrame(OfflineFrameJob& job, std::string& error);
    bool emitOutputFrame(uint32_t outputFrameIndex, double timestampSeconds,
                         const std::vector<uint8_t>& rgba,
                         double renderSeconds, double readbackSeconds,
                         std::string& error);
    void latchError(const std::string& error);
    void updateStatsFromManifest();

    Config config_;
    mutable std::mutex mutex_;
    std::condition_variable cv_;
    std::condition_variable spaceCv_;
    std::deque<OfflineFrameJob> queue_;
    bool stopRequested_ = false;
    bool cancelRequested_ = false;
    bool finishRequested_ = false;
    bool workerRunning_ = false;
    std::unique_ptr<std::thread> worker_;
    RenderManifest manifest_;
    mutable std::mutex manifestMutex_;
    Stats stats_;
    std::string lastError_;
    double startTimeSeconds_ = 0.0;

    // Worker-only temporal accumulation state.
    uint32_t accumOrdinal_ = 0;
    uint32_t accumSampleCount_ = 0;
    uint32_t accumReceived_ = 0;
    uint32_t accumFrameIndex_ = 0;
    double accumTimestamp_ = 0.0;
    double accumRenderSeconds_ = 0.0;
    double accumReadbackSeconds_ = 0.0;
    std::vector<uint16_t> accumLinear_; // 4 x uint16 linear-light average

    struct Mp4StreamState;
    std::unique_ptr<Mp4StreamState> mp4Stream_;
    std::unique_ptr<OverlayCompositor> overlayCompositor_;
};
