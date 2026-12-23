#include "src/core/character/HandParameters.hpp"

#include <algorithm>
#include <cmath>

namespace {

float clampFinite(float v, float lo, float hi, float fallback) {
    return std::isfinite(v) ? std::clamp(v, lo, hi) : fallback;
}

float clamp01(float v) {
    if (!std::isfinite(v)) return 0.0f;
    return std::clamp(v, 0.0f, 1.0f);
}

}  // namespace

HandParameters::HandParameters() {
    setGesture(HandGesture::Relaxed);
}

void HandParameters::sanitize() {
    palmWidth = clampFinite(palmWidth, 0.65f, 1.45f, 1.0f);
    palmLength = clampFinite(palmLength, 0.65f, 1.45f, 1.0f);
    palmThickness = clampFinite(palmThickness, 0.55f, 1.65f, 1.0f);
    thenarVolume = clamp01(thenarVolume);
    hypothenarVolume = clamp01(hypothenarVolume);
    for (FingerParameters& finger : fingers) finger.sanitize();
    thumbOpposition = clamp01(thumbOpposition);
    thumbRotationDeg = clampFinite(thumbRotationDeg, -75.0f, 75.0f, 0.0f);
    tendonVisibility = clamp01(tendonVisibility);
    nailLength = clamp01(nailLength);
    nailWidth = clamp01(nailWidth);
    creaseDepth = clamp01(creaseDepth);
    if (static_cast<uint32_t>(gesture) >= kHandGestureCount)
        gesture = HandGesture::Relaxed;
}

bool HandParameters::valid() const {
    HandParameters copy = *this;
    copy.sanitize();
    auto eq = [](float a, float b) { return std::abs(a - b) < 1.0e-4f; };
    if (!eq(copy.palmWidth, palmWidth) || !eq(copy.palmLength, palmLength) ||
        !eq(copy.palmThickness, palmThickness) ||
        !eq(copy.thenarVolume, thenarVolume) ||
        !eq(copy.hypothenarVolume, hypothenarVolume) ||
        !eq(copy.thumbOpposition, thumbOpposition) ||
        !eq(copy.thumbRotationDeg, thumbRotationDeg) ||
        !eq(copy.tendonVisibility, tendonVisibility) ||
        !eq(copy.nailLength, nailLength) || !eq(copy.nailWidth, nailWidth) ||
        !eq(copy.creaseDepth, creaseDepth))
        return false;
    for (size_t i = 0; i < fingers.size(); ++i) {
        const FingerParameters& a = fingers[i];
        const FingerParameters& b = copy.fingers[i];
        if (!eq(a.lengthScale, b.lengthScale) ||
            !eq(a.thickness, b.thickness) ||
            !eq(a.proximalCurl, b.proximalCurl) ||
            !eq(a.middleCurl, b.middleCurl) ||
            !eq(a.distalCurl, b.distalCurl) ||
            !eq(a.spreadDeg, b.spreadDeg))
            return false;
    }
    return static_cast<uint32_t>(gesture) < kHandGestureCount;
}

void HandParameters::setGesture(HandGesture newGesture) {
    gesture = newGesture;
    auto setDigit = [&](int digit, float proximal, float middle, float distal,
                        float spread) {
        FingerParameters& f = fingers[static_cast<size_t>(digit)];
        f.proximalCurl = proximal;
        f.middleCurl = middle;
        f.distalCurl = distal;
        f.spreadDeg = spread;
    };
    switch (newGesture) {
        case HandGesture::Open:
            setDigit(0, 0.05f, 0.04f, 0.03f, 8.0f);
            setDigit(1, 0.04f, 0.06f, 0.03f, 6.0f);
            setDigit(2, 0.05f, 0.07f, 0.03f, 2.0f);
            setDigit(3, 0.06f, 0.08f, 0.04f, -2.0f);
            setDigit(4, 0.08f, 0.10f, 0.05f, -6.0f);
            thumbOpposition = 0.05f;
            thumbRotationDeg = 0.0f;
            break;
        case HandGesture::Fist:
            setDigit(0, 0.55f, 0.45f, 0.30f, 0.0f);
            setDigit(1, 1.35f, 1.45f, 1.10f, 0.0f);
            setDigit(2, 1.38f, 1.48f, 1.15f, 0.0f);
            setDigit(3, 1.36f, 1.46f, 1.12f, 0.0f);
            setDigit(4, 1.32f, 1.42f, 1.08f, 0.0f);
            thumbOpposition = 0.88f;
            thumbRotationDeg = 25.0f;
            break;
        case HandGesture::Relaxed:
            setDigit(0, 0.20f, 0.18f, 0.12f, 3.0f);
            setDigit(1, 0.28f, 0.34f, 0.20f, 3.0f);
            setDigit(2, 0.32f, 0.38f, 0.22f, 1.0f);
            setDigit(3, 0.36f, 0.42f, 0.25f, -1.0f);
            setDigit(4, 0.40f, 0.46f, 0.27f, -3.0f);
            thumbOpposition = 0.15f;
            thumbRotationDeg = 0.0f;
            break;
        case HandGesture::Point:
            setDigit(0, 0.45f, 0.40f, 0.28f, 2.0f);
            setDigit(1, 0.05f, 0.07f, 0.04f, 2.0f);
            setDigit(2, 1.35f, 1.45f, 1.10f, 0.0f);
            setDigit(3, 1.36f, 1.46f, 1.12f, 0.0f);
            setDigit(4, 1.32f, 1.42f, 1.08f, 0.0f);
            thumbOpposition = 0.72f;
            thumbRotationDeg = 18.0f;
            break;
        case HandGesture::Pinch:
            setDigit(0, 0.48f, 0.40f, 0.30f, 4.0f);
            setDigit(1, 0.56f, 0.64f, 0.38f, 1.0f);
            setDigit(2, 0.24f, 0.28f, 0.18f, 1.0f);
            setDigit(3, 0.28f, 0.32f, 0.20f, -1.0f);
            setDigit(4, 0.32f, 0.36f, 0.22f, -3.0f);
            thumbOpposition = 0.82f;
            thumbRotationDeg = 35.0f;
            break;
        case HandGesture::Grip:
            setDigit(0, 0.62f, 0.52f, 0.34f, 3.0f);
            setDigit(1, 0.98f, 1.05f, 0.78f, 2.0f);
            setDigit(2, 1.00f, 1.08f, 0.80f, 1.0f);
            setDigit(3, 1.00f, 1.08f, 0.80f, 0.0f);
            setDigit(4, 0.98f, 1.04f, 0.78f, -1.0f);
            thumbOpposition = 0.65f;
            thumbRotationDeg = 12.0f;
            break;
        case HandGesture::Count:
            break;
    }
    sanitize();
}

float HandParameters::maximumCurl() const {
    float result = 0.0f;
    for (const FingerParameters& f : fingers) {
        result = std::max(result, std::max(f.proximalCurl,
                                           std::max(f.middleCurl, f.distalCurl)));
    }
    return result;
}
