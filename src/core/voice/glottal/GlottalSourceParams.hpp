#pragma once

#include "src/core/voice/formant/FormantVoice.hpp"

// Bounded glottal-source controls, independent of language/phoneme rules and
// emotional delivery. `spectralTilt` is 0 = bright (least high-frequency
// rolloff) to 1 = dark (maximum rolloff). Defaults are neutral engineering
// starting values.
struct GlottalSourceParams {
    float openQuotient = 0.62f;        // [0.35, 0.85] open phase fraction
    float closingPhaseRatio = 0.45f;   // [0.20, 0.75] closing share of open
    float spectralTilt = 0.50f;        // [0, 1] 0 bright .. 1 dark
    float voicingStrength = 1.0f;      // [0, 1]
    float breathiness = 0.10f;         // [0, 1] aspiration noise mix
    float jitter = 0.05f;              // [0, 1] bounded cycle F0 variation
    float roughness = 0.05f;           // [0, 1] bounded cycle amplitude/subharmonic

    void sanitize();
    bool valid() const;
    static GlottalSourceParams neutral();
    // Maps existing FormantVoice controls without adding duplicate identity
    // fields: brightness -> tilt/open/closing, roughness -> jitter/roughness,
    // breathiness and voicingStrength pass through.
    static GlottalSourceParams fromVoice(const FormantVoice& voice);
};
