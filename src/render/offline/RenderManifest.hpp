#pragma once

#include <cstdint>
#include <string>
#include <vector>

// Persistent render manifest for an image-sequence export. It stores the
// export identity (project/scene/render hashes and settings) and one entry per
// frame with an explicit completion status. A frame is never marked complete
// until its file has been written and atomically renamed into place.
class RenderManifest {
public:
    enum class Status {
        Pending = 0,
        Complete = 1,
        Failed = 2
    };

    struct Entry {
        int frameIndex = 0;
        double timestampSeconds = 0.0;
        std::string filename;
        Status status = Status::Pending;
        double renderSeconds = 0.0;
        double readbackSeconds = 0.0;
        double encodeSeconds = 0.0;
        uint64_t bytes = 0;
        // FNV-1a over the final image file bytes (0 = not recorded, legacy v1).
        uint64_t checksum = 0;
        std::string error;
    };

    static constexpr int kVersion = 2;

    std::string projectName;
    std::string sequenceName;
    int sequenceIndex = -1;
    std::string sceneIdentity;
    uint64_t projectHash = 0;
    uint64_t settingsHash = 0;
    uint64_t sceneVersion = 0;
    int64_t frameRateNumerator = 30;
    int64_t frameRateDenominator = 1;
    uint32_t width = 0;
    uint32_t height = 0;
    std::string outputFormat = "png";
    std::string outputMode = "image_sequence";
    bool streamingEncode = false;
    std::string colorSpace = "sRGB (Rec.709 primaries, sRGB transfer)";
    std::string qualityPreset = "standard";
    int temporalSamples = 1;
    bool motionBlur = false;
    float shutterAngleDeg = 180.0f;
    int startFrame = 0;
    int endFrame = -1;
    // Two-stage MP4 export state: true only after the video was atomically
    // finalized and validated. The image sequence stays authoritative.
    bool mp4EncodingComplete = false;
    std::string videoPath;
    std::vector<Entry> entries;

    Entry* find(int frameIndex);
    const Entry* find(int frameIndex) const;
    Entry& ensureEntry(int frameIndex, double timestampSeconds,
                       const std::string& filename);
    bool isComplete(int frameIndex) const;
    int completedCount() const;
    int failedCount() const;
    std::vector<int> missingFrames() const;

    void markComplete(int frameIndex, double renderSeconds,
                      double readbackSeconds, double encodeSeconds,
                      uint64_t bytes, uint64_t checksum = 0);
    void markFailed(int frameIndex, const std::string& error);

    // True when the identity fields that invalidate cached frames match.
    bool sameIdentity(const RenderManifest& other) const;

    std::string serialize() const;
    bool deserialize(const std::string& json, std::string* error = nullptr);
    bool loadFromFile(const std::string& path, std::string* error = nullptr);
    bool saveToFile(const std::string& path, std::string* error = nullptr) const;

private:
    void sortEntries();
};
