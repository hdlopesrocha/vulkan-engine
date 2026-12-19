#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "src/core/animation/AudioTrack.hpp"
#include "src/core/animation/VideoCodec.hpp"

// FFmpeg-backed MP4 encoder (H.264 / H.265 + optional AAC audio). The render
// thread never calls the heavy encoding path directly in normal operation: the
// OfflineEncoder worker or a controller-owned encode worker invokes addFrame /
// encodePngFiles. Without FFmpeg the methods report unavailable with a clear
// error (image sequence export remains fully functional).
class Mp4Encoder {
public:
    struct Config {
        std::string outputPath;
        uint32_t width = 0;
        uint32_t height = 0;
        int64_t frameRateNumerator = 30;
        int64_t frameRateDenominator = 1;
        VideoCodec codec = VideoCodec::H264;
        int crf = 18;
        int bitrateKbps = 0; // 0 = CRF mode
        std::string preset = "medium";
        bool audioEnabled = true;
        int audioBitrateKbps = 192;
        double timelineStartSeconds = 0.0; // time of output frame 0
        std::vector<AudioTrack> audioTracks;
    };

    Mp4Encoder();
    ~Mp4Encoder();

    Mp4Encoder(const Mp4Encoder&) = delete;
    Mp4Encoder& operator=(const Mp4Encoder&) = delete;

    static bool ffmpegAvailable();
    static bool codecAvailable(VideoCodec codec);

    // Opens the container, encoder(s) and stream headers.
    bool begin(const Config& config, std::string* error);
    // Adds one top-down RGBA8 frame at the next sequential frame timestamp.
    bool addFrame(const uint8_t* rgba, std::string* error);
    // Flushes video, encodes/muxes audio and writes the trailer.
    bool finish(std::string* error);
    // Tears down without finalizing (partial output file is removed when
    // possible).
    void abort();
    int framesWritten() const;

    // Two-stage helper: decode a completed image sequence (PNG RGBA8 or
    // uncompressed half-float EXR written by the offline encoder, converted
    // from linear light to sRGB RGBA8) and encode it to MP4 on the calling
    // thread. Invoke from an encoder worker, never the render thread.
    // `progress` receives (done, total).
    static bool encodeImageFiles(const Config& config,
                                 const std::vector<std::string>& files,
                                 const std::function<void(int, int)>& progress,
                                 const std::function<bool()>& cancelled,
                                 std::string* error);
    // Backwards-compatible alias for PNG-only callers.
    static bool encodePngFiles(const Config& config,
                               const std::vector<std::string>& files,
                               const std::function<void(int, int)>& progress,
                               const std::function<bool()>& cancelled,
                               std::string* error) {
        return encodeImageFiles(config, files, progress, cancelled, error);
    }

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
