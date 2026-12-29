#pragma once

#include <cstdint>
#include <memory>
#include <string>

#include "src/core/voice/expressive/ExpressiveConfig.hpp"
#include "src/core/voice/expressive/ExpressiveParams.hpp"
#include "src/core/voice/formant/FormantSynthesizer.hpp"
#include "src/core/voice/streaming/SpeechStreamConfig.hpp"
#include "src/core/voice/streaming/SpeechStreamDiagnostics.hpp"
#include "src/core/voice/streaming/SpeechStreamVoiceDiagnostics.hpp"

// Real-time streaming speech engine: fixed synthesis worker pool producing
// bounded PCM blocks into per-voice SPSC rings, consumed by a lock-free,
// allocation-free mixer callback. Control methods are for the main/control
// thread; render() is for one audio thread. The core outputs 48 kHz stereo
// float32; device conversion/attachment lives in the app audio backend.
class SpeechStreamingEngine {
public:
    SpeechStreamingEngine();
    ~SpeechStreamingEngine();

    SpeechStreamingEngine(const SpeechStreamingEngine&) = delete;
    SpeechStreamingEngine& operator=(const SpeechStreamingEngine&) = delete;

    bool configure(const SpeechStreamConfig& config,
                   std::string* error = nullptr);
    bool configured() const;
    const SpeechStreamConfig& config() const;

    // Main/control-thread API. submitPlan/replacePlan atomically publish a new
    // generation for voiceId; an active older generation is cancelled and its
    // queued blocks are discarded by the consumer. Plan/voice/config copies are
    // bounded by queue capacity. Voice ids are 0..maxVoices-1.
    bool submitPlan(uint32_t voiceId, const FormantSynthesisPlan& plan,
                    const FormantVoice& voice, float gain = 1.0f,
                    float pan = 0.0f, std::string* error = nullptr);
    bool replacePlan(uint32_t voiceId, const FormantSynthesisPlan& plan,
                     const FormantVoice& voice, float gain = 1.0f,
                     float pan = 0.0f, std::string* error = nullptr);
    bool stopVoice(uint32_t voiceId);
    bool cancelVoice(uint32_t voiceId);
    bool pauseVoice(uint32_t voiceId);
    bool resumeVoice(uint32_t voiceId);
    bool setVoiceGain(uint32_t voiceId, float gain);
    bool setVoicePan(uint32_t voiceId, float pan);
    // Queue a supported expressive update for an active voice. The worker
    // applies it between synthesis blocks with smooth per-sample transitions
    // (queued audio blocks are untouched; timing/prosody changes require a new
    // plan via replacePlan). Deterministic next-block policy.
    bool updateExpressive(uint32_t voiceId, const ExpressiveConfig& config,
                          float transitionSeconds = 0.08f,
                          std::string* error = nullptr);
    bool updateExpressiveParams(uint32_t voiceId,
                                const ExpressiveParams& params,
                                float transitionSeconds = 0.08f,
                                std::string* error = nullptr);
    void stopAll();

    // RT consumer API (one audio thread). Writes frameCount stereo float32
    // frames into interleaved output; no allocation, locks, logging or I/O.
    void render(float* interleavedStereo, uint32_t frameCount);

    uint32_t maxVoices() const;
    bool voiceActive(uint32_t voiceId) const;
    uint64_t activeGeneration(uint32_t voiceId) const;

    SpeechStreamDiagnostics diagnostics() const;
    SpeechStreamVoiceDiagnostics voiceDiagnostics(uint32_t voiceId) const;

    // Control-thread orderly shutdown: cancels streams, stops/joins workers,
    // releases worker/job state. No render() may run concurrently.
    void shutdown();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
