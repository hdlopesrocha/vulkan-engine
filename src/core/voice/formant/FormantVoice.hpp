#pragma once

// Compact voice control block for the original formant synthesizer. Defaults
// are neutral and deliberately do not encode realistic gender claims; phase 5
// maps a separate voice-identity profile onto these controls.
struct FormantVoice {
    float baseF0Hz = 120.0f;              // [70, 320] Hz
    float pitchRangeSemitones = 8.0f;     // [0, 24]
    float pitchVariation = 0.45f;         // [0, 1]
    float formantScale = 1.0f;            // [0.75, 1.35] vocal-tract scaling
    float formantBandwidthScale = 1.0f;   // [0.5, 2.0]
    float overallGain = 0.85f;            // [0, 1.5]
    float breathiness = 0.10f;            // [0, 1] aspiration/breath mix
    float spectralBrightness = 0.50f;     // [0, 1] glottal richness/tilt
    float roughness = 0.05f;              // [0, 1] controlled cycle perturbation
    float voicingStrength = 1.0f;         // [0, 1] voiced source level
    float speakingRate = 1.0f;            // [0.5, 2.0] baseline rate preference

    void sanitize();
    static FormantVoice neutral();
};
