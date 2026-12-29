#pragma once

#include <string>

// Bounded multi-dimensional expressive delivery parameters. Multiplicative
// fields have neutral value 1.0; additive fields have neutral value 0.0.
// Pitch/rate/stress/pause/final/amplitude/timbre/articulation dimensions are
// coordinated per preset and combined with the voice identity baseline rather
// than overwriting speaker characteristics.
struct ExpressiveParams {
    float pitchBaselineSemitones = 0.0f;  // [-3, 3] absolute semitone offset
    float pitchRangeScale = 1.0f;         // [0.35, 1.8]
    float pitchDynamicsScale = 1.0f;      // [0.25, 1.6] accents/declination
    float rateScale = 1.0f;               // [0.6, 1.6]
    float stressDurationScale = 1.0f;     // [0.7, 1.4]
    float stressAmplitudeScale = 1.0f;    // [0.7, 1.4]
    float stressPitchScale = 1.0f;        // [0.6, 1.5]
    float amplitudeScale = 1.0f;          // [0.5, 1.5]
    float pauseScale = 1.0f;              // [0.5, 1.8]
    float finalLengtheningScale = 1.0f;   // [0.6, 1.5]
    float finalPitchScale = 1.0f;         // [0.4, 1.8]
    float breathinessAdd = 0.0f;          // [-0.15, 0.55]
    float roughnessAdd = 0.0f;            // [-0.10, 0.30]
    float brightnessAdd = 0.0f;           // [-0.30, 0.30]
    float voicingScale = 1.0f;            // [0.05, 1.2] periodic source scale
    float articulationScale = 1.0f;       // [0.80, 1.25] vowel-space contrast

    void sanitize();
    bool valid(std::string* error = nullptr) const;
    bool isNeutral() const;
    static ExpressiveParams neutral();
    static ExpressiveParams interpolate(const ExpressiveParams& a,
                                        const ExpressiveParams& b, float t);
};
