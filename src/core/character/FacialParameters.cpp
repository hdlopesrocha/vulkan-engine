#include "src/core/character/FacialParameters.hpp"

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

void FacialParameters::sanitize() {
    eyeSize = clampFinite(eyeSize, 0.65f, 1.5f, 1.0f);
    eyeSpacing = clampFinite(eyeSpacing, 0.75f, 1.35f, 1.0f);
    eyeSocketDepth = clampFinite(eyeSocketDepth, 0.0f, 1.0f, 0.25f);
    irisSize = clampFinite(irisSize, 0.25f, 0.85f, 0.55f);
    pupilSize = clampFinite(pupilSize, 0.12f, 0.85f, 0.35f);
    gazeYawDeg = clampFinite(gazeYawDeg, -45.0f, 45.0f, 0.0f);
    gazePitchDeg = clampFinite(gazePitchDeg, -35.0f, 35.0f, 0.0f);
    eyelidOpenLeft = clamp01(eyelidOpenLeft);
    eyelidOpenRight = clamp01(eyelidOpenRight);
    browHeight = clampFinite(browHeight, 0.0f, 1.0f, 0.5f);
    browArch = clampFinite(browArch, 0.0f, 1.0f, 0.5f);
    browThickness = clampFinite(browThickness, 0.0f, 1.0f, 0.5f);
    noseBridgeHeight = clampFinite(noseBridgeHeight, 0.0f, 1.0f, 0.5f);
    noseBridgeWidth = clampFinite(noseBridgeWidth, 0.0f, 1.0f, 0.5f);
    noseTipProjection = clampFinite(noseTipProjection, 0.0f, 1.0f, 0.55f);
    noseTipWidth = clampFinite(noseTipWidth, 0.0f, 1.0f, 0.5f);
    noseTipRotationDeg = clampFinite(noseTipRotationDeg, -35.0f, 35.0f, 0.0f);
    nostrilWidth = clampFinite(nostrilWidth, 0.0f, 1.0f, 0.5f);
    nostrilFlare = clampFinite(nostrilFlare, 0.0f, 1.0f, 0.1f);
    cartilageThickness = clampFinite(cartilageThickness, 0.0f, 1.0f, 0.5f);
    upperLipThickness = clampFinite(upperLipThickness, 0.0f, 1.0f, 0.5f);
    lowerLipThickness = clampFinite(lowerLipThickness, 0.0f, 1.0f, 0.5f);
    philtrumDepth = clampFinite(philtrumDepth, 0.0f, 1.0f, 0.4f);
    mouthWidth = clampFinite(mouthWidth, 0.0f, 1.0f, 0.5f);
    mouthOpen = clamp01(mouthOpen);
    jawWidth = clampFinite(jawWidth, 0.0f, 1.0f, 0.5f);
    chinProjection = clampFinite(chinProjection, 0.0f, 1.0f, 0.5f);
    chinHeight = clampFinite(chinHeight, 0.0f, 1.0f, 0.5f);
    cheekboneProminence = clampFinite(cheekboneProminence, 0.0f, 1.0f, 0.5f);
    cheekFullness = clampFinite(cheekFullness, 0.0f, 1.0f, 0.5f);
    earSize = clampFinite(earSize, 0.0f, 1.0f, 0.5f);
    earRotationDeg = clampFinite(earRotationDeg, -40.0f, 40.0f, 0.0f);
    earPosition = clampFinite(earPosition, 0.0f, 1.0f, 0.5f);
    buccalFat = clamp01(buccalFat);
    malarFat = clamp01(malarFat);
    asymmetry = clampFinite(asymmetry, -1.0f, 1.0f, 0.0f);
    auto cw = [](float& v) { v = clamp01(v); };
    cw(frontalis);
    cw(temporalis);
    cw(orbicularisOculi);
    cw(zygomaticusMajor);
    cw(zygomaticusMinor);
    cw(risorius);
    cw(buccinator);
    cw(masseter);
    cw(orbicularisOris);
    cw(mentalis);
    cw(depressorAnguliOris);
    cw(nasalis);
    cw(platysma);
    cw(blinkLeft);
    cw(blinkRight);
    cw(jawOpen);
    cw(squint);
    cw(speak);
    cw(chew);
}

bool FacialParameters::valid() const {
    FacialParameters copy = *this;
    copy.sanitize();
    auto eq = [](float a, float b) { return std::abs(a - b) < 1.0e-4f; };
    return eq(copy.eyeSize, eyeSize) && eq(copy.eyeSpacing, eyeSpacing) &&
           eq(copy.eyeSocketDepth, eyeSocketDepth) &&
           eq(copy.irisSize, irisSize) && eq(copy.pupilSize, pupilSize) &&
           eq(copy.gazeYawDeg, gazeYawDeg) &&
           eq(copy.gazePitchDeg, gazePitchDeg) &&
           eq(copy.eyelidOpenLeft, eyelidOpenLeft) &&
           eq(copy.eyelidOpenRight, eyelidOpenRight) &&
           eq(copy.browHeight, browHeight) && eq(copy.browArch, browArch) &&
           eq(copy.browThickness, browThickness) &&
           eq(copy.noseBridgeHeight, noseBridgeHeight) &&
           eq(copy.noseBridgeWidth, noseBridgeWidth) &&
           eq(copy.noseTipProjection, noseTipProjection) &&
           eq(copy.noseTipWidth, noseTipWidth) &&
           eq(copy.noseTipRotationDeg, noseTipRotationDeg) &&
           eq(copy.nostrilWidth, nostrilWidth) &&
           eq(copy.nostrilFlare, nostrilFlare) &&
           eq(copy.cartilageThickness, cartilageThickness) &&
           eq(copy.upperLipThickness, upperLipThickness) &&
           eq(copy.lowerLipThickness, lowerLipThickness) &&
           eq(copy.philtrumDepth, philtrumDepth) &&
           eq(copy.mouthWidth, mouthWidth) && eq(copy.mouthOpen, mouthOpen) &&
           eq(copy.jawWidth, jawWidth) &&
           eq(copy.chinProjection, chinProjection) &&
           eq(copy.chinHeight, chinHeight) &&
           eq(copy.cheekboneProminence, cheekboneProminence) &&
           eq(copy.cheekFullness, cheekFullness) && eq(copy.earSize, earSize) &&
           eq(copy.earRotationDeg, earRotationDeg) &&
           eq(copy.earPosition, earPosition) && eq(copy.buccalFat, buccalFat) &&
           eq(copy.malarFat, malarFat) && eq(copy.asymmetry, asymmetry) &&
           eq(copy.frontalis, frontalis) &&
           eq(copy.temporalis, temporalis) &&
           eq(copy.orbicularisOculi, orbicularisOculi) &&
           eq(copy.zygomaticusMajor, zygomaticusMajor) &&
           eq(copy.zygomaticusMinor, zygomaticusMinor) &&
           eq(copy.risorius, risorius) && eq(copy.buccinator, buccinator) &&
           eq(copy.masseter, masseter) &&
           eq(copy.orbicularisOris, orbicularisOris) &&
           eq(copy.mentalis, mentalis) &&
           eq(copy.depressorAnguliOris, depressorAnguliOris) &&
           eq(copy.nasalis, nasalis) && eq(copy.platysma, platysma) &&
           eq(copy.blinkLeft, blinkLeft) &&
           eq(copy.blinkRight, blinkRight) && eq(copy.jawOpen, jawOpen) &&
           eq(copy.squint, squint) && eq(copy.speak, speak) &&
           eq(copy.chew, chew);
}

void FacialParameters::resetExpressions() {
    frontalis = 0.0f;
    temporalis = 0.0f;
    orbicularisOculi = 0.0f;
    zygomaticusMajor = 0.0f;
    zygomaticusMinor = 0.0f;
    risorius = 0.0f;
    buccinator = 0.0f;
    masseter = 0.0f;
    orbicularisOris = 0.0f;
    mentalis = 0.0f;
    depressorAnguliOris = 0.0f;
    nasalis = 0.0f;
    platysma = 0.0f;
    blinkLeft = 0.0f;
    blinkRight = 0.0f;
    jawOpen = 0.0f;
    squint = 0.0f;
    speak = 0.0f;
    chew = 0.0f;
}

void FacialParameters::blendExpression(FacialExpression expression,
                                       float weight) {
    const float w = clamp01(weight);
    switch (expression) {
        case FacialExpression::Neutral:
            break;
        case FacialExpression::Smile:
            zygomaticusMajor = clamp01(std::max(zygomaticusMajor, 0.80f * w));
            zygomaticusMinor = clamp01(std::max(zygomaticusMinor, 0.35f * w));
            risorius = clamp01(std::max(risorius, 0.40f * w));
            orbicularisOculi = clamp01(std::max(orbicularisOculi, 0.12f * w));
            buccinator = clamp01(std::max(buccinator, 0.15f * w));
            break;
        case FacialExpression::Frown:
            depressorAnguliOris =
                clamp01(std::max(depressorAnguliOris, 0.75f * w));
            mentalis = clamp01(std::max(mentalis, 0.45f * w));
            orbicularisOris = clamp01(std::max(orbicularisOris, 0.20f * w));
            frontalis = clamp01(std::max(frontalis, 0.15f * w));
            break;
        case FacialExpression::Surprise:
            frontalis = clamp01(std::max(frontalis, 0.90f * w));
            orbicularisOculi = clamp01(std::max(orbicularisOculi, 0.30f * w));
            jawOpen = clamp01(std::max(jawOpen, 0.55f * w));
            break;
        case FacialExpression::Anger:
            masseter = clamp01(std::max(masseter, 0.65f * w));
            temporalis = clamp01(std::max(temporalis, 0.30f * w));
            orbicularisOculi = clamp01(std::max(orbicularisOculi, 0.35f * w));
            depressorAnguliOris =
                clamp01(std::max(depressorAnguliOris, 0.50f * w));
            nasalis = clamp01(std::max(nasalis, 0.40f * w));
            break;
        case FacialExpression::Sadness:
            frontalis = clamp01(std::max(frontalis, 0.45f * w));
            depressorAnguliOris =
                clamp01(std::max(depressorAnguliOris, 0.55f * w));
            mentalis = clamp01(std::max(mentalis, 0.30f * w));
            orbicularisOculi = clamp01(std::max(orbicularisOculi, 0.15f * w));
            break;
        case FacialExpression::BlinkLeft:
            blinkLeft = clamp01(std::max(blinkLeft, w));
            orbicularisOculi = clamp01(std::max(orbicularisOculi, 0.20f * w));
            break;
        case FacialExpression::BlinkRight:
            blinkRight = clamp01(std::max(blinkRight, w));
            orbicularisOculi = clamp01(std::max(orbicularisOculi, 0.20f * w));
            break;
        case FacialExpression::Squint:
            squint = clamp01(std::max(squint, w));
            orbicularisOculi = clamp01(std::max(orbicularisOculi, 0.55f * w));
            break;
        case FacialExpression::Speak:
            speak = clamp01(std::max(speak, w));
            orbicularisOris = clamp01(std::max(orbicularisOris, 0.30f * w));
            jawOpen = clamp01(std::max(jawOpen, 0.25f * w));
            break;
        case FacialExpression::Chew:
            chew = clamp01(std::max(chew, w));
            masseter = clamp01(std::max(masseter, 0.50f * w));
            temporalis = clamp01(std::max(temporalis, 0.25f * w));
            break;
        case FacialExpression::Count:
            break;
    }
}

void FacialParameters::setExpression(FacialExpression expression,
                                     float weight) {
    resetExpressions();
    blendExpression(expression, weight);
}

float FacialParameters::effectiveLeftEyelidOpen() const {
    const float open = eyelidOpenLeft * (1.0f - clamp01(blinkLeft)) -
                       orbicularisOculi * 0.25f - squint * 0.35f;
    return clamp01(open);
}

float FacialParameters::effectiveRightEyelidOpen() const {
    const float open = eyelidOpenRight * (1.0f - clamp01(blinkRight)) -
                       orbicularisOculi * 0.25f - squint * 0.35f;
    return clamp01(open);
}

bool FacialParameters::leftEyelidContact() const {
    return effectiveLeftEyelidOpen() <= 0.02f;
}

bool FacialParameters::rightEyelidContact() const {
    return effectiveRightEyelidOpen() <= 0.02f;
}

float FacialParameters::effectiveMouthOpen() const {
    return clamp01(mouthOpen + jawOpen * 0.65f + speak * 0.22f +
                   chew * 0.10f);
}

glm::vec3 FacialParameters::gazeDirection() const {
    const float yaw = glm::radians(gazeYawDeg);
    const float pitch = glm::radians(gazePitchDeg);
    const glm::vec3 forward(std::sin(yaw) * std::cos(pitch),
                            std::sin(pitch),
                            std::cos(yaw) * std::cos(pitch));
    return glm::normalize(forward);
}

float FacialParameters::expressionIntensity() const {
    return clamp01(frontalis + temporalis + orbicularisOculi +
                   zygomaticusMajor + zygomaticusMinor + risorius +
                   buccinator + masseter + orbicularisOris + mentalis +
                   depressorAnguliOris + nasalis + platysma + blinkLeft +
                   blinkRight + squint + speak + chew + jawOpen);
}
