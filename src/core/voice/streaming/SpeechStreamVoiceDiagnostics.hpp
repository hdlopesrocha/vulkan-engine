#pragma once

#include <cstdint>

// Snapshot of one voice's streaming state and counters (outside callback).
struct SpeechStreamVoiceDiagnostics {
    uint32_t voiceId = 0;
    bool active = false;
    bool paused = false;
    bool workerBusy = false;
    uint64_t generation = 0;
    uint32_t queueOccupancyBlocks = 0;
    uint32_t queueHighWaterBlocks = 0;
    uint64_t producedBlocks = 0;
    uint64_t consumedBlocks = 0;
    uint64_t underrunBlocks = 0;
    uint64_t underrunFrames = 0;
    double workerMs = 0.0;
    uint64_t expressiveUpdatesApplied = 0;
    bool expressiveUpdatePending = false;
    float userGain = 1.0f;
    float pan = 0.0f;
};
