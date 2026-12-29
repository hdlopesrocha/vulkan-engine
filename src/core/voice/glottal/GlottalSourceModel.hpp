#pragma once

#include <cstdint>

#include "src/core/voice/glottal/GlottalSourceParams.hpp"

// Compact LF-inspired glottal flow/derivative excitation source with
// persistent phase/filter/RNG state. Generates a smooth asymmetric flow pulse
// (raised-cosine opening/closing with controllable open quotient and closing
// share), differentiates it to excite the vocal-tract filter, applies bounded
// spectral tilt and deterministic cycle-to-cycle jitter/roughness, and returns
// shaped aspiration noise separately. No allocation, locks or I/O; safe for
// sample-by-sample incremental generation across blocks.
class GlottalSourceModel {
public:
    GlottalSourceModel();

    void reset(uint32_t seed = 1u);
    void setSeed(uint32_t seed);

    // Advances one sample at f0Hz/sampleRate and writes shaped aspiration noise
    // to *aspirationOut when non-null. The returned value is the voiced flow
    // derivative scaled by voicing strength (zero when voicingStrength=0).
    // Parameter changes are expected to be already smoothed by caller.
    float next(double f0Hz, double sampleRate,
               const GlottalSourceParams& params,
               float* aspirationOut = nullptr);

    double phase() const;
    uint64_t cycleCount() const;
    uint32_t seed() const;

private:
    uint32_t nextRandom();
    float unitRandom();

    double phase_ = 0.0;
    double previousFlow_ = 0.0;
    double tiltLpState_ = 0.0;
    double aspirationLpState_ = 0.0;
    double aspirationHpState_ = 0.0;
    double cycleF0Scale_ = 1.0;
    double cycleAmpScale_ = 1.0;
    uint64_t cycleCount_ = 0;
    uint32_t rngState_ = 1u;
    uint32_t seed_ = 1u;
};
