#include "src/core/character/SkeletalMorphology.hpp"

#include <algorithm>
#include <cmath>

namespace {

float clampFinite(float value, float lo, float hi, float fallback) {
    return std::isfinite(value) ? std::clamp(value, lo, hi) : fallback;
}

float clampSigned(float value) {
    return std::isfinite(value) ? std::clamp(value, -1.0f, 1.0f) : 0.0f;
}

// Neutral calibrated 1.75 m key heights/anchors (metres). These are the
// anchors of the calibrated skeleton in CharacterSkeleton.cpp and are
// centralized here so warp, skeleton and metric getters agree.
constexpr float kNeutralHeight = 1.75f;
constexpr float kAnkleY = 0.0754f;
constexpr float kKneeY = 0.4712f;
constexpr float kHipY = 0.8953f;
constexpr float kChestY = 1.2157f;
constexpr float kShoulderY = 1.3947f;
constexpr float kNeckY = 1.4607f;
constexpr float kHeadY = 1.5455f;
constexpr float kVertexY = 1.75f;
constexpr float kElbowY = 1.0897f;
constexpr float kWristY = 0.8347f;
constexpr float kShoulderX = 0.1932f;
constexpr float kHipX = 0.0848f;
constexpr float kFootCenterX = 0.0848f;

// Neutral metric baselines (metres), all measured at the neutral 1.75 m
// custom profile. Preset fields scale these values relative to stature.
constexpr float kExternalHeadWidth = 0.155f;
constexpr float kExternalHeadHeight = 0.232f;
constexpr float kExternalHeadLength = 0.190f;
constexpr float kNeuroWidth = 0.146f;
constexpr float kNeuroHeight = 0.130f;
constexpr float kNeuroLength = 0.186f;
constexpr float kBrainWidth = 0.130f;
constexpr float kBrainHeight = 0.093f;
constexpr float kBrainLength = 0.168f;
constexpr float kShoulderJointWidth = 2.0f * kShoulderX;
constexpr float kThoracicWidth = 0.300f;
constexpr float kThoracicDepth = 0.210f;
constexpr float kRibcageLength = kShoulderY - kHipY;
constexpr float kPelvicInletAp = 0.120f;
constexpr float kPelvicInletTransverse = 0.126f;
constexpr float kPelvicOutletAp = 0.104f;
constexpr float kPelvicOutletTransverse = 0.100f;
constexpr float kSacrumWidth = 0.110f;
constexpr float kSacrumLength = 0.108f;
constexpr float kIschialSpacing = 0.106f;
constexpr float kAcetabularSpacing = 2.0f * kHipX;
constexpr float kFemoralHead = 0.0455f;
constexpr float kHumerusLength = kShoulderY - kElbowY;
constexpr float kForearmLength = kElbowY - kWristY;
constexpr float kFemurLength = kHipY - kKneeY;
constexpr float kTibiaLength = kKneeY - kAnkleY;
constexpr float kHandLength = 0.185f;
constexpr float kFootLength = 0.260f;

float warpLinear(float x, float x0, float x1, float y0, float y1) {
    if (x1 <= x0 + 1.0e-6f) return y0;
    return y0 + (x - x0) * (y1 - y0) / (x1 - x0);
}

struct VerticalMap {
    float ankle = 0.0f;
    float knee = 0.0f;
    float hip = 0.0f;
    float chest = 0.0f;
    float shoulder = 0.0f;
    float neck = 0.0f;
    float head = 0.0f;
    float vertex = 0.0f;
};

VerticalMap buildVerticalMap(const SkeletalMorphology& m, float statureMeters) {
    VerticalMap v;
    const float rawAnkle = kAnkleY;
    const float rawKnee =
        rawAnkle + (kKneeY - kAnkleY) * m.tibiaLengthScale;
    const float rawHip =
        rawKnee + (kHipY - kKneeY) * m.femurLengthScale;
    const float rawChest =
        rawHip + (kChestY - kHipY) * m.ribcageLengthScale;
    const float rawShoulder =
        rawHip + (kShoulderY - kHipY) * m.ribcageLengthScale;
    const float rawNeck = rawShoulder + (kNeckY - kShoulderY);
    const float rawHead = rawNeck + (kHeadY - kNeckY);
    const float rawVertex =
        rawHead + (kVertexY - kHeadY) * m.cranialHeightScale;
    const float norm = statureMeters / std::max(rawVertex, 0.5f);
    v.ankle = rawAnkle * norm;
    v.knee = rawKnee * norm;
    v.hip = rawHip * norm;
    v.chest = rawChest * norm;
    v.shoulder = rawShoulder * norm;
    v.neck = rawNeck * norm;
    v.head = rawHead * norm;
    v.vertex = statureMeters;
    return v;
}

float mapVertical(const VerticalMap& v, float y, bool extrapolateHead) {
    if (y <= 0.0f) return y;
    if (y < kAnkleY)
        return warpLinear(y, 0.0f, kAnkleY, 0.0f, v.ankle);
    if (y < kKneeY)
        return warpLinear(y, kAnkleY, kKneeY, v.ankle, v.knee);
    if (y < kHipY)
        return warpLinear(y, kKneeY, kHipY, v.knee, v.hip);
    if (y < kChestY)
        return warpLinear(y, kHipY, kChestY, v.hip, v.chest);
    if (y < kShoulderY)
        return warpLinear(y, kChestY, kShoulderY, v.chest, v.shoulder);
    if (y < kNeckY)
        return warpLinear(y, kShoulderY, kNeckY, v.shoulder, v.neck);
    if (y < kHeadY)
        return warpLinear(y, kNeckY, kHeadY, v.neck, v.head);
    if (y < kVertexY || extrapolateHead)
        return warpLinear(y, kHeadY, kVertexY, v.head, v.vertex);
    return v.vertex + (y - kVertexY);
}

bool isFacialRegion(CharacterRegion r) {
    return r == CharacterRegion::Face || r == CharacterRegion::Nose ||
           r == CharacterRegion::Mouth || r == CharacterRegion::LeftEye ||
           r == CharacterRegion::RightEye || r == CharacterRegion::LeftEar ||
           r == CharacterRegion::RightEar;
}

bool isArmRegion(CharacterRegion r) {
    return r == CharacterRegion::LeftUpperArm ||
           r == CharacterRegion::RightUpperArm;
}

bool isForearmRegion(CharacterRegion r) {
    return r == CharacterRegion::LeftForearm ||
           r == CharacterRegion::RightForearm;
}

bool isHandRegion(CharacterRegion r) {
    return r == CharacterRegion::LeftHand ||
           r == CharacterRegion::RightHand ||
           characterRegionIsHandDigit(r);
}

bool isLegRegion(CharacterRegion r) {
    return r == CharacterRegion::LeftThigh ||
           r == CharacterRegion::RightThigh;
}

bool isLowerLegRegion(CharacterRegion r) {
    return r == CharacterRegion::LeftLowerLeg ||
           r == CharacterRegion::RightLowerLeg;
}

bool isFootRegion(CharacterRegion r) {
    return r == CharacterRegion::LeftFoot ||
           r == CharacterRegion::RightFoot ||
           characterRegionIsFootToes(r);
}

bool regionIsLeft(CharacterRegion r) {
    return characterRegionIsLeft(r);
}

}  // namespace

void SkeletalMorphology::applyPreset(SkeletalProfilePreset value) {
    preset = value;
    // Neutral baseline.
    robusticity = 1.0f;
    shoulderBreadthScale = 1.0f;
    clavicleLengthScale = 1.0f;
    thoracicWidthScale = 1.0f;
    thoracicDepthScale = 1.0f;
    ribcageLengthScale = 1.0f;
    humerusLengthScale = 1.0f;
    forearmLengthScale = 1.0f;
    handLengthScale = 1.0f;
    femurLengthScale = 1.0f;
    tibiaLengthScale = 1.0f;
    footLengthScale = 1.0f;
    pelvicWidthScale = 1.0f;
    pelvicDepthScale = 1.0f;
    pelvicInletApScale = 1.0f;
    pelvicInletTransverseScale = 1.0f;
    subpubicAngleDeg = 80.0f;
    iliacFlareDeg = 16.0f;
    sacrumWidthScale = 1.0f;
    sacrumLengthScale = 1.0f;
    sacrumTiltDeg = 36.0f;
    ischialTuberositySpacingScale = 1.0f;
    acetabularSpacingScale = 1.0f;
    acetabularAnteversionDeg = 20.0f;
    femoralNeckAngleDeg = 125.0f;
    femoralHeadScale = 1.0f;
    cranialLengthScale = 1.0f;
    cranialWidthScale = 1.0f;
    cranialHeightScale = 1.0f;
    facialWidthScale = 1.0f;
    facialHeightScale = 1.0f;
    foreheadSlopeDeg = 14.0f;
    browRidgeScale = 1.0f;
    chinProjectionScale = 1.0f;
    brainLengthScale = 1.0f;
    brainWidthScale = 1.0f;
    brainHeightScale = 1.0f;
    brainVolumeScale = 1.13f;
    asymmetry = 0.0f;
    ageYears = 30.0f;
    variationSeed = 1u;
    if (value == SkeletalProfilePreset::Male) {
        robusticity = 1.08f;
        shoulderBreadthScale = 1.06f;
        clavicleLengthScale = 1.04f;
        thoracicWidthScale = 1.055f;
        thoracicDepthScale = 1.05f;
        ribcageLengthScale = 1.01f;
        humerusLengthScale = 1.035f;
        forearmLengthScale = 1.03f;
        handLengthScale = 1.025f;
        femurLengthScale = 1.02f;
        tibiaLengthScale = 1.02f;
        footLengthScale = 1.02f;
        pelvicWidthScale = 0.98f;
        pelvicDepthScale = 0.98f;
        pelvicInletApScale = 0.97f;
        pelvicInletTransverseScale = 0.95f;
        subpubicAngleDeg = 68.0f;
        iliacFlareDeg = 11.5f;
        sacrumWidthScale = 0.94f;
        sacrumLengthScale = 1.07f;
        sacrumTiltDeg = 40.0f;
        ischialTuberositySpacingScale = 0.92f;
        acetabularSpacingScale = 0.98f;
        acetabularAnteversionDeg = 17.0f;
        femoralNeckAngleDeg = 126.0f;
        femoralHeadScale = 1.06f;
        cranialLengthScale = 1.03f;
        cranialWidthScale = 1.012f;
        cranialHeightScale = 1.005f;
        facialWidthScale = 1.04f;
        facialHeightScale = 1.02f;
        foreheadSlopeDeg = 11.0f;
        browRidgeScale = 1.22f;
        chinProjectionScale = 1.08f;
        brainLengthScale = 1.019f;
        brainWidthScale = 1.04f;
        brainHeightScale = 1.048f;
        brainVolumeScale = 1.07f;
    } else if (value == SkeletalProfilePreset::Female) {
        robusticity = 0.91f;
        shoulderBreadthScale = 0.955f;
        clavicleLengthScale = 0.96f;
        thoracicWidthScale = 0.955f;
        thoracicDepthScale = 0.95f;
        ribcageLengthScale = 0.985f;
        humerusLengthScale = 0.985f;
        forearmLengthScale = 0.985f;
        handLengthScale = 0.975f;
        femurLengthScale = 0.985f;
        tibiaLengthScale = 0.985f;
        footLengthScale = 0.98f;
        pelvicWidthScale = 1.07f;
        pelvicDepthScale = 1.03f;
        pelvicInletApScale = 1.07f;
        pelvicInletTransverseScale = 1.09f;
        subpubicAngleDeg = 92.0f;
        iliacFlareDeg = 20.0f;
        sacrumWidthScale = 1.06f;
        sacrumLengthScale = 0.94f;
        sacrumTiltDeg = 33.0f;
        ischialTuberositySpacingScale = 1.08f;
        acetabularSpacingScale = 1.04f;
        acetabularAnteversionDeg = 22.0f;
        femoralNeckAngleDeg = 124.0f;
        femoralHeadScale = 0.94f;
        cranialLengthScale = 1.012f;
        cranialWidthScale = 1.02f;
        cranialHeightScale = 1.025f;
        facialWidthScale = 1.015f;
        facialHeightScale = 1.01f;
        foreheadSlopeDeg = 16.0f;
        browRidgeScale = 0.80f;
        chinProjectionScale = 0.92f;
        brainLengthScale = 1.016f;
        brainWidthScale = 1.085f;
        brainHeightScale = 1.068f;
        brainVolumeScale = 1.15f;
    }
}

void SkeletalMorphology::sanitize() {
    if (static_cast<uint32_t>(preset) >= kSkeletalProfilePresetCount)
        preset = SkeletalProfilePreset::Custom;
    auto stat = [&](float& v, float lo, float hi, float fallback = 1.0f) {
        v = clampFinite(v, lo, hi, fallback);
    };
    stat(robusticity, 0.80f, 1.20f);
    stat(shoulderBreadthScale, 0.85f, 1.15f);
    stat(clavicleLengthScale, 0.85f, 1.15f);
    stat(thoracicWidthScale, 0.85f, 1.15f);
    stat(thoracicDepthScale, 0.85f, 1.15f);
    stat(ribcageLengthScale, 0.88f, 1.12f);
    stat(humerusLengthScale, 0.88f, 1.12f);
    stat(forearmLengthScale, 0.88f, 1.12f);
    stat(handLengthScale, 0.88f, 1.12f);
    stat(femurLengthScale, 0.88f, 1.12f);
    stat(tibiaLengthScale, 0.88f, 1.12f);
    stat(footLengthScale, 0.88f, 1.12f);
    stat(pelvicWidthScale, 0.85f, 1.15f);
    stat(pelvicDepthScale, 0.85f, 1.15f);
    stat(pelvicInletApScale, 0.80f, 1.20f);
    stat(pelvicInletTransverseScale, 0.80f, 1.20f);
    subpubicAngleDeg = clampFinite(subpubicAngleDeg, 55.0f, 110.0f, 80.0f);
    iliacFlareDeg = clampFinite(iliacFlareDeg, 4.0f, 28.0f, 16.0f);
    stat(sacrumWidthScale, 0.80f, 1.20f);
    stat(sacrumLengthScale, 0.80f, 1.20f);
    sacrumTiltDeg = clampFinite(sacrumTiltDeg, 20.0f, 55.0f, 36.0f);
    stat(ischialTuberositySpacingScale, 0.80f, 1.20f);
    stat(acetabularSpacingScale, 0.85f, 1.15f);
    acetabularAnteversionDeg =
        clampFinite(acetabularAnteversionDeg, 5.0f, 35.0f, 20.0f);
    femoralNeckAngleDeg =
        clampFinite(femoralNeckAngleDeg, 110.0f, 140.0f, 125.0f);
    stat(femoralHeadScale, 0.85f, 1.15f);
    stat(cranialLengthScale, 0.88f, 1.12f);
    stat(cranialWidthScale, 0.88f, 1.12f);
    stat(cranialHeightScale, 0.88f, 1.12f);
    stat(facialWidthScale, 0.88f, 1.12f);
    stat(facialHeightScale, 0.88f, 1.12f);
    foreheadSlopeDeg = clampFinite(foreheadSlopeDeg, 4.0f, 26.0f, 14.0f);
    stat(browRidgeScale, 0.65f, 1.35f);
    stat(chinProjectionScale, 0.75f, 1.25f);
    stat(brainLengthScale, 0.85f, 1.15f);
    stat(brainWidthScale, 0.85f, 1.15f);
    stat(brainHeightScale, 0.85f, 1.15f);
    stat(brainVolumeScale, 0.85f, 1.15f);
    asymmetry = clampSigned(asymmetry);
    ageYears = clampFinite(ageYears, 18.0f, 85.0f, 30.0f);
    if (variationSeed == 0u) variationSeed = 1u;
}

bool SkeletalMorphology::valid() const {
    SkeletalMorphology copy = *this;
    copy.sanitize();
    auto eq = [](float a, float b) {
        return std::abs(a - b) < 1.0e-5f;
    };
    return copy.preset == preset && eq(copy.robusticity, robusticity) &&
           eq(copy.shoulderBreadthScale, shoulderBreadthScale) &&
           eq(copy.clavicleLengthScale, clavicleLengthScale) &&
           eq(copy.thoracicWidthScale, thoracicWidthScale) &&
           eq(copy.thoracicDepthScale, thoracicDepthScale) &&
           eq(copy.ribcageLengthScale, ribcageLengthScale) &&
           eq(copy.humerusLengthScale, humerusLengthScale) &&
           eq(copy.forearmLengthScale, forearmLengthScale) &&
           eq(copy.handLengthScale, handLengthScale) &&
           eq(copy.femurLengthScale, femurLengthScale) &&
           eq(copy.tibiaLengthScale, tibiaLengthScale) &&
           eq(copy.footLengthScale, footLengthScale) &&
           eq(copy.pelvicWidthScale, pelvicWidthScale) &&
           eq(copy.pelvicDepthScale, pelvicDepthScale) &&
           eq(copy.pelvicInletApScale, pelvicInletApScale) &&
           eq(copy.pelvicInletTransverseScale, pelvicInletTransverseScale) &&
           eq(copy.subpubicAngleDeg, subpubicAngleDeg) &&
           eq(copy.iliacFlareDeg, iliacFlareDeg) &&
           eq(copy.sacrumWidthScale, sacrumWidthScale) &&
           eq(copy.sacrumLengthScale, sacrumLengthScale) &&
           eq(copy.sacrumTiltDeg, sacrumTiltDeg) &&
           eq(copy.ischialTuberositySpacingScale,
              ischialTuberositySpacingScale) &&
           eq(copy.acetabularSpacingScale, acetabularSpacingScale) &&
           eq(copy.acetabularAnteversionDeg, acetabularAnteversionDeg) &&
           eq(copy.femoralNeckAngleDeg, femoralNeckAngleDeg) &&
           eq(copy.femoralHeadScale, femoralHeadScale) &&
           eq(copy.cranialLengthScale, cranialLengthScale) &&
           eq(copy.cranialWidthScale, cranialWidthScale) &&
           eq(copy.cranialHeightScale, cranialHeightScale) &&
           eq(copy.facialWidthScale, facialWidthScale) &&
           eq(copy.facialHeightScale, facialHeightScale) &&
           eq(copy.foreheadSlopeDeg, foreheadSlopeDeg) &&
           eq(copy.browRidgeScale, browRidgeScale) &&
           eq(copy.chinProjectionScale, chinProjectionScale) &&
           eq(copy.brainLengthScale, brainLengthScale) &&
           eq(copy.brainWidthScale, brainWidthScale) &&
           eq(copy.brainHeightScale, brainHeightScale) &&
           eq(copy.brainVolumeScale, brainVolumeScale) &&
           eq(copy.asymmetry, asymmetry) && eq(copy.ageYears, ageYears) &&
           copy.variationSeed == variationSeed;
}

bool SkeletalMorphology::isNeutral(float statureMeters) const {
    return std::abs(statureMeters - 1.75f) < 1.0e-6f &&
           std::abs(robusticity - 1.0f) < 1.0e-6f &&
           std::abs(shoulderBreadthScale - 1.0f) < 1.0e-6f &&
           std::abs(clavicleLengthScale - 1.0f) < 1.0e-6f &&
           std::abs(thoracicWidthScale - 1.0f) < 1.0e-6f &&
           std::abs(thoracicDepthScale - 1.0f) < 1.0e-6f &&
           std::abs(ribcageLengthScale - 1.0f) < 1.0e-6f &&
           std::abs(humerusLengthScale - 1.0f) < 1.0e-6f &&
           std::abs(forearmLengthScale - 1.0f) < 1.0e-6f &&
           std::abs(handLengthScale - 1.0f) < 1.0e-6f &&
           std::abs(femurLengthScale - 1.0f) < 1.0e-6f &&
           std::abs(tibiaLengthScale - 1.0f) < 1.0e-6f &&
           std::abs(footLengthScale - 1.0f) < 1.0e-6f &&
           std::abs(pelvicWidthScale - 1.0f) < 1.0e-6f &&
           std::abs(pelvicDepthScale - 1.0f) < 1.0e-6f &&
           std::abs(pelvicInletApScale - 1.0f) < 1.0e-6f &&
           std::abs(pelvicInletTransverseScale - 1.0f) < 1.0e-6f &&
           std::abs(sacrumWidthScale - 1.0f) < 1.0e-6f &&
           std::abs(sacrumLengthScale - 1.0f) < 1.0e-6f &&
           std::abs(ischialTuberositySpacingScale - 1.0f) < 1.0e-6f &&
           std::abs(acetabularSpacingScale - 1.0f) < 1.0e-6f &&
           std::abs(femoralHeadScale - 1.0f) < 1.0e-6f &&
           std::abs(cranialLengthScale - 1.0f) < 1.0e-6f &&
           std::abs(cranialWidthScale - 1.0f) < 1.0e-6f &&
           std::abs(cranialHeightScale - 1.0f) < 1.0e-6f &&
           std::abs(facialWidthScale - 1.0f) < 1.0e-6f &&
           std::abs(facialHeightScale - 1.0f) < 1.0e-6f &&
           std::abs(browRidgeScale - 1.0f) < 1.0e-6f &&
           std::abs(chinProjectionScale - 1.0f) < 1.0e-6f &&
           std::abs(brainLengthScale - 1.0f) < 1.0e-6f &&
           std::abs(brainWidthScale - 1.0f) < 1.0e-6f &&
           std::abs(brainHeightScale - 1.0f) < 1.0e-6f &&
           std::abs(brainVolumeScale - 1.13f) < 1.0e-6f &&
           std::abs(asymmetry) < 1.0e-6f;
}

bool SkeletalMorphology::sameAs(const SkeletalMorphology& o) const {
    auto eq = [](float a, float b) {
        return std::abs(a - b) < 1.0e-5f;
    };
    return preset == o.preset && eq(robusticity, o.robusticity) &&
           eq(shoulderBreadthScale, o.shoulderBreadthScale) &&
           eq(clavicleLengthScale, o.clavicleLengthScale) &&
           eq(thoracicWidthScale, o.thoracicWidthScale) &&
           eq(thoracicDepthScale, o.thoracicDepthScale) &&
           eq(ribcageLengthScale, o.ribcageLengthScale) &&
           eq(humerusLengthScale, o.humerusLengthScale) &&
           eq(forearmLengthScale, o.forearmLengthScale) &&
           eq(handLengthScale, o.handLengthScale) &&
           eq(femurLengthScale, o.femurLengthScale) &&
           eq(tibiaLengthScale, o.tibiaLengthScale) &&
           eq(footLengthScale, o.footLengthScale) &&
           eq(pelvicWidthScale, o.pelvicWidthScale) &&
           eq(pelvicDepthScale, o.pelvicDepthScale) &&
           eq(pelvicInletApScale, o.pelvicInletApScale) &&
           eq(pelvicInletTransverseScale, o.pelvicInletTransverseScale) &&
           eq(subpubicAngleDeg, o.subpubicAngleDeg) &&
           eq(iliacFlareDeg, o.iliacFlareDeg) &&
           eq(sacrumWidthScale, o.sacrumWidthScale) &&
           eq(sacrumLengthScale, o.sacrumLengthScale) &&
           eq(sacrumTiltDeg, o.sacrumTiltDeg) &&
           eq(ischialTuberositySpacingScale,
              o.ischialTuberositySpacingScale) &&
           eq(acetabularSpacingScale, o.acetabularSpacingScale) &&
           eq(acetabularAnteversionDeg, o.acetabularAnteversionDeg) &&
           eq(femoralNeckAngleDeg, o.femoralNeckAngleDeg) &&
           eq(femoralHeadScale, o.femoralHeadScale) &&
           eq(cranialLengthScale, o.cranialLengthScale) &&
           eq(cranialWidthScale, o.cranialWidthScale) &&
           eq(cranialHeightScale, o.cranialHeightScale) &&
           eq(facialWidthScale, o.facialWidthScale) &&
           eq(facialHeightScale, o.facialHeightScale) &&
           eq(foreheadSlopeDeg, o.foreheadSlopeDeg) &&
           eq(browRidgeScale, o.browRidgeScale) &&
           eq(chinProjectionScale, o.chinProjectionScale) &&
           eq(brainLengthScale, o.brainLengthScale) &&
           eq(brainWidthScale, o.brainWidthScale) &&
           eq(brainHeightScale, o.brainHeightScale) &&
           eq(brainVolumeScale, o.brainVolumeScale) &&
           eq(asymmetry, o.asymmetry) && eq(ageYears, o.ageYears) &&
           variationSeed == o.variationSeed;
}

glm::vec3 SkeletalMorphology::warpPoint(const glm::vec3& neutral,
                                        CharacterRegion region,
                                        CharacterBoneId bone,
                                        float statureMeters) const {
    if (isNeutral(statureMeters)) return neutral;
    const VerticalMap v = buildVerticalMap(*this, statureMeters);
    const float base = statureMeters / kNeutralHeight;
    const float limbGirth = std::pow(std::max(robusticity, 0.4f), 0.5f);
    const float asym = asymmetry;
    float x = neutral.x;
    float y = neutral.y;
    float z = neutral.z;
    const float sideSign = regionIsLeft(region) ? 1.0f : -1.0f;

    // Vertical placement.
    if (isArmRegion(region)) {
        const float shoulderY = mapVertical(v, kShoulderY, false);
        const float elbowY =
            shoulderY - (kShoulderY - kElbowY) * base * humerusLengthScale;
        y = elbowY + (neutral.y - kElbowY) * base * humerusLengthScale;
        (void)shoulderY;
    } else if (isForearmRegion(region)) {
        const float shoulderY = mapVertical(v, kShoulderY, false);
        const float elbowY =
            shoulderY - (kShoulderY - kElbowY) * base * humerusLengthScale;
        y = elbowY + (neutral.y - kElbowY) * base * forearmLengthScale;
    } else if (isHandRegion(region)) {
        const float shoulderY = mapVertical(v, kShoulderY, false);
        const float elbowY =
            shoulderY - (kShoulderY - kElbowY) * base * humerusLengthScale;
        const float wristY =
            elbowY - (kElbowY - kWristY) * base * forearmLengthScale;
        y = wristY + (neutral.y - kWristY) * base * handLengthScale;
    } else if (isFacialRegion(region) &&
               std::abs(facialHeightScale - 1.0f) > 1.0e-6f) {
        const float mapped = mapVertical(v, neutral.y, false);
        const float pivot = mapVertical(v, kHeadY, false);
        y = pivot + (mapped - pivot) * facialHeightScale;
    } else {
        y = mapVertical(v, neutral.y, region == CharacterRegion::Head);
    }

    // Horizontal placement.
    if (region == CharacterRegion::Head ||
        region == CharacterRegion::LeftEye ||
        region == CharacterRegion::RightEye ||
        region == CharacterRegion::LeftEar ||
        region == CharacterRegion::RightEar) {
        x = neutral.x * base * cranialWidthScale;
        z = neutral.z * base * cranialLengthScale;
    } else if (isFacialRegion(region)) {
        x = neutral.x * base * facialWidthScale;
        z = neutral.z * base * cranialLengthScale;
    } else if (region == CharacterRegion::Neck) {
        const float s = std::sqrt(std::max(0.25f,
            shoulderBreadthScale * thoracicWidthScale));
        x = neutral.x * base * s;
        z = neutral.z * base * std::sqrt(std::max(0.25f,
            thoracicDepthScale * 1.0f));
    } else if (region == CharacterRegion::Thorax) {
        const bool shoulderGirdle =
            bone == CharacterBoneId::LeftClavicle ||
            bone == CharacterBoneId::RightClavicle ||
            bone == CharacterBoneId::LeftScapula ||
            bone == CharacterBoneId::RightScapula;
        const float sx = shoulderGirdle ? shoulderBreadthScale
                                        : thoracicWidthScale;
        x = neutral.x * base * sx;
        z = neutral.z * base * thoracicDepthScale;
    } else if (region == CharacterRegion::Abdomen) {
        const float sx = 0.5f * (thoracicWidthScale + pelvicWidthScale);
        const float sz = 0.5f * (thoracicDepthScale + pelvicDepthScale);
        x = neutral.x * base * sx;
        z = neutral.z * base * sz;
    } else if (region == CharacterRegion::Pelvis) {
        x = neutral.x * base * pelvicWidthScale;
        z = neutral.z * base * pelvicDepthScale;
    } else if (isArmRegion(region) || isForearmRegion(region) ||
               isHandRegion(region)) {
        const float centerX = sideSign * kShoulderX;
        const float targetCenterX =
            sideSign * kShoulderX * base * shoulderBreadthScale;
        const float localScale = base * limbGirth *
            (1.0f + sideSign * asym * 0.015f);
        x = targetCenterX + (neutral.x - centerX) * localScale;
        z = neutral.z * base * limbGirth;
    } else if (isLegRegion(region) || isLowerLegRegion(region) ||
               isFootRegion(region)) {
        const float centerX = sideSign * kHipX;
        const float targetCenterX =
            sideSign * kHipX * base * pelvicWidthScale *
            acetabularSpacingScale;
        const float localScale = base * limbGirth *
            (1.0f + sideSign * asym * 0.015f);
        x = targetCenterX + (neutral.x - centerX) * localScale;
        z = isFootRegion(region)
            ? neutral.z * base * footLengthScale
            : neutral.z * base * limbGirth;
        (void)kFootCenterX;
    } else {
        x = neutral.x * base;
        z = neutral.z * base;
    }
    // Small individual asymmetry shift for paired structures.
    if (asym != 0.0f && (isArmRegion(region) || isForearmRegion(region) ||
                         isHandRegion(region) || isLegRegion(region) ||
                         isLowerLegRegion(region) || isFootRegion(region))) {
        y += sideSign * asym * 0.0015f;
    }
    return glm::vec3(x, y, z);
}

glm::vec3 SkeletalMorphology::warpPointForBone(CharacterBoneId bone,
                                               const glm::vec3& neutral,
                                               float statureMeters) const {
    if (bone == CharacterBoneId::Root) return neutral;
    return warpPoint(neutral, characterRegionForBone(bone), bone,
                     statureMeters);
}

glm::vec3 SkeletalMorphology::warpScaleAt(const glm::vec3& neutral,
                                          CharacterRegion region,
                                          CharacterBoneId bone,
                                          float statureMeters) const {
    if (isNeutral(statureMeters)) return glm::vec3(1.0f);
    const float eps = 0.01f;
    const glm::vec3 px = warpPoint(neutral + glm::vec3(eps, 0.0f, 0.0f),
                                   region, bone, statureMeters) -
                         warpPoint(neutral - glm::vec3(eps, 0.0f, 0.0f),
                                   region, bone, statureMeters);
    const glm::vec3 py = warpPoint(neutral + glm::vec3(0.0f, eps, 0.0f),
                                   region, bone, statureMeters) -
                         warpPoint(neutral - glm::vec3(0.0f, eps, 0.0f),
                                   region, bone, statureMeters);
    const glm::vec3 pz = warpPoint(neutral + glm::vec3(0.0f, 0.0f, eps),
                                   region, bone, statureMeters) -
                         warpPoint(neutral - glm::vec3(0.0f, 0.0f, eps),
                                   region, bone, statureMeters);
    return glm::vec3(glm::length(px), glm::length(py), glm::length(pz)) /
           (2.0f * eps);
}

glm::vec3 SkeletalMorphology::externalHeadDimensionsM(
    float statureMeters) const {
    const float s = statureMeters / kNeutralHeight;
    return glm::vec3(kExternalHeadWidth * s * cranialWidthScale,
                     kExternalHeadHeight * s * cranialHeightScale *
                         facialHeightScale,
                     kExternalHeadLength * s * cranialLengthScale);
}

glm::vec3 SkeletalMorphology::neurocraniumDimensionsM(
    float statureMeters) const {
    const float s = statureMeters / kNeutralHeight;
    return glm::vec3(kNeuroWidth * s * cranialWidthScale,
                     kNeuroHeight * s * cranialHeightScale,
                     kNeuroLength * s * cranialLengthScale);
}

glm::vec3 SkeletalMorphology::brainDimensionsM(float statureMeters) const {
    const float s = statureMeters / kNeutralHeight;
    return glm::vec3(kBrainWidth * s * brainWidthScale,
                     kBrainHeight * s * brainHeightScale,
                     kBrainLength * s * brainLengthScale);
}

glm::vec3 SkeletalMorphology::cranialCavityDimensionsM(
    float statureMeters) const {
    const float s = statureMeters / kNeutralHeight;
    const glm::vec3 brain = brainDimensionsM(statureMeters);
    return glm::vec3(brain.x + 0.006f * s, brain.y + 0.008f * s,
                     brain.z + 0.008f * s);
}

float SkeletalMorphology::brainVolumeLitres(float statureMeters) const {
    const glm::vec3 b = brainDimensionsM(statureMeters);
    const float volumeM3 = (3.14159265358979323846f / 6.0f) *
                           b.x * b.y * b.z;
    return volumeM3 * 1000.0f * brainVolumeScale;
}

float SkeletalMorphology::shoulderJointWidthM(float statureMeters) const {
    return kShoulderJointWidth * (statureMeters / kNeutralHeight) *
           shoulderBreadthScale;
}
float SkeletalMorphology::thoracicWidthM(float statureMeters) const {
    return kThoracicWidth * (statureMeters / kNeutralHeight) *
           thoracicWidthScale;
}
float SkeletalMorphology::thoracicDepthM(float statureMeters) const {
    return kThoracicDepth * (statureMeters / kNeutralHeight) *
           thoracicDepthScale;
}
float SkeletalMorphology::ribcageLengthM(float statureMeters) const {
    return kRibcageLength * (statureMeters / kNeutralHeight) *
           ribcageLengthScale;
}
float SkeletalMorphology::pelvicInletApM(float statureMeters) const {
    return kPelvicInletAp * (statureMeters / kNeutralHeight) *
           pelvicInletApScale * pelvicDepthScale;
}
float SkeletalMorphology::pelvicInletTransverseM(float statureMeters) const {
    return kPelvicInletTransverse * (statureMeters / kNeutralHeight) *
           pelvicInletTransverseScale * pelvicWidthScale;
}
float SkeletalMorphology::pelvicOutletApM(float statureMeters) const {
    return kPelvicOutletAp * (statureMeters / kNeutralHeight) *
           pelvicInletApScale * pelvicDepthScale;
}
float SkeletalMorphology::pelvicOutletTransverseM(float statureMeters) const {
    return kPelvicOutletTransverse * (statureMeters / kNeutralHeight) *
           ischialTuberositySpacingScale * pelvicWidthScale;
}
float SkeletalMorphology::sacrumWidthM(float statureMeters) const {
    return kSacrumWidth * (statureMeters / kNeutralHeight) *
           sacrumWidthScale;
}
float SkeletalMorphology::sacrumLengthM(float statureMeters) const {
    return kSacrumLength * (statureMeters / kNeutralHeight) *
           sacrumLengthScale;
}
float SkeletalMorphology::ischialTuberositySpacingM(float statureMeters) const {
    return kIschialSpacing * (statureMeters / kNeutralHeight) *
           ischialTuberositySpacingScale;
}
float SkeletalMorphology::acetabularSpacingM(float statureMeters) const {
    return kAcetabularSpacing * (statureMeters / kNeutralHeight) *
           acetabularSpacingScale * pelvicWidthScale;
}
float SkeletalMorphology::femoralHeadDiameterM(float statureMeters) const {
    return kFemoralHead * (statureMeters / kNeutralHeight) *
           femoralHeadScale;
}
float SkeletalMorphology::humerusLengthM(float statureMeters) const {
    return kHumerusLength * (statureMeters / kNeutralHeight) *
           humerusLengthScale;
}
float SkeletalMorphology::forearmLengthM(float statureMeters) const {
    return kForearmLength * (statureMeters / kNeutralHeight) *
           forearmLengthScale;
}
float SkeletalMorphology::femurLengthM(float statureMeters) const {
    return kFemurLength * (statureMeters / kNeutralHeight) *
           femurLengthScale;
}
float SkeletalMorphology::tibiaLengthM(float statureMeters) const {
    return kTibiaLength * (statureMeters / kNeutralHeight) *
           tibiaLengthScale;
}
float SkeletalMorphology::handLengthM(float statureMeters) const {
    return kHandLength * (statureMeters / kNeutralHeight) * handLengthScale;
}
float SkeletalMorphology::footLengthM(float statureMeters) const {
    return kFootLength * (statureMeters / kNeutralHeight) * footLengthScale;
}
