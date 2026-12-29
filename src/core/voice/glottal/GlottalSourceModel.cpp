#include "src/core/voice/glottal/GlottalSourceModel.hpp"

#include <algorithm>
#include <cmath>

namespace {
constexpr double kPi = 3.14159265358979323846;

double clampDouble(double v, double lo, double hi) {
    if (!std::isfinite(v)) return lo;
    return std::min(std::max(v, lo), hi);
}
}  // namespace

GlottalSourceModel::GlottalSourceModel() { reset(1u); }

void GlottalSourceModel::reset(uint32_t seed) {
    seed_ = seed == 0u ? 1u : seed;
    rngState_ = seed_;
    phase_ = 0.0;
    previousFlow_ = 0.0;
    tiltLpState_ = 0.0;
    aspirationLpState_ = 0.0;
    aspirationHpState_ = 0.0;
    cycleF0Scale_ = 1.0;
    cycleAmpScale_ = 1.0;
    cycleCount_ = 0u;
}

void GlottalSourceModel::setSeed(uint32_t seed) {
    reset(seed);
}

uint32_t GlottalSourceModel::nextRandom() {
    if (rngState_ == 0u) rngState_ = 0x9E3779B9u;
    rngState_ ^= rngState_ << 13u;
    rngState_ ^= rngState_ >> 17u;
    rngState_ ^= rngState_ << 5u;
    return rngState_;
}

float GlottalSourceModel::unitRandom() {
    return static_cast<float>(nextRandom() & 0xFFFFFFu) / 8388608.0f - 1.0f;
}

float GlottalSourceModel::next(double f0Hz, double sampleRate,
                               const GlottalSourceParams& params,
                               float* aspirationOut) {
    const double fs = sampleRate > 1.0 ? sampleRate : 48000.0;
    double f0 = std::isfinite(f0Hz) ? f0Hz : 120.0;
    f0 = clampDouble(f0, 40.0, 700.0);
    const double open = clampDouble(params.openQuotient, 0.35, 0.85);
    const double closing =
        clampDouble(params.closingPhaseRatio, 0.20, 0.75);
    const double opening = open * (1.0 - closing);
    const double closingDur = open * closing;

    const double increment = f0 * cycleF0Scale_ / fs;
    phase_ += increment;
    if (phase_ >= 1.0) {
        phase_ -= std::floor(phase_);
        ++cycleCount_;
        const double jitterSample = static_cast<double>(unitRandom());
        const double roughSample = static_cast<double>(unitRandom());
        cycleF0Scale_ =
            1.0 + static_cast<double>(params.jitter) * 0.008 * jitterSample;
        cycleAmpScale_ =
            1.0 + static_cast<double>(params.roughness) * 0.18 * roughSample;
    }

    double flow = 0.0;
    if (phase_ < opening) {
        const double u = opening > 1e-9 ? phase_ / opening : 1.0;
        const double s = std::sin(0.5 * kPi * clampDouble(u, 0.0, 1.0));
        flow = s * s;
    } else if (phase_ < open) {
        const double v = closingDur > 1e-9
            ? (phase_ - opening) / closingDur : 1.0;
        const double c = std::cos(0.5 * kPi * clampDouble(v, 0.0, 1.0));
        flow = c;
    }
    double derivative = flow - previousFlow_;
    previousFlow_ = flow;

    // Bounded spectral tilt: blend derivative with a first-order low-pass
    // (≈1.8 kHz at 48 kHz) by tilt amount (0 bright .. 1 dark).
    const double lpCoef = 1.0 - std::exp(-2.0 * kPi * 1000.0 / fs);
    tiltLpState_ += (derivative - tiltLpState_) * lpCoef;
    const double tilt = clampDouble(params.spectralTilt, 0.0, 1.0);
    derivative = derivative * (1.0 - 0.85 * tilt) +
                 tiltLpState_ * (0.85 * tilt);

    const double voiced =
        derivative * cycleAmpScale_ *
        clampDouble(params.voicingStrength, 0.0, 1.0);

    // Shaped aspiration/breath noise: band-limited (high-pass ~300 Hz,
    // low-pass ~4.5 kHz) deterministic noise, separate from the periodic
    // glottal derivative.
    float aspiration = 0.0f;
    if (aspirationOut) {
        const double white = static_cast<double>(unitRandom());
        const double lpCoefAsp = 1.0 - std::exp(-2.0 * kPi * 4500.0 / fs);
        const double hpCoefAsp = 1.0 - std::exp(-2.0 * kPi * 300.0 / fs);
        aspirationLpState_ += (white - aspirationLpState_) * lpCoefAsp;
        aspirationHpState_ +=
            (aspirationLpState_ - aspirationHpState_) * hpCoefAsp;
        const double shaped = aspirationLpState_ - aspirationHpState_;
        const double breath = clampDouble(params.breathiness, 0.0, 1.0);
        aspiration = static_cast<float>(
            shaped * breath * (0.35 + 0.65 * params.voicingStrength) * 0.30);
        *aspirationOut = std::isfinite(aspiration) ? aspiration : 0.0f;
    }
    return std::isfinite(voiced) ? static_cast<float>(voiced) : 0.0f;
}

double GlottalSourceModel::phase() const { return phase_; }
uint64_t GlottalSourceModel::cycleCount() const { return cycleCount_; }
uint32_t GlottalSourceModel::seed() const { return seed_; }
