#include "src/core/character/FatDistribution.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace {

float clamp01(float v) {
    if (!std::isfinite(v)) return 0.0f;
    return std::clamp(v, 0.0f, 1.0f);
}

float sideFactor(CharacterRegion region) {
    switch (region) {
        case CharacterRegion::LeftUpperArm:
        case CharacterRegion::LeftForearm:
        case CharacterRegion::LeftHand:
        case CharacterRegion::LeftThigh:
        case CharacterRegion::LeftLowerLeg:
        case CharacterRegion::LeftFoot:
        case CharacterRegion::LeftFootToes:
        case CharacterRegion::LeftThumb:
        case CharacterRegion::LeftIndexFinger:
        case CharacterRegion::LeftMiddleFinger:
        case CharacterRegion::LeftRingFinger:
        case CharacterRegion::LeftLittleFinger:
        case CharacterRegion::LeftEar:
        case CharacterRegion::LeftEye:
            return 1.0f;
        case CharacterRegion::RightUpperArm:
        case CharacterRegion::RightForearm:
        case CharacterRegion::RightHand:
        case CharacterRegion::RightThigh:
        case CharacterRegion::RightLowerLeg:
        case CharacterRegion::RightFoot:
        case CharacterRegion::RightFootToes:
        case CharacterRegion::RightThumb:
        case CharacterRegion::RightIndexFinger:
        case CharacterRegion::RightMiddleFinger:
        case CharacterRegion::RightRingFinger:
        case CharacterRegion::RightLittleFinger:
        case CharacterRegion::RightEar:
        case CharacterRegion::RightEye:
            return -1.0f;
        default:
            return 0.0f;
    }
}

}  // namespace

void FatDistribution::sanitize() {
    overallBodyFat = clamp01(overallBodyFat);
    subcutaneous = clamp01(subcutaneous);
    visceral = clamp01(visceral);
    facialBuccal = clamp01(facialBuccal);
    facialMalar = clamp01(facialMalar);
    neck = clamp01(neck);
    chest = clamp01(chest);
    back = clamp01(back);
    abdominal = clamp01(abdominal);
    flank = clamp01(flank);
    hip = clamp01(hip);
    gluteal = clamp01(gluteal);
    thigh = clamp01(thigh);
    arm = clamp01(arm);
    calf = clamp01(calf);
    aroundJoints = clamp01(aroundJoints);
    if (!std::isfinite(asymmetry)) asymmetry = 0.0f;
    asymmetry = std::clamp(asymmetry, -1.0f, 1.0f);
    deepSubcutaneous = clamp01(deepSubcutaneous);
    superficialFraction = clamp01(superficialFraction);
    septaDensity = clamp01(septaDensity);
}

bool FatDistribution::valid() const {
    auto ok01 = [](float v) {
        return std::isfinite(v) && v >= 0.0f && v <= 1.0f;
    };
    return ok01(overallBodyFat) && ok01(subcutaneous) && ok01(visceral) &&
           ok01(facialBuccal) && ok01(facialMalar) && ok01(neck) &&
           ok01(chest) && ok01(back) && ok01(abdominal) && ok01(flank) &&
           ok01(hip) && ok01(gluteal) && ok01(thigh) && ok01(arm) &&
           ok01(calf) && ok01(aroundJoints) &&
           std::isfinite(asymmetry) && asymmetry >= -1.0f && asymmetry <= 1.0f &&
           ok01(deepSubcutaneous) && ok01(superficialFraction) &&
           ok01(septaDensity);
}

void FatDistribution::applyPreset(BodyTypePreset preset) {
    auto set = [&](float overall, float sub, float visc, float face,
                   float neckV, float chestV, float backV, float abdo,
                   float flankV, float hipV, float glute, float thighV,
                   float armV, float calfV, float joint) {
        overallBodyFat = overall;
        subcutaneous = sub;
        visceral = visc;
        facialBuccal = face;
        facialMalar = face * 0.9f;
        neck = neckV;
        chest = chestV;
        back = backV;
        abdominal = abdo;
        flank = flankV;
        hip = hipV;
        gluteal = glute;
        thigh = thighV;
        arm = armV;
        calf = calfV;
        aroundJoints = joint;
        asymmetry = 0.0f;
        sanitize();
        deepSubcutaneous = clamp01(0.22f + 0.75f * overall);
        superficialFraction = clamp01(0.74f - 0.22f * overall);
        septaDensity = clamp01(0.32f + 0.75f * overall);
    };
    switch (preset) {
        case BodyTypePreset::VeryLean:
            set(0.06f, 0.38f, 0.08f, 0.10f, 0.08f, 0.10f, 0.08f, 0.12f,
                0.08f, 0.10f, 0.14f, 0.12f, 0.10f, 0.08f, 0.04f);
            break;
        case BodyTypePreset::Athletic:
            set(0.12f, 0.72f, 0.14f, 0.16f, 0.18f, 0.24f, 0.22f, 0.20f,
                0.16f, 0.20f, 0.26f, 0.22f, 0.18f, 0.16f, 0.08f);
            break;
        case BodyTypePreset::Muscular:
            set(0.10f, 0.58f, 0.16f, 0.16f, 0.20f, 0.26f, 0.24f, 0.20f,
                0.16f, 0.20f, 0.26f, 0.22f, 0.18f, 0.16f, 0.08f);
            break;
        case BodyTypePreset::Average:
            set(0.16f, 1.0f, 0.25f, 0.30f, 0.28f, 0.30f, 0.28f, 0.40f,
                0.30f, 0.30f, 0.38f, 0.30f, 0.24f, 0.24f, 0.12f);
            break;
        case BodyTypePreset::Overweight:
            set(0.33f, 1.0f, 0.48f, 0.46f, 0.48f, 0.44f, 0.42f, 0.62f,
                0.56f, 0.50f, 0.56f, 0.46f, 0.36f, 0.30f, 0.16f);
            break;
        case BodyTypePreset::Obese:
            set(0.56f, 1.0f, 0.75f, 0.74f, 0.72f, 0.68f, 0.68f, 0.92f,
                0.86f, 0.80f, 0.86f, 0.76f, 0.62f, 0.50f, 0.26f);
            break;
        case BodyTypePreset::NaturallyBroad:
            set(0.18f, 1.0f, 0.25f, 0.28f, 0.30f, 0.38f, 0.38f, 0.38f,
                0.30f, 0.30f, 0.34f, 0.28f, 0.24f, 0.22f, 0.11f);
            break;
        case BodyTypePreset::NaturallyNarrow:
            set(0.14f, 0.85f, 0.20f, 0.26f, 0.22f, 0.22f, 0.22f, 0.30f,
                0.24f, 0.26f, 0.30f, 0.26f, 0.20f, 0.20f, 0.10f);
            break;
        case BodyTypePreset::Count:
            break;
    }
}

float FatDistribution::regionFactor(CharacterRegion region) const {
    switch (region) {
        case CharacterRegion::Head:
            return 0.30f * facialMalar + 0.20f * facialBuccal;
        case CharacterRegion::Face:
        case CharacterRegion::LeftEye:
        case CharacterRegion::RightEye:
            return 0.55f * facialBuccal + 0.35f * facialMalar;
        case CharacterRegion::Nose:
        case CharacterRegion::Mouth:
            return 0.25f * facialBuccal;
        case CharacterRegion::LeftEar:
        case CharacterRegion::RightEar:
            return 0.10f * facialMalar;
        case CharacterRegion::Neck:
            return neck;
        case CharacterRegion::Thorax:
            return 0.60f * chest + 0.40f * back;
        case CharacterRegion::Abdomen:
            return 0.65f * abdominal + 0.35f * flank;
        case CharacterRegion::Pelvis:
            return 0.50f * hip + 0.50f * gluteal;
        case CharacterRegion::LeftUpperArm:
        case CharacterRegion::RightUpperArm:
            return arm;
        case CharacterRegion::LeftForearm:
        case CharacterRegion::RightForearm:
            return arm * 0.72f + aroundJoints * 0.12f;
        case CharacterRegion::LeftHand:
        case CharacterRegion::RightHand:
        case CharacterRegion::LeftThumb:
        case CharacterRegion::LeftIndexFinger:
        case CharacterRegion::LeftMiddleFinger:
        case CharacterRegion::LeftRingFinger:
        case CharacterRegion::LeftLittleFinger:
        case CharacterRegion::RightThumb:
        case CharacterRegion::RightIndexFinger:
        case CharacterRegion::RightMiddleFinger:
        case CharacterRegion::RightRingFinger:
        case CharacterRegion::RightLittleFinger:
            return arm * 0.30f;
        case CharacterRegion::LeftThigh:
        case CharacterRegion::RightThigh:
            return thigh;
        case CharacterRegion::LeftLowerLeg:
        case CharacterRegion::RightLowerLeg:
            return calf;
        case CharacterRegion::LeftFoot:
        case CharacterRegion::RightFoot:
            return calf * 0.25f + aroundJoints * 0.35f;
        case CharacterRegion::LeftFootToes:
        case CharacterRegion::RightFootToes:
            return aroundJoints * 0.12f;
        case CharacterRegion::Count:
            break;
    }
    return 0.25f;
}

float FatDistribution::regionThickness(CharacterRegion region) const {
    const float factor = clamp01(regionFactor(region));
    const float combined = clamp01(overallBodyFat) * clamp01(subcutaneous);
    // Region-specific anatomical baseline (metres) captures the thin facial
    // layer versus thicker abdominal/gluteal/thigh depots on top of the
    // user-controlled regional fat factors.
    const auto baseline = [](CharacterRegion r) -> float {
        switch (r) {
            case CharacterRegion::Head: return 0.0006f;
            case CharacterRegion::Face:
            case CharacterRegion::LeftEye:
            case CharacterRegion::RightEye: return 0.0004f;
            case CharacterRegion::Nose:
            case CharacterRegion::Mouth: return 0.0007f;
            case CharacterRegion::LeftEar:
            case CharacterRegion::RightEar: return 0.0004f;
            case CharacterRegion::Neck: return 0.0019f;
            case CharacterRegion::Thorax: return 0.0030f;
            case CharacterRegion::Abdomen: return 0.0049f;
            case CharacterRegion::Pelvis: return 0.0028f;
            case CharacterRegion::LeftUpperArm:
            case CharacterRegion::RightUpperArm: return 0.0003f;
            case CharacterRegion::LeftForearm:
            case CharacterRegion::RightForearm: return 0.0f;
            case CharacterRegion::LeftHand:
            case CharacterRegion::RightHand:
            case CharacterRegion::LeftThumb:
            case CharacterRegion::LeftIndexFinger:
            case CharacterRegion::LeftMiddleFinger:
            case CharacterRegion::LeftRingFinger:
            case CharacterRegion::LeftLittleFinger:
            case CharacterRegion::RightThumb:
            case CharacterRegion::RightIndexFinger:
            case CharacterRegion::RightMiddleFinger:
            case CharacterRegion::RightRingFinger:
            case CharacterRegion::RightLittleFinger: return 0.0f;
            case CharacterRegion::LeftThigh:
            case CharacterRegion::RightThigh: return 0.0f;
            case CharacterRegion::LeftLowerLeg:
            case CharacterRegion::RightLowerLeg: return 0.0026f;
            case CharacterRegion::LeftFoot:
            case CharacterRegion::RightFoot: return 0.0010f;
            case CharacterRegion::LeftFootToes:
            case CharacterRegion::RightFootToes: return 0.0004f;
            case CharacterRegion::Count: break;
        }
        return 0.0015f;
    };
    return 0.0015f + baseline(region) + 0.0030f * factor +
           0.060f * combined * factor;
}

float FatDistribution::superficialThickness(CharacterRegion region,
                                             bool left) const {
    return sideThickness(region, left) *
           (0.55f + 0.45f * clamp01(superficialFraction));
}

float FatDistribution::deepThickness(CharacterRegion region, bool left) const {
    return sideThickness(region, left) * clamp01(deepSubcutaneous) *
           (0.45f + 0.65f * (1.0f - clamp01(superficialFraction)));
}

float FatDistribution::septaDensityFor(CharacterRegion region) const {
    return clamp01(septaDensity) *
           (0.55f + 0.45f * clamp01(regionFactor(region)));
}

float FatDistribution::sideThickness(CharacterRegion region, bool left) const {
    const float base = regionThickness(region);
    const float side = sideFactor(region);
    if (side == 0.0f) return base;
    const float sign = (left ? 1.0f : -1.0f) * side;
    return std::max(0.0f, base * (1.0f + 0.35f * asymmetry * sign));
}

float FatDistribution::jointPadThickness() const {
    return 0.0010f + 0.014f * clamp01(overallBodyFat) *
                          clamp01(subcutaneous) * clamp01(aroundJoints);
}

float FatDistribution::silhouetteOffset(CharacterRegion region,
                                        bool left) const {
    float offset = sideThickness(region, left);
    switch (region) {
        case CharacterRegion::LeftForearm:
        case CharacterRegion::RightForearm:
        case CharacterRegion::LeftThigh:
        case CharacterRegion::RightThigh:
            offset += jointPadThickness() * 0.35f;
            break;
        default:
            break;
    }
    return offset;
}

float FatDistribution::visceralExpansion() const {
    const float combined = clamp01(overallBodyFat) * clamp01(subcutaneous) *
                           clamp01(visceral);
    return 0.004f + 0.085f * combined;
}

const char* FatDistribution::fieldDisplayName(const char* fieldKey) {
    if (!fieldKey) return "";
    if (std::strcmp(fieldKey, "overall") == 0) return "Overall Body Fat";
    if (std::strcmp(fieldKey, "subcutaneous") == 0) return "Subcutaneous";
    if (std::strcmp(fieldKey, "visceral") == 0) return "Visceral";
    if (std::strcmp(fieldKey, "facialBuccal") == 0) return "Facial Buccal";
    if (std::strcmp(fieldKey, "facialMalar") == 0) return "Facial Malar";
    if (std::strcmp(fieldKey, "neck") == 0) return "Neck";
    if (std::strcmp(fieldKey, "chest") == 0) return "Chest";
    if (std::strcmp(fieldKey, "back") == 0) return "Back";
    if (std::strcmp(fieldKey, "abdominal") == 0) return "Abdominal";
    if (std::strcmp(fieldKey, "flank") == 0) return "Flank";
    if (std::strcmp(fieldKey, "hip") == 0) return "Hip";
    if (std::strcmp(fieldKey, "gluteal") == 0) return "Gluteal";
    if (std::strcmp(fieldKey, "thigh") == 0) return "Thigh";
    if (std::strcmp(fieldKey, "arm") == 0) return "Arm";
    if (std::strcmp(fieldKey, "calf") == 0) return "Calf";
    if (std::strcmp(fieldKey, "aroundJoints") == 0) return "Around Joints";
    if (std::strcmp(fieldKey, "asymmetry") == 0) return "Fat Asymmetry";
    return fieldKey;
}
