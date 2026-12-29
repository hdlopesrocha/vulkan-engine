#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <string>

#include "src/core/voice/SpeechAudioBackend.hpp"

class SpeechStreamingEngine;

// Real-time miniaudio playback backend for character speech and nonverbal
// vocalizations. Supports 3D positioned voices, distance attenuation,
// listener-relative volume, multiple simultaneous speakers, pause/resume,
// interruption and graceful audio-device failure. Initialization is lazy and
// disabled when VULKAN_NO_AUDIO is set.
class MiniaudioSpeechAudioBackend : public SpeechAudioBackend {
public:
    static constexpr uint32_t kMaxVoices = 16;

    MiniaudioSpeechAudioBackend();
    ~MiniaudioSpeechAudioBackend() override;

    std::string name() const override { return "miniaudio"; }
    bool available() const override;

    bool play(uint32_t voiceId, const std::string& audioPath,
              float volume, float pitch, bool loop = false) override;
    void stop(uint32_t voiceId) override;
    void pause(uint32_t voiceId) override;
    void resume(uint32_t voiceId) override;
    void setVolume(uint32_t voiceId, float volume) override;
    void setPitch(uint32_t voiceId, float pitch) override;
    void setVoicePosition(uint32_t voiceId, const glm::vec3& position) override;
    void setListener(const glm::vec3& position, const glm::vec3& forward,
                     const glm::vec3& up) override;
    void update(float deltaSeconds) override;
    SpeechPlaybackState state(uint32_t voiceId) const override;
    double cursorSeconds(uint32_t voiceId) const override;
    double durationSeconds(uint32_t voiceId) const override;
    void stopAll() override;

    // Optional bridge for the original real-time streaming speech engine. The
    // engine is mixed by a custom miniaudio data source on this backend's
    // existing ma_engine (48 kHz stereo float32 source; miniaudio handles any
    // device-rate/channel conversion). The engine must outlive attachment or be
    // detached before destruction.
    void attachStreamingEngine(SpeechStreamingEngine* engine);
    void detachStreamingEngine();
    bool streamingSourceReady() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    bool initAudio();
};
