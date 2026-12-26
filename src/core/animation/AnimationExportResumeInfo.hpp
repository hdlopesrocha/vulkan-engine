#pragma once

#include <cstdint>
#include <string>

#include "src/core/animation/AnimationExportStage.hpp"

// Snapshot of a previous (possibly interrupted) export discovered from an
// export manifest. The Animation Studio uses it to advertise a recoverable
// export and offer Resume Export / Restart Export without touching GPU state.
struct AnimationExportResumeInfo {
    bool detected = false;         // a manifest (or recoverable temp manifest) exists
    bool recoverable = false;      // identity matches and unfinished work remains
    bool complete = false;         // identity matches and all requested work is done
    bool identityMismatch = false; // current project/render settings no longer match
    bool manifestCorrupt = false;  // manifest could not be parsed
    AnimationExportStage stage = AnimationExportStage::None;

    // Animation/project/sequence identity.
    std::string animationName;
    std::string sequenceName;
    int sequenceIndex = -1;

    // Progress.
    int startFrame = 0;
    int endFrame = -1;
    int totalFrames = 0;
    int completedFrames = 0;
    int remainingFrames = 0;
    int firstMissingFrame = -1;
    int missingFrameCount = 0;
    int invalidFrameCount = 0;

    // Previous export configuration.
    uint32_t width = 0;
    uint32_t height = 0;
    int64_t frameRateNumerator = 30;
    int64_t frameRateDenominator = 1;
    std::string outputFormat;
    std::string outputMode;
    std::string qualityPreset;
    int temporalSamples = 1;
    bool motionBlur = false;
    float shutterAngleDeg = 180.0f;
    bool mp4EncodingComplete = false;

    // Paths.
    std::string outputDirectory;
    std::string manifestPath;
    std::string videoPath;

    // Human-readable mismatch/corruption diagnostics.
    std::string mismatchReason;
    std::string statusText;
};
