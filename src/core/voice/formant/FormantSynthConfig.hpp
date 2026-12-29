#pragma once

#include <cstdint>
#include <string>

// Configuration for streaming formant synthesis. All synthesis output is
// mono float32 at `sampleRate` (48000 Hz default); `blockFrames` is the
// default producer block size and must remain small for streaming latency.
struct FormantSynthConfig {
    int sampleRate = 48000;
    uint32_t blockFrames = 480;          // 10 ms at 48 kHz
    float transitionSeconds = 0.022f;    // formant/amplitude target time constant
    float stopClosureLevel = 0.06f;      // residual voice bar during closure
    float burstDecaySeconds = 0.010f;    // plosive/affricate release decay
    float outputLimit = 0.95f;           // soft-limited peak bound

    void sanitize();
    bool valid(std::string* error = nullptr) const;
};
