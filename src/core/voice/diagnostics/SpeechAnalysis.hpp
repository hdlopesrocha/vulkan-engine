#pragma once

#include <cstdint>

// Objective signal/plan diagnostics snapshot for offline verification and
// reproducible test reporting (not a perceptual quality metric).
struct SpeechAnalysis {
    int sampleRate = 0;
    uint64_t sampleCount = 0;
    double durationSeconds = 0.0;

    double rms = 0.0;
    double peak = 0.0;
    double dcOffset = 0.0;
    uint64_t clippedSamples = 0;     // |x| >= 0.999
    uint64_t nonFiniteSamples = 0;

    double maxSampleStep = 0.0;
    double maxBlockBoundaryStep = 0.0;
    uint32_t blockFramesChecked = 0;

    double spectralCentroidHz = 0.0;
    double lowBandRatio = 0.0;       // <= 700 Hz
    double midBandRatio = 0.0;       // 700..2500 Hz
    double highBandRatio = 0.0;      // >= 2500 Hz

    double f0MedianHz = 0.0;
    double f0MinHz = 0.0;
    double f0MaxHz = 0.0;
    double f0RangeSemitones = 0.0;
    double voicedFraction = 0.0;
    double estimatedHnrDb = 0.0;

    // Plan-level timing/class summaries when analyzePlan is used.
    uint32_t segmentCount = 0;
    uint32_t phonemeCount = 0;
    uint32_t wordCount = 0;
    double voicedSeconds = 0.0;
    double unvoicedSeconds = 0.0;
    double silenceSeconds = 0.0;
    double stopClosureSeconds = 0.0;
    double fricativeSeconds = 0.0;
};
