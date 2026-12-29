#include "src/core/voice/formant/FormantSynthConfig.hpp"

#include <algorithm>
#include <cmath>

namespace {
float clampFinite(float value, float lo, float hi, float fallback) {
    if (!std::isfinite(value)) return fallback;
    return std::clamp(value, lo, hi);
}
}  // namespace

void FormantSynthConfig::sanitize() {
    if (sampleRate < 8000 || sampleRate > 192000) sampleRate = 48000;
    if (blockFrames < 32u) blockFrames = 32u;
    if (blockFrames > 8192u) blockFrames = 8192u;
    transitionSeconds =
        clampFinite(transitionSeconds, 0.004f, 0.12f, 0.022f);
    stopClosureLevel =
        clampFinite(stopClosureLevel, 0.0f, 0.25f, 0.06f);
    burstDecaySeconds =
        clampFinite(burstDecaySeconds, 0.002f, 0.05f, 0.010f);
    outputLimit = clampFinite(outputLimit, 0.5f, 1.0f, 0.95f);
}

bool FormantSynthConfig::valid(std::string* error) const {
    if (sampleRate < 8000 || sampleRate > 192000) {
        if (error) *error = "sampleRate must be in [8000, 192000]";
        return false;
    }
    if (blockFrames < 32u || blockFrames > 8192u) {
        if (error) *error = "blockFrames must be in [32, 8192]";
        return false;
    }
    if (!std::isfinite(transitionSeconds) || transitionSeconds < 0.004f ||
        transitionSeconds > 0.12f) {
        if (error) *error = "transitionSeconds out of range";
        return false;
    }
    if (!std::isfinite(stopClosureLevel) || stopClosureLevel < 0.0f ||
        stopClosureLevel > 0.25f) {
        if (error) *error = "stopClosureLevel out of range";
        return false;
    }
    if (!std::isfinite(burstDecaySeconds) || burstDecaySeconds < 0.002f ||
        burstDecaySeconds > 0.05f) {
        if (error) *error = "burstDecaySeconds out of range";
        return false;
    }
    if (!std::isfinite(outputLimit) || outputLimit < 0.5f ||
        outputLimit > 1.0f) {
        if (error) *error = "outputLimit out of range";
        return false;
    }
    return true;
}
