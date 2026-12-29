#pragma once

#include <cstdint>
#include <string>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/core/voice/formant/FormantVoice.hpp"

// Versioned, language-independent voice identity profile. Every acoustic
// parameter maps directly to a FormantVoice control used by the prosody and
// formant synthesis stages; pronunciation/delivery style are deliberately not
// stored here.
struct VoiceIdentityProfile {
    static constexpr uint32_t kCurrentVersion = 1u;

    uint32_t version = kCurrentVersion;
    std::string id = "voice.identity.mid";
    std::string name = "Mid-range neutral";
    float baseF0Hz = 120.0f;             // [70, 320] Hz
    float pitchRangeSemitones = 8.0f;    // [0, 24]
    float pitchVariation = 0.45f;        // [0, 1]
    float formantScale = 1.0f;           // [0.75, 1.35]
    float formantBandwidthScale = 1.0f;  // [0.5, 2.0]
    float overallGain = 0.85f;           // [0, 1.5]
    float breathiness = 0.10f;           // [0, 1]
    float spectralBrightness = 0.50f;    // [0, 1]
    float roughness = 0.05f;             // [0, 1]
    float voicingStrength = 1.0f;        // [0, 1]
    float speakingRate = 1.0f;           // [0.5, 2.0]

    void sanitize();
    bool valid() const;
    geojson::Value toJson() const;
    bool fromJson(const geojson::Value& node, std::string* error = nullptr);
    uint64_t contentHash() const;
    bool saveToFile(const std::string& path, std::string* error = nullptr) const;
    bool loadFromFile(const std::string& path, std::string* error = nullptr);

    FormantVoice toFormantVoice() const;
    static VoiceIdentityProfile fromFormantVoice(
        const FormantVoice& voice,
        const std::string& id = "voice.identity.custom",
        const std::string& name = "Custom Voice Identity");
};
