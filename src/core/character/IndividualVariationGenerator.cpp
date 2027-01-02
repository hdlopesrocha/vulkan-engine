#include "src/core/character/IndividualVariationGenerator.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

#include "src/core/character/CharacterAnatomySchema.hpp"
#include "src/core/character/CharacterSkeleton.hpp"
#include "src/core/character/DeterministicPrng.hpp"
#include "src/core/character/FacialParameters.hpp"
#include "src/core/character/FatDistribution.hpp"
#include "src/core/character/SkinParameters.hpp"

namespace {

bool fail(std::string* error, const std::string& message) {
    if (error) *error = message;
    return false;
}

constexpr double kReferenceStature = 1.75;
// Mapping anchors/gains documented in the Task 03 report. Anchors are either
// the calibrated neutral 1.75 m model dimension (metres) or, where the ANSUR
// surface protocol measures a longer envelope than the model joint-centre
// dimension, the ANSUR II male working-database mean scaled proportionally to
// 1.75 m stature. Gains compress measured ratio deviations into the bounded
// SkeletalMorphology modifier range without clamping individual values.
constexpr double kAnchorShoulder = 0.3864;
constexpr double kGainShoulder = 0.60;
constexpr double kAnchorThoracicWidth = 0.300;
constexpr double kGainThoracicWidth = 0.50;
constexpr double kAnchorChestDepth = 0.2529;
constexpr double kGainThoracicDepth = 0.28;
constexpr double kAnchorRibcage = 0.3204;
constexpr double kGainRibcage = 0.38;
constexpr double kAnchorHumerus = 0.3624;
constexpr double kGainHumerus = 0.94;
constexpr double kAnchorForearm = 0.255;
constexpr double kGainForearm = 0.50;
constexpr double kAnchorHand = 0.185;
constexpr double kGainHand = 0.42;
constexpr double kAnchorFemur = 0.4241;
constexpr double kGainFemur = 0.44;
constexpr double kAnchorTibia = 0.4712;
constexpr double kGainTibia = 0.80;
constexpr double kAnchorFoot = 0.260;
constexpr double kGainFoot = 0.55;
constexpr double kAnchorCranialWidth = 0.155;
constexpr double kGainCranialWidth = 0.44;
constexpr double kAnchorCranialLength = 0.190;
constexpr double kGainCranialLength = 0.42;
constexpr double kAnchorFacialWidth = 0.1421;
constexpr double kGainFacialWidth = 0.48;
constexpr double kAnchorFacialHeight = 0.1222;
constexpr double kGainFacialHeight = 0.38;
constexpr double kAnchorPelvicWidth = 0.2745;
constexpr double kGainPelvicWidth = 0.36;

uint32_t deriveVariationSeed(uint64_t seed, uint64_t salt) {
    const uint64_t mixed = DeterministicPrng::mixSeed(seed, salt);
    uint32_t value = static_cast<uint32_t>(mixed & 0xffffffffull);
    return value == 0u ? 1u : value;
}

void seedProfileVariation(CharacterAnatomyProfile& profile, uint64_t seed) {
    profile.skeletal.variationSeed = deriveVariationSeed(seed, 0x534b454cull);
    profile.dental.variationSeed = deriveVariationSeed(seed, 0x44454e54ull);
    // Hair variation has its own independent substream/seed. It is derived
    // only from the request seed and a dedicated salt, never from skeletal,
    // skin, facial or reference-dataset trait values (no fabricated hair
    // population statistics exist in the repository).
    profile.hair.seed =
        DeterministicPrng::mixSeed(seed, 0x484149523035ull);
}

double smoothAdiposityFromBmi(double bmi) {
    const double logistic = 1.0 / (1.0 + std::exp(-(bmi - 27.0) / 8.0));
    return 0.04 + 0.66 * logistic;
}

float clamp01(double value) {
    if (!std::isfinite(value)) return 0.0f;
    return static_cast<float>(std::clamp(value, 0.0, 1.0));
}

float clampRange(double value, double lo, double hi) {
    if (!std::isfinite(value)) return static_cast<float>(lo);
    return static_cast<float>(std::clamp(value, lo, hi));
}

void applyFatFromBmi(FatDistribution& fat, double bmi) {
    const double adiposity = smoothAdiposityFromBmi(bmi);
    FatDistribution base;
    base.applyPreset(BodyTypePreset::Average);
    const double factor =
        std::clamp(0.5 + 0.5 * (adiposity / 0.16), 0.4, 2.2);
    fat = base;
    fat.overallBodyFat = clamp01(adiposity);
    fat.facialBuccal = clamp01(base.facialBuccal * factor);
    fat.facialMalar = clamp01(base.facialMalar * factor);
    fat.neck = clamp01(base.neck * factor);
    fat.chest = clamp01(base.chest * factor);
    fat.back = clamp01(base.back * factor);
    fat.abdominal = clamp01(base.abdominal * factor);
    fat.flank = clamp01(base.flank * factor);
    fat.hip = clamp01(base.hip * factor);
    fat.gluteal = clamp01(base.gluteal * factor);
    fat.thigh = clamp01(base.thigh * factor);
    fat.arm = clamp01(base.arm * factor);
    fat.calf = clamp01(base.calf * factor);
    fat.aroundJoints = clamp01(base.aroundJoints * factor);
    fat.subcutaneous = 1.0f;
    fat.visceral = clampRange(0.08 + 1.5 * std::max(adiposity - 0.14, 0.0),
                              0.05, 0.90);
    fat.asymmetry = 0.0f;
    fat.deepSubcutaneous = clamp01(0.22 + 0.75 * adiposity);
    fat.superficialFraction = clamp01(0.74 - 0.22 * adiposity);
    fat.septaDensity = clamp01(0.32 + 0.75 * adiposity);
}

struct SkeletalFieldEntry {
    const char* key;
    float SkeletalMorphology::* member;
};
constexpr SkeletalFieldEntry kSkeletalOverrides[] = {
    {"skeletal.robusticity", &SkeletalMorphology::robusticity},
    {"skeletal.shoulderBreadthScale",
     &SkeletalMorphology::shoulderBreadthScale},
    {"skeletal.clavicleLengthScale", &SkeletalMorphology::clavicleLengthScale},
    {"skeletal.thoracicWidthScale", &SkeletalMorphology::thoracicWidthScale},
    {"skeletal.thoracicDepthScale", &SkeletalMorphology::thoracicDepthScale},
    {"skeletal.ribcageLengthScale", &SkeletalMorphology::ribcageLengthScale},
    {"skeletal.humerusLengthScale", &SkeletalMorphology::humerusLengthScale},
    {"skeletal.forearmLengthScale", &SkeletalMorphology::forearmLengthScale},
    {"skeletal.handLengthScale", &SkeletalMorphology::handLengthScale},
    {"skeletal.femurLengthScale", &SkeletalMorphology::femurLengthScale},
    {"skeletal.tibiaLengthScale", &SkeletalMorphology::tibiaLengthScale},
    {"skeletal.footLengthScale", &SkeletalMorphology::footLengthScale},
    {"skeletal.pelvicWidthScale", &SkeletalMorphology::pelvicWidthScale},
    {"skeletal.pelvicDepthScale", &SkeletalMorphology::pelvicDepthScale},
    {"skeletal.pelvicInletApScale", &SkeletalMorphology::pelvicInletApScale},
    {"skeletal.pelvicInletTransverseScale",
     &SkeletalMorphology::pelvicInletTransverseScale},
    {"skeletal.subpubicAngleDeg", &SkeletalMorphology::subpubicAngleDeg},
    {"skeletal.iliacFlareDeg", &SkeletalMorphology::iliacFlareDeg},
    {"skeletal.sacrumWidthScale", &SkeletalMorphology::sacrumWidthScale},
    {"skeletal.sacrumLengthScale", &SkeletalMorphology::sacrumLengthScale},
    {"skeletal.sacrumTiltDeg", &SkeletalMorphology::sacrumTiltDeg},
    {"skeletal.ischialTuberositySpacingScale",
     &SkeletalMorphology::ischialTuberositySpacingScale},
    {"skeletal.acetabularSpacingScale",
     &SkeletalMorphology::acetabularSpacingScale},
    {"skeletal.acetabularAnteversionDeg",
     &SkeletalMorphology::acetabularAnteversionDeg},
    {"skeletal.femoralNeckAngleDeg",
     &SkeletalMorphology::femoralNeckAngleDeg},
    {"skeletal.femoralHeadScale", &SkeletalMorphology::femoralHeadScale},
    {"skeletal.cranialLengthScale", &SkeletalMorphology::cranialLengthScale},
    {"skeletal.cranialWidthScale", &SkeletalMorphology::cranialWidthScale},
    {"skeletal.cranialHeightScale", &SkeletalMorphology::cranialHeightScale},
    {"skeletal.facialWidthScale", &SkeletalMorphology::facialWidthScale},
    {"skeletal.facialHeightScale", &SkeletalMorphology::facialHeightScale},
    {"skeletal.foreheadSlopeDeg", &SkeletalMorphology::foreheadSlopeDeg},
    {"skeletal.browRidgeScale", &SkeletalMorphology::browRidgeScale},
    {"skeletal.chinProjectionScale", &SkeletalMorphology::chinProjectionScale},
    {"skeletal.brainLengthScale", &SkeletalMorphology::brainLengthScale},
    {"skeletal.brainWidthScale", &SkeletalMorphology::brainWidthScale},
    {"skeletal.brainHeightScale", &SkeletalMorphology::brainHeightScale},
    {"skeletal.brainVolumeScale", &SkeletalMorphology::brainVolumeScale},
    {"skeletal.asymmetry", &SkeletalMorphology::asymmetry},
    {"skeletal.ageYears", &SkeletalMorphology::ageYears},
};

struct ProportionFieldEntry {
    const char* key;
    float BodyProportions::* member;
};
constexpr ProportionFieldEntry kProportionOverrides[] = {
    {"proportions.height", &BodyProportions::height},
    {"proportions.shoulderWidth", &BodyProportions::shoulderWidth},
    {"proportions.chestWidth", &BodyProportions::chestWidth},
    {"proportions.chestDepth", &BodyProportions::chestDepth},
    {"proportions.waistWidth", &BodyProportions::waistWidth},
    {"proportions.waistDepth", &BodyProportions::waistDepth},
    {"proportions.hipWidth", &BodyProportions::hipWidth},
    {"proportions.hipDepth", &BodyProportions::hipDepth},
    {"proportions.armLengthScale", &BodyProportions::armLengthScale},
    {"proportions.legLengthScale", &BodyProportions::legLengthScale},
    {"proportions.upperArmScale", &BodyProportions::upperArmScale},
    {"proportions.forearmScale", &BodyProportions::forearmScale},
    {"proportions.thighScale", &BodyProportions::thighScale},
    {"proportions.calfScale", &BodyProportions::calfScale},
    {"proportions.muscleVolumeScale", &BodyProportions::muscleVolumeScale},
    {"proportions.shoulderHeightAsymmetry",
     &BodyProportions::shoulderHeightAsymmetry},
    {"proportions.armLengthAsymmetry", &BodyProportions::armLengthAsymmetry},
    {"proportions.legLengthAsymmetry", &BodyProportions::legLengthAsymmetry},
    {"proportions.muscleVolumeAsymmetry",
     &BodyProportions::muscleVolumeAsymmetry},
    {"proportions.facialAsymmetry", &BodyProportions::facialAsymmetry},
    {"proportions.naturalAsymmetry", &BodyProportions::naturalAsymmetry},
};

struct FatFieldEntry {
    const char* key;
    float FatDistribution::* member;
};
constexpr FatFieldEntry kFatOverrides[] = {
    {"fat.overallBodyFat", &FatDistribution::overallBodyFat},
    {"fat.subcutaneous", &FatDistribution::subcutaneous},
    {"fat.visceral", &FatDistribution::visceral},
    {"fat.facialBuccal", &FatDistribution::facialBuccal},
    {"fat.facialMalar", &FatDistribution::facialMalar},
    {"fat.neck", &FatDistribution::neck},
    {"fat.chest", &FatDistribution::chest},
    {"fat.back", &FatDistribution::back},
    {"fat.abdominal", &FatDistribution::abdominal},
    {"fat.flank", &FatDistribution::flank},
    {"fat.hip", &FatDistribution::hip},
    {"fat.gluteal", &FatDistribution::gluteal},
    {"fat.thigh", &FatDistribution::thigh},
    {"fat.arm", &FatDistribution::arm},
    {"fat.calf", &FatDistribution::calf},
    {"fat.aroundJoints", &FatDistribution::aroundJoints},
    {"fat.asymmetry", &FatDistribution::asymmetry},
    {"fat.deepSubcutaneous", &FatDistribution::deepSubcutaneous},
    {"fat.superficialFraction", &FatDistribution::superficialFraction},
    {"fat.septaDensity", &FatDistribution::septaDensity},
};

struct MorphologyFieldEntry {
    const char* key;
    float CharacterMorphologyProfile::* member;
};
constexpr MorphologyFieldEntry kMorphologyOverrides[] = {
    {"morphology.surfaceBlendScale",
     &CharacterMorphologyProfile::surfaceBlendScale},
    {"morphology.surfaceContinuity",
     &CharacterMorphologyProfile::surfaceContinuity},
    {"morphology.torsoVolume", &CharacterMorphologyProfile::torsoVolume},
    {"morphology.shoulderMorphology",
     &CharacterMorphologyProfile::shoulderMorphology},
    {"morphology.limbVolume", &CharacterMorphologyProfile::limbVolume},
    {"morphology.jointDefinition",
     &CharacterMorphologyProfile::jointDefinition},
    {"morphology.facialSoftness",
     &CharacterMorphologyProfile::facialSoftness},
    {"morphology.handVolume", &CharacterMorphologyProfile::handVolume},
    {"morphology.footVolume", &CharacterMorphologyProfile::footVolume},
};

struct SkinFieldEntry {
    const char* key;
    float SkinParameters::* member;
};
constexpr SkinFieldEntry kSkinOverrides[] = {
    {"skin.epidermisThicknessMm", &SkinParameters::epidermisThicknessMm},
    {"skin.dermisThicknessMm", &SkinParameters::dermisThicknessMm},
    {"skin.elasticity", &SkinParameters::elasticity},
    {"skin.tension", &SkinParameters::tension},
    {"skin.roughness", &SkinParameters::roughness},
    {"skin.poreSize", &SkinParameters::poreSize},
    {"skin.wrinkleDepth", &SkinParameters::wrinkleDepth},
    {"skin.sssStrength", &SkinParameters::sssStrength},
    {"skin.oiliness", &SkinParameters::oiliness},
    {"skin.melanin", &SkinParameters::melanin},
    {"skin.poreFrequency", &SkinParameters::poreFrequency},
    {"skin.poreIntensity", &SkinParameters::poreIntensity},
    {"skin.microNormalStrength", &SkinParameters::microNormalStrength},
    {"skin.fineDetailScale", &SkinParameters::fineDetailScale},
    {"skin.macroColourVariation", &SkinParameters::macroColourVariation},
    {"skin.follicleIntensity", &SkinParameters::follicleIntensity},
    {"skin.freckleIntensity", &SkinParameters::freckleIntensity},
    {"skin.stratumBasaleFraction", &SkinParameters::stratumBasaleFraction},
    {"skin.stratumSpinosumFraction", &SkinParameters::stratumSpinosumFraction},
    {"skin.stratumGranulosumFraction",
     &SkinParameters::stratumGranulosumFraction},
    {"skin.stratumCorneumFraction", &SkinParameters::stratumCorneumFraction},
    {"skin.lucidumThicknessMm", &SkinParameters::lucidumThicknessMm},
    {"skin.papillaryDermisFraction", &SkinParameters::papillaryDermisFraction},
    {"skin.hairFollicleDensity", &SkinParameters::hairFollicleDensity},
    {"skin.sebaceousGlandDensity", &SkinParameters::sebaceousGlandDensity},
    {"skin.eccrineGlandDensity", &SkinParameters::eccrineGlandDensity},
    {"skin.apocrineGlandDensity", &SkinParameters::apocrineGlandDensity},
};

bool applyOverrides(CharacterAnatomyProfile& profile,
                    const std::map<std::string, float>& overrides,
                    std::string* error) {
    for (const auto& [key, value] : overrides) {
        if (key.empty() || !std::isfinite(value))
            return fail(error, "invalid override target/value: " + key);
        bool found = false;
        auto applyTable = [&](auto& object, const auto& table) {
            for (const auto& entry : table) {
                if (key == entry.key) {
                    object.*(entry.member) = value;
                    found = true;
                    return;
                }
            }
        };
        applyTable(profile.skeletal, kSkeletalOverrides);
        applyTable(profile.proportions, kProportionOverrides);
        applyTable(profile.fat, kFatOverrides);
        applyTable(profile.morphology, kMorphologyOverrides);
        applyTable(profile.skin, kSkinOverrides);
        if (!found)
            return fail(error, "unknown anatomy override target: " + key);
    }
    return true;
}

bool validateAnatomy(CharacterAnatomyProfile& profile, std::string* error) {
    if (profile.schemaVersion != CharacterAnatomySchema::kCurrentVersion)
        return fail(error, "generated profile is not current schema version");
    if (!profile.variation.valid(error))
        return fail(error, "generated profile variation metadata invalid: " +
                               (error ? *error : std::string()));
    if (!profile.proportions.valid())
        return fail(error, "generated body proportions out of range");
    if (!profile.fat.valid())
        return fail(error, "generated fat distribution out of range");
    if (!profile.skin.valid())
        return fail(error, "generated skin parameters out of range");
    if (!profile.hair.valid(error))
        return fail(error, "generated hair parameters out of range");
    if (!profile.morphology.valid())
        return fail(error, "generated morphology parameters out of range");
    if (!profile.skeletal.valid())
        return fail(error, "generated skeletal morphology out of range");
    if (!profile.validate(error)) return false;
    const float stature = profile.proportions.height;
    if (!std::isfinite(stature) || stature < 1.35f || stature > 2.15f)
        return fail(error, "generated stature outside anatomical hard range");
    const SkeletalMorphology& skeletal = profile.skeletal;
    const float humerus = skeletal.humerusLengthM(stature);
    const float forearm = skeletal.forearmLengthM(stature);
    const float hand = skeletal.handLengthM(stature);
    const float femur = skeletal.femurLengthM(stature);
    const float tibia = skeletal.tibiaLengthM(stature);
    const float foot = skeletal.footLengthM(stature);
    for (float metric : {humerus, forearm, hand, femur, tibia, foot}) {
        if (!std::isfinite(metric) || metric <= 0.0f)
            return fail(error, "generated limb metric is not positive/finite");
    }
    const float armSum = humerus + forearm + hand;
    const float legSum = femur + tibia;
    if (armSum < 0.28f * stature || armSum > 0.58f * stature)
        return fail(error, "generated arm segment sum inconsistent with stature");
    if (legSum < 0.34f * stature || legSum > 0.62f * stature)
        return fail(error, "generated leg segment sum inconsistent with stature");
    if (humerus < 0.50f * femur || humerus > 1.05f * femur)
        return fail(error, "generated humerus/femur proportion implausible");
    if (forearm < 0.50f * humerus || forearm > 1.20f * humerus)
        return fail(error, "generated forearm/humerus proportion implausible");
    if (tibia < 0.60f * femur || tibia > 1.28f * femur)
        return fail(error, "generated tibia/femur proportion implausible");
    const float shoulder = skeletal.shoulderJointWidthM(stature);
    if (!std::isfinite(shoulder) || shoulder < 0.15f * stature ||
        shoulder > 0.30f * stature)
        return fail(error, "generated shoulder breadth inconsistent with stature");
    const glm::vec3 head = skeletal.externalHeadDimensionsM(stature);
    const glm::vec3 neuro = skeletal.neurocraniumDimensionsM(stature);
    const glm::vec3 brain = skeletal.brainDimensionsM(stature);
    const glm::vec3 cavity = skeletal.cranialCavityDimensionsM(stature);
    if (!std::isfinite(head.x) || !std::isfinite(head.y) ||
        !std::isfinite(head.z))
        return fail(error, "generated cranial dimensions non-finite");
    if (head.x <= neuro.x || head.y <= neuro.y || head.z <= neuro.z)
        return fail(error, "generated external head does not enclose neurocranium");
    if (brain.x >= cavity.x || brain.y >= cavity.y || brain.z >= cavity.z)
        return fail(error, "generated brain does not fit cranial cavity");
    if (head.y < 0.08f * stature || head.y > 0.25f * stature ||
        head.x < 0.04f * stature || head.x > 0.16f * stature)
        return fail(error, "generated cranial dimensions inconsistent with stature");
    CharacterSkeleton skeleton(skeletal, stature);
    if (skeleton.boneCount() != kCharacterBoneCount)
        return fail(error, "generated skeleton bone count mismatch");
    const auto world = skeleton.restWorld();
    for (const auto& matrix : world) {
        for (int col = 0; col < 4; ++col) {
            for (int row = 0; row < 4; ++row) {
                if (!std::isfinite(matrix[col][row]))
                    return fail(error, "generated skeleton has non-finite rest transform");
            }
        }
    }
    const glm::vec3 headRest =
        glm::vec3(world[static_cast<size_t>(CharacterBoneId::Head)][3]);
    if (!std::isfinite(headRest.y) || headRest.y < 0.60f * stature ||
        headRest.y > 1.15f * stature)
        return fail(error, "generated skeleton head position inconsistent with stature");
    return true;
}

void mapTraits(const std::vector<std::string>& traitIds,
               const std::vector<double>& traitValues,
               const IndividualVariationRequest& request,
               CharacterAnatomyProfile& profile) {
    auto findTrait = [&](const char* id, double& out) {
        for (size_t i = 0; i < traitIds.size(); ++i) {
            if (traitIds[i] == id) {
                out = traitValues[i];
                return true;
            }
        }
        return false;
    };
    double statureTrait = 0.0;
    double stature = kReferenceStature;
    if (findTrait("stature", statureTrait)) {
        stature = statureTrait;
        profile.proportions.height = static_cast<float>(stature);
    } else if (request.statureMeters) {
        stature = static_cast<double>(*request.statureMeters);
        profile.proportions.height = *request.statureMeters;
    }
    double direct = 0.0;
    if (findTrait("biacromialBreadth", direct))
        profile.proportions.shoulderWidth = static_cast<float>(direct);
    if (findTrait("chestBreadth", direct))
        profile.proportions.chestWidth = static_cast<float>(direct);
    if (findTrait("chestDepth", direct))
        profile.proportions.chestDepth = static_cast<float>(direct);
    if (findTrait("waistBreadth", direct))
        profile.proportions.waistWidth = static_cast<float>(direct);
    if (findTrait("waistDepth", direct))
        profile.proportions.waistDepth = static_cast<float>(direct);
    if (findTrait("hipBreadth", direct))
        profile.proportions.hipWidth = static_cast<float>(direct);

    SkeletalMorphology& skeletal = profile.skeletal;
    auto applyScale = [&](const char* traitId, float& field, double anchor,
                          double gain) {
        double value = 0.0;
        if (!findTrait(traitId, value)) return;
        const double ratio = value / (anchor * stature / kReferenceStature);
        field = static_cast<float>(1.0 + gain * (ratio - 1.0));
    };
    applyScale("biacromialBreadth", skeletal.shoulderBreadthScale,
               kAnchorShoulder, kGainShoulder);
    applyScale("chestBreadth", skeletal.thoracicWidthScale,
               kAnchorThoracicWidth, kGainThoracicWidth);
    applyScale("chestDepth", skeletal.thoracicDepthScale, kAnchorChestDepth,
               kGainThoracicDepth);
    applyScale("ribcageLength", skeletal.ribcageLengthScale, kAnchorRibcage,
               kGainRibcage);
    applyScale("shoulderElbowLength", skeletal.humerusLengthScale,
               kAnchorHumerus, kGainHumerus);
    applyScale("forearmLength", skeletal.forearmLengthScale, kAnchorForearm,
               kGainForearm);
    applyScale("handLength", skeletal.handLengthScale, kAnchorHand, kGainHand);
    applyScale("thighLinkLength", skeletal.femurLengthScale, kAnchorFemur,
               kGainFemur);
    applyScale("tibialHeight", skeletal.tibiaLengthScale, kAnchorTibia,
               kGainTibia);
    applyScale("footLength", skeletal.footLengthScale, kAnchorFoot, kGainFoot);
    applyScale("bicristalBreadth", skeletal.pelvicWidthScale,
               kAnchorPelvicWidth, kGainPelvicWidth);
    applyScale("headBreadth", skeletal.cranialWidthScale, kAnchorCranialWidth,
               kGainCranialWidth);
    applyScale("headLength", skeletal.cranialLengthScale, kAnchorCranialLength,
               kGainCranialLength);
    applyScale("bizygomaticBreadth", skeletal.facialWidthScale,
               kAnchorFacialWidth, kGainFacialWidth);
    applyScale("facialHeight", skeletal.facialHeightScale, kAnchorFacialHeight,
               kGainFacialHeight);

    double bmi = 0.0;
    if (findTrait("bmiKgM2", bmi)) {
        applyFatFromBmi(profile.fat, bmi);
    } else if (request.bodyMassIndex) {
        applyFatFromBmi(profile.fat, static_cast<double>(*request.bodyMassIndex));
    }
    if (request.ageYears) skeletal.ageYears = *request.ageYears;
    seedProfileVariation(profile, request.seed);
    // Limb lengths come from SkeletalMorphology only; BodyProportions limb
    // scales remain neutral to prevent double limb scaling.
    profile.proportions.armLengthScale = 1.0f;
    profile.proportions.legLengthScale = 1.0f;
    profile.proportions.upperArmScale = 1.0f;
    profile.proportions.forearmScale = 1.0f;
    profile.proportions.thighScale = 1.0f;
    profile.proportions.calfScale = 1.0f;
}

}  // namespace

IndividualVariationGenerator::IndividualVariationGenerator(
    const ReferenceDataset* dataset)
    : dataset_(dataset) {
    if (dataset_) {
        sampler_ = std::make_unique<CorrelatedReferenceSampler>(*dataset_);
        if (!sampler_->valid()) {
            valid_ = false;
            error_ = sampler_->error();
        }
    }
}

IndividualVariationGenerator::~IndividualVariationGenerator() = default;
IndividualVariationGenerator::IndividualVariationGenerator(
    IndividualVariationGenerator&&) noexcept = default;
IndividualVariationGenerator& IndividualVariationGenerator::operator=(
    IndividualVariationGenerator&&) noexcept = default;

bool IndividualVariationGenerator::generate(
    const IndividualVariationRequest& request,
    CharacterAnatomyProfile& outProfile, std::string* error) const {
    if (!valid_)
        return fail(error, "variation generator invalid: " + error_);
    if (!std::isfinite(request.variationIntensity) ||
        request.variationIntensity < 0.0f ||
        request.variationIntensity > 2.0f)
        return fail(error, "variation intensity outside [0,2]");
    if (request.ageYears &&
        (!std::isfinite(*request.ageYears) || *request.ageYears < 18.0f ||
         *request.ageYears > 85.0f))
        return fail(error, "requested age outside [18,85]");
    if (request.statureMeters &&
        (!std::isfinite(*request.statureMeters) ||
         *request.statureMeters < 1.35f || *request.statureMeters > 2.15f))
        return fail(error, "requested stature outside [1.35,2.15]");
    if (request.bodyMassIndex &&
        (!std::isfinite(*request.bodyMassIndex) ||
         *request.bodyMassIndex < 10.0f || *request.bodyMassIndex > 70.0f))
        return fail(error, "requested body mass index outside [10,70]");
    for (const auto& [key, value] : request.overrides) {
        if (key.empty() || !std::isfinite(value))
            return fail(error, "invalid override target/value: " + key);
    }
    if (!request.referenceDatasetId.empty()) {
        if (!dataset_)
            return fail(error, "request dataset '" +
                                   request.referenceDatasetId + "' not bound");
        if (request.referenceDatasetId != dataset_->metadata.id)
            return fail(error, "request dataset id does not match bound dataset");
    }
    CharacterVariationMetadata metadata;
    metadata.generated = true;
    metadata.algorithmId = kAlgorithmId;
    metadata.algorithmVersion = kAlgorithmVersion;
    metadata.seed = request.seed;
    metadata.variationIntensity = request.variationIntensity;
    metadata.hasAgeOverride = request.ageYears.has_value();
    if (request.ageYears) metadata.ageYears = *request.ageYears;
    metadata.hasStatureOverride = request.statureMeters.has_value();
    if (request.statureMeters) metadata.statureMeters = *request.statureMeters;
    metadata.hasBodyCompositionOverride = request.bodyMassIndex.has_value();
    if (request.bodyMassIndex)
        metadata.bodyMassIndex = *request.bodyMassIndex;
    metadata.fieldOverrides = request.overrides;
    if (dataset_) {
        metadata.referenceDatasetId = dataset_->metadata.id;
        metadata.referenceDatasetVersion = dataset_->metadata.version;
        metadata.referenceDatasetHash = dataset_->contentHashHex();
    }
    if (!metadata.valid(error)) return false;
    if (!dataset_)
        return generateNeutral(request, metadata, outProfile, error);
    return generateStatistical(request, metadata, outProfile, error);
}

bool IndividualVariationGenerator::generateNeutral(
    const IndividualVariationRequest& request,
    const CharacterVariationMetadata& metadata,
    CharacterAnatomyProfile& outProfile, std::string* error) const {
    CharacterAnatomyProfile candidate = CharacterAnatomyProfile::defaultHuman();
    if (request.statureMeters)
        candidate.proportions.height = *request.statureMeters;
    if (request.bodyMassIndex)
        applyFatFromBmi(candidate.fat, static_cast<double>(*request.bodyMassIndex));
    if (request.ageYears) candidate.skeletal.ageYears = *request.ageYears;
    seedProfileVariation(candidate, request.seed);
    if (!applyOverrides(candidate, request.overrides, error)) return false;
    candidate.variation = metadata;
    if (!validateAnatomy(candidate, error)) return false;
    outProfile = std::move(candidate);
    return true;
}

bool IndividualVariationGenerator::generateStatistical(
    const IndividualVariationRequest& request,
    const CharacterVariationMetadata& metadata,
    CharacterAnatomyProfile& outProfile, std::string* error) const {
    if (!sampler_ || !sampler_->valid())
        return fail(error, "sampler is not initialized");
    std::vector<std::pair<std::string, double>> fixedTraits;
    if (request.statureMeters && dataset_->trait("stature"))
        fixedTraits.emplace_back("stature",
                                 static_cast<double>(*request.statureMeters));
    if (request.bodyMassIndex && dataset_->trait("bmiKgM2"))
        fixedTraits.emplace_back(
            "bmiKgM2", static_cast<double>(*request.bodyMassIndex));
    std::string lastError;
    for (uint32_t attempt = 0; attempt < kMaxAttempts; ++attempt) {
        const uint64_t attemptSeed =
            attempt == 0u
                ? request.seed
                : DeterministicPrng::mixSeed(request.seed,
                                             static_cast<uint64_t>(attempt));
        std::vector<double> traitValues;
        std::string sampleError;
        if (!sampler_->sampleConditioned(attemptSeed,
                                         request.variationIntensity,
                                         fixedTraits, traitValues,
                                         &sampleError))
            return fail(error, "reference sampling failed: " + sampleError);
        CharacterAnatomyProfile candidate =
            CharacterAnatomyProfile::defaultHuman();
        mapTraits(sampler_->traitIds(), traitValues, request, candidate);
        if (request.statureMeters)
            candidate.proportions.height = *request.statureMeters;
        if (request.ageYears) candidate.skeletal.ageYears = *request.ageYears;
        if (!applyOverrides(candidate, request.overrides, &lastError)) {
            if (error) *error = lastError;
            return false;
        }
        candidate.variation = metadata;
        if (validateAnatomy(candidate, &lastError)) {
            outProfile = std::move(candidate);
            return true;
        }
    }
    return fail(error, "anatomical hard-constraint rejection after " +
                           std::to_string(kMaxAttempts) +
                           " deterministic attempts: " + lastError);
}

bool IndividualVariationGenerator::regenerate(
    const CharacterAnatomyProfile& generatedProfile,
    const ReferenceDatasetLibrary& library,
    CharacterAnatomyProfile& outProfile, std::string* error) {
    const CharacterVariationMetadata& metadata =
        generatedProfile.variation;
    if (!metadata.generated)
        return fail(error, "profile has no generation metadata");
    if (!metadata.valid(error)) return false;
    if (metadata.algorithmId != kAlgorithmId ||
        metadata.algorithmVersion != kAlgorithmVersion)
        return fail(error, "unsupported generator algorithm id/version");
    const ReferenceDataset* dataset = nullptr;
    if (!metadata.referenceDatasetId.empty()) {
        dataset = library.find(metadata.referenceDatasetId);
        if (!dataset)
            return fail(error, "reference dataset not found: " +
                                   metadata.referenceDatasetId);
        if (dataset->metadata.version != metadata.referenceDatasetVersion)
            return fail(error, "reference dataset version mismatch: expected " +
                                   metadata.referenceDatasetVersion +
                                   ", found " + dataset->metadata.version);
        if (!metadata.referenceDatasetHash.empty() &&
            dataset->contentHashHex() != metadata.referenceDatasetHash)
            return fail(error, "reference dataset content hash mismatch");
    }
    IndividualVariationGenerator generator(dataset);
    if (!generator.valid())
        return fail(error, "cannot regenerate: " + generator.error());
    IndividualVariationRequest request;
    request.referenceDatasetId = metadata.referenceDatasetId;
    request.seed = metadata.seed;
    request.variationIntensity = metadata.variationIntensity;
    if (metadata.hasAgeOverride) request.ageYears = metadata.ageYears;
    if (metadata.hasStatureOverride)
        request.statureMeters = metadata.statureMeters;
    if (metadata.hasBodyCompositionOverride)
        request.bodyMassIndex = metadata.bodyMassIndex;
    request.overrides = metadata.fieldOverrides;
    CharacterAnatomyProfile result;
    if (!generator.generate(request, result, error)) return false;
    if (result.variation != metadata) {
        return fail(error, "regenerated variation metadata differs from "
                           "persisted metadata");
    }
    outProfile = std::move(result);
    return true;
}

std::vector<ReferenceParameterCoverage>
IndividualVariationGenerator::parameterCoverage() {
    std::vector<ReferenceParameterCoverage> list;
    auto add = [&](const char* target, ReferenceCoverageStatus status,
                   std::vector<std::string> traits, const char* note) {
        ReferenceParameterCoverage entry;
        entry.targetId = target;
        entry.status = status;
        entry.sourceTraits = std::move(traits);
        entry.note = note;
        list.push_back(std::move(entry));
    };
    add("proportions.height", ReferenceCoverageStatus::Measured, {"stature"},
        "Direct stature measurement in metres.");
    add("proportions.shoulderWidth", ReferenceCoverageStatus::Measured,
        {"biacromialBreadth"}, "Direct biacromial breadth in metres.");
    add("proportions.chestWidth", ReferenceCoverageStatus::Measured,
        {"chestBreadth"}, "Direct transverse chest breadth in metres.");
    add("proportions.chestDepth", ReferenceCoverageStatus::Measured,
        {"chestDepth"}, "Direct chest depth in metres.");
    add("proportions.waistWidth", ReferenceCoverageStatus::Measured,
        {"waistBreadth"}, "Direct waist breadth in metres.");
    add("proportions.waistDepth", ReferenceCoverageStatus::Measured,
        {"waistDepth"}, "Direct waist depth in metres.");
    add("proportions.hipWidth", ReferenceCoverageStatus::Measured,
        {"hipBreadth"}, "Direct hip breadth in metres.");
    const char* measuredScales[] = {
        "skeletal.shoulderBreadthScale", "skeletal.thoracicWidthScale",
        "skeletal.thoracicDepthScale", "skeletal.ribcageLengthScale",
        "skeletal.humerusLengthScale", "skeletal.forearmLengthScale",
        "skeletal.handLengthScale", "skeletal.femurLengthScale",
        "skeletal.tibiaLengthScale", "skeletal.footLengthScale",
        "skeletal.pelvicWidthScale", "skeletal.cranialWidthScale",
        "skeletal.cranialLengthScale", "skeletal.facialWidthScale",
        "skeletal.facialHeightScale"};
    for (const char* id : measuredScales)
        add(id, ReferenceCoverageStatus::Derived, {"stature"},
            "Bounded multiplicative scale derived from measured surface "
            "dimensions and stature by the documented affine mapping.");
    const char* fatDerived[] = {
        "fat.overallBodyFat", "fat.visceral", "fat.facialBuccal",
        "fat.facialMalar", "fat.neck", "fat.chest", "fat.back",
        "fat.abdominal", "fat.flank", "fat.hip", "fat.gluteal", "fat.thigh",
        "fat.arm", "fat.calf", "fat.aroundJoints", "fat.deepSubcutaneous",
        "fat.superficialFraction", "fat.septaDensity"};
    for (const char* id : fatDerived)
        add(id, ReferenceCoverageStatus::Derived, {"bmiKgM2", "stature"},
            "Engine soft-tissue proxy mapping from measured BMI; not a "
            "measured body-fat percentage or depot volume.");
    const char* fallbackSkeletal[] = {
        "skeletal.robusticity", "skeletal.clavicleLengthScale",
        "skeletal.pelvicDepthScale", "skeletal.pelvicInletApScale",
        "skeletal.pelvicInletTransverseScale", "skeletal.subpubicAngleDeg",
        "skeletal.iliacFlareDeg", "skeletal.sacrumWidthScale",
        "skeletal.sacrumLengthScale", "skeletal.sacrumTiltDeg",
        "skeletal.ischialTuberositySpacingScale",
        "skeletal.acetabularSpacingScale",
        "skeletal.acetabularAnteversionDeg", "skeletal.femoralNeckAngleDeg",
        "skeletal.femoralHeadScale", "skeletal.foreheadSlopeDeg",
        "skeletal.browRidgeScale", "skeletal.chinProjectionScale",
        "skeletal.brainLengthScale", "skeletal.brainWidthScale",
        "skeletal.brainHeightScale", "skeletal.brainVolumeScale",
        "skeletal.asymmetry", "skeletal.ageYears",
        "skeletal.variationSeed"};
    for (const char* id : fallbackSkeletal)
        add(id, ReferenceCoverageStatus::Fallback, {},
            "ANSUR II has no skeletal angle, brain, robusticity or "
            "asymmetry measurement; engine neutral default/request age is "
            "used.");
    const char* fallbackProportions[] = {
        "proportions.armLengthScale", "proportions.legLengthScale",
        "proportions.upperArmScale", "proportions.forearmScale",
        "proportions.thighScale", "proportions.calfScale",
        "proportions.muscleVolumeScale", "proportions.hipDepth"};
    for (const char* id : fallbackProportions)
        add(id, ReferenceCoverageStatus::Fallback, {},
            "Limb length is driven only by SkeletalMorphology (single source "
            "of truth, no double limb scaling); muscle volume is not inferred "
            "from BMI.");
    const char* fallbackMorphology[] = {
        "morphology.surfaceBlendScale", "morphology.surfaceContinuity",
        "morphology.torsoVolume", "morphology.shoulderMorphology",
        "morphology.limbVolume", "morphology.jointDefinition",
        "morphology.facialSoftness", "morphology.handVolume",
        "morphology.footVolume"};
    for (const char* id : fallbackMorphology)
        add(id, ReferenceCoverageStatus::Fallback, {},
            "No reference data supports SDF blend/envelope morphology "
            "controls; engine neutral defaults are kept.");
    const char* unsupportedSkin[] = {
        "skin.epidermisThicknessMm", "skin.dermisThicknessMm",
        "skin.elasticity", "skin.tension", "skin.roughness",
        "skin.poreSize", "skin.wrinkleDepth", "skin.sssStrength",
        "skin.oiliness", "skin.melanin", "skin.poreFrequency",
        "skin.poreIntensity", "skin.microNormalStrength",
        "skin.fineDetailScale", "skin.macroColourVariation",
        "skin.follicleIntensity", "skin.freckleIntensity",
        "skin.stratumBasaleFraction", "skin.stratumSpinosumFraction",
        "skin.stratumGranulosumFraction", "skin.stratumCorneumFraction",
        "skin.lucidumThicknessMm", "skin.papillaryDermisFraction",
        "skin.hairFollicleDensity", "skin.sebaceousGlandDensity",
        "skin.eccrineGlandDensity", "skin.apocrineGlandDensity"};
    for (const char* id : unsupportedSkin)
        add(id, ReferenceCoverageStatus::Unsupported, {},
            "ANSUR II contains no dermatological measurements; defaults are "
            "preserved and no scalar-melanin population claim is made.");
    add("skin.regions", ReferenceCoverageStatus::Unsupported, {},
        "All 36 x 16 regional modifier defaults are preserved; not sampled.");
    add("hair.profile", ReferenceCoverageStatus::Unsupported, {},
        "ANSUR II has no hair morphology/colour/pigmentation measurements; "
        "neutral deterministic authoring defaults and independent hair seed kept.");
    add("face.parameters", ReferenceCoverageStatus::Unsupported, {},
        "Soft-tissue facial parameters are not in ANSUR II; defaults kept.");
    add("dental.parameters", ReferenceCoverageStatus::Unsupported, {},
        "ANSUR II has no dental measurements; defaults/seed variation kept.");
    return list;
}
