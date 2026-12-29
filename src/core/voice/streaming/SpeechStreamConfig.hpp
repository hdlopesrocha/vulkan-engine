#pragma once

#include <cstdint>
#include <string>

// Configuration for the real-time streaming speech engine. The core mixer
// produces 48 kHz stereo float32 PCM; a device/output adapter performs any
// required sample-rate/channel conversion. All queue memory is preallocated in
// configure().
struct SpeechStreamConfig {
    int sampleRate = 48000;        // fixed 48000 Hz for core mixer
    uint32_t channels = 2;         // fixed stereo interleaved output
    uint32_t blockFrames = 480;    // 10 ms synthesis block at 48 kHz
    uint32_t blocksPerVoice = 32;  // 320 ms max queued audio per voice
    uint32_t maxVoices = 16;       // matches existing participant/voice cap
    uint32_t workerCount = 2;      // fixed synthesis worker threads
    uint32_t fadeFrames = 240;     // 5 ms linear gain ramps
    uint32_t jobQueueCapacity = 64;
    float softClipThreshold = 0.80f;

    void sanitize();
    bool valid(std::string* error = nullptr) const;
    uint64_t ringBytesPerVoice() const;
    uint64_t totalRingBytes() const;
};
