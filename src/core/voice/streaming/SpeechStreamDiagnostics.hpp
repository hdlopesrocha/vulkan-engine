#pragma once

#include <cstdint>

// Snapshot of engine-wide streaming diagnostics. Read outside the audio
// callback from atomics; safe to call from any thread.
struct SpeechStreamDiagnostics {
    bool configured = false;
    uint32_t maxVoices = 0;
    uint32_t activeVoices = 0;
    uint32_t pendingJobs = 0;
    uint32_t sampleRate = 0;
    uint32_t blockFrames = 0;
    uint64_t producedBlocks = 0;
    uint64_t consumedBlocks = 0;
    uint64_t underrunBlocks = 0;
    uint64_t underrunFrames = 0;
    uint64_t cancelledUtterances = 0;
    uint64_t completedUtterances = 0;
    uint64_t failedJobs = 0;
    uint64_t renderCalls = 0;
    uint64_t renderedFrames = 0;
    uint64_t expressiveUpdatesApplied = 0;
    float peakMixed = 0.0f;
    double workerTotalMs = 0.0;
    uint64_t totalRingBytes = 0;
};
