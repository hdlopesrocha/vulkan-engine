#pragma once

#include <cstdint>
#include <string>

#include "src/core/animation/AnimationStudioRenderState.hpp"

// Progress/diagnostics snapshot shared between the controller and the
// Animation Studio UI panel.
struct AnimationStudioDiagnostics {
    AnimationStudioRenderState state = AnimationStudioRenderState::Idle;
    bool renderActive = false;
    bool mp4Encoding = false;
    bool offlineSessionActive = false;
    bool previewEnabled = false;
    bool playing = false;
    bool ffmpegAvailable = false;
    int currentFrame = 0;
    int totalFrames = 0;
    int exportStartFrame = 0;
    int exportEndFrame = -1;
    int sequenceIndex = -1;
    bool batchActive = false;
    uint32_t width = 0;
    uint32_t height = 0;
    int64_t frameRateNumerator = 30;
    int64_t frameRateDenominator = 1;
    int temporalSamples = 1;
    uint64_t submittedFrames = 0;
    uint64_t encodedFrames = 0;
    uint64_t skippedFrames = 0;
    uint64_t failedFrames = 0;
    uint64_t manifestCompletedFrames = 0;
    uint32_t queueOccupancy = 0;
    uint32_t queueCapacity = 0;
    uint32_t ringOccupancy = 0;
    uint32_t ringSize = 0;
    double lastRenderSeconds = 0.0;
    double lastReadbackSeconds = 0.0;
    double lastEncodeSeconds = 0.0;
    double lastConversionSeconds = 0.0;
    double elapsedSeconds = 0.0;
    double estimatedRemainingSeconds = 0.0;
    int mp4Progress = 0;
    int mp4Total = 0;
    bool mp4EncodingThreadRunning = false;
    std::string statusMessage;
    std::string errorMessage;
    std::string outputDirectory;
    std::string manifestPath;
    std::string videoPath;
};
