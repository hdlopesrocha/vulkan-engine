#include "src/app/controllers/HumanCharacterStudioController.hpp"

#include <limits>

#include "src/geometry/character/CharacterSdfModel.hpp"
#include "src/geometry/character/CharacterDigestiveMucosaFilter.hpp"
#include "src/geometry/character/CharacterVertebralInspectionFilter.hpp"
#include "src/geometry/character/CharacterThoracicInspectionFilter.hpp"
#include "src/geometry/character/CharacterPelvicInspectionFilter.hpp"
#include "src/geometry/character/CharacterShoulderInspectionFilter.hpp"
#include "src/geometry/character/CharacterUpperLimbInspectionFilter.hpp"
#include "src/geometry/character/CharacterUpperLimbGeometry.hpp"
#include "src/geometry/character/CharacterLowerLimbGeometry.hpp"
#include "src/geometry/character/CharacterLowerLimbInspectionFilter.hpp"
#include "src/geometry/character/CharacterShoulderGirdleGeometry.hpp"
#include "src/geometry/character/CharacterIntersectionDetector.hpp"
#include "src/core/character/BiomechanicalPoseSolver.hpp"
#include "src/core/character/CharacterShoulderGirdleArticulation.hpp"
#include "src/core/character/CharacterUpperLimbArticulation.hpp"
#include "src/core/character/CharacterLowerLimbArticulation.hpp"
#include "src/geometry/character/CharacterSkinGpuSidecar.hpp"
#include "src/geometry/character/CharacterHairGpuBuffer.hpp"
#include "src/geometry/character/CharacterHairSystem.hpp"
#include "src/geometry/character/CharacterSdfPackedField.hpp"
#include "src/geometry/character/CharacterSdfQueryStats.hpp"
#include "src/geometry/character/CharacterSurfaceGroup.hpp"

#include <algorithm>
#include <cstdlib>
#include <array>
#include <chrono>
#include <cctype>
#include <cmath>
#include <cstring>
#include <iomanip>
#include <iostream>
#include <set>
#include <string>

#include <glm/gtc/quaternion.hpp>
#include <glm/gtx/quaternion.hpp>

#include "src/core/character/CardiopulmonaryCatalogue.hpp"
#include "src/core/character/DigestiveCatalogue.hpp"
#include "src/core/character/FacialAction.hpp"
#include "src/core/character/AnatomicalLandmarkCatalogue.hpp"
#include "src/core/character/CharacterAnatomyValidation.hpp"
#include "src/core/character/CharacterBoneId.hpp"
#include "src/core/character/ConnectiveTissueClass.hpp"
#include "src/core/character/TendonCatalogue.hpp"
#include "src/core/character/FasciaCatalogue.hpp"
#include "src/core/character/PosePresetCatalogue.hpp"
#include "src/core/io/DocumentJson.hpp"
#include "src/core/voice/ScriptedDialogueController.hpp"
#include "src/geometry/character/CharacterAnatomyBuilder.hpp"
#include "src/geometry/character/CharacterGeometryTemplate.hpp"
#include "src/world/characters/CharacterPropertyChannels.hpp"
#include "src/world/scenes/document/SceneDocument.hpp"

namespace {

float clamp01(float v) {
    if (!std::isfinite(v)) return 0.0f;
    return std::clamp(v, 0.0f, 1.0f);
}

bool boneForPropertySuffix(const std::string& suffix, CharacterBoneId& out) {
    return CharacterPropertyChannels::boneFromPropertySuffix(suffix, out);
}

uint64_t facialRegionMask() {
    uint64_t mask = 0;
    for (CharacterRegion r : {CharacterRegion::Head, CharacterRegion::Face,
                              CharacterRegion::LeftEye,
                              CharacterRegion::RightEye,
                              CharacterRegion::LeftEar,
                              CharacterRegion::RightEar,
                              CharacterRegion::Mouth,
                              CharacterRegion::Nose}) {
        mask |= characterRegionBit(r);
    }
    return mask;
}

uint64_t handRegionMask(bool left) {
    uint64_t mask = characterRegionBit(left ? CharacterRegion::LeftHand
                                            : CharacterRegion::RightHand);
    const CharacterRegion first = left ? CharacterRegion::LeftThumb
                                       : CharacterRegion::RightThumb;
    const CharacterRegion last = left ? CharacterRegion::LeftLittleFinger
                                      : CharacterRegion::RightLittleFinger;
    for (uint32_t r = static_cast<uint32_t>(first);
         r <= static_cast<uint32_t>(last); ++r) {
        mask |= uint64_t{1} << r;
    }
    return mask;
}

uint64_t footRegionMask(bool left) {
    uint64_t mask = characterRegionBit(left ? CharacterRegion::LeftFoot
                                            : CharacterRegion::RightFoot);
    mask |= characterRegionBit(left ? CharacterRegion::LeftFootToes
                                    : CharacterRegion::RightFootToes);
    mask |= characterRegionBit(left ? CharacterRegion::LeftLowerLeg
                                    : CharacterRegion::RightLowerLeg);
    return mask;
}

uint64_t upperBodyMask() {
    uint64_t mask = 0;
    for (CharacterRegion r : {CharacterRegion::Thorax,
                              CharacterRegion::Abdomen,
                              CharacterRegion::Neck,
                              CharacterRegion::Head,
                              CharacterRegion::Face,
                              CharacterRegion::LeftEye,
                              CharacterRegion::RightEye,
                              CharacterRegion::LeftEar,
                              CharacterRegion::RightEar,
                              CharacterRegion::Mouth,
                              CharacterRegion::Nose,
                              CharacterRegion::LeftUpperArm,
                              CharacterRegion::RightUpperArm,
                              CharacterRegion::LeftForearm,
                              CharacterRegion::RightForearm}) {
        mask |= characterRegionBit(r);
    }
    mask |= handRegionMask(true);
    mask |= handRegionMask(false);
    return mask;
}

uint64_t torsoMask() {
    return characterRegionBit(CharacterRegion::Thorax) |
           characterRegionBit(CharacterRegion::Abdomen) |
           characterRegionBit(CharacterRegion::Neck) |
           characterRegionBit(CharacterRegion::LeftUpperArm) |
           characterRegionBit(CharacterRegion::RightUpperArm);
}

uint64_t allBodyMask() { return kAllCharacterRegionsMask; }

bool regionAllowedByVisualization(CharacterVisualizationMode mode,
                                  CharacterRegion region) {
    switch (mode) {
        case CharacterVisualizationMode::Facial:
            return characterRegionIsFacial(region) ||
                   region == CharacterRegion::Head;
        case CharacterVisualizationMode::Hand:
            return characterRegionIsHandDigit(region) ||
                   region == CharacterRegion::LeftHand ||
                   region == CharacterRegion::RightHand ||
                   region == CharacterRegion::LeftForearm ||
                   region == CharacterRegion::RightForearm;
        case CharacterVisualizationMode::Foot:
            return characterRegionIsFootToes(region) ||
                   region == CharacterRegion::LeftFoot ||
                   region == CharacterRegion::RightFoot ||
                   region == CharacterRegion::LeftLowerLeg ||
                   region == CharacterRegion::RightLowerLeg;
        case CharacterVisualizationMode::Dentition:
        case CharacterVisualizationMode::DentalEnamel:
        case CharacterVisualizationMode::DentalDentin:
        case CharacterVisualizationMode::DentalPulp:
        case CharacterVisualizationMode::DentalCementum:
        case CharacterVisualizationMode::DentalLigament:
            return region == CharacterRegion::Mouth;
        case CharacterVisualizationMode::Brain:
            return region == CharacterRegion::Head ||
                   region == CharacterRegion::Neck;
        default:
            return true;
    }
}

FacialExpression expressionFromSuffix(const std::string& suffix,
                                      bool& valid) {
    valid = false;
    auto normalize = [](const std::string& text) {
        std::string out;
        out.reserve(text.size());
        for (char c : text) {
            if (c == '-' || c == '_' || c == ' ' || c == '.') continue;
            out.push_back(static_cast<char>(std::tolower(
                static_cast<unsigned char>(c))));
        }
        return out;
    };
    std::string bare = suffix;
    const std::string prefix = "Face.Expression.";
    if (bare.rfind(prefix, 0) == 0) bare = bare.substr(prefix.size());
    const std::string key = normalize(bare);
    for (size_t i = 0; i < kFacialExpressionCount; ++i) {
        const auto expression = static_cast<FacialExpression>(i);
        if (normalize(facialExpressionKey(expression)) == key ||
            normalize(facialExpressionDisplayName(expression)) == key) {
            valid = true;
            return expression;
        }
    }
    return FacialExpression::Neutral;
}

FacialAction facialActionFromSuffix(const std::string& suffix, bool& valid) {
    valid = false;
    auto normalize = [](const std::string& text) {
        std::string out;
        out.reserve(text.size());
        for (char c : text) {
            if (c == '-' || c == '_' || c == ' ' || c == '.') continue;
            out.push_back(static_cast<char>(std::tolower(
                static_cast<unsigned char>(c))));
        }
        return out;
    };
    const std::string key = normalize(suffix);
    for (size_t i = 0; i < kFacialActionCount; ++i) {
        const auto action = static_cast<FacialAction>(i);
        if (normalize(facialActionKey(action)) == key ||
            normalize(facialActionDisplayName(action)) == key) {
            valid = true;
            return action;
        }
    }
    return FacialAction::Count;
}

float expressionValueFromFace(const FacialParameters& face,
                              FacialExpression expression) {
    if (expression == FacialExpression::Neutral) return 0.0f;
    if (face.hasActiveFacialActions()) {
        const auto weights = facialExpressionActionWeights(expression);
        float value = 0.0f;
        for (size_t i = 0; i < weights.size(); ++i) {
            if (weights[i] <= 1.0e-4f) continue;
            const auto action = static_cast<FacialAction>(i);
            value = std::max(value,
                clamp01(face.facialAction(action) / weights[i]));
        }
        return clamp01(value);
    }
    switch (expression) {
        case FacialExpression::BlinkLeft: return clamp01(face.blinkLeft);
        case FacialExpression::BlinkRight: return clamp01(face.blinkRight);
        case FacialExpression::Squint: return clamp01(face.squint);
        case FacialExpression::Speak: return clamp01(face.speak);
        case FacialExpression::Chew: return clamp01(face.chew);
        case FacialExpression::Smile:
            return clamp01(face.zygomaticusMajor / 0.80f);
        case FacialExpression::Frown:
            return clamp01(face.depressorAnguliOris / 0.75f);
        case FacialExpression::Surprise:
            return clamp01(face.frontalis / 0.90f);
        case FacialExpression::Anger:
            return clamp01(face.masseter / 0.65f);
        case FacialExpression::Sadness:
            return clamp01(face.frontalis / 0.45f);
        default: break;
    }
    return 0.0f;
}

void setBodyBounds(DynamicSdfBodyGpu& body, const glm::vec3& minPoint,
                   const glm::vec3& maxPoint) {
    body.boundsMin = glm::vec4(minPoint, 0.0f);
    body.boundsMax = glm::vec4(maxPoint, 0.0f);
}

std::array<float, kCharacterRegionCount> computeWrinkleDrivers(
    const CharacterAnatomyProfile& profile, const CharacterSkeleton& skeleton,
    const SkeletonPose& pose, float timeSeconds) {
    std::array<float, kCharacterRegionCount> wrinkleDrivers{};
    const SkeletonPose effectivePose = CharacterAnatomyBuilder::effectivePose(
        skeleton, profile, pose, timeSeconds);
    const auto quatAngle = [](const glm::quat& q) {
        return 2.0f * std::acos(std::clamp(std::abs(q.w), 0.0f, 1.0f));
    };
    const auto boneBend = [&](CharacterBoneId bone) {
        return quatAngle(effectivePose.localRotations[
            static_cast<size_t>(bone)]);
    };
    const FacialParameters& faceForSkin = profile.face;
    const float facialExpression = clamp01(
        faceForSkin.expressionIntensity() +
        0.5f * (faceForSkin.blinkLeft + faceForSkin.blinkRight));
    const float postureStrain = clamp01(
        (std::abs(profile.posture.forwardHeadDeg) +
         std::abs(profile.posture.roundedShouldersDeg) +
         std::abs(profile.posture.thoracicKyphosisDeg) +
         std::abs(profile.posture.lumbarLordosisDeg) +
         std::abs(profile.posture.pelvicTiltDeg) +
         std::abs(profile.posture.kneeValgusDeg) +
         std::abs(profile.posture.footRotationDeg)) / 120.0f);
    for (size_t ri = 0; ri < kCharacterRegionCount; ++ri) {
        const CharacterRegion region = static_cast<CharacterRegion>(ri);
        float bend = 0.0f;
        float expression = facialExpression;
        if (region == CharacterRegion::LeftEye ||
            region == CharacterRegion::RightEye) {
            const bool leftEye = region == CharacterRegion::LeftEye;
            expression = clamp01(
                (leftEye ? faceForSkin.blinkLeft : faceForSkin.blinkRight) +
                faceForSkin.squint + faceForSkin.orbicularisOculi);
            bend = 0.35f * expression;
        } else if (region == CharacterRegion::Mouth) {
            expression = clamp01(faceForSkin.effectiveMouthOpen() +
                                 faceForSkin.orbicularisOris +
                                 faceForSkin.expressionIntensity());
            bend = std::max(bend, faceForSkin.effectiveMouthOpen() * 0.9f);
        } else if (characterRegionIsFacial(region) ||
                   region == CharacterRegion::Head) {
            bend = 0.35f * facialExpression;
        } else if (region == CharacterRegion::Neck) {
            bend = boneBend(CharacterBoneId::Neck) +
                   boneBend(CharacterBoneId::Head);
        } else if (region == CharacterRegion::Thorax) {
            bend = boneBend(CharacterBoneId::Chest) +
                   boneBend(CharacterBoneId::Thoracic1) +
                   boneBend(CharacterBoneId::Thoracic2) +
                   boneBend(CharacterBoneId::Thoracic3);
        } else if (region == CharacterRegion::Abdomen) {
            bend = boneBend(CharacterBoneId::Spine) +
                   boneBend(CharacterBoneId::Lumbar1) +
                   boneBend(CharacterBoneId::Lumbar2) +
                   boneBend(CharacterBoneId::Lumbar3);
        } else if (region == CharacterRegion::Pelvis) {
            bend = boneBend(CharacterBoneId::Pelvis);
        } else if (region == CharacterRegion::LeftUpperArm ||
                   region == CharacterRegion::RightUpperArm) {
            bend = boneBend(region == CharacterRegion::LeftUpperArm
                                ? CharacterBoneId::LeftShoulder
                                : CharacterBoneId::RightShoulder);
        } else if (region == CharacterRegion::LeftForearm ||
                   region == CharacterRegion::RightForearm) {
            bend = boneBend(region == CharacterRegion::LeftForearm
                                ? CharacterBoneId::LeftElbow
                                : CharacterBoneId::RightElbow) +
                   boneBend(region == CharacterRegion::LeftForearm
                                ? CharacterBoneId::LeftWrist
                                : CharacterBoneId::RightWrist);
        } else if (region == CharacterRegion::LeftThigh ||
                   region == CharacterRegion::RightThigh) {
            bend = boneBend(region == CharacterRegion::LeftThigh
                                ? CharacterBoneId::LeftHip
                                : CharacterBoneId::RightHip);
        } else if (region == CharacterRegion::LeftLowerLeg ||
                   region == CharacterRegion::RightLowerLeg) {
            bend = boneBend(region == CharacterRegion::LeftLowerLeg
                                ? CharacterBoneId::LeftKnee
                                : CharacterBoneId::RightKnee) +
                   boneBend(region == CharacterRegion::LeftLowerLeg
                                ? CharacterBoneId::LeftAnkle
                                : CharacterBoneId::RightAnkle);
        } else if (characterRegionIsHandDigit(region)) {
            const bool left = characterRegionIsLeft(region);
            const HandParameters& hand =
                left ? profile.leftHand : profile.rightHand;
            if (region == CharacterRegion::LeftThumb ||
                region == CharacterRegion::RightThumb) {
                bend = hand.fingers[0].proximalCurl +
                       hand.fingers[0].distalCurl;
            } else {
                const uint32_t idx = static_cast<uint32_t>(region) -
                    static_cast<uint32_t>(
                        left ? CharacterRegion::LeftIndexFinger
                             : CharacterRegion::RightIndexFinger);
                const int digit =
                    std::clamp(static_cast<int>(idx) + 1, 0, 4);
                const FingerParameters& fp =
                    hand.fingers[static_cast<size_t>(digit)];
                bend = fp.proximalCurl + fp.middleCurl + fp.distalCurl;
            }
            expression *= 0.5f;
        } else if (characterRegionIsFootToes(region) ||
                   region == CharacterRegion::LeftFoot ||
                   region == CharacterRegion::RightFoot) {
            const bool left = region == CharacterRegion::LeftFootToes ||
                              region == CharacterRegion::LeftFoot;
            const FootParameters& foot =
                left ? profile.leftFoot : profile.rightFoot;
            bend = std::abs(foot.toeCurl[0]) +
                   boneBend(left ? CharacterBoneId::LeftAnkle
                                 : CharacterBoneId::RightAnkle);
        } else if (region == CharacterRegion::LeftHand ||
                   region == CharacterRegion::RightHand) {
            const HandParameters& hand =
                region == CharacterRegion::LeftHand ? profile.leftHand
                                                    : profile.rightHand;
            bend = hand.maximumCurl() +
                   boneBend(region == CharacterRegion::LeftHand
                                ? CharacterBoneId::LeftWrist
                                : CharacterBoneId::RightWrist);
        }
        wrinkleDrivers[ri] = CharacterSkinGpuSidecar::wrinkleDriverForRegion(
            profile.skin, region, clamp01(bend / 1.5f),
            clamp01(expression), profile.fat.regionThickness(region),
            postureStrain);
    }
    return wrinkleDrivers;
}

struct PackedCharacterBodyInfo {
    bool valid = false;
    CharacterSdfModel model;
    CharacterSdfPackedField field;
    uint32_t skinWordOffset = 0u;
    uint32_t surfaceGroupCount = 0u;
    uint32_t domainCount = 0u;
    uint32_t primitiveNodeCount = 0u;
    uint32_t groupNodeCount = 0u;
    uint32_t sweptCount = 0u;
    uint32_t curvedPlateCount = 0u;
    uint32_t capsuleCount = 0u;
    uint32_t ellipsoidCount = 0u;
    uint32_t roundedBoxCount = 0u;
    uint32_t visiblePrimitiveCount = 0u;
    uint32_t hairWordOffset = 0u;
    uint32_t hairStrandCount = 0u;
    uint32_t hairCandidateCount = 0u;
    uint32_t hairRejectedCount = 0u;
    uint32_t hairWordCount = 0u;
    uint32_t hairBvhNodeCount = 0u;
    float hairBuildMs = 0.0f;
    glm::vec3 hairBoundsMin{0.0f};
    glm::vec3 hairBoundsMax{0.0f};
};

bool appendCharacterFieldBody(CharacterInstance& instance,
                              const CharacterAnatomyProfile& profile,
                              const SkeletonPose& pose, float timeSeconds,
                              std::vector<glm::vec4>& words,
                              std::vector<DynamicSdfBodyGpu>& bodies,
                              PackedCharacterBodyInfo* outInfo,
                              int inspectedBone = -1,
                              uint64_t extraLayerMask = 0u,
                              int isolatedVertebraBone = -1,
                              int isolatedThoraxBone = -1,
                              int isolatedThoraxRibLevel = 0,
                              int isolatedThoraxSide = 0,
                              int isolatedPelvisBone = -1,
                              int isolatedPelvisRegion = 0,
                              int isolatedPelvisSide = 0,
                              int isolatedShoulderBone = -1,
                              int isolatedShoulderRegion = 0,
                              int isolatedShoulderSide = 0,
                              bool shoulderCrossSection = false,
                              int isolatedUpperLimbBone = -1,
                              int isolatedUpperLimbRegion = 0,
                              int isolatedUpperLimbSide = 0,
                              int isolatedUpperLimbDigit = -1,
                              bool upperLimbElbowCrossSection = false,
                              bool upperLimbWristCrossSection = false,
                              bool upperLimbCarpalTunnel = false,
                              int isolatedLowerLimbBone = -1,
                              int isolatedLowerLimbRegion = 0,
                              int isolatedLowerLimbSide = 0,
                              int isolatedLowerLimbDigit = -1,
                              bool lowerLimbHipCrossSection = false,
                              bool lowerLimbKneeCrossSection = false,
                              bool lowerLimbAnkleCrossSection = false,
                              bool lowerLimbFootCrossSection = false,
                              int isolatedSkullBone = -1,
                              int isolatedSkullRegion = 0,
                              int isolatedSkullSide = 0) {
    if (!instance.initialized()) return false;
    const uint64_t layerMask =
        (profile.effectiveLayerMask() | extraLayerMask) &
        kAllAnatomicalLayersMask;
    const CharacterVisualizationMode mode = profile.visualizationMode;
    const CharacterAnatomyDeformer& deformer =
        instance.anatomyDeformer();
    const auto& primitives = deformer.primitives();
    std::vector<CharacterPrimitive> visible;
    visible.reserve(primitives.size());
    uint32_t capsuleCount = 0u;
    uint32_t ellipsoidCount = 0u;
    uint32_t roundedBoxCount = 0u;
    uint32_t curvedPlateCount = 0u;
    uint32_t sweptCount = 0u;
    for (size_t pi = 0; pi < primitives.size(); ++pi) {
        const CharacterPrimitive& prim = primitives[pi];
        const size_t layerIndex = static_cast<size_t>(prim.layer);
        if (layerIndex >= kAnatomicalLayerCount) continue;
        if ((layerMask & anatomicalLayerBit(prim.layer)) == 0u) continue;
        if (prim.layer == AnatomicalLayer::DigestiveMucosa &&
            !characterVisualizationDigestiveMucosaAllowed(
                mode, prim.surfaceGroup))
            continue;
        const bool vertebralMode = characterVisualizationIsVertebralMode(mode);
        if (vertebralMode &&
            !characterVertebralPrimitiveAllowed(mode, prim))
            continue;
        if (isolatedVertebraBone >= 0 && vertebralMode &&
            (prim.layer == AnatomicalLayer::Bone ||
             prim.layer == AnatomicalLayer::LigamentCapsule) &&
            characterBoneIsVertebra(prim.bone) &&
            static_cast<int>(prim.bone) != isolatedVertebraBone)
            continue;
        if (isolatedVertebraBone >= 0 && vertebralMode &&
            prim.layer == AnatomicalLayer::LigamentCapsule &&
            !characterBoneIsVertebra(prim.bone))
            continue;
        const bool thoracicMode = characterVisualizationIsThoracicMode(mode);
        if (thoracicMode && !characterThoracicPrimitiveAllowed(mode, prim))
            continue;
        if (thoracicMode &&
            (isolatedThoraxBone >= 0 || isolatedThoraxRibLevel > 0 ||
             isolatedThoraxSide != 0)) {
            if (prim.layer != AnatomicalLayer::Bone) continue;
            if (isolatedThoraxBone >= 0) {
                if (static_cast<int>(prim.bone) != isolatedThoraxBone)
                    continue;
            } else if (isolatedThoraxRibLevel > 0) {
                if (!characterBoneIsRib(prim.bone) ||
                    characterRibNumber(prim.bone) !=
                        isolatedThoraxRibLevel)
                    continue;
                if (isolatedThoraxSide != 0 &&
                    characterRibSide(prim.bone) != isolatedThoraxSide)
                    continue;
            } else {
                if (characterBoneIsRib(prim.bone)) {
                    if (characterRibSide(prim.bone) != isolatedThoraxSide)
                        continue;
                } else if (prim.bone != CharacterBoneId::Sternum) {
                    continue;
                }
            }
        }
        const bool pelvicMode = characterVisualizationIsPelvicMode(mode);
        if (pelvicMode && !characterPelvicPrimitiveAllowed(mode, prim))
            continue;
        if (pelvicMode &&
            (isolatedPelvisBone >= 0 || isolatedPelvisRegion != 0 ||
             isolatedPelvisSide != 0)) {
            if (prim.layer != AnatomicalLayer::Bone) continue;
            if (isolatedPelvisBone >= 0 &&
                static_cast<int>(prim.bone) != isolatedPelvisBone)
                continue;
            if (isolatedPelvisRegion != 0) {
                const bool match =
                    (isolatedPelvisRegion == 1 &&
                     characterBoneIsIlium(prim.bone)) ||
                    (isolatedPelvisRegion == 2 &&
                     characterBoneIsIschium(prim.bone)) ||
                    (isolatedPelvisRegion == 3 &&
                     characterBoneIsPubis(prim.bone)) ||
                    (isolatedPelvisRegion == 4 &&
                     prim.bone == CharacterBoneId::Pelvis);
                if (!match) continue;
            }
            if (isolatedPelvisSide != 0 &&
                characterHipBoneSide(prim.bone) != isolatedPelvisSide)
                continue;
        }
        const bool shoulderMode = characterVisualizationIsShoulderMode(mode);
        if (shoulderMode && !characterShoulderPrimitiveAllowed(mode, prim))
            continue;
        if (shoulderMode &&
            (isolatedShoulderBone >= 0 || isolatedShoulderRegion != 0 ||
             isolatedShoulderSide != 0)) {
            if (prim.layer != AnatomicalLayer::Bone) continue;
            if (isolatedShoulderBone >= 0 &&
                static_cast<int>(prim.bone) != isolatedShoulderBone)
                continue;
            if (isolatedShoulderRegion != 0) {
                const auto part =
                    static_cast<ShoulderPart>(prim.surfaceSubId);
                bool match = false;
                switch (isolatedShoulderRegion) {
                    case 1: match = characterBoneIsClavicle(prim.bone); break;
                    case 2: match = characterBoneIsScapula(prim.bone); break;
                    case 3: match = characterBoneIsScapula(prim.bone) &&
                                CharacterShoulderGirdleGeometry::
                                    isAcromionPart(prim); break;
                    case 4: match = characterBoneIsScapula(prim.bone) &&
                                CharacterShoulderGirdleGeometry::
                                    isCoracoidPart(prim); break;
                    case 5: match = characterBoneIsScapula(prim.bone) &&
                                CharacterShoulderGirdleGeometry::
                                    isGlenoidPart(prim); break;
                    case 6: match = characterBoneIsScapula(prim.bone) &&
                                part == ShoulderPart::ScapularSpine; break;
                    default: break;
                }
                if (!match) continue;
            }
            if (isolatedShoulderSide != 0 &&
                characterShoulderBoneSide(prim.bone) != isolatedShoulderSide)
                continue;
        }
        const bool upperLimbMode = characterVisualizationIsUpperLimbMode(mode);
        if (upperLimbMode &&
            !characterUpperLimbPrimitiveAllowed(mode, prim))
            continue;
        if (upperLimbCarpalTunnel &&
            !characterUpperLimbPrimitiveAllowed(
                CharacterVisualizationMode::CarpalTunnel, prim))
            continue;
        if (upperLimbMode &&
            (isolatedUpperLimbBone >= 0 || isolatedUpperLimbRegion != 0 ||
             isolatedUpperLimbSide != 0 || isolatedUpperLimbDigit >= 0)) {
            if (prim.layer != AnatomicalLayer::Bone) continue;
            if (isolatedUpperLimbBone >= 0 &&
                static_cast<int>(prim.bone) != isolatedUpperLimbBone)
                continue;
            if (isolatedUpperLimbSide != 0 &&
                characterUpperLimbBoneSide(prim.bone) !=
                    isolatedUpperLimbSide)
                continue;
            if (isolatedUpperLimbDigit >= 0 &&
                characterHandDigit(prim.bone) != isolatedUpperLimbDigit)
                continue;
            if (isolatedUpperLimbRegion != 0) {
                bool match = false;
                switch (isolatedUpperLimbRegion) {
                    case 1:
                        match = CharacterUpperLimbGeometry::isHumerusPrimitive(
                            prim);
                        break;
                    case 2:
                        match = CharacterUpperLimbGeometry::isRadiusPrimitive(
                            prim);
                        break;
                    case 3:
                        match = CharacterUpperLimbGeometry::isUlnaPrimitive(
                            prim);
                        break;
                    case 4:
                        match = CharacterUpperLimbGeometry::isCarpalPrimitive(
                            prim);
                        break;
                    case 5:
                        match = CharacterUpperLimbGeometry::
                            isMetacarpalPrimitive(prim);
                        break;
                    case 6:
                        match = CharacterUpperLimbGeometry::isPhalanxPrimitive(
                            prim);
                        break;
                    case 7:
                        match = CharacterUpperLimbGeometry::isRadiusPrimitive(
                                    prim) ||
                                CharacterUpperLimbGeometry::isUlnaPrimitive(
                                    prim);
                        break;
                    case 8:
                        match = CharacterUpperLimbGeometry::isCarpalPrimitive(
                                    prim) ||
                                CharacterUpperLimbGeometry::isRadiusPrimitive(
                                    prim) ||
                                CharacterUpperLimbGeometry::isUlnaPrimitive(
                                    prim);
                        break;
                    case 9:
                        match = CharacterUpperLimbGeometry::isElbowJointPart(
                            prim);
                        break;
                    default:
                        break;
                }
                if (!match) continue;
            }
        }
        const bool lowerLimbMode = characterVisualizationIsLowerLimbMode(mode);
        if (lowerLimbMode &&
            !characterLowerLimbPrimitiveAllowed(mode, prim))
            continue;
        if (lowerLimbMode &&
            (isolatedLowerLimbBone >= 0 || isolatedLowerLimbRegion != 0 ||
             isolatedLowerLimbSide != 0 || isolatedLowerLimbDigit >= 0)) {
            if (prim.layer != AnatomicalLayer::Bone) continue;
            if (isolatedLowerLimbBone >= 0 &&
                static_cast<int>(prim.bone) != isolatedLowerLimbBone)
                continue;
            if (isolatedLowerLimbSide != 0 &&
                characterLowerLimbBoneSide(prim.bone) !=
                    isolatedLowerLimbSide)
                continue;
            if (isolatedLowerLimbDigit >= 0 &&
                characterFootDigit(prim.bone) != isolatedLowerLimbDigit)
                continue;
            if (isolatedLowerLimbRegion != 0) {
                bool match = false;
                switch (isolatedLowerLimbRegion) {
                    case 1:
                        match = CharacterLowerLimbGeometry::isFemurPrimitive(
                            prim);
                        break;
                    case 2:
                        match = CharacterLowerLimbGeometry::isPatellaPrimitive(
                            prim);
                        break;
                    case 3:
                        match = CharacterLowerLimbGeometry::isTibiaPrimitive(
                            prim);
                        break;
                    case 4:
                        match = CharacterLowerLimbGeometry::isFibulaPrimitive(
                            prim);
                        break;
                    case 5:
                        match = CharacterLowerLimbGeometry::isTarsalPrimitive(
                            prim);
                        break;
                    case 6:
                        match = CharacterLowerLimbGeometry::
                            isMetatarsalPrimitive(prim);
                        break;
                    case 7:
                        match = CharacterLowerLimbGeometry::
                            isFootPhalanxPrimitive(prim);
                        break;
                    case 8:
                        match = CharacterLowerLimbGeometry::
                            isTarsalPrimitive(prim) ||
                            CharacterLowerLimbGeometry::
                            isMetatarsalPrimitive(prim) ||
                            CharacterLowerLimbGeometry::
                            isFootPhalanxPrimitive(prim);
                        break;
                    case 9:
                        match = CharacterLowerLimbGeometry::isHipJointPart(
                            prim);
                        break;
                    case 10:
                        match = CharacterLowerLimbGeometry::isKneeJointPart(
                            prim) ||
                            CharacterLowerLimbGeometry::
                            isPatellaPrimitive(prim);
                        break;
                    case 11:
                        match = CharacterLowerLimbGeometry::isAnkleJointPart(
                            prim);
                        break;
                    default:
                        break;
                }
                if (!match) continue;
            }
        }
        const bool skullMode =
            mode == CharacterVisualizationMode::Skull ||
            mode == CharacterVisualizationMode::SkullAndBrain;
        if (skullMode &&
            (isolatedSkullBone >= 0 || isolatedSkullRegion != 0 ||
             isolatedSkullSide != 0)) {
            if (prim.layer != AnatomicalLayer::Bone) continue;
            const bool isSkullBone =
                prim.bone == CharacterBoneId::Skull ||
                prim.bone == CharacterBoneId::Mandible ||
                (prim.bone >= CharacterBoneId::Frontal &&
                 prim.bone <= CharacterBoneId::RightStapes) ||
                prim.bone == CharacterBoneId::Hyoid;
            if (!isSkullBone) continue;
            if (isolatedSkullBone >= 0 &&
                static_cast<int>(prim.bone) != isolatedSkullBone)
                continue;
            if (isolatedSkullRegion != 0) {
                bool match = false;
                switch (isolatedSkullRegion) {
                    case 1:
                        match = prim.bone == CharacterBoneId::Skull ||
                                prim.bone == CharacterBoneId::Frontal ||
                                prim.bone == CharacterBoneId::LeftParietal ||
                                prim.bone == CharacterBoneId::RightParietal ||
                                prim.bone == CharacterBoneId::Occipital ||
                                prim.bone == CharacterBoneId::LeftTemporal ||
                                prim.bone == CharacterBoneId::RightTemporal;
                        break;
                    case 2:
                        match = prim.bone == CharacterBoneId::Sphenoid ||
                                prim.bone == CharacterBoneId::Ethmoid ||
                                prim.bone == CharacterBoneId::Vomer ||
                                prim.bone == CharacterBoneId::LeftZygomatic ||
                                prim.bone == CharacterBoneId::RightZygomatic ||
                                prim.bone == CharacterBoneId::LeftMaxilla ||
                                prim.bone == CharacterBoneId::RightMaxilla ||
                                prim.bone == CharacterBoneId::LeftNasal ||
                                prim.bone == CharacterBoneId::RightNasal ||
                                prim.bone == CharacterBoneId::LeftLacrimal ||
                                prim.bone == CharacterBoneId::RightLacrimal ||
                                prim.bone == CharacterBoneId::LeftPalatine ||
                                prim.bone == CharacterBoneId::RightPalatine ||
                                prim.bone == CharacterBoneId::LeftInferiorNasalConcha ||
                                prim.bone == CharacterBoneId::RightInferiorNasalConcha;
                        break;
                    case 3: match = prim.bone == CharacterBoneId::Mandible; break;
                    case 4: match = prim.bone == CharacterBoneId::Hyoid; break;
                    case 5:
                        match = prim.bone >= CharacterBoneId::LeftMalleus &&
                                prim.bone <= CharacterBoneId::RightStapes;
                        break;
                    case 6:
                        match = prim.bone == CharacterBoneId::Skull ||
                                prim.bone == CharacterBoneId::Occipital ||
                                prim.bone == CharacterBoneId::Sphenoid ||
                                prim.bone == CharacterBoneId::Ethmoid ||
                                prim.bone == CharacterBoneId::LeftTemporal ||
                                prim.bone == CharacterBoneId::RightTemporal;
                        break;
                    default: break;
                }
                if (!match) continue;
            }
            if (isolatedSkullSide != 0) {
                // Paired skull bones use the standard left/right keys;
                // midline bones (Skull, Frontal, Occipital, Sphenoid,
                // Ethmoid, Vomer, Mandible, Hyoid) have no side.
                const bool isPaired =
                    prim.bone == CharacterBoneId::LeftParietal ||
                    prim.bone == CharacterBoneId::RightParietal ||
                    prim.bone == CharacterBoneId::LeftTemporal ||
                    prim.bone == CharacterBoneId::RightTemporal ||
                    prim.bone == CharacterBoneId::LeftZygomatic ||
                    prim.bone == CharacterBoneId::RightZygomatic ||
                    prim.bone == CharacterBoneId::LeftMaxilla ||
                    prim.bone == CharacterBoneId::RightMaxilla ||
                    prim.bone == CharacterBoneId::LeftNasal ||
                    prim.bone == CharacterBoneId::RightNasal ||
                    prim.bone == CharacterBoneId::LeftLacrimal ||
                    prim.bone == CharacterBoneId::RightLacrimal ||
                    prim.bone == CharacterBoneId::LeftPalatine ||
                    prim.bone == CharacterBoneId::RightPalatine ||
                    prim.bone == CharacterBoneId::LeftInferiorNasalConcha ||
                    prim.bone == CharacterBoneId::RightInferiorNasalConcha ||
                    (prim.bone >= CharacterBoneId::LeftMalleus &&
                     prim.bone <= CharacterBoneId::RightStapes);
                if (isPaired &&
                    (characterBoneIsLeft(prim.bone) ? 1 : -1) !=
                        isolatedSkullSide)
                    continue;
            }
        }
        if (!instance.isRegionVisible(prim.region)) continue;
        if (!regionAllowedByVisualization(mode, prim.region)) continue;
        if (!characterVisualizationBoneAllowed(
                mode, static_cast<uint32_t>(prim.bone)) &&
            !((vertebralMode || thoracicMode) &&
              prim.layer == AnatomicalLayer::LigamentCapsule))
            continue;
        if (inspectedBone >= 0 &&
            static_cast<uint32_t>(prim.bone) !=
                static_cast<uint32_t>(inspectedBone))
            continue;
        if (!profile.isolatedCardiopulmonaryStructure.empty() &&
            prim.layer >= AnatomicalLayer::TracheaBronchi) {
            static const std::vector<CardiopulmonaryStructure> cpStructures =
                CardiopulmonaryCatalogue::createDefaultHuman();
            const int cpIndex = CardiopulmonaryCatalogue::indexOf(
                cpStructures, profile.isolatedCardiopulmonaryStructure.c_str());
            const uint32_t cpGroup = cpIndex >= 0
                ? CharacterSurfaceGroupId::kCardiopulmonaryBase +
                      static_cast<uint32_t>(cpIndex)
                : 0u;
            if (prim.surfaceGroup != cpGroup) continue;
        }
        if (!profile.isolatedDigestiveStructure.empty() &&
            prim.layer >= AnatomicalLayer::OralDigestive) {
            static const std::vector<DigestiveStructure> dgStructures =
                DigestiveCatalogue::createDefaultHuman();
            const int dgIndex = DigestiveCatalogue::indexOf(
                dgStructures, profile.isolatedDigestiveStructure.c_str());
            const uint32_t dgGroup = dgIndex >= 0
                ? CharacterSurfaceGroupId::kDigestiveBase +
                      static_cast<uint32_t>(dgIndex)
                : 0u;
            if (prim.surfaceGroup != dgGroup) continue;
        }
        if (mode == CharacterVisualizationMode::DeepMuscles &&
            (prim.layer != AnatomicalLayer::Muscle || prim.depthLayer == 0u))
            continue;
        if (mode == CharacterVisualizationMode::SuperficialMuscles &&
            (prim.layer != AnatomicalLayer::Muscle || prim.depthLayer != 0u))
            continue;
        if (mode == CharacterVisualizationMode::IntermediateMuscles &&
            (prim.layer != AnatomicalLayer::Muscle || prim.depthLayer != 1u))
            continue;
        if (mode == CharacterVisualizationMode::MuscleLeftRight) {
            if (prim.layer != AnatomicalLayer::Muscle) continue;
            const bool leftSide = prim.center.x >= 0.0f;
            if (leftSide ? prim.depthLayer != 0u : prim.depthLayer == 0u)
                continue;
        }
        if (mode == CharacterVisualizationMode::MuscleFibers &&
            prim.layer != AnatomicalLayer::Muscle)
            continue;
        if (mode == CharacterVisualizationMode::Aponeuroses &&
            (prim.layer != AnatomicalLayer::FasciaDeep ||
             prim.connectiveClass !=
                 static_cast<uint32_t>(ConnectiveTissueClass::Aponeurosis)))
            continue;
        if (mode == CharacterVisualizationMode::ConnectiveLeftRight) {
            const bool leftSide = prim.center.x >= 0.0f;
            const auto cls = static_cast<ConnectiveTissueClass>(
                prim.connectiveClass);
            const bool leftGroup =
                cls == ConnectiveTissueClass::Tendon ||
                cls == ConnectiveTissueClass::Ligament ||
                cls == ConnectiveTissueClass::JointCapsule;
            if (leftSide != leftGroup) continue;
        }
        if (mode == CharacterVisualizationMode::ConnectiveIsolation &&
            !profile.isolatedConnectiveStructure.empty()) {
            uint32_t targetGroup = 0u;
            bool resolved = false;
            const auto tendons = TendonCatalogue::createDefaultHuman();
            for (size_t ti = 0; ti < tendons.size(); ++ti) {
                if (tendons[ti].id == profile.isolatedConnectiveStructure) {
                    targetGroup = CharacterSurfaceGroupId::tendon(
                        static_cast<uint32_t>(ti));
                    resolved = true;
                    break;
                }
            }
            if (!resolved) {
                const auto fascia = FasciaCatalogue::createDefaultHuman();
                for (size_t fi = 0; fi < fascia.size(); ++fi) {
                    if (fascia[fi].id != profile.isolatedConnectiveStructure)
                        continue;
                    targetGroup =
                        fascia[fi].layer == AnatomicalLayer::LigamentCapsule
                            ? CharacterSurfaceGroupId::ligament(
                                  static_cast<uint32_t>(fi))
                            : CharacterSurfaceGroupId::fascia(
                                  static_cast<uint32_t>(fi));
                    resolved = true;
                    break;
                }
            }
            if (resolved && prim.surfaceGroup != targetGroup) continue;
        }
        visible.push_back(prim);
        switch (prim.kind) {
            case CharacterPrimitiveKind::TaperedCapsule: ++capsuleCount; break;
            case CharacterPrimitiveKind::Ellipsoid: ++ellipsoidCount; break;
            case CharacterPrimitiveKind::Sphere: ++ellipsoidCount; break;
            case CharacterPrimitiveKind::RoundedBox: ++roundedBoxCount; break;
            case CharacterPrimitiveKind::CurvedPlate: ++curvedPlateCount; break;
            case CharacterPrimitiveKind::SweptTube: ++sweptCount; break;
            case CharacterPrimitiveKind::Count: break;
        }
    }
    // Muscle attachment and fibre-direction visualization overlays. These are
    // generated only in their inspection modes from the already posed muscle
    // primitives, so the default anatomical field and GPU word budget are
    // untouched.
    if (mode == CharacterVisualizationMode::MuscleOriginsInsertions ||
        mode == CharacterVisualizationMode::MuscleFibers) {
        const auto rotateToDirection = [](const glm::vec3& direction) {
            const glm::vec3 y(0.0f, 1.0f, 0.0f);
            const float d = std::clamp(glm::dot(y, direction), -1.0f, 1.0f);
            if (d > 0.9999f)
                return glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
            if (d < -0.9999f)
                return glm::quat(0.0f, 1.0f, 0.0f, 0.0f);
            const glm::vec3 axis =
                glm::normalize(glm::cross(y, direction));
            return glm::angleAxis(std::acos(d), axis);
        };
        const size_t baseVisible = visible.size();
        for (size_t i = 0; i < baseVisible; ++i) {
            const CharacterPrimitive& prim = visible[i];
            if (prim.layer != AnatomicalLayer::Muscle ||
                prim.kind != CharacterPrimitiveKind::SweptTube ||
                prim.sweep.size() < 3u)
                continue;
            const glm::quat rot = glm::normalize(prim.rotation);
            if (mode == CharacterVisualizationMode::MuscleOriginsInsertions) {
                const auto addMarker = [&](const CharacterSweepSample& s,
                                           const CharacterSweepSample& inward,
                                           CharacterMaterialStyle style,
                                           uint32_t groupOffset) {
                    const glm::vec3 centreLocal = rot * s.position;
                    const glm::vec3 inwardLocal = rot * inward.position;
                    glm::vec3 outward = centreLocal - inwardLocal;
                    if (glm::length(outward) > 1.0e-5f)
                        outward = glm::normalize(outward);
                    else
                        outward = rot * s.normal;
                    const float endRadius = std::max(s.radii.x, s.radii.y);
                    const float r = std::clamp(endRadius * 0.95f,
                                               0.0045f, 0.0130f);
                    CharacterPrimitive marker;
                    marker.kind = CharacterPrimitiveKind::Sphere;
                    marker.center = prim.center + centreLocal +
                                    outward * (endRadius * 0.85f + r * 0.5f);
                    marker.radii = glm::vec3(r);
                    marker.style = style;
                    marker.layer = AnatomicalLayer::Muscle;
                    marker.bone = prim.bone;
                    marker.region = prim.region;
                    marker.blendRadius = 0.0008f;
                    marker.surfaceGroup =
                        0x7000u + groupOffset +
                        static_cast<uint32_t>(i * 2u);
                    visible.push_back(marker);
                    ++ellipsoidCount;
                };
                addMarker(prim.sweep.front(), prim.sweep[1],
                          CharacterMaterialStyle::Bone, 0u);
                addMarker(prim.sweep.back(),
                          prim.sweep[prim.sweep.size() - 2u],
                          CharacterMaterialStyle::Fascia, 1u);
            } else {
                const size_t n = prim.sweep.size();
                const size_t indices[2] = {n / 3u, (2u * n) / 3u};
                for (size_t k = 0; k < 2u; ++k) {
                    const size_t idx = std::min(indices[k], n - 2u);
                    const glm::vec3 p0 = prim.center + rot *
                        prim.sweep[idx > 0u ? idx - 1u : idx].position;
                    const glm::vec3 p1 = prim.center + rot *
                        prim.sweep[std::min(idx + 1u, n - 1u)].position;
                    glm::vec3 tangent = p1 - p0;
                    if (glm::length(tangent) < 1.0e-5f) continue;
                    tangent = glm::normalize(tangent);
                    glm::vec3 normal = rot * prim.sweep[idx].normal;
                    normal -= tangent * glm::dot(normal, tangent);
                    if (glm::length(normal) < 1.0e-4f)
                        normal = glm::vec3(0.0f, 0.0f, 1.0f);
                    normal = glm::normalize(normal);
                    glm::vec3 lateral = glm::cross(tangent, normal);
                    if (glm::length(lateral) < 1.0e-4f)
                        lateral = glm::vec3(1.0f, 0.0f, 0.0f);
                    lateral = glm::normalize(lateral);
                    const float angle = glm::radians(
                        std::clamp(prim.fiberAngleDeg, 0.0f, 55.0f));
                    const glm::vec3 fiber = glm::normalize(
                        std::cos(angle) * tangent +
                        std::sin(angle) * lateral);
                    const float radial = std::max(prim.sweep[idx].radii.x,
                                                  prim.sweep[idx].radii.y);
                    const float halfLen = std::clamp(radial * 1.45f,
                                                     0.0070f, 0.030f);
                    const float radius = std::clamp(halfLen * 0.12f,
                                                    0.0012f, 0.0030f);
                    CharacterPrimitive line;
                    line.kind = CharacterPrimitiveKind::TaperedCapsule;
                    line.center = prim.center + rot * prim.sweep[idx].position +
                                  normal * (prim.sweep[idx].radii.y * 1.05f +
                                            radius * 1.4f);
                    line.rotation = rotateToDirection(fiber);
                    line.radii = glm::vec3(radius, radius * 0.8f, halfLen);
                    line.style = CharacterMaterialStyle::Tendon;
                    line.layer = AnatomicalLayer::Muscle;
                    line.bone = prim.bone;
                    line.region = prim.region;
                    line.blendRadius = 0.0006f;
                    line.surfaceGroup =
                        0x7200u + static_cast<uint32_t>(i * 2u + k);
                    visible.push_back(line);
                    ++capsuleCount;
                }
            }
        }
    }
    // Connective tissue origin/insertion attachment markers (deduplicated per
    // tendon/fascia/ligament surface group).
    if (mode == CharacterVisualizationMode::ConnectiveAttachments) {
        std::set<uint32_t> seenGroups;
        const size_t baseVisible = visible.size();
        for (size_t i = 0; i < baseVisible; ++i) {
            const CharacterPrimitive& prim = visible[i];
            if (prim.layer != AnatomicalLayer::Tendon &&
                prim.layer != AnatomicalLayer::FasciaSuperficial &&
                prim.layer != AnatomicalLayer::FasciaDeep &&
                prim.layer != AnatomicalLayer::LigamentCapsule)
                continue;
            if (!seenGroups.insert(prim.surfaceGroup).second) continue;
            const auto addAttachment = [&](const glm::vec3& point,
                                           CharacterMaterialStyle style,
                                           uint32_t groupOffset) {
                if (glm::length(point) < 1.0e-5f) return;
                CharacterPrimitive marker;
                marker.kind = CharacterPrimitiveKind::Sphere;
                marker.center = point;
                marker.radii = glm::vec3(0.0045f);
                marker.style = style;
                marker.layer = prim.layer;
                marker.bone = prim.bone;
                marker.region = prim.region;
                marker.blendRadius = 0.0006f;
                marker.surfaceGroup =
                    0x7400u + groupOffset +
                    static_cast<uint32_t>(i * 2u);
                visible.push_back(marker);
                ++ellipsoidCount;
            };
            addAttachment(prim.attachmentA, CharacterMaterialStyle::Bone, 0u);
            addAttachment(prim.attachmentB, CharacterMaterialStyle::Tendon, 1u);
        }
    }
    // Visualization-only cutaway windows for combined modes. The default
    // Complete/anatomical field is untouched (the facial CSG cut budget and
    // builder primitive contract stay unchanged); these subtractive primitives
    // exist only in the filtered GPU field of the combined inspection modes.
    const float statureScale =
        std::clamp(profile.proportions.height / 1.75f, 0.75f, 1.25f);
    if (mode == CharacterVisualizationMode::SkinSkeleton ||
        mode == CharacterVisualizationMode::SkinMuscles) {
        CharacterPrimitive cutaway;
        cutaway.kind = CharacterPrimitiveKind::Ellipsoid;
        cutaway.center = {0.015f * statureScale, 1.160f * statureScale,
                          0.145f * statureScale};
        cutaway.radii = {0.135f * statureScale, 0.285f * statureScale,
                         0.200f * statureScale};
        cutaway.style = CharacterMaterialStyle::SkinEpidermis;
        cutaway.layer = AnatomicalLayer::SkinEpidermis;
        cutaway.bone = CharacterBoneId::Chest;
        cutaway.region = CharacterRegion::Thorax;
        cutaway.blendRadius = 0.003f;
        cutaway.surfaceGroup = CharacterSurfaceGroupId::kSkinBody;
        cutaway.subtractive = true;
        visible.push_back(cutaway);
    } else if (mode == CharacterVisualizationMode::SkullAndBrain) {
        CharacterPrimitive cutaway;
        cutaway.kind = CharacterPrimitiveKind::Ellipsoid;
        cutaway.center = {0.052f * statureScale, 1.665f * statureScale,
                          0.035f * statureScale};
        cutaway.radii = {0.055f * statureScale, 0.080f * statureScale,
                         0.090f * statureScale};
        cutaway.style = CharacterMaterialStyle::Bone;
        cutaway.layer = AnatomicalLayer::Bone;
        cutaway.bone = CharacterBoneId::Skull;
        cutaway.region = CharacterRegion::Head;
        cutaway.blendRadius = 0.003f;
        cutaway.surfaceGroup = CharacterSurfaceGroupId::kSkullBone;
        cutaway.subtractive = true;
        visible.push_back(cutaway);
    } else if (mode == CharacterVisualizationMode::SkinCrossSection) {
        struct CutSpec {
            CharacterMaterialStyle style;
            AnatomicalLayer layer;
            uint32_t group;
            CharacterBoneId bone;
            CharacterRegion region;
        };
        const CutSpec cuts[] = {
            {CharacterMaterialStyle::SkinEpidermis,
             AnatomicalLayer::SkinEpidermis, CharacterSurfaceGroupId::kSkinBody,
             CharacterBoneId::Chest, CharacterRegion::Thorax},
            {CharacterMaterialStyle::SkinDermis,
             AnatomicalLayer::SkinDermis, CharacterSurfaceGroupId::kSkinDermis,
             CharacterBoneId::Chest, CharacterRegion::Thorax},
            {CharacterMaterialStyle::SkinDermis,
             AnatomicalLayer::SkinDermisPapillary,
             CharacterSurfaceGroupId::kDermisPapillary,
             CharacterBoneId::Chest, CharacterRegion::Thorax},
            {CharacterMaterialStyle::SkinDermis,
             AnatomicalLayer::SkinDermisReticular,
             CharacterSurfaceGroupId::kDermisReticular,
             CharacterBoneId::Chest, CharacterRegion::Thorax},
            {CharacterMaterialStyle::SkinEpidermis,
             AnatomicalLayer::EpidermisBasale,
             CharacterSurfaceGroupId::kEpidermisStrata,
             CharacterBoneId::Chest, CharacterRegion::Thorax},
            {CharacterMaterialStyle::SkinEpidermis,
             AnatomicalLayer::EpidermisSpinosum,
             CharacterSurfaceGroupId::kEpidermisStrata,
             CharacterBoneId::Chest, CharacterRegion::Thorax},
            {CharacterMaterialStyle::SkinEpidermis,
             AnatomicalLayer::EpidermisGranulosum,
             CharacterSurfaceGroupId::kEpidermisStrata,
             CharacterBoneId::Chest, CharacterRegion::Thorax},
            {CharacterMaterialStyle::SkinEpidermis,
             AnatomicalLayer::EpidermisCorneum,
             CharacterSurfaceGroupId::kEpidermisStrata,
             CharacterBoneId::Chest, CharacterRegion::Thorax},
            {CharacterMaterialStyle::Fat, AnatomicalLayer::SubcutaneousFat,
             CharacterSurfaceGroupId::kSubcutaneousFat,
             CharacterBoneId::Chest, CharacterRegion::Thorax},
            {CharacterMaterialStyle::Fat,
             AnatomicalLayer::DeepSubcutaneousFat,
             CharacterSurfaceGroupId::kDeepSubcutaneousFat,
             CharacterBoneId::Chest, CharacterRegion::Thorax},
            {CharacterMaterialStyle::Fascia, AnatomicalLayer::AdiposeSeptum,
             CharacterSurfaceGroupId::kAdiposeSeptum,
             CharacterBoneId::Chest, CharacterRegion::Thorax}};
        for (const CutSpec& spec : cuts) {
            CharacterPrimitive cutaway;
            cutaway.kind = CharacterPrimitiveKind::Ellipsoid;
            cutaway.center = {0.0f, 1.155f * statureScale,
                              0.130f * statureScale};
            cutaway.radii = {0.125f * statureScale, 0.130f * statureScale,
                             0.100f * statureScale};
            cutaway.style = spec.style;
            cutaway.layer = spec.layer;
            cutaway.bone = spec.bone;
            cutaway.region = spec.region;
            cutaway.blendRadius = 0.0018f;
            cutaway.surfaceGroup = spec.group;
            cutaway.subtractive = true;
            visible.push_back(cutaway);
        }
    } else if (mode == CharacterVisualizationMode::CardiopulmonaryCrossSection) {
        static const std::vector<CardiopulmonaryStructure> cpStructures =
            CardiopulmonaryCatalogue::createDefaultHuman();
        struct CpCut {
            const char* id;
            CharacterMaterialStyle style;
            AnatomicalLayer layer;
        };
        const CpCut cuts[] = {
            {"pericardium.fibrous", CharacterMaterialStyle::Pericardium,
             AnatomicalLayer::Pericardium},
            {"pericardium.serous_parietal", CharacterMaterialStyle::Pericardium,
             AnatomicalLayer::Pericardium},
            {"heart.wall.epicardium", CharacterMaterialStyle::Epicardium,
             AnatomicalLayer::HeartEpicardium},
            {"heart.wall.myocardium", CharacterMaterialStyle::Myocardium,
             AnatomicalLayer::HeartMyocardium},
            {"lung.right.middle", CharacterMaterialStyle::LungParenchyma,
             AnatomicalLayer::LungParenchyma},
            {"lung.right.upper", CharacterMaterialStyle::LungParenchyma,
             AnatomicalLayer::LungParenchyma},
            {"lung.left.upper", CharacterMaterialStyle::LungParenchyma,
             AnatomicalLayer::LungParenchyma},
            {"lung.left.lingula", CharacterMaterialStyle::LungParenchyma,
             AnatomicalLayer::LungParenchyma}};
        for (const CpCut& cut : cuts) {
            const int idx = CardiopulmonaryCatalogue::indexOf(cpStructures, cut.id);
            if (idx < 0) continue;
            CharacterPrimitive cutaway;
            cutaway.kind = CharacterPrimitiveKind::Ellipsoid;
            cutaway.center = {0.010f * statureScale, 1.325f * statureScale,
                              0.085f * statureScale};
            cutaway.radii = {0.060f * statureScale, 0.088f * statureScale,
                             0.070f * statureScale};
            cutaway.style = cut.style;
            cutaway.layer = cut.layer;
            cutaway.bone = CharacterBoneId::Chest;
            cutaway.region = CharacterRegion::Thorax;
            cutaway.blendRadius = 0.0020f;
            cutaway.surfaceGroup = CharacterSurfaceGroupId::kCardiopulmonaryBase +
                                   static_cast<uint32_t>(idx);
            cutaway.subtractive = true;
            visible.push_back(cutaway);
        }
    } else if (mode == CharacterVisualizationMode::DigestiveCrossSection) {
        static const std::vector<DigestiveStructure> dgStructures =
            DigestiveCatalogue::createDefaultHuman();
        struct DgCut {
            const char* id;
            CharacterMaterialStyle style;
            AnatomicalLayer layer;
        };
        const DgCut cuts[] = {
            {"stomach.body", CharacterMaterialStyle::StomachWall,
             AnatomicalLayer::Stomach},
            {"stomach.fundus", CharacterMaterialStyle::StomachWall,
             AnatomicalLayer::Stomach},
            {"stomach.antrum", CharacterMaterialStyle::StomachWall,
             AnatomicalLayer::Stomach},
            {"liver.right_lobe", CharacterMaterialStyle::Liver,
             AnatomicalLayer::Liver},
            {"liver.left_lobe", CharacterMaterialStyle::Liver,
             AnatomicalLayer::Liver},
            {"pancreas.body", CharacterMaterialStyle::Pancreas,
             AnatomicalLayer::Pancreas},
            {"jejunum.loops", CharacterMaterialStyle::IntestinalWall,
             AnatomicalLayer::SmallIntestine},
            {"ileum.loops", CharacterMaterialStyle::IntestinalWall,
             AnatomicalLayer::SmallIntestine},
            {"colon.ascending", CharacterMaterialStyle::IntestinalWall,
             AnatomicalLayer::LargeIntestine},
            {"colon.transverse", CharacterMaterialStyle::IntestinalWall,
             AnatomicalLayer::LargeIntestine},
            {"colon.descending", CharacterMaterialStyle::IntestinalWall,
             AnatomicalLayer::LargeIntestine},
            {"peritoneum.parietal", CharacterMaterialStyle::Fascia,
             AnatomicalLayer::PeritoneumMesentery},
            {"omentum.greater", CharacterMaterialStyle::VisceralFat,
             AnatomicalLayer::PeritoneumMesentery}};
        for (const DgCut& cut : cuts) {
            const int idx = DigestiveCatalogue::indexOf(dgStructures, cut.id);
            if (idx < 0) continue;
            CharacterPrimitive cutaway;
            cutaway.kind = CharacterPrimitiveKind::Ellipsoid;
            cutaway.center = {-0.010f * statureScale, 1.075f * statureScale,
                              0.070f * statureScale};
            cutaway.radii = {0.088f * statureScale, 0.078f * statureScale,
                             0.050f * statureScale};
            cutaway.style = cut.style;
            cutaway.layer = cut.layer;
            cutaway.bone = CharacterBoneId::Lumbar1;
            cutaway.region = CharacterRegion::Abdomen;
            cutaway.blendRadius = 0.0018f;
            cutaway.surfaceGroup = CharacterSurfaceGroupId::kDigestiveBase +
                                   static_cast<uint32_t>(idx);
            cutaway.subtractive = true;
            visible.push_back(cutaway);
        }
    } else if (mode == CharacterVisualizationMode::VertebralCanal ||
               mode == CharacterVisualizationMode::VertebralCrossSection ||
               mode == CharacterVisualizationMode::VertebralForamina) {
        // Sagittal hemisection cutaway for the vertebral canal / foramina /
        // cross-section inspection modes. One cut per spatial mobile bone
        // group (the sacrum already carries its own 8 foraminal cuts).
        for (size_t bi = 0; bi < kCharacterBoneCount; ++bi) {
            const auto bone = static_cast<CharacterBoneId>(bi);
            if (!characterBoneIsVertebra(bone)) continue;
            if (bone == CharacterBoneId::Sacrum) continue;
            CharacterPrimitive cutaway;
            cutaway.kind = CharacterPrimitiveKind::RoundedBox;
            cutaway.center = {0.105f * statureScale, 1.15f * statureScale,
                              -0.015f * statureScale};
            cutaway.radii = {0.100f * statureScale, 0.56f * statureScale,
                             0.17f * statureScale};
            cutaway.bevel = 0.0015f;
            cutaway.style = CharacterMaterialStyle::Bone;
            cutaway.layer = AnatomicalLayer::Bone;
            cutaway.bone = bone;
            cutaway.region = characterRegionForBone(bone);
            cutaway.blendRadius = 0.0012f;
            cutaway.surfaceGroup = CharacterSurfaceGroupId::bone(
                static_cast<uint32_t>(bone));
            cutaway.subtractive = true;
            visible.push_back(cutaway);
        }
    } else if (mode == CharacterVisualizationMode::ThoracicCrossSection) {
        // Sagittal hemisection cutaway of the thoracic cage: one subtractive
        // cut per rib bone group and four (3 sternal notch + 1 section) for
        // the sternum domain, all within the 8-cut GPU domain budget.
        for (size_t bi = 0; bi < kCharacterBoneCount; ++bi) {
            const auto bone = static_cast<CharacterBoneId>(bi);
            if (!characterBoneIsRib(bone) && bone != CharacterBoneId::Sternum)
                continue;
            CharacterPrimitive cutaway;
            cutaway.kind = CharacterPrimitiveKind::RoundedBox;
            cutaway.center = {0.160f * statureScale, 1.235f * statureScale,
                              0.020f * statureScale};
            cutaway.radii = {0.160f * statureScale, 0.230f * statureScale,
                             0.150f * statureScale};
            cutaway.bevel = 0.0015f;
            cutaway.style = CharacterMaterialStyle::Bone;
            cutaway.layer = AnatomicalLayer::Bone;
            cutaway.bone = bone;
            cutaway.region = CharacterRegion::Thorax;
            cutaway.blendRadius = 0.0012f;
            cutaway.surfaceGroup = CharacterSurfaceGroupId::bone(
                static_cast<uint32_t>(bone));
            cutaway.subtractive = true;
            visible.push_back(cutaway);
        }
    } else if (mode == CharacterVisualizationMode::PelvicCrossSection) {
        // Sagittal hemisection through the pelvic girdle: remove x>0 (left
        // side) for each bone group so the right hemipelvis and the cut
        // acetabular/obturator/sacroiliac cross-sections are visible.
        const std::array<CharacterBoneId, 7> pelvicBones = {
            CharacterBoneId::LeftIlium, CharacterBoneId::RightIlium,
            CharacterBoneId::LeftIschium, CharacterBoneId::RightIschium,
            CharacterBoneId::LeftPubis, CharacterBoneId::RightPubis,
            CharacterBoneId::Pelvis};
        for (CharacterBoneId bone : pelvicBones) {
            CharacterPrimitive cutaway;
            cutaway.kind = CharacterPrimitiveKind::RoundedBox;
            cutaway.center = {0.140f * statureScale, 0.880f * statureScale,
                              0.025f * statureScale};
            cutaway.radii = {0.140f * statureScale, 0.260f * statureScale,
                             0.160f * statureScale};
            cutaway.bevel = 0.0015f;
            cutaway.style = CharacterMaterialStyle::Bone;
            cutaway.layer = AnatomicalLayer::Bone;
            cutaway.bone = bone;
            cutaway.region = CharacterRegion::Pelvis;
            cutaway.blendRadius = 0.0012f;
            cutaway.surfaceGroup = CharacterSurfaceGroupId::bone(
                static_cast<uint32_t>(bone));
            cutaway.subtractive = true;
            visible.push_back(cutaway);
        }
    } else if (mode == CharacterVisualizationMode::Scapulothoracic &&
               shoulderCrossSection) {
        // Sagittal scapulothoracic cross-section: remove the lateral right
        // shoulder/rib portion beyond the mid-scapular plane so the exposed
        // cut surfaces show the scapula-to-rib gliding interval. One cut per
        // bone domain stays within the 8-cut GPU budget.
        const std::array<CharacterBoneId, 12> bones = {
            CharacterBoneId::LeftScapula, CharacterBoneId::RightScapula,
            CharacterBoneId::LeftRib2, CharacterBoneId::RightRib2,
            CharacterBoneId::LeftRib3, CharacterBoneId::RightRib3,
            CharacterBoneId::LeftRib4, CharacterBoneId::RightRib4,
            CharacterBoneId::LeftRib5, CharacterBoneId::RightRib5,
            CharacterBoneId::LeftRib6, CharacterBoneId::RightRib6};
        for (CharacterBoneId bone : bones) {
            CharacterPrimitive cutaway;
            cutaway.kind = CharacterPrimitiveKind::RoundedBox;
            cutaway.center = {-0.320f * statureScale, 1.280f * statureScale,
                              -0.020f * statureScale};
            cutaway.radii = {0.190f * statureScale, 0.340f * statureScale,
                             0.200f * statureScale};
            cutaway.bevel = 0.0015f;
            cutaway.style = CharacterMaterialStyle::Bone;
            cutaway.layer = AnatomicalLayer::Bone;
            cutaway.bone = bone;
            cutaway.region = characterRegionForBone(bone);
            cutaway.blendRadius = 0.0012f;
            cutaway.surfaceGroup = CharacterSurfaceGroupId::bone(
                static_cast<uint32_t>(bone));
            cutaway.subtractive = true;
            visible.push_back(cutaway);
        }
    } else if (mode == CharacterVisualizationMode::ElbowJoints &&
               upperLimbElbowCrossSection) {
        // Capture-only sagittal elbow cutaway removing the lateral half of
        // humerus/radius/ulna so the articular surfaces are exposed.
        const auto restWorld = instance.skeleton().restWorld();
        const std::array<CharacterBoneId, 6> bones = {
            CharacterBoneId::LeftHumerus, CharacterBoneId::LeftRadius,
            CharacterBoneId::LeftUlna, CharacterBoneId::RightHumerus,
            CharacterBoneId::RightRadius, CharacterBoneId::RightUlna};
        for (CharacterBoneId bone : bones) {
            const bool left = characterUpperLimbBoneSide(bone) > 0;
            const float sx = left ? 1.0f : -1.0f;
            const CharacterBoneId elbowBone =
                left ? CharacterBoneId::LeftElbow
                     : CharacterBoneId::RightElbow;
            const glm::vec3 elbowPos = glm::vec3(
                restWorld[static_cast<size_t>(elbowBone)][3]);
            CharacterPrimitive cutaway;
            cutaway.kind = CharacterPrimitiveKind::RoundedBox;
            cutaway.center = elbowPos +
                glm::vec3(sx * 0.030f * statureScale, 0.006f * statureScale,
                          0.0f);
            cutaway.radii = {0.032f * statureScale, 0.075f * statureScale,
                             0.080f * statureScale};
            cutaway.bevel = 0.0015f;
            cutaway.style = CharacterMaterialStyle::Bone;
            cutaway.layer = AnatomicalLayer::Bone;
            cutaway.bone = bone;
            cutaway.region = characterRegionForBone(bone);
            cutaway.blendRadius = 0.0012f;
            cutaway.surfaceGroup = CharacterSurfaceGroupId::bone(
                static_cast<uint32_t>(bone));
            cutaway.subtractive = true;
            visible.push_back(cutaway);
        }
    } else if (mode == CharacterVisualizationMode::WristJoints &&
               upperLimbWristCrossSection) {
        // Capture-only sagittal wrist cutaway removing the lateral half of
        // distal radius/ulna and all eight carpals for radiocarpal/midcarpal
        // and carpal-tunnel surface inspection.
        const auto restWorld = instance.skeleton().restWorld();
        std::array<CharacterBoneId, 10> bones = {
            CharacterBoneId::LeftRadius, CharacterBoneId::LeftUlna,
            CharacterBoneId::LeftScaphoid, CharacterBoneId::LeftLunate,
            CharacterBoneId::LeftTriquetrum, CharacterBoneId::LeftPisiform,
            CharacterBoneId::LeftTrapezium, CharacterBoneId::LeftTrapezoid,
            CharacterBoneId::LeftCapitate, CharacterBoneId::LeftHamate};
        for (int side = 0; side < 2; ++side) {
            const bool left = side == 0;
            const float sx = left ? 1.0f : -1.0f;
            std::array<CharacterBoneId, 10> sideBones = bones;
            if (!left) {
                for (CharacterBoneId& b : sideBones) {
                    switch (b) {
                        case CharacterBoneId::LeftRadius: b = CharacterBoneId::RightRadius; break;
                        case CharacterBoneId::LeftUlna: b = CharacterBoneId::RightUlna; break;
                        case CharacterBoneId::LeftScaphoid: b = CharacterBoneId::RightScaphoid; break;
                        case CharacterBoneId::LeftLunate: b = CharacterBoneId::RightLunate; break;
                        case CharacterBoneId::LeftTriquetrum: b = CharacterBoneId::RightTriquetrum; break;
                        case CharacterBoneId::LeftPisiform: b = CharacterBoneId::RightPisiform; break;
                        case CharacterBoneId::LeftTrapezium: b = CharacterBoneId::RightTrapezium; break;
                        case CharacterBoneId::LeftTrapezoid: b = CharacterBoneId::RightTrapezoid; break;
                        case CharacterBoneId::LeftCapitate: b = CharacterBoneId::RightCapitate; break;
                        case CharacterBoneId::LeftHamate: b = CharacterBoneId::RightHamate; break;
                        default: break;
                    }
                }
            }
            const CharacterBoneId wristBone =
                left ? CharacterBoneId::LeftWrist
                     : CharacterBoneId::RightWrist;
            const glm::vec3 wristPos = glm::vec3(
                restWorld[static_cast<size_t>(wristBone)][3]);
            for (CharacterBoneId bone : sideBones) {
                CharacterPrimitive cutaway;
                cutaway.kind = CharacterPrimitiveKind::RoundedBox;
                cutaway.center = wristPos +
                    glm::vec3(sx * 0.034f * statureScale,
                              -0.010f * statureScale, 0.0f);
                cutaway.radii = {0.030f * statureScale,
                                 0.065f * statureScale,
                                 0.075f * statureScale};
                cutaway.bevel = 0.0015f;
                cutaway.style = CharacterMaterialStyle::Bone;
                cutaway.layer = AnatomicalLayer::Bone;
                cutaway.bone = bone;
                cutaway.region = characterRegionForBone(bone);
                cutaway.blendRadius = 0.0012f;
                cutaway.surfaceGroup = CharacterSurfaceGroupId::bone(
                    static_cast<uint32_t>(bone));
                cutaway.subtractive = true;
                visible.push_back(cutaway);
            }
        }
    }
    // Capture-only Task 09 lower-limb cross-sections.
    if (lowerLimbHipCrossSection &&
        (mode == CharacterVisualizationMode::HipJoints ||
         mode == CharacterVisualizationMode::LowerLimbCrossSection)) {
        const auto restWorld = instance.skeleton().restWorld();
        for (CharacterBoneId bone : {CharacterBoneId::LeftFemur,
                                     CharacterBoneId::RightFemur,
                                     CharacterBoneId::LeftIlium,
                                     CharacterBoneId::RightIlium}) {
            const int side = characterLowerLimbBoneSide(bone);
            const int hipSide = side != 0 ? side : characterHipBoneSide(bone);
            const float sx = hipSide > 0 ? 1.0f : -1.0f;
            const CharacterBoneId hipBone = hipSide > 0
                ? CharacterBoneId::LeftHip : CharacterBoneId::RightHip;
            const glm::vec3 hipPos = glm::vec3(
                restWorld[static_cast<size_t>(hipBone)][3]);
            CharacterPrimitive cutaway;
            cutaway.kind = CharacterPrimitiveKind::RoundedBox;
            cutaway.center = hipPos +
                glm::vec3(sx * 0.036f * statureScale, 0.002f * statureScale,
                          0.0f);
            cutaway.radii = {0.032f * statureScale, 0.065f * statureScale,
                             0.060f * statureScale};
            cutaway.bevel = 0.0015f;
            cutaway.style = CharacterMaterialStyle::Bone;
            cutaway.layer = AnatomicalLayer::Bone;
            cutaway.bone = bone;
            cutaway.region = characterRegionForBone(bone);
            cutaway.blendRadius = 0.0012f;
            cutaway.surfaceGroup = CharacterSurfaceGroupId::bone(
                static_cast<uint32_t>(bone));
            cutaway.subtractive = true;
            visible.push_back(cutaway);
        }
    }
    if (lowerLimbKneeCrossSection &&
        (mode == CharacterVisualizationMode::KneeJoints ||
         mode == CharacterVisualizationMode::LowerLimbCrossSection)) {
        const auto restWorld = instance.skeleton().restWorld();
        for (CharacterBoneId bone : {CharacterBoneId::LeftFemur,
                                     CharacterBoneId::LeftTibia,
                                     CharacterBoneId::LeftFibula,
                                     CharacterBoneId::LeftPatella,
                                     CharacterBoneId::RightFemur,
                                     CharacterBoneId::RightTibia,
                                     CharacterBoneId::RightFibula,
                                     CharacterBoneId::RightPatella}) {
            const bool left = characterLowerLimbBoneSide(bone) > 0;
            const float sx = left ? 1.0f : -1.0f;
            const CharacterBoneId kneeBone = left
                ? CharacterBoneId::LeftKnee : CharacterBoneId::RightKnee;
            const glm::vec3 kneePos = glm::vec3(
                restWorld[static_cast<size_t>(kneeBone)][3]);
            CharacterPrimitive cutaway;
            cutaway.kind = CharacterPrimitiveKind::RoundedBox;
            cutaway.center = kneePos +
                glm::vec3(sx * 0.034f * statureScale, 0.002f * statureScale,
                          0.0f);
            cutaway.radii = {0.030f * statureScale, 0.085f * statureScale,
                             0.075f * statureScale};
            cutaway.bevel = 0.0015f;
            cutaway.style = CharacterMaterialStyle::Bone;
            cutaway.layer = AnatomicalLayer::Bone;
            cutaway.bone = bone;
            cutaway.region = characterRegionForBone(bone);
            cutaway.blendRadius = 0.0012f;
            cutaway.surfaceGroup = CharacterSurfaceGroupId::bone(
                static_cast<uint32_t>(bone));
            cutaway.subtractive = true;
            visible.push_back(cutaway);
        }
    }
    if (lowerLimbAnkleCrossSection &&
        (mode == CharacterVisualizationMode::AnkleJoints ||
         mode == CharacterVisualizationMode::LowerLimbCrossSection)) {
        const auto restWorld = instance.skeleton().restWorld();
        for (int side = 0; side < 2; ++side) {
            const bool left = side == 0;
            const float sx = left ? 1.0f : -1.0f;
            const CharacterBoneId ankleBone = left
                ? CharacterBoneId::LeftAnkle : CharacterBoneId::RightAnkle;
            const glm::vec3 anklePos = glm::vec3(
                restWorld[static_cast<size_t>(ankleBone)][3]);
            const std::array<CharacterBoneId, 4> bones = {
                left ? CharacterBoneId::LeftTibia : CharacterBoneId::RightTibia,
                left ? CharacterBoneId::LeftFibula : CharacterBoneId::RightFibula,
                left ? CharacterBoneId::LeftTalus : CharacterBoneId::RightTalus,
                left ? CharacterBoneId::LeftCalcaneus : CharacterBoneId::RightCalcaneus};
            for (CharacterBoneId bone : bones) {
                CharacterPrimitive cutaway;
                cutaway.kind = CharacterPrimitiveKind::RoundedBox;
                cutaway.center = anklePos +
                    glm::vec3(sx * 0.030f * statureScale,
                              -0.010f * statureScale, 0.0f);
                cutaway.radii = {0.028f * statureScale,
                                 0.065f * statureScale,
                                 0.070f * statureScale};
                cutaway.bevel = 0.0015f;
                cutaway.style = CharacterMaterialStyle::Bone;
                cutaway.layer = AnatomicalLayer::Bone;
                cutaway.bone = bone;
                cutaway.region = characterRegionForBone(bone);
                cutaway.blendRadius = 0.0012f;
                cutaway.surfaceGroup = CharacterSurfaceGroupId::bone(
                    static_cast<uint32_t>(bone));
                cutaway.subtractive = true;
                visible.push_back(cutaway);
            }
        }
    }
    if (lowerLimbFootCrossSection &&
        (mode == CharacterVisualizationMode::FootArches ||
         mode == CharacterVisualizationMode::LowerLimbCrossSection)) {
        const auto restWorld = instance.skeleton().restWorld();
        for (int side = 0; side < 2; ++side) {
            const bool left = side == 0;
            const float sx = left ? 1.0f : -1.0f;
            const CharacterBoneId ankleBone = left
                ? CharacterBoneId::LeftAnkle : CharacterBoneId::RightAnkle;
            const glm::vec3 anklePos = glm::vec3(
                restWorld[static_cast<size_t>(ankleBone)][3]);
            for (int i = 0; i < 7; ++i) {
                CharacterBoneId bone = CharacterBoneId::Root;
                switch (i) {
                    case 0: bone = left ? CharacterBoneId::LeftTalus : CharacterBoneId::RightTalus; break;
                    case 1: bone = left ? CharacterBoneId::LeftCalcaneus : CharacterBoneId::RightCalcaneus; break;
                    case 2: bone = left ? CharacterBoneId::LeftNavicular : CharacterBoneId::RightNavicular; break;
                    case 3: bone = left ? CharacterBoneId::LeftCuboid : CharacterBoneId::RightCuboid; break;
                    case 4: bone = left ? CharacterBoneId::LeftMedialCuneiform : CharacterBoneId::RightMedialCuneiform; break;
                    case 5: bone = left ? CharacterBoneId::LeftIntermediateCuneiform : CharacterBoneId::RightIntermediateCuneiform; break;
                    case 6: bone = left ? CharacterBoneId::LeftLateralCuneiform : CharacterBoneId::RightLateralCuneiform; break;
                    default: break;
                }
                CharacterPrimitive cutaway;
                cutaway.kind = CharacterPrimitiveKind::RoundedBox;
                cutaway.center = anklePos +
                    glm::vec3(sx * (0.055f + 0.010f * static_cast<float>(i)) * statureScale,
                              -0.025f * statureScale, 0.0f);
                cutaway.radii = {0.004f * statureScale,
                                 0.035f * statureScale,
                                 0.070f * statureScale};
                cutaway.bevel = 0.0015f;
                cutaway.style = CharacterMaterialStyle::Bone;
                cutaway.layer = AnatomicalLayer::Bone;
                cutaway.bone = bone;
                cutaway.region = characterRegionForBone(bone);
                cutaway.blendRadius = 0.0012f;
                cutaway.surfaceGroup = CharacterSurfaceGroupId::bone(
                    static_cast<uint32_t>(bone));
                cutaway.subtractive = true;
                visible.push_back(cutaway);
            }
        }
    }
    CharacterSdfModel model;
    model.build(visible, profile.morphology.effectiveSurfaceBlendScale());
    CharacterSdfPackedField field;
    std::vector<glm::vec4> localWords;
    model.packGpuWords(localWords, field);
    if (!model.valid() || !field.valid) return false;
    constexpr size_t kSkinSidecarWords = CharacterSkinGpuSidecar::kTotalWords;
    if (words.size() + localWords.size() + kSkinSidecarWords >
        kCharacterSdfMaxWords)
        return false;
    const uint32_t base = static_cast<uint32_t>(words.size());
    words.insert(words.end(), localWords.begin(), localWords.end());
    field.primitiveOffset += base;
    field.sweepOffset += base;
    field.primitiveNodeOffset += base;
    field.groupOffset += base;
    field.groupNodeOffset += base;
    const auto wrinkleDrivers = computeWrinkleDrivers(
        profile, instance.skeleton(), pose, timeSeconds);
    const std::array<CharacterNailFrame, 20> nailFrames =
        CharacterAnatomyBuilder::extractNailFrames(primitives);
    const std::array<float, 8> nailAppearance = {
        profile.leftHand.nailRoughness, profile.rightHand.nailRoughness,
        profile.leftFoot.nailRoughness, profile.rightFoot.nailRoughness,
        profile.leftHand.nailLunulaVisibility,
        profile.rightHand.nailLunulaVisibility,
        profile.leftFoot.nailLunulaVisibility,
        profile.rightFoot.nailLunulaVisibility};
    const uint32_t skinWordOffset = CharacterSkinGpuSidecar::append(
        words, profile.skin, wrinkleDrivers, nailFrames,
        characterVisualizationSkinInspectionMode(mode), &nailAppearance);
    // Compact bounded hair block appended immediately after the unchanged
    // 286-word v3 skin sidecar (offset derived as skinWordOffset + 286; the
    // 192 B body record and skin sidecar layout are untouched). Generation
    // uses the same visible epidermis primitives, pose and deterministic seed.
    uint32_t hairWordOffset = 0u;
    uint32_t hairStrandCount = 0u;
    uint32_t hairCandidateCount = 0u;
    uint32_t hairRejectedCount = 0u;
    uint32_t hairWordCount = 0u;
    uint32_t hairBvhNodeCount = 0u;
    float hairBuildMs = 0.0f;
    glm::vec3 hairBoundsMin(std::numeric_limits<float>::max());
    glm::vec3 hairBoundsMax(std::numeric_limits<float>::lowest());
    const bool hairLayerVisible =
        (layerMask & anatomicalLayerBit(AnatomicalLayer::HairClothing)) != 0u;
    std::vector<CharacterHairStrand> hairStrands;
    if (hairLayerVisible) {
        const auto hb0 = std::chrono::steady_clock::now();
        hairStrands = CharacterHairSystem::generate(
            visible, profile, instance.skeleton(), pose, timeSeconds,
            CharacterHairGpuBuffer::kMaxStrands, &hairCandidateCount,
            &hairRejectedCount);
        const auto hb1 = std::chrono::steady_clock::now();
        hairBuildMs = std::chrono::duration<float, std::milli>(hb1 - hb0)
                          .count();
        if (!hairStrands.empty()) {
            for (const CharacterHairStrand& s : hairStrands) {
                const float r = std::max({s.rootRadius, s.midRadius,
                                          s.tipRadius});
                hairBoundsMin = glm::min(
                    hairBoundsMin,
                    glm::min(s.root, glm::min(s.mid, s.tip)) - glm::vec3(r));
                hairBoundsMax = glm::max(
                    hairBoundsMax,
                    glm::max(s.root, glm::max(s.mid, s.tip)) + glm::vec3(r));
            }
            hairStrandCount = static_cast<uint32_t>(hairStrands.size());
        }
    }
    uint32_t hairOffsetOut = 0u;
    if (CharacterHairGpuBuffer::append(
            words, hairStrands, profile.hair,
            characterVisualizationHairInspectionMode(mode),
            kCharacterSdfMaxWords, hairOffsetOut)) {
        hairWordOffset = hairOffsetOut;
        CharacterHairGpuHeader hairHeader;
        if (CharacterHairGpuBuffer::decodeHeader(
                words, hairWordOffset, hairHeader)) {
            hairWordCount = hairHeader.totalWords;
            hairBvhNodeCount = hairHeader.nodeCount;
        }
    }
    DynamicSdfBodyGpu body{};
    body.posType = glm::vec4(0.0f, 0.0f, 0.0f, 0.0f);
    body.rot = glm::vec4(0.0f, 0.0f, 0.0f, 1.0f);
    glm::vec3 bodyBoundsMin = field.boundsMin;
    glm::vec3 bodyBoundsMax = field.boundsMax;
    if (hairStrandCount > 0u) {
        bodyBoundsMin = glm::min(bodyBoundsMin, hairBoundsMin);
        bodyBoundsMax = glm::max(bodyBoundsMax, hairBoundsMax);
    }
    setBodyBounds(body, bodyBoundsMin, bodyBoundsMax);
    body.shape = glm::vec4(
        static_cast<float>(field.primitiveCount),
        static_cast<float>(field.sweepCount),
        static_cast<float>(field.primitiveNodeCount),
        static_cast<float>(field.groupCount));
    body.cutMin = glm::vec4(
        static_cast<float>(field.primitiveOffset),
        static_cast<float>(field.sweepOffset),
        static_cast<float>(field.primitiveNodeOffset),
        static_cast<float>(field.groupOffset));
    body.cutMax = glm::vec4(
        static_cast<float>(field.groupNodeOffset),
        static_cast<float>(field.groupRoot),
        static_cast<float>(skinWordOffset),
        static_cast<float>(field.groupNodeCount));
    body.wall0 = glm::vec4(1.0f, 1.0f, 1.0f, 0.5f);
    body.wall1 = glm::vec4(0.25f, 0.01f, 0.005f, 0.0f);
    body.home = glm::vec4(1000.0f, 0.0f, 0.0f, 0.0f);
    body.carveCenter = glm::vec4(0.0f);
    body.meta = glm::uvec4(0x9e3779b9u, 0u, 0u,
                           DynamicSdfBodyGpu::kCharacterField);
    bodies.push_back(body);
    if (outInfo) {
        outInfo->valid = true;
        outInfo->model = model;
        outInfo->field = field;
        outInfo->skinWordOffset = skinWordOffset;
        outInfo->surfaceGroupCount = model.surfaceGroupCount();
        outInfo->domainCount = model.domainCount();
        outInfo->primitiveNodeCount = model.primitiveNodeCount();
        outInfo->groupNodeCount = model.groupNodeCount();
        outInfo->sweptCount = sweptCount;
        outInfo->curvedPlateCount = curvedPlateCount;
        outInfo->capsuleCount = capsuleCount;
        outInfo->ellipsoidCount = ellipsoidCount;
        outInfo->roundedBoxCount = roundedBoxCount;
        outInfo->visiblePrimitiveCount =
            static_cast<uint32_t>(visible.size());
        outInfo->hairWordOffset = hairWordOffset;
        outInfo->hairStrandCount = hairStrandCount;
        outInfo->hairCandidateCount = hairCandidateCount;
        outInfo->hairRejectedCount = hairRejectedCount;
        outInfo->hairWordCount = hairWordCount;
        outInfo->hairBvhNodeCount = hairBvhNodeCount;
        outInfo->hairBuildMs = hairBuildMs;
        outInfo->hairBoundsMin = hairBoundsMin;
        outInfo->hairBoundsMax = hairBoundsMax;
    }
    return true;
}

uint64_t faceHash(const FacialParameters& face) {
    uint64_t h = 1469598103934665603ull;
    auto mix = [&](float v) {
        uint32_t bits = 0u;
        std::memcpy(&bits, &v, sizeof(bits));
        h ^= bits;
        h *= 1099511628211ull;
    };
    for (float a : face.facialActions) mix(a);
    mix(face.gazeYawDeg);
    mix(face.gazePitchDeg);
    mix(face.eyelidOpenLeft);
    mix(face.eyelidOpenRight);
    mix(face.blinkLeft);
    mix(face.blinkRight);
    mix(face.jawOpen);
    mix(face.speak);
    mix(face.speechLipContact);
    mix(face.speechLabiodental);
    mix(face.speechTongueHeight);
    mix(face.speechTongueTip);
    mix(face.speechTongueRetract);
    mix(face.speechTongueExtension);
    mix(face.speechTeethVisible);
    return h;
}

CharacterVoiceProfile defaultSpeechVoice(size_t index,
                                         const std::string& name) {
    CharacterVoiceProfile profile;
    profile.id = "voice." + std::to_string(index + 1u);
    profile.name = name.empty()
        ? "Voice " + std::to_string(index + 1u) : name;
    profile.voiceIdentity = "voice-" + std::to_string(index + 1u);
    static const float kDefaultPitch[4] = {120.0f, 168.0f, 146.0f, 192.0f};
    profile.basePitchHz = kDefaultPitch[index % 4u];
    profile.language = "en";
    profile.accent = "neutral";
    profile.provider = "builtin";
    profile.sanitize();
    return profile;
}

}  // namespace

HumanCharacterStudioController::HumanCharacterStudioController() = default;
HumanCharacterStudioController::~HumanCharacterStudioController() = default;

void HumanCharacterStudioController::clear() {
    character_ = CharacterInstance{};
    library_.clear();
    bodies_.clear();
    characterWords_.clear();
    characterFieldModel_.clear();
    editProfile_ = CharacterAnatomyProfile::defaultHuman();
    document_ = nullptr;
    configured_ = false;
    poseDirty_ = true;
    profileDirty_ = false;
    activationDirty_ = false;
    bodiesDirty_ = true;
    breathingDriven_ = false;
    breathing_ = 0.0f;
    jawOpen_ = 0.0f;
    leftEyeBlink_ = 0.0f;
    rightEyeBlink_ = 0.0f;
    sceneTimeSeconds_ = 0.0f;
    lastUpdateTime_ = -1.0e9f;
    lastUploadedVersion_ = ~uint64_t{0};
    activation_.clear();
    activationChannelValues_.clear();
    for (auto& side : gestureWeights_) side.fill(0.0f);
    muscles_.clear();
    tendons_.clear();
    fascia_.clear();
    landmarks_.clear();
    cameras_.clear();
    validationCameraIndex_ = 0;
    diagnostics_ = CharacterDiagnostics{};
    intersectionReport_.clear();
    lastPoseCorrectionCount_ = 0u;
    interactionRuntime_ = CharacterInteractionRuntime{};
    interactionIntent_ = CharacterInteractionIntent{};
    interactionEnvironment_.clear();
    interactionSample_ = CharacterInteractionSample{};
    locomotionIntent_ = CharacterLocomotionIntent{};
    locomotionGround_ = CharacterGroundSurface{};
    locomotionSample_ = CharacterLocomotionSample{};
    interactionObjectOverrides_.clear();
    locomotionEnabled_ = false;
    socialCharacters_.clear();
    socialEditProfiles_.clear();
    socialParticipantConfigs_.clear();
    socialCharacterActive_.clear();
    socialFaceHashes_.clear();
    socialConfig_ = CharacterSocialInteractionConfig{};
    socialRuntime_ = CharacterSocialRuntime{};
    socialSpeechCues_.clear();
    socialEvents_.clear();
    socialPlaybackMeta_.clear();
    socialEnabled_ = false;
    if (speechAudioBackend_) speechAudioBackend_->stopAll();
    speechRuntime_.clear();
    speechRecognition_ = SpeechRecognitionService{};
    speechVoiceProfiles_.clear();
    speechSceneDialogue_.clear();
    speechEnabled_ = false;
    speechSceneConfigured_ = false;
}

bool HumanCharacterStudioController::configure(const SceneDocument* document) {
    if (configured_ && document_ == document) return true;
    clear();
    document_ = document;
    library_.createDefaultHumanTemplates();

    CharacterDefinition definition = CharacterDefinition::defaultHuman();
    if (document) {
        if (const geojson::Value* node = document->configObject("character");
            node && node->isObject()) {
            std::string parseError;
            if (!definition.fromJson(*node, &parseError)) {
                std::cerr << "[HumanCharacter] scene character configuration "
                             "fallback: " << parseError << std::endl;
                definition = CharacterDefinition::defaultHuman();
            }
        }
    }
    std::string initError;
    if (!character_.initialize(definition, library_, &initError)) {
        std::cerr << "[HumanCharacter] initialization failed: "
                  << initError << std::endl;
        clear();
        return false;
    }
    // Relaxed standing rest pose for the interactive scene (the walking
    // animation supplies full joint tracks when active).
    SkeletonPose& pose = character_.pose();
    pose.localRotations[static_cast<size_t>(CharacterBoneId::LeftShoulder)] =
        glm::angleAxis(0.075f, glm::vec3(0.0f, 0.0f, 1.0f));
    pose.localRotations[static_cast<size_t>(CharacterBoneId::RightShoulder)] =
        glm::angleAxis(-0.075f, glm::vec3(0.0f, 0.0f, 1.0f));
    pose.localRotations[static_cast<size_t>(CharacterBoneId::LeftElbow)] =
        glm::angleAxis(-0.18f, glm::vec3(1.0f, 0.0f, 0.0f));
    pose.localRotations[static_cast<size_t>(CharacterBoneId::RightElbow)] =
        glm::angleAxis(-0.18f, glm::vec3(1.0f, 0.0f, 0.0f));

    editProfile_ = character_.anatomyProfile();
    editProfile_.sanitize();
    if (const char* profileEnv = std::getenv("VULKAN_HUMAN_ANATOMY_PROFILE")) {
        SkeletalProfilePreset preset = SkeletalProfilePreset::Custom;
        if (skeletalProfilePresetFromKey(profileEnv, preset)) {
            editProfile_.applySkeletalPreset(preset);
            std::string profileError;
            if (!character_.setAnatomyProfile(editProfile_, &profileError,
                                              kAllCharacterRegionsMask)) {
                std::cerr << "[HumanCharacter] profile override failed: "
                          << profileError << std::endl;
            }
        }
    }
    captureExtraLayerMask_ = 0u;
    if (const char* extraEnv = std::getenv(
            "VULKAN_HUMAN_ANATOMY_EXTRA_LAYERS"); extraEnv && *extraEnv) {
        const auto addLayer = [&](AnatomicalLayer l) {
            captureExtraLayerMask_ |= anatomicalLayerBit(l);
        };
        const auto addRange = [&](AnatomicalLayer first, AnatomicalLayer last) {
            for (uint32_t l = static_cast<uint32_t>(first);
                 l <= static_cast<uint32_t>(last); ++l)
                addLayer(static_cast<AnatomicalLayer>(l));
        };
        std::string tokens(extraEnv);
        size_t start = 0;
        while (start <= tokens.size()) {
            const size_t end = tokens.find_first_of(",+", start);
            std::string token = tokens.substr(
                start, end == std::string::npos ? std::string::npos
                                                : end - start);
            while (!token.empty() &&
                   std::isspace(static_cast<unsigned char>(token.front())))
                token.erase(token.begin());
            while (!token.empty() &&
                   std::isspace(static_cast<unsigned char>(token.back())))
                token.pop_back();
            if (token == "body-context" || token == "body") {
                addLayer(AnatomicalLayer::Bone);
                addLayer(AnatomicalLayer::Muscle);
                addLayer(AnatomicalLayer::Tendon);
                addLayer(AnatomicalLayer::FasciaSuperficial);
                addLayer(AnatomicalLayer::FasciaDeep);
                addLayer(AnatomicalLayer::LigamentCapsule);
                addLayer(AnatomicalLayer::SubcutaneousFat);
                addLayer(AnatomicalLayer::DeepSubcutaneousFat);
                addLayer(AnatomicalLayer::SkinEpidermis);
                addLayer(AnatomicalLayer::SkinDermis);
            } else if (token == "digestive-all" || token == "digestive") {
                addRange(AnatomicalLayer::OralDigestive,
                         AnatomicalLayer::PeritoneumParietal);
            } else if (token == "cardiopulmonary-all" ||
                       token == "cardiopulmonary") {
                addRange(AnatomicalLayer::TracheaBronchi,
                         AnatomicalLayer::CirculationFlow);
            } else {
                AnatomicalLayer layer;
                if (!token.empty() && anatomicalLayerFromKey(token.c_str(), layer))
                    addLayer(layer);
            }
            if (end == std::string::npos) break;
            start = end + 1u;
        }
        captureExtraLayerMask_ &= kAllAnatomicalLayersMask;
        std::cout << "[HumanCharacter] capture extra layers mask="
                  << captureExtraLayerMask_ << " env=" << extraEnv << std::endl;
    }
    isolatedVertebraBone_ = -1;
    if (const char* vertebraEnv = std::getenv(
            "VULKAN_HUMAN_ANATOMY_VERTEBRA_ISOLATE");
        vertebraEnv && *vertebraEnv) {
        CharacterBoneId bone = CharacterBoneId::Root;
        if (!characterBoneFromKey(vertebraEnv, bone)) {
            for (size_t i = 0; i < kCharacterBoneCount; ++i) {
                const auto candidate = static_cast<CharacterBoneId>(i);
                if (characterBoneIsVertebra(candidate) &&
                    characterBoneDisplayName(candidate) == vertebraEnv) {
                    bone = candidate;
                    break;
                }
            }
        }
        if (characterBoneIsVertebra(bone)) {
            isolatedVertebraBone_ = static_cast<int>(bone);
            std::cout << "[HumanCharacter] isolated vertebra bone=\""
                      << characterBoneKey(bone) << "\"" << std::endl;
        }
    }
    isolatedThoraxBone_ = -1;
    isolatedThoraxRibLevel_ = 0;
    isolatedThoraxSide_ = 0;
    const auto parseThoraxSideToken = [](std::string token) {
        std::transform(token.begin(), token.end(), token.begin(),
                       [](unsigned char c) {
                           return static_cast<char>(std::tolower(c));
                       });
        if (token == "left" || token == ".left" || token == "_left" ||
            token == "l")
            return 1;
        if (token == "right" || token == ".right" || token == "_right" ||
            token == "r")
            return -1;
        return 0;
    };
    const auto applyThoraxIsolateToken = [&](std::string token) {
        std::transform(token.begin(), token.end(), token.begin(),
                       [](unsigned char c) {
                           return static_cast<char>(std::tolower(c));
                       });
        if (token.empty()) return;
        const int sideOnly = parseThoraxSideToken(token);
        if (sideOnly != 0) {
            isolatedThoraxSide_ = sideOnly;
            return;
        }
        // Normalize rib aliases: rib5, rib.5, rib_5, rib5.left, rib.5.right.
        int side = 0;
        std::string baseToken = token;
        const size_t dot = baseToken.rfind('.');
        if (dot != std::string::npos &&
            dot + 1 < baseToken.size()) {
            const int s = parseThoraxSideToken(baseToken.substr(dot));
            if (s != 0) {
                side = s;
                baseToken = baseToken.substr(0, dot);
            }
        }
        if (baseToken.rfind("rib", 0) == 0) {
            std::string digits;
            for (size_t i = 3; i < baseToken.size(); ++i) {
                const char c = baseToken[i];
                if (std::isdigit(static_cast<unsigned char>(c)))
                    digits.push_back(c);
                else if (c != '.' && c != '_' && c != '-') {
                    digits.clear();
                    break;
                }
            }
            if (!digits.empty()) {
                const int level = std::atoi(digits.c_str());
                if (level >= 1 && level <= 12) {
                    isolatedThoraxRibLevel_ = level;
                    if (side != 0) isolatedThoraxSide_ = side;
                    return;
                }
            }
        }
        CharacterBoneId bone = CharacterBoneId::Root;
        bool found = characterBoneFromKey(token.c_str(), bone);
        if (!found) {
            for (size_t i = 0; i < kCharacterBoneCount; ++i) {
                const auto candidate = static_cast<CharacterBoneId>(i);
                if (!characterBoneIsRib(candidate) &&
                    candidate != CharacterBoneId::Sternum)
                    continue;
                std::string display = characterBoneDisplayName(candidate);
                std::transform(display.begin(), display.end(), display.begin(),
                               [](unsigned char c) {
                                   return static_cast<char>(std::tolower(c));
                               });
                if (display == token) {
                    bone = candidate;
                    found = true;
                    break;
                }
            }
        }
        if (found &&
            (characterBoneIsRib(bone) ||
             bone == CharacterBoneId::Sternum)) {
            isolatedThoraxBone_ = static_cast<int>(bone);
        }
    };
    if (const char* thoraxEnv = std::getenv(
            "VULKAN_HUMAN_ANATOMY_THORAX_ISOLATE");
        thoraxEnv && *thoraxEnv) {
        std::string value(thoraxEnv);
        size_t startPos = 0;
        while (startPos <= value.size()) {
            const size_t comma = value.find(',', startPos);
            const std::string token = value.substr(
                startPos, comma == std::string::npos
                               ? std::string::npos
                               : comma - startPos);
            applyThoraxIsolateToken(token);
            if (comma == std::string::npos) break;
            startPos = comma + 1;
        }
    }
    if (const char* sideEnv = std::getenv(
            "VULKAN_HUMAN_ANATOMY_THORACIC_SIDE");
        sideEnv && *sideEnv) {
        applyThoraxIsolateToken(sideEnv);
    }
    if (isolatedThoraxBone_ >= 0 || isolatedThoraxRibLevel_ > 0 ||
        isolatedThoraxSide_ != 0) {
        std::cout << "[HumanCharacter] isolated thorax bone="
                  << isolatedThoraxBone_ << " ribLevel="
                  << isolatedThoraxRibLevel_ << " side="
                  << isolatedThoraxSide_ << std::endl;
    }
    isolatedPelvisBone_ = -1;
    isolatedPelvisRegion_ = 0;
    isolatedPelvisSide_ = 0;
    const auto parsePelvicSideToken = [](std::string token) {
        std::transform(token.begin(), token.end(), token.begin(),
                       [](unsigned char c) {
                           return static_cast<char>(std::tolower(c));
                       });
        if (token == "left" || token == ".left" || token == "_left" ||
            token == "-left" || token == "l")
            return 1;
        if (token == "right" || token == ".right" || token == "_right" ||
            token == "-right" || token == "r")
            return -1;
        return 0;
    };
    const auto applyPelvisIsolateToken = [&](std::string token) {
        std::transform(token.begin(), token.end(), token.begin(),
                       [](unsigned char c) {
                           return static_cast<char>(std::tolower(c));
                       });
        if (token.empty()) return;
        const int sideOnly = parsePelvicSideToken(token);
        if (sideOnly != 0) {
            isolatedPelvisSide_ = sideOnly;
            return;
        }
        int side = 0;
        std::string baseToken = token;
        for (const char* prefix : {"left-", "left_"}) {
            if (baseToken.rfind(prefix, 0) == 0) {
                side = 1;
                baseToken = baseToken.substr(std::string(prefix).size());
                break;
            }
        }
        if (side == 0) {
            for (const char* prefix : {"right-", "right_"}) {
                if (baseToken.rfind(prefix, 0) == 0) {
                    side = -1;
                    baseToken = baseToken.substr(std::string(prefix).size());
                    break;
                }
            }
        }
        const size_t dot = baseToken.rfind('.');
        if (dot != std::string::npos && dot + 1 < baseToken.size()) {
            const int s = parsePelvicSideToken(baseToken.substr(dot));
            if (s != 0) {
                side = s;
                baseToken = baseToken.substr(0, dot);
            }
        }
        int region = 0;
        if (baseToken == "ilium") region = 1;
        else if (baseToken == "ischium") region = 2;
        else if (baseToken == "pubis") region = 3;
        else if (baseToken == "symphysis" || baseToken == "pelvis") region = 4;
        if (region != 0) {
            isolatedPelvisRegion_ = region;
            if (side != 0) isolatedPelvisSide_ = side;
            return;
        }
        CharacterBoneId bone = CharacterBoneId::Root;
        bool found = characterBoneFromKey(token.c_str(), bone);
        if (!found) {
            for (size_t i = 0; i < kCharacterBoneCount; ++i) {
                const auto candidate = static_cast<CharacterBoneId>(i);
                if (!characterBoneIsHipBone(candidate) &&
                    candidate != CharacterBoneId::Pelvis &&
                    candidate != CharacterBoneId::Sacrum &&
                    candidate != CharacterBoneId::Coccyx)
                    continue;
                std::string display = characterBoneDisplayName(candidate);
                std::transform(display.begin(), display.end(), display.begin(),
                               [](unsigned char c) {
                                   return static_cast<char>(std::tolower(c));
                               });
                if (display == token) {
                    bone = candidate;
                    found = true;
                    break;
                }
            }
        }
        if (found &&
            (characterBoneIsHipBone(bone) ||
             bone == CharacterBoneId::Pelvis ||
             bone == CharacterBoneId::Sacrum ||
             bone == CharacterBoneId::Coccyx)) {
            isolatedPelvisBone_ = static_cast<int>(bone);
        }
    };
    if (const char* pelvisEnv = std::getenv(
            "VULKAN_HUMAN_ANATOMY_PELVIS_ISOLATE");
        pelvisEnv && *pelvisEnv) {
        std::string value(pelvisEnv);
        size_t startPos = 0;
        while (startPos <= value.size()) {
            const size_t comma = value.find(',', startPos);
            const std::string token = value.substr(
                startPos, comma == std::string::npos
                               ? std::string::npos
                               : comma - startPos);
            applyPelvisIsolateToken(token);
            if (comma == std::string::npos) break;
            startPos = comma + 1;
        }
    }
    if (const char* sideEnv = std::getenv(
            "VULKAN_HUMAN_ANATOMY_PELVIC_SIDE");
        sideEnv && *sideEnv) {
        applyPelvisIsolateToken(sideEnv);
    }
    if (isolatedPelvisBone_ >= 0 || isolatedPelvisRegion_ != 0 ||
        isolatedPelvisSide_ != 0) {
        std::cout << "[HumanCharacter] isolated pelvis bone="
                  << isolatedPelvisBone_ << " region="
                  << isolatedPelvisRegion_ << " side="
                  << isolatedPelvisSide_ << std::endl;
    }
    isolatedShoulderBone_ = -1;
    isolatedShoulderRegion_ = 0;
    isolatedShoulderSide_ = 0;
    shoulderCrossSection_ = false;
    const auto parseShoulderSideToken = [](std::string token) {
        std::transform(token.begin(), token.end(), token.begin(),
                       [](unsigned char c) {
                           return static_cast<char>(std::tolower(c));
                       });
        if (token == "left" || token == ".left" || token == "_left" ||
            token == "-left" || token == "l")
            return 1;
        if (token == "right" || token == ".right" || token == "_right" ||
            token == "-right" || token == "r")
            return -1;
        return 0;
    };
    const auto applyShoulderIsolateToken = [&](std::string token) {
        std::transform(token.begin(), token.end(), token.begin(),
                       [](unsigned char c) {
                           return static_cast<char>(std::tolower(c));
                       });
        if (token.empty()) return;
        const int sideOnly = parseShoulderSideToken(token);
        if (sideOnly != 0) {
            isolatedShoulderSide_ = sideOnly;
            return;
        }
        int side = 0;
        std::string baseToken = token;
        for (const char* prefix : {"left-", "left_"}) {
            if (baseToken.rfind(prefix, 0) == 0) {
                side = 1;
                baseToken = baseToken.substr(std::string(prefix).size());
                break;
            }
        }
        if (side == 0) {
            for (const char* prefix : {"right-", "right_"}) {
                if (baseToken.rfind(prefix, 0) == 0) {
                    side = -1;
                    baseToken = baseToken.substr(std::string(prefix).size());
                    break;
                }
            }
        }
        const size_t dot = baseToken.rfind('.');
        if (dot != std::string::npos && dot + 1 < baseToken.size()) {
            const int s = parseShoulderSideToken(baseToken.substr(dot));
            if (s != 0) {
                side = s;
                baseToken = baseToken.substr(0, dot);
            }
        }
        int region = 0;
        if (baseToken == "clavicle") region = 1;
        else if (baseToken == "scapula") region = 2;
        else if (baseToken == "acromion") region = 3;
        else if (baseToken == "coracoid") region = 4;
        else if (baseToken == "glenoid") region = 5;
        else if (baseToken == "spine" || baseToken == "scapular_spine")
            region = 6;
        if (region != 0) {
            isolatedShoulderRegion_ = region;
            if (side != 0) isolatedShoulderSide_ = side;
            return;
        }
        CharacterBoneId bone = CharacterBoneId::Root;
        bool found = characterBoneFromKey(token.c_str(), bone);
        if (!found) {
            for (size_t i = 0; i < kCharacterBoneCount; ++i) {
                const auto candidate = static_cast<CharacterBoneId>(i);
                if (!characterBoneIsShoulderGirdleBone(candidate)) continue;
                std::string display = characterBoneDisplayName(candidate);
                std::transform(display.begin(), display.end(), display.begin(),
                               [](unsigned char c) {
                                   return static_cast<char>(std::tolower(c));
                               });
                if (display == token) {
                    bone = candidate;
                    found = true;
                    break;
                }
            }
        }
        if (found && characterBoneIsShoulderGirdleBone(bone)) {
            isolatedShoulderBone_ = static_cast<int>(bone);
            if (side != 0) isolatedShoulderSide_ = side;
        }
    };
    if (const char* shoulderEnv = std::getenv(
            "VULKAN_HUMAN_ANATOMY_SHOULDER_ISOLATE");
        shoulderEnv && *shoulderEnv) {
        std::string value(shoulderEnv);
        size_t startPos = 0;
        while (startPos <= value.size()) {
            const size_t comma = value.find(',', startPos);
            const std::string token = value.substr(
                startPos, comma == std::string::npos
                               ? std::string::npos
                               : comma - startPos);
            applyShoulderIsolateToken(token);
            if (comma == std::string::npos) break;
            startPos = comma + 1;
        }
    }
    if (const char* sideEnv = std::getenv(
            "VULKAN_HUMAN_ANATOMY_SHOULDER_SIDE");
        sideEnv && *sideEnv) {
        applyShoulderIsolateToken(sideEnv);
    }
    if (const char* sectionEnv = std::getenv(
            "VULKAN_HUMAN_ANATOMY_SHOULDER_CROSS_SECTION");
        sectionEnv && *sectionEnv && std::atoi(sectionEnv) != 0) {
        shoulderCrossSection_ = true;
    }
    if (const char* detailEnv = std::getenv(
            "VULKAN_HUMAN_ANATOMY_DETAIL");
        detailEnv && *detailEnv) {
        const float detail = std::clamp(
            static_cast<float>(std::atof(detailEnv)), 0.25f, 1.0f);
        if (std::abs(detail - editProfile_.anatomyDetail) > 1.0e-4f) {
            editProfile_.anatomyDetail = detail;
            std::string profileError;
            if (!character_.setAnatomyProfile(editProfile_, &profileError,
                                              kAllCharacterRegionsMask)) {
                std::cerr << "[HumanCharacter] detail override failed: "
                          << profileError << std::endl;
            }
        }
    }
    if (isolatedShoulderBone_ >= 0 || isolatedShoulderRegion_ != 0 ||
        isolatedShoulderSide_ != 0 || shoulderCrossSection_) {
        std::cout << "[HumanCharacter] isolated shoulder bone="
                  << isolatedShoulderBone_ << " region="
                  << isolatedShoulderRegion_ << " side="
                  << isolatedShoulderSide_ << " crossSection="
                  << shoulderCrossSection_ << std::endl;
    }
    isolatedSkullBone_ = -1;
    isolatedSkullRegion_ = 0;
    isolatedSkullSide_ = 0;
    if (const char* skullEnv = std::getenv(
            "VULKAN_HUMAN_ANATOMY_SKULL_ISOLATE");
        skullEnv && *skullEnv) {
        const auto parseSkullSide = [](std::string token) {
            std::transform(token.begin(), token.end(), token.begin(),
                           [](unsigned char c) {
                               return static_cast<char>(std::tolower(c));
                           });
            if (token == "left" || token == ".left" || token == "_left" ||
                token == "-left" || token == "l")
                return 1;
            if (token == "right" || token == ".right" || token == "_right" ||
                token == "-right" || token == "r")
                return -1;
            return 0;
        };
        std::string value(skullEnv);
        size_t startPos = 0;
        while (startPos <= value.size()) {
            const size_t comma = value.find(',', startPos);
            std::string token = value.substr(
                startPos, comma == std::string::npos ? std::string::npos
                                                     : comma - startPos);
            std::transform(token.begin(), token.end(), token.begin(),
                           [](unsigned char c) {
                               return static_cast<char>(std::tolower(c));
                           });
            while (!token.empty() &&
                   std::isspace(static_cast<unsigned char>(token.front())))
                token.erase(token.begin());
            while (!token.empty() &&
                   std::isspace(static_cast<unsigned char>(token.back())))
                token.pop_back();
            if (!token.empty()) {
                const int sideOnly = parseSkullSide(token);
                if (sideOnly != 0) {
                    isolatedSkullSide_ = sideOnly;
                } else {
                    int side = 0;
                    std::string baseToken = token;
                    for (const char* prefix : {"left-", "left_"}) {
                        if (baseToken.rfind(prefix, 0) == 0) {
                            side = 1;
                            baseToken = baseToken.substr(std::strlen(prefix));
                            break;
                        }
                    }
                    if (side == 0) {
                        for (const char* prefix : {"right-", "right_"}) {
                            if (baseToken.rfind(prefix, 0) == 0) {
                                side = -1;
                                baseToken = baseToken.substr(std::strlen(prefix));
                                break;
                            }
                        }
                    }
                    const size_t dot = baseToken.rfind('.');
                    if (dot != std::string::npos && dot + 1 < baseToken.size()) {
                        const int s = parseSkullSide(baseToken.substr(dot));
                        if (s != 0) {
                            side = s;
                            baseToken = baseToken.substr(0, dot);
                        }
                    }
                    int region = 0;
                    if (baseToken == "vault" || baseToken == "cranium" ||
                        baseToken == "neurocranium")
                        region = 1;
                    else if (baseToken == "face" ||
                             baseToken == "viscerocranium")
                        region = 2;
                    else if (baseToken == "mandible" || baseToken == "jaw")
                        region = 3;
                    else if (baseToken == "hyoid")
                        region = 4;
                    else if (baseToken == "ossicles" ||
                             baseToken == "auditory_ossicles")
                        region = 5;
                    else if (baseToken == "basicranium" ||
                             baseToken == "base")
                        region = 6;
                    if (region != 0) {
                        isolatedSkullRegion_ = region;
                        if (side != 0) isolatedSkullSide_ = side;
                    } else {
                        CharacterBoneId bone = CharacterBoneId::Root;
                        // Exact bone keys (e.g. skeleton.ear.malleus.left)
                        // already carry their side suffix; try the full
                        // lower-cased token before side stripping.
                        bool found = characterBoneFromKey(token.c_str(), bone) ||
                                     characterBoneFromKey(baseToken.c_str(), bone);
                        if (!found) {
                            for (size_t i = 0; i < kCharacterBoneCount; ++i) {
                                const auto candidate =
                                    static_cast<CharacterBoneId>(i);
                                std::string display =
                                    characterBoneDisplayName(candidate);
                                std::transform(display.begin(), display.end(),
                                               display.begin(),
                                               [](unsigned char c) {
                                                   return static_cast<char>(
                                                       std::tolower(c));
                                               });
                                if (display == baseToken) {
                                    bone = candidate;
                                    found = true;
                                    break;
                                }
                            }
                        }
                        const bool skullBone =
                            bone == CharacterBoneId::Skull ||
                            bone == CharacterBoneId::Mandible ||
                            (bone >= CharacterBoneId::Frontal &&
                             bone <= CharacterBoneId::RightStapes) ||
                            bone == CharacterBoneId::Hyoid;
                        if (found && skullBone) {
                            isolatedSkullBone_ = static_cast<int>(bone);
                            if (side != 0) isolatedSkullSide_ = side;
                        }
                    }
                }
            }
            if (comma == std::string::npos) break;
            startPos = comma + 1;
        }
    }
    if (isolatedSkullBone_ >= 0 || isolatedSkullRegion_ != 0 ||
        isolatedSkullSide_ != 0) {
        std::cout << "[HumanCharacter] isolated skull bone="
                  << isolatedSkullBone_ << " region="
                  << isolatedSkullRegion_ << " side="
                  << isolatedSkullSide_ << std::endl;
    }
    if (const char* bodyTypeEnv = std::getenv(
            "VULKAN_HUMAN_ANATOMY_BODY_TYPE")) {
        BodyTypePreset preset = BodyTypePreset::Average;
        if (bodyTypePresetFromKey(bodyTypeEnv, preset)) {
            editProfile_.applyBodyType(preset);
            std::string profileError;
            if (!character_.setAnatomyProfile(editProfile_, &profileError,
                                              kAllCharacterRegionsMask)) {
                std::cerr << "[HumanCharacter] body-type override failed: "
                          << profileError << std::endl;
            }
        }
    }
    if (const char* motionEnv = std::getenv(
            "VULKAN_HUMAN_ANATOMY_SHOULDER_MOTION");
        motionEnv && *motionEnv) {
        ShoulderGirdleMotion motion;
        std::string tokens(motionEnv);
        size_t start = 0;
        bool any = false;
        while (start <= tokens.size()) {
            const size_t end = tokens.find_first_of(",+", start);
            std::string token = tokens.substr(
                start, end == std::string::npos ? std::string::npos
                                                : end - start);
            std::transform(token.begin(), token.end(), token.begin(),
                           [](unsigned char c) {
                               return static_cast<char>(std::tolower(c));
                           });
            if (token == "elevation") { motion.elevationDeg = 25.0f; any = true; }
            else if (token == "depression") { motion.elevationDeg = -20.0f; any = true; }
            else if (token == "protraction") { motion.protractionDeg = 25.0f; any = true; }
            else if (token == "retraction") { motion.protractionDeg = -20.0f; any = true; }
            else if (token == "scapular-rotation" || token == "upward-rotation") {
                motion.upwardRotationDeg = 25.0f; any = true;
            }
            else if (token == "flexion") { motion.flexionDeg = 60.0f; any = true; }
            else if (token == "extension") { motion.flexionDeg = -40.0f; any = true; }
            else if (token == "abduction") { motion.abductionDeg = 70.0f; any = true; }
            else if (token == "adduction") { motion.abductionDeg = -20.0f; any = true; }
            else if (token == "internal-rotation") {
                motion.internalRotationDeg = 45.0f; any = true;
            }
            else if (token == "external-rotation") {
                motion.internalRotationDeg = -45.0f; any = true;
            }
            else if (token == "combined") {
                motion.elevationDeg = 20.0f;
                motion.protractionDeg = 15.0f;
                motion.upwardRotationDeg = 15.0f;
                motion.flexionDeg = 50.0f;
                motion.abductionDeg = 40.0f;
                motion.internalRotationDeg = 20.0f;
                any = true;
            }
            if (end == std::string::npos) break;
            start = end + 1;
        }
        if (any) {
            shoulderMotion_ = motion;
            hasShoulderMotion_ = true;
            character_.pose() = CharacterShoulderGirdleArticulation::apply(
                character_.skeleton(), character_.anatomyProfile(),
                character_.pose(), motion, true, true);
            std::cout << "[HumanCharacter] shoulder motion applied: "
                      << motionEnv << std::endl;
        }
    }
    // ── Task 08 capture-only upper-limb isolation/cross-section/LOD/motion ─
    isolatedUpperLimbBone_ = -1;
    isolatedUpperLimbRegion_ = 0;
    isolatedUpperLimbSide_ = 0;
    isolatedUpperLimbDigit_ = -1;
    upperLimbElbowCrossSection_ = false;
    upperLimbWristCrossSection_ = false;
    upperLimbCarpalTunnel_ = false;
    hasUpperLimbMotion_ = false;
    const auto parseUpperSideToken = [](std::string token) {
        std::transform(token.begin(), token.end(), token.begin(),
                       [](unsigned char c) {
                           return static_cast<char>(std::tolower(c));
                       });
        if (token == "left" || token == ".left" || token == "_left" ||
            token == "-left" || token == "l")
            return 1;
        if (token == "right" || token == ".right" || token == "_right" ||
            token == "-right" || token == "r")
            return -1;
        return 0;
    };
    const auto parseUpperDigitToken = [](const std::string& token) {
        if (token == "thumb" || token == "thumb-finger" ||
            token == "digit1" || token == "digit-1" || token == "1" ||
            token == "1st")
            return 0;
        if (token == "index" || token == "index-finger" ||
            token == "digit2" || token == "digit-2" || token == "2" ||
            token == "2nd")
            return 1;
        if (token == "middle" || token == "middle-finger" ||
            token == "digit3" || token == "digit-3" || token == "3" ||
            token == "3rd")
            return 2;
        if (token == "ring" || token == "ring-finger" ||
            token == "digit4" || token == "digit-4" || token == "4" ||
            token == "4th")
            return 3;
        if (token == "little" || token == "little-finger" ||
            token == "pinky" || token == "digit5" || token == "digit-5" ||
            token == "5" || token == "5th")
            return 4;
        return -1;
    };
    const auto applyUpperLimbIsolateToken = [&](std::string token) {
        std::transform(token.begin(), token.end(), token.begin(),
                       [](unsigned char c) {
                           return static_cast<char>(std::tolower(c));
                       });
        if (token.empty()) return;
        const int sideOnly = parseUpperSideToken(token);
        if (sideOnly != 0) {
            isolatedUpperLimbSide_ = sideOnly;
            return;
        }
        int side = 0;
        std::string baseToken = token;
        for (const char* prefix : {"left-", "left_"}) {
            if (baseToken.rfind(prefix, 0) == 0) {
                side = 1;
                baseToken = baseToken.substr(std::string(prefix).size());
                break;
            }
        }
        if (side == 0) {
            for (const char* prefix : {"right-", "right_"}) {
                if (baseToken.rfind(prefix, 0) == 0) {
                    side = -1;
                    baseToken = baseToken.substr(std::string(prefix).size());
                    break;
                }
            }
        }
        const size_t dot = baseToken.rfind('.');
        if (dot != std::string::npos && dot + 1 < baseToken.size()) {
            const int s = parseUpperSideToken(baseToken.substr(dot));
            if (s != 0) {
                side = s;
                baseToken = baseToken.substr(0, dot);
            }
        }
        const int digit = parseUpperDigitToken(baseToken);
        if (digit >= 0) {
            isolatedUpperLimbDigit_ = digit;
            if (side != 0) isolatedUpperLimbSide_ = side;
            return;
        }
        int region = 0;
        if (baseToken == "humerus") region = 1;
        else if (baseToken == "radius") region = 2;
        else if (baseToken == "ulna") region = 3;
        else if (baseToken == "carpal" || baseToken == "carpals" ||
                 baseToken == "carpus") region = 4;
        else if (baseToken == "metacarpal" || baseToken == "metacarpals")
            region = 5;
        else if (baseToken == "phalanx" || baseToken == "phalanges")
            region = 6;
        else if (baseToken == "forearm" || baseToken == "radius-ulna" ||
                 baseToken == "radius_ulna")
            region = 7;
        else if (baseToken == "wrist") region = 8;
        else if (baseToken == "elbow") region = 9;
        if (region != 0) {
            isolatedUpperLimbRegion_ = region;
            if (side != 0) isolatedUpperLimbSide_ = side;
            return;
        }
        CharacterBoneId bone = CharacterBoneId::Root;
        bool found = characterBoneFromKey(token.c_str(), bone);
        if (!found) {
            found = characterBoneFromKey(baseToken.c_str(), bone);
        }
        if (!found) {
            for (size_t i = 0; i < kCharacterBoneCount; ++i) {
                const auto candidate = static_cast<CharacterBoneId>(i);
                if (!characterBoneIsUpperLimbBone(candidate)) continue;
                std::string display = characterBoneDisplayName(candidate);
                std::transform(display.begin(), display.end(), display.begin(),
                               [](unsigned char c) {
                                   return static_cast<char>(std::tolower(c));
                               });
                if (display == baseToken) {
                    bone = candidate;
                    found = true;
                    break;
                }
            }
        }
        if (found && characterBoneIsUpperLimbBone(bone)) {
            isolatedUpperLimbBone_ = static_cast<int>(bone);
            if (side != 0) isolatedUpperLimbSide_ = side;
        }
    };
    if (const char* upperEnv = std::getenv(
            "VULKAN_HUMAN_ANATOMY_UPPER_LIMB_ISOLATE");
        upperEnv && *upperEnv) {
        std::string value(upperEnv);
        size_t startPos = 0;
        while (startPos <= value.size()) {
            const size_t comma = value.find(',', startPos);
            const std::string token = value.substr(
                startPos, comma == std::string::npos
                               ? std::string::npos
                               : comma - startPos);
            applyUpperLimbIsolateToken(token);
            if (comma == std::string::npos) break;
            startPos = comma + 1;
        }
    }
    if (const char* upperSideEnv = std::getenv(
            "VULKAN_HUMAN_ANATOMY_UPPER_LIMB_SIDE");
        upperSideEnv && *upperSideEnv) {
        applyUpperLimbIsolateToken(upperSideEnv);
    }
    if (const char* upperDigitEnv = std::getenv(
            "VULKAN_HUMAN_ANATOMY_UPPER_LIMB_DIGIT");
        upperDigitEnv && *upperDigitEnv) {
        applyUpperLimbIsolateToken(upperDigitEnv);
    }
    if (const char* env = std::getenv(
            "VULKAN_HUMAN_ANATOMY_UPPER_LIMB_ELBOW_CROSS_SECTION");
        env && *env && std::atoi(env) != 0) {
        upperLimbElbowCrossSection_ = true;
    }
    if (const char* env = std::getenv(
            "VULKAN_HUMAN_ANATOMY_UPPER_LIMB_WRIST_CROSS_SECTION");
        env && *env && std::atoi(env) != 0) {
        upperLimbWristCrossSection_ = true;
    }
    if (const char* env = std::getenv(
            "VULKAN_HUMAN_ANATOMY_UPPER_LIMB_CARPAL_TUNNEL");
        env && *env && std::atoi(env) != 0) {
        upperLimbCarpalTunnel_ = true;
    }
    if (const char* upperDetailEnv = std::getenv(
            "VULKAN_HUMAN_ANATOMY_UPPER_LIMB_DETAIL");
        upperDetailEnv && *upperDetailEnv) {
        const float detail = std::clamp(
            static_cast<float>(std::atof(upperDetailEnv)), 0.25f, 1.0f);
        if (std::abs(detail - editProfile_.anatomyDetail) > 1.0e-4f) {
            editProfile_.anatomyDetail = detail;
            std::string profileError;
            if (!character_.setAnatomyProfile(editProfile_, &profileError,
                                              kAllCharacterRegionsMask)) {
                std::cerr << "[HumanCharacter] upper-limb detail override "
                             "failed: " << profileError << std::endl;
            }
        }
    }
    if (const char* env = std::getenv(
            "VULKAN_HUMAN_ANATOMY_UPPER_LIMB_MOTION");
        env && *env) {
        UpperLimbMotion motion;
        std::string tokens(env);
        size_t start = 0;
        bool any = false;
        while (start <= tokens.size()) {
            const size_t end = tokens.find_first_of(",+", start);
            std::string token = tokens.substr(
                start, end == std::string::npos ? std::string::npos
                                                : end - start);
            std::transform(token.begin(), token.end(), token.begin(),
                           [](unsigned char c) {
                               return static_cast<char>(std::tolower(c));
                           });
            if (token == "elbow-flexion" || token == "elbow_flexion") {
                motion.elbowFlexionDeg = 60.0f; any = true;
            } else if (token == "elbow-extension" || token == "elbow_extension") {
                motion.elbowFlexionDeg = -10.0f; any = true;
            } else if (token == "pronation") {
                motion.forearmPronationDeg = 70.0f; any = true;
            } else if (token == "supination") {
                motion.forearmPronationDeg = -60.0f; any = true;
            } else if (token == "wrist-flexion" || token == "wrist_flexion") {
                motion.wristFlexionDeg = 50.0f; any = true;
            } else if (token == "wrist-extension" || token == "wrist_extension") {
                motion.wristFlexionDeg = -40.0f; any = true;
            } else if (token == "radial-deviation" ||
                       token == "radial_deviation") {
                motion.wristRadialDeviationDeg = 25.0f; any = true;
            } else if (token == "ulnar-deviation" ||
                       token == "ulnar_deviation") {
                motion.wristRadialDeviationDeg = -25.0f; any = true;
            } else if (token == "finger-flexion" ||
                       token == "finger_flexion") {
                motion.fingerFlexionDeg = {55.0f, 55.0f, 55.0f, 55.0f, 55.0f};
                any = true;
            } else if (token == "finger-extension" ||
                       token == "finger_extension") {
                motion.fingerFlexionDeg = {-20.0f, -20.0f, -20.0f, -20.0f,
                                           -20.0f};
                any = true;
            } else if (token == "finger-abduction" ||
                       token == "finger_abduction") {
                motion.fingerAbductionDeg = {0.0f, 15.0f, 0.0f, 15.0f, 15.0f};
                any = true;
            } else if (token == "finger-adduction" ||
                       token == "finger_adduction") {
                motion.fingerAbductionDeg = {0.0f, -12.0f, 0.0f, -12.0f,
                                             -12.0f};
                any = true;
            } else if (token == "thumb-opposition" ||
                       token == "thumb_opposition") {
                motion.thumbOppositionDeg = 55.0f; any = true;
            } else if (token == "thumb-reposition" ||
                       token == "thumb_reposition") {
                motion.thumbRepositionDeg = 35.0f; any = true;
            } else if (token == "grasp" || token == "grasp-like") {
                motion = UpperLimbMotion::grasp(1.0f); any = true;
            } else if (token == "combined") {
                motion.elbowFlexionDeg = 45.0f;
                motion.forearmPronationDeg = 35.0f;
                motion.wristFlexionDeg = 25.0f;
                motion.wristRadialDeviationDeg = 10.0f;
                motion.fingerFlexionDeg = {30.0f, 42.0f, 42.0f, 42.0f,
                                           42.0f};
                motion.fingerAbductionDeg = {0.0f, 6.0f, 0.0f, 6.0f, 6.0f};
                motion.thumbOppositionDeg = 30.0f;
                any = true;
            }
            if (end == std::string::npos) break;
            start = end + 1;
        }
        if (any) {
            upperLimbMotion_ = motion;
            hasUpperLimbMotion_ = true;
            character_.pose() = CharacterUpperLimbArticulation::apply(
                character_.skeleton(), character_.anatomyProfile(),
                character_.pose(), motion, true, true);
            std::cout << "[HumanCharacter] upper-limb motion applied: "
                      << env << std::endl;
        }
    }
    if (isolatedUpperLimbBone_ >= 0 || isolatedUpperLimbRegion_ != 0 ||
        isolatedUpperLimbSide_ != 0 || isolatedUpperLimbDigit_ >= 0 ||
        upperLimbElbowCrossSection_ || upperLimbWristCrossSection_ ||
        upperLimbCarpalTunnel_) {
        std::cout << "[HumanCharacter] isolated upper limb bone="
                  << isolatedUpperLimbBone_ << " region="
                  << isolatedUpperLimbRegion_ << " side="
                  << isolatedUpperLimbSide_ << " digit="
                  << isolatedUpperLimbDigit_ << " elbowCross="
                  << upperLimbElbowCrossSection_ << " wristCross="
                  << upperLimbWristCrossSection_ << " carpalTunnel="
                  << upperLimbCarpalTunnel_ << std::endl;
    }
    // ── Task 09 capture-only lower-limb isolation/cross-section/LOD/motion ─
    isolatedLowerLimbBone_ = -1;
    isolatedLowerLimbRegion_ = 0;
    isolatedLowerLimbSide_ = 0;
    isolatedLowerLimbDigit_ = -1;
    lowerLimbHipCrossSection_ = false;
    lowerLimbKneeCrossSection_ = false;
    lowerLimbAnkleCrossSection_ = false;
    lowerLimbFootCrossSection_ = false;
    hasLowerLimbMotion_ = false;
    const auto parseLowerSideToken = [](std::string token) {
        std::transform(token.begin(), token.end(), token.begin(),
                       [](unsigned char c) {
                           return static_cast<char>(std::tolower(c));
                       });
        if (token == "left" || token == ".left" || token == "_left" ||
            token == "-left" || token == "l")
            return 1;
        if (token == "right" || token == ".right" || token == "_right" ||
            token == "-right" || token == "r")
            return -1;
        return 0;
    };
    const auto parseLowerDigitToken = [](const std::string& token) {
        if (token == "hallux" || token == "big-toe" || token == "toe1" ||
            token == "toe-1" || token == "digit1" || token == "digit-1" ||
            token == "1" || token == "1st")
            return 0;
        if (token == "toe2" || token == "toe-2" || token == "digit2" ||
            token == "digit-2" || token == "2" || token == "2nd")
            return 1;
        if (token == "toe3" || token == "toe-3" || token == "digit3" ||
            token == "digit-3" || token == "3" || token == "3rd")
            return 2;
        if (token == "toe4" || token == "toe-4" || token == "digit4" ||
            token == "digit-4" || token == "4" || token == "4th")
            return 3;
        if (token == "toe5" || token == "toe-5" || token == "digit5" ||
            token == "digit-5" || token == "5" || token == "5th" ||
            token == "little-toe")
            return 4;
        return -1;
    };
    const auto applyLowerLimbIsolateToken = [&](std::string token) {
        std::transform(token.begin(), token.end(), token.begin(),
                       [](unsigned char c) {
                           return static_cast<char>(std::tolower(c));
                       });
        if (token.empty()) return;
        const int sideOnly = parseLowerSideToken(token);
        if (sideOnly != 0) {
            isolatedLowerLimbSide_ = sideOnly;
            return;
        }
        int side = 0;
        std::string baseToken = token;
        for (const char* prefix : {"left-", "left_"}) {
            if (baseToken.rfind(prefix, 0) == 0) {
                side = 1;
                baseToken = baseToken.substr(std::string(prefix).size());
                break;
            }
        }
        if (side == 0) {
            for (const char* prefix : {"right-", "right_"}) {
                if (baseToken.rfind(prefix, 0) == 0) {
                    side = -1;
                    baseToken = baseToken.substr(std::string(prefix).size());
                    break;
                }
            }
        }
        const size_t dot = baseToken.rfind('.');
        if (dot != std::string::npos && dot + 1 < baseToken.size()) {
            const int s = parseLowerSideToken(baseToken.substr(dot));
            if (s != 0) {
                side = s;
                baseToken = baseToken.substr(0, dot);
            }
        }
        const int digit = parseLowerDigitToken(baseToken);
        if (digit >= 0) {
            isolatedLowerLimbDigit_ = digit;
            if (side != 0) isolatedLowerLimbSide_ = side;
            return;
        }
        int region = 0;
        if (baseToken == "femur") region = 1;
        else if (baseToken == "patella") region = 2;
        else if (baseToken == "tibia") region = 3;
        else if (baseToken == "fibula") region = 4;
        else if (baseToken == "tarsal" || baseToken == "tarsals" ||
                 baseToken == "carpals" || baseToken == "tarsus") region = 5;
        else if (baseToken == "metatarsal" || baseToken == "metatarsals")
            region = 6;
        else if (baseToken == "phalanx" || baseToken == "phalanges" ||
                 baseToken == "toes" || baseToken == "toe") region = 7;
        else if (baseToken == "foot" || baseToken == "feet") region = 8;
        else if (baseToken == "hip") region = 9;
        else if (baseToken == "knee") region = 10;
        else if (baseToken == "ankle") region = 11;
        if (region != 0) {
            isolatedLowerLimbRegion_ = region;
            if (side != 0) isolatedLowerLimbSide_ = side;
            return;
        }
        CharacterBoneId bone = CharacterBoneId::Root;
        bool found = characterBoneFromKey(token.c_str(), bone);
        if (!found) found = characterBoneFromKey(baseToken.c_str(), bone);
        if (!found) {
            for (size_t i = 0; i < kCharacterBoneCount; ++i) {
                const auto candidate = static_cast<CharacterBoneId>(i);
                if (!characterBoneIsLowerLimbBone(candidate)) continue;
                std::string display = characterBoneDisplayName(candidate);
                std::transform(display.begin(), display.end(), display.begin(),
                               [](unsigned char c) {
                                   return static_cast<char>(std::tolower(c));
                               });
                if (display == baseToken) {
                    bone = candidate;
                    found = true;
                    break;
                }
            }
        }
        if (found && characterBoneIsLowerLimbBone(bone)) {
            isolatedLowerLimbBone_ = static_cast<int>(bone);
            if (side != 0) isolatedLowerLimbSide_ = side;
        }
    };
    if (const char* lowerEnv = std::getenv(
            "VULKAN_HUMAN_ANATOMY_LOWER_LIMB_ISOLATE");
        lowerEnv && *lowerEnv) {
        std::string value(lowerEnv);
        size_t startPos = 0;
        while (startPos <= value.size()) {
            const size_t comma = value.find(',', startPos);
            const std::string token = value.substr(
                startPos, comma == std::string::npos
                               ? std::string::npos
                               : comma - startPos);
            applyLowerLimbIsolateToken(token);
            if (comma == std::string::npos) break;
            startPos = comma + 1;
        }
    }
    if (const char* lowerSideEnv = std::getenv(
            "VULKAN_HUMAN_ANATOMY_LOWER_LIMB_SIDE");
        lowerSideEnv && *lowerSideEnv) {
        applyLowerLimbIsolateToken(lowerSideEnv);
    }
    if (const char* lowerDigitEnv = std::getenv(
            "VULKAN_HUMAN_ANATOMY_LOWER_LIMB_DIGIT");
        lowerDigitEnv && *lowerDigitEnv) {
        applyLowerLimbIsolateToken(lowerDigitEnv);
    }
    if (const char* env = std::getenv(
            "VULKAN_HUMAN_ANATOMY_LOWER_LIMB_HIP_CROSS_SECTION");
        env && *env && std::atoi(env) != 0) {
        lowerLimbHipCrossSection_ = true;
    }
    if (const char* env = std::getenv(
            "VULKAN_HUMAN_ANATOMY_LOWER_LIMB_KNEE_CROSS_SECTION");
        env && *env && std::atoi(env) != 0) {
        lowerLimbKneeCrossSection_ = true;
    }
    if (const char* env = std::getenv(
            "VULKAN_HUMAN_ANATOMY_LOWER_LIMB_ANKLE_CROSS_SECTION");
        env && *env && std::atoi(env) != 0) {
        lowerLimbAnkleCrossSection_ = true;
    }
    if (const char* env = std::getenv(
            "VULKAN_HUMAN_ANATOMY_LOWER_LIMB_FOOT_CROSS_SECTION");
        env && *env && std::atoi(env) != 0) {
        lowerLimbFootCrossSection_ = true;
    }
    if (const char* lowerDetailEnv = std::getenv(
            "VULKAN_HUMAN_ANATOMY_LOWER_LIMB_DETAIL");
        lowerDetailEnv && *lowerDetailEnv) {
        const float detail = std::clamp(
            static_cast<float>(std::atof(lowerDetailEnv)), 0.25f, 1.0f);
        if (std::abs(detail - editProfile_.anatomyDetail) > 1.0e-4f) {
            editProfile_.anatomyDetail = detail;
            std::string profileError;
            if (!character_.setAnatomyProfile(editProfile_, &profileError,
                                              kAllCharacterRegionsMask)) {
                std::cerr << "[HumanCharacter] lower-limb detail override "
                             "failed: " << profileError << std::endl;
            }
        }
    }
    if (const char* env = std::getenv(
            "VULKAN_HUMAN_ANATOMY_LOWER_LIMB_MOTION");
        env && *env) {
        LowerLimbMotion motion;
        std::string tokens(env);
        size_t start = 0;
        bool any = false;
        while (start <= tokens.size()) {
            const size_t end = tokens.find_first_of(",+", start);
            std::string token = tokens.substr(
                start, end == std::string::npos ? std::string::npos
                                                : end - start);
            std::transform(token.begin(), token.end(), token.begin(),
                           [](unsigned char c) {
                               return static_cast<char>(std::tolower(c));
                           });
            if (token == "hip-flexion") {
                motion.hipFlexionDeg = 55.0f; any = true;
            } else if (token == "hip-extension") {
                motion.hipFlexionDeg = -20.0f; any = true;
            } else if (token == "hip-abduction") {
                motion.hipAbductionDeg = 30.0f; any = true;
            } else if (token == "hip-adduction") {
                motion.hipAbductionDeg = -15.0f; any = true;
            } else if (token == "hip-rotation") {
                motion.hipRotationDeg = 25.0f; any = true;
            } else if (token == "knee-flexion") {
                motion.kneeFlexionDeg = 65.0f; any = true;
            } else if (token == "knee-extension") {
                motion.kneeFlexionDeg = 0.0f; any = true;
            } else if (token == "tibial-rotation") {
                motion.tibialRotationDeg = 10.0f; any = true;
            } else if (token == "ankle-dorsiflexion") {
                motion.ankleDorsiflexionDeg = 20.0f; any = true;
            } else if (token == "ankle-plantarflexion") {
                motion.ankleDorsiflexionDeg = -30.0f; any = true;
            } else if (token == "foot-inversion") {
                motion.footInversionDeg = 20.0f; any = true;
            } else if (token == "foot-eversion") {
                motion.footInversionDeg = -15.0f; any = true;
            } else if (token == "foot-abduction") {
                motion.footAbductionDeg = 15.0f; any = true;
            } else if (token == "foot-adduction") {
                motion.footAbductionDeg = -12.0f; any = true;
            } else if (token == "toe-flexion") {
                motion.toeFlexionDeg = {30.0f, 30.0f, 30.0f, 30.0f, 30.0f};
                any = true;
            } else if (token == "toe-extension") {
                motion.toeFlexionDeg = {-15.0f, -15.0f, -15.0f, -15.0f, -15.0f};
                any = true;
            } else if (token == "hallux-flexion") {
                motion.halluxFlexionDeg = 35.0f; any = true;
            } else if (token == "standing") {
                motion = LowerLimbMotion::standing(); any = true;
            } else if (token == "walking") {
                motion = LowerLimbMotion::walking(0.25f, true); any = true;
            } else if (token == "squat") {
                motion = LowerLimbMotion::squat(); any = true;
            } else if (token == "sit") {
                motion = LowerLimbMotion::sit(); any = true;
            } else if (token == "toe-off") {
                motion = LowerLimbMotion::toeOff(); any = true;
            } else if (token == "heel-contact") {
                motion = LowerLimbMotion::heelContact(); any = true;
            } else if (token == "foot-placement") {
                motion = LowerLimbMotion::footPlacement(); any = true;
            } else if (token == "single-leg" || token == "single-leg-support") {
                motion = LowerLimbMotion::singleLegSupport(); any = true;
            } else if (token == "combined") {
                motion = LowerLimbMotion::footPlacement();
                motion.hipFlexionDeg = 35.0f;
                motion.kneeFlexionDeg = 40.0f;
                motion.ankleDorsiflexionDeg = 15.0f;
                motion.footInversionDeg = 10.0f;
                motion.toeFlexionDeg = {20.0f, 20.0f, 20.0f, 20.0f, 20.0f};
                any = true;
            }
            if (end == std::string::npos) break;
            start = end + 1;
        }
        if (any) {
            lowerLimbMotion_ = motion;
            hasLowerLimbMotion_ = true;
            character_.pose() = CharacterLowerLimbArticulation::apply(
                character_.skeleton(), character_.anatomyProfile(),
                character_.pose(), motion, true, true);
            std::cout << "[HumanCharacter] lower-limb motion applied: "
                      << env << std::endl;
        }
    }
    if (isolatedLowerLimbBone_ >= 0 || isolatedLowerLimbRegion_ != 0 ||
        isolatedLowerLimbSide_ != 0 || isolatedLowerLimbDigit_ >= 0 ||
        lowerLimbHipCrossSection_ || lowerLimbKneeCrossSection_ ||
        lowerLimbAnkleCrossSection_ || lowerLimbFootCrossSection_) {
        std::cout << "[HumanCharacter] isolated lower limb bone="
                  << isolatedLowerLimbBone_ << " region="
                  << isolatedLowerLimbRegion_ << " side="
                  << isolatedLowerLimbSide_ << " digit="
                  << isolatedLowerLimbDigit_ << " hipCross="
                  << lowerLimbHipCrossSection_ << " kneeCross="
                  << lowerLimbKneeCrossSection_ << " ankleCross="
                  << lowerLimbAnkleCrossSection_ << " footCross="
                  << lowerLimbFootCrossSection_ << std::endl;
    }
    bool cardioEnvApplied = false;
    if (const char* phaseEnv = std::getenv(
            "VULKAN_HUMAN_ANATOMY_CARDIAC_PHASE")) {
        editProfile_.cardiopulmonary.cardiacPhaseOffset =
            static_cast<float>(std::atof(phaseEnv));
        cardioEnvApplied = true;
    }
    if (const char* phaseEnv = std::getenv(
            "VULKAN_HUMAN_ANATOMY_RESPIRATORY_PHASE")) {
        editProfile_.cardiopulmonary.respiratoryPhaseOffset =
            static_cast<float>(std::atof(phaseEnv));
        cardioEnvApplied = true;
    }
    if (const char* lodEnv = std::getenv(
            "VULKAN_HUMAN_ANATOMY_ALVEOLAR_LOD")) {
        editProfile_.cardiopulmonary.alveolarLod =
            static_cast<float>(std::atof(lodEnv));
        cardioEnvApplied = true;
    }
    if (const char* flowEnv = std::getenv(
            "VULKAN_HUMAN_ANATOMY_FLOW_SPEED")) {
        editProfile_.cardiopulmonary.flowSpeed =
            static_cast<float>(std::atof(flowEnv));
        cardioEnvApplied = true;
    }
    if (const char* isolateEnv = std::getenv(
            "VULKAN_HUMAN_ANATOMY_CARDIO_ISOLATE")) {
        editProfile_.isolatedCardiopulmonaryStructure = isolateEnv;
        cardioEnvApplied = true;
    }
    if (cardioEnvApplied) {
        std::string profileError;
        if (!character_.setAnatomyProfile(editProfile_, &profileError,
                                          kAllCharacterRegionsMask)) {
            std::cerr << "[HumanCharacter] cardiopulmonary override failed: "
                      << profileError << std::endl;
        }
    }
    bool digestiveEnvApplied = false;
    if (const char* e = std::getenv("VULKAN_HUMAN_ANATOMY_DIGESTIVE_PHASE")) {
        editProfile_.digestive.processPhase = static_cast<float>(std::atof(e));
        digestiveEnvApplied = true;
    }
    if (const char* e = std::getenv("VULKAN_HUMAN_ANATOMY_DIGESTIVE_LOD")) {
        editProfile_.digestive.detailLod = static_cast<float>(std::atof(e));
        digestiveEnvApplied = true;
    }
    if (const char* e = std::getenv("VULKAN_HUMAN_ANATOMY_DIGESTIVE_SPEED")) {
        editProfile_.digestive.processSpeed = static_cast<float>(std::atof(e));
        digestiveEnvApplied = true;
    }
    if (const char* e = std::getenv("VULKAN_HUMAN_ANATOMY_DIGESTIVE_DISTENSION")) {
        editProfile_.digestive.distensionScale = static_cast<float>(std::atof(e));
        digestiveEnvApplied = true;
    }
    if (const char* e = std::getenv("VULKAN_HUMAN_ANATOMY_DIGESTIVE_ISOLATE")) {
        editProfile_.isolatedDigestiveStructure = e;
        digestiveEnvApplied = true;
    }
    if (const char* e = std::getenv("VULKAN_HUMAN_ANATOMY_DIGESTIVE_STAGE")) {
        editProfile_.digestive.oralStageEnabled = false;
        editProfile_.digestive.esophagealStageEnabled = false;
        editProfile_.digestive.gastricStageEnabled = false;
        editProfile_.digestive.intestinalStageEnabled = false;
        editProfile_.digestive.colonicStageEnabled = false;
        editProfile_.digestive.biliaryStageEnabled = false;
        const std::string stage = e;
        if (stage.find("oral") != std::string::npos)
            editProfile_.digestive.oralStageEnabled = true;
        if (stage.find("esophageal") != std::string::npos)
            editProfile_.digestive.esophagealStageEnabled = true;
        if (stage.find("gastric") != std::string::npos)
            editProfile_.digestive.gastricStageEnabled = true;
        if (stage.find("intestinal") != std::string::npos)
            editProfile_.digestive.intestinalStageEnabled = true;
        if (stage.find("colonic") != std::string::npos)
            editProfile_.digestive.colonicStageEnabled = true;
        if (stage.find("biliary") != std::string::npos)
            editProfile_.digestive.biliaryStageEnabled = true;
        if (stage.find("all") != std::string::npos) {
            editProfile_.digestive.oralStageEnabled = true;
            editProfile_.digestive.esophagealStageEnabled = true;
            editProfile_.digestive.gastricStageEnabled = true;
            editProfile_.digestive.intestinalStageEnabled = true;
            editProfile_.digestive.colonicStageEnabled = true;
            editProfile_.digestive.biliaryStageEnabled = true;
        }
        digestiveEnvApplied = true;
    }
    if (digestiveEnvApplied) {
        std::string profileError;
        if (!character_.setAnatomyProfile(editProfile_, &profileError,
                                          kAllCharacterRegionsMask)) {
            std::cerr << "[HumanCharacter] digestive override failed: "
                      << profileError << std::endl;
        }
    }
    // Load furniture, walls/benches and dynamic interaction props from the
    // scene document (static document objects + sceneConfiguration.interaction
    // metadata). Ground/terrain remains the analytic CharacterGroundSurface.
    if (document) {
        std::string interactionError;
        if (!interactionEnvironment_.loadSceneObjects(document->objects,
                                                      &interactionError)) {
            std::cerr << "[HumanCharacter] interaction scene objects: "
                      << interactionError << std::endl;
            interactionEnvironment_.clear();
        }
        if (!interactionEnvironment_.loadInteractionConfiguration(
                &document->sceneConfiguration, &interactionError)) {
            std::cerr << "[HumanCharacter] interaction configuration: "
                      << interactionError << std::endl;
        }
    }
    muscles_ = MuscleCatalogue::createDefaultHuman();
    tendons_ = TendonCatalogue::createDefaultHuman();
    fascia_ = FasciaCatalogue::createDefaultHuman();
    landmarks_ = AnatomicalLandmarkCatalogue::createDefaultHuman(
        character_.skeleton());
    cameras_ = CharacterAnatomyValidation::cameraViews();
    validationCameraIndex_ = 0;
    activation_.clear();
    activationChannelValues_.clear();
    for (auto& side : gestureWeights_) side.fill(0.0f);
    breathingDriven_ = false;
    breathing_ = 0.0f;
    jawOpen_ = editProfile_.face.jawOpen;
    leftEyeBlink_ = editProfile_.face.blinkLeft;
    rightEyeBlink_ = editProfile_.face.blinkRight;
    configureSocial(document);
    configureSpeech(document);
    configured_ = true;
    poseDirty_ = true;
    profileDirty_ = true;
    bodiesDirty_ = true;
    refreshAfterEdit();
    initializeLocomotion();
    std::cout << "[HumanCharacter] configured id=\"" << definition.id
              << "\" name=\"" << definition.name
              << "\" templates=" << library_.uniqueTemplateCount()
              << " regions=" << kCharacterRegionCount
              << " bones=" << kCharacterBoneCount
              << " muscles=" << muscles_.size()
              << " bodies=" << bodies_.size()
              << " dynamicCapacity=" << kDynamicSdfMaxBodies << std::endl;
    return true;
}

void HumanCharacterStudioController::configureSocial(
    const SceneDocument* document) {
    std::vector<CharacterSocialParticipantConfig> participants;
    CharacterSocialInteractionConfig config;
    std::vector<CharacterSocialSpeechCue> cues;
    std::vector<CharacterSocialEvent> events;
    if (document) {
        std::string error;
        CharacterSocialRuntime::parseSceneConfiguration(
            &document->sceneConfiguration, participants, config, cues,
            events, &error);
        if (!error.empty()) {
            std::cerr << "[HumanCharacter] social configuration: " << error
                      << std::endl;
        }
    }
    if (participants.empty()) {
        CharacterSocialParticipantConfig p;
        p.id = 1u;
        p.name = character_.definition().name;
        p.role = CharacterSocialRole::GroupMember;
        p.initialPosition = glm::vec3(0.0f);
        p.initialYawDeg = 0.0f;
        p.profile = editProfile_.social;
        p.active = true;
        p.initialPhase = CharacterSocialPhase::Unaware;
        p.initialIntent = CharacterSocialIntent::None;
        p.initialAttention = CharacterSocialAttentionTarget::None;
        p.initialExpression = CharacterSocialExpression::Neutral;
        participants.push_back(p);
    }
    if (participants.size() > kCharacterSocialMaxParticipants)
        participants.resize(kCharacterSocialMaxParticipants);
    // Participant 0 configures the primary character.
    const CharacterSocialParticipantConfig& p0 = participants[0];
    editProfile_.social = p0.profile;
    if (std::abs(p0.heightScale - 1.0f) > 1.0e-4f) {
        editProfile_.proportions.height = std::clamp(
            editProfile_.proportions.height * p0.heightScale, 1.35f, 2.15f);
    }
    if (p0.skinMelanin >= 0.0f)
        editProfile_.skin.melanin = p0.skinMelanin;
    if (p0.skinRoughness >= 0.0f)
        editProfile_.skin.roughness = p0.skinRoughness;
    editProfile_.sanitize();
    {
        std::string error;
        character_.setAnatomyProfile(editProfile_, &error,
                                     kAllCharacterRegionsMask);
    }
    SkeletonPose& primaryPose = character_.pose();
    primaryPose.rootPosition = p0.initialPosition;
    primaryPose.rootRotation = glm::angleAxis(
        glm::radians(p0.initialYawDeg), glm::vec3(0.0f, 1.0f, 0.0f));
    // Additional participants share the geometry library but own independent
    // instances, poses, anatomy profiles and deformer caches.
    for (size_t i = 1; i < participants.size(); ++i) {
        CharacterDefinition def = character_.definition();
        def.id = "character.social." + std::to_string(participants[i].id);
        def.name = participants[i].name.empty()
            ? ("Participant " + std::to_string(i + 1u))
            : participants[i].name;
        def.anatomy.social = participants[i].profile;
        if (std::abs(participants[i].heightScale - 1.0f) > 1.0e-4f) {
            def.anatomy.proportions.height = std::clamp(
                def.anatomy.proportions.height * participants[i].heightScale,
                1.35f, 2.15f);
        }
        if (participants[i].skinMelanin >= 0.0f)
            def.anatomy.skin.melanin = participants[i].skinMelanin;
        if (participants[i].skinRoughness >= 0.0f)
            def.anatomy.skin.roughness = participants[i].skinRoughness;
        def.anatomy.sanitize();
        CharacterInstance inst;
        std::string initError;
        if (!inst.initialize(def, library_, &initError)) {
            std::cerr << "[HumanCharacter] social participant "
                      << participants[i].id << " init failed: " << initError
                      << std::endl;
            continue;
        }
        SkeletonPose& pose = inst.pose();
        pose.rootPosition = participants[i].initialPosition;
        pose.rootRotation = glm::angleAxis(
            glm::radians(participants[i].initialYawDeg),
            glm::vec3(0.0f, 1.0f, 0.0f));
        pose.localRotations[static_cast<size_t>(
            CharacterBoneId::LeftShoulder)] =
            glm::angleAxis(0.075f, glm::vec3(0.0f, 0.0f, 1.0f));
        pose.localRotations[static_cast<size_t>(
            CharacterBoneId::RightShoulder)] =
            glm::angleAxis(-0.075f, glm::vec3(0.0f, 0.0f, 1.0f));
        pose.localRotations[static_cast<size_t>(
            CharacterBoneId::LeftElbow)] =
            glm::angleAxis(-0.18f, glm::vec3(1.0f, 0.0f, 0.0f));
        pose.localRotations[static_cast<size_t>(
            CharacterBoneId::RightElbow)] =
            glm::angleAxis(-0.18f, glm::vec3(1.0f, 0.0f, 0.0f));
        socialCharacters_.push_back(std::move(inst));
        socialEditProfiles_.push_back(def.anatomy);
    }
    socialParticipantConfigs_ = participants;
    socialConfig_ = config;
    socialConfig_.sanitize();
    socialSpeechCues_ = cues;
    socialEvents_ = events;
    const size_t totalCharacters = 1u + socialCharacters_.size();
    socialCharacterActive_.assign(totalCharacters, true);
    socialFaceHashes_.assign(totalCharacters, 0u);
    for (size_t i = 0; i < totalCharacters &&
                       i < socialParticipantConfigs_.size(); ++i) {
        socialCharacterActive_[i] = socialParticipantConfigs_[i].active;
    }
    std::vector<CharacterSocialParticipantConfig> runtimeParticipants;
    runtimeParticipants.reserve(totalCharacters);
    for (size_t i = 0; i < totalCharacters &&
                       i < socialParticipantConfigs_.size(); ++i) {
        runtimeParticipants.push_back(socialParticipantConfigs_[i]);
    }
    socialRuntime_.configure(1.0 / 120.0);
    if (!socialRuntime_.reset(character_.skeleton(), editProfile_,
                              locomotionGround_, interactionEnvironment_,
                              runtimeParticipants, socialConfig_)) {
        std::cerr << "[HumanCharacter] social runtime reset failed"
                  << std::endl;
    } else {
        socialRuntime_.setSpeechCues(socialSpeechCues_);
        socialRuntime_.setEvents(socialEvents_);
    }
    socialEnabled_ = document && document->configObject("social") != nullptr;
    if (socialEnabled_) {
        applySocialRuntimeToCharacters();
    }
}

void HumanCharacterStudioController::configureSpeech(
    const SceneDocument* document) {
    speechVoiceProfiles_.clear();
    speechSceneDialogue_.clear();
    speechSceneConfigured_ = false;
    speechEnabled_ = false;
    if (!configured_ && !socialRuntime_.configured()) {
        // configure() calls this before configured_ is set; social runtime is
        // already configured at this point.
    }
    std::vector<CharacterSpeechParticipantConfig> parsed;
    std::vector<DialogueLine> dialogue;
    if (document) {
        std::string error;
        CharacterSpeechRuntime::parseSceneConfiguration(
            &document->sceneConfiguration, parsed, dialogue, &error);
        if (!error.empty()) {
            std::cerr << "[HumanCharacter] voice configuration: " << error
                      << std::endl;
        }
    }
    const geojson::Value* block = nullptr;
    if (document) {
        block = document->configObject("voice");
        if (!block) block = document->configObject("speech");
    }
    if (block && block->isObject()) {
        speechSceneConfigured_ = true;
        std::string provider;
        if (documentJsonReadString(*block, "provider", provider) &&
            !provider.empty())
            speechProvider_ = provider;
        std::string cacheDir;
        if (documentJsonReadString(*block, "cacheDirectory", cacheDir) &&
            !cacheDir.empty())
            speechCacheDirectory_ = cacheDir;
    }
    if (speechCacheDirectory_.empty())
        speechCacheDirectory_ = "logs/human-voice-and-speech-upgrade/cache";
    const size_t totalCharacters = 1u + socialCharacters_.size();
    std::vector<CharacterSpeechParticipantConfig> speechParticipants;
    speechParticipants.reserve(totalCharacters);
    for (size_t i = 0; i < totalCharacters; ++i) {
        CharacterSpeechParticipantConfig cfg;
        if (i < socialParticipantConfigs_.size()) {
            cfg.id = socialParticipantConfigs_[i].id;
            cfg.name = socialParticipantConfigs_[i].name;
            cfg.active = socialParticipantConfigs_[i].active;
            cfg.position = socialParticipantConfigs_[i].initialPosition;
            cfg.yawDeg = socialParticipantConfigs_[i].initialYawDeg;
        } else {
            cfg.id = static_cast<uint32_t>(i + 1u);
            cfg.name = "Participant " + std::to_string(i + 1u);
        }
        bool found = false;
        for (const CharacterSpeechParticipantConfig& p : parsed) {
            if (p.id == cfg.id) {
                cfg.voice = p.voice;
                found = true;
                break;
            }
        }
        if (!found) cfg.voice = defaultSpeechVoice(i, cfg.name);
        cfg.sanitize();
        speechParticipants.push_back(std::move(cfg));
        speechVoiceProfiles_.push_back(cfg.voice);
    }
    speechSceneDialogue_ = dialogue;
    speechRuntime_.configure(1.0 / 120.0);
    if (!speechRuntime_.reset(character_.skeleton(), editProfile_,
                              speechParticipants)) {
        std::cerr << "[HumanCharacter] speech runtime reset failed"
                  << std::endl;
        return;
    }
    speechRuntime_.setSynthesisCacheDirectory(speechCacheDirectory_);
    speechRuntime_.setProvider(speechProvider_);
    speechRuntime_.setAudioBackend(speechAudioBackend_);
    speechRuntime_.setSocialRuntime(&socialRuntime_);
    auto scripted = std::make_shared<ScriptedDialogueController>();
    scripted->loadScript(dialogue);
    speechRuntime_.setDialogueController(scripted);
    if (block && block->isObject()) {
        bool flag = false;
        if (documentJsonReadBool(*block, "conversationEnabled", flag))
            speechRuntime_.setConversationEnabled(flag);
        if (documentJsonReadBool(*block, "allowOverlap", flag))
            speechRuntime_.setAllowOverlap(flag);
        if (documentJsonReadBool(*block, "backchannelEnabled", flag))
            speechRuntime_.setBackchannelEnabled(flag);
        double number = 0.0;
        if (documentJsonReadNumber(*block, "turnDuration", number))
            speechRuntime_.setTurnDuration(number);
    }
    speechEnabled_ = speechSceneConfigured_;
    if (speechEnabled_) {
        speechRuntime_.setSocialRuntime(&socialRuntime_);
        applySpeechToCharacters();
    }
}

void HumanCharacterStudioController::applySpeechToCharacters() {
    if (!speechRuntime_.configured()) return;
    const uint32_t count = speechRuntime_.participantCount();
    for (uint32_t i = 0; i < count; ++i) {
        CharacterAnatomyProfile base;
        SkeletonPose pose;
        if (socialRuntime_.configured() && i < socialRuntime_.participantCount()) {
            base = socialRuntime_.participantProfile(i);
            pose = socialRuntime_.participantPose(i);
        } else if (i == 0u) {
            base = character_.definition().anatomy;
            pose = character_.pose();
        } else if (i - 1u < socialCharacters_.size()) {
            base = socialCharacters_[i - 1u].anatomyProfile();
            pose = socialCharacters_[i - 1u].pose();
        } else {
            continue;
        }
        CharacterAnatomyProfile target = base;
        speechRuntime_.applyToProfile(i, target);
        speechRuntime_.applyToPose(i, pose);
        const uint64_t hash = faceHash(target.face);
        const bool faceChanged =
            i >= socialFaceHashes_.size() || socialFaceHashes_[i] != hash;
        if (i == 0u) {
            character_.pose() = pose;
            if (faceChanged) {
                editProfile_.face = target.face;
                editProfile_.social = base.social;
                editProfile_.sanitize();
                std::string error;
                character_.setAnatomyProfile(editProfile_, &error,
                                             facialRegionMask());
                if (i < socialFaceHashes_.size())
                    socialFaceHashes_[i] = hash;
            }
        } else if (i - 1u < socialCharacters_.size()) {
            CharacterInstance& inst = socialCharacters_[i - 1u];
            inst.pose() = pose;
            if (faceChanged && i - 1u < socialEditProfiles_.size()) {
                socialEditProfiles_[i - 1u].face = target.face;
                socialEditProfiles_[i - 1u].social = base.social;
                socialEditProfiles_[i - 1u].sanitize();
                std::string error;
                inst.setAnatomyProfile(socialEditProfiles_[i - 1u], &error,
                                       facialRegionMask());
                if (i < socialFaceHashes_.size())
                    socialFaceHashes_[i] = hash;
            }
        }
    }
    poseDirty_ = true;
    profileDirty_ = true;
    bodiesDirty_ = true;
}

void HumanCharacterStudioController::updateSpeechPositions() {
    if (!speechRuntime_.configured()) return;
    const uint32_t count = speechRuntime_.participantCount();
    for (uint32_t i = 0; i < count; ++i) {
        glm::vec3 root(0.0f);
        if (socialRuntime_.configured() && i < socialRuntime_.participantCount())
            root = socialRuntime_.participantPose(i).rootPosition;
        else if (i == 0u)
            root = character_.pose().rootPosition;
        else if (i - 1u < socialCharacters_.size())
            root = socialCharacters_[i - 1u].pose().rootPosition;
        speechRuntime_.setParticipantPosition(
            speechRuntime_.participantId(i), root + glm::vec3(0.0f, 1.55f, 0.0f));
    }
}

void HumanCharacterStudioController::applySocialRuntimeToCharacters() {
    if (!socialRuntime_.configured()) return;
    const uint32_t count = socialRuntime_.participantCount();
    for (uint32_t i = 0; i < count; ++i) {
        const SkeletonPose& pose = socialRuntime_.participantPose(i);
        const CharacterAnatomyProfile& profile =
            socialRuntime_.participantProfile(i);
        const uint64_t hash = faceHash(profile.face);
        const bool faceChanged =
            i >= socialFaceHashes_.size() || socialFaceHashes_[i] != hash;
        if (i == 0u) {
            character_.pose() = pose;
            if (faceChanged) {
                editProfile_.face = profile.face;
                editProfile_.social = profile.social;
                editProfile_.sanitize();
                std::string error;
                character_.setAnatomyProfile(editProfile_, &error,
                                             facialRegionMask());
                if (i < socialFaceHashes_.size())
                    socialFaceHashes_[i] = hash;
            }
        } else if (i - 1u < socialCharacters_.size()) {
            CharacterInstance& inst = socialCharacters_[i - 1u];
            inst.pose() = pose;
            if (faceChanged && i - 1u < socialEditProfiles_.size()) {
                socialEditProfiles_[i - 1u].face = profile.face;
                socialEditProfiles_[i - 1u].social = profile.social;
                socialEditProfiles_[i - 1u].sanitize();
                std::string error;
                inst.setAnatomyProfile(socialEditProfiles_[i - 1u], &error,
                                       facialRegionMask());
                if (i < socialFaceHashes_.size())
                    socialFaceHashes_[i] = hash;
            }
        }
        if (i < socialCharacterActive_.size()) {
            const CharacterSocialSample& sample =
                socialRuntime_.participantSample(i);
            socialCharacterActive_[i] = sample.active;
        }
    }
    if (speechEnabled_ && speechRuntime_.configured())
        applySpeechToCharacters();
    poseDirty_ = true;
    profileDirty_ = true;
    bodiesDirty_ = true;
}

void HumanCharacterStudioController::refreshSocialPose() {
    if (!configured_) return;
    if (socialRuntime_.configured()) socialRuntime_.refreshCurrent();
    applySocialRuntimeToCharacters();
    character_.updateAnatomy(&activation_, sceneTimeSeconds_,
                             breathingArgument(), false);
    for (size_t i = 0; i < socialCharacters_.size(); ++i) {
        if (i + 1u < socialCharacterActive_.size() &&
            !socialCharacterActive_[i + 1u])
            continue;
        const float breath = speechEnabled_ && speechRuntime_.configured()
            ? speechRuntime_.breath(static_cast<uint32_t>(i + 1u))
            : -1.0f;
        socialCharacters_[i].updateAnatomy(nullptr, sceneTimeSeconds_,
                                           breath, false);
    }
    rebuildBodies();
    poseDirty_ = false;
    profileDirty_ = false;
    activationDirty_ = false;
    bodiesDirty_ = false;
    updateDiagnostics();
}

bool HumanCharacterStudioController::setSocialEnabled(bool enabled) {
    if (!configured_ || !socialRuntime_.configured()) {
        socialEnabled_ = false;
        return false;
    }
    if (enabled == socialEnabled_) return true;
    socialEnabled_ = enabled;
    if (enabled) {
        socialRuntime_.setPaused(false);
        refreshSocialPose();
    }
    return true;
}

void HumanCharacterStudioController::setSocialPaused(bool paused) {
    if (socialRuntime_.configured()) socialRuntime_.setPaused(paused);
}

bool HumanCharacterStudioController::resetSocial() {
    if (!configured_ || !socialRuntime_.configured()) return false;
    std::vector<CharacterSocialParticipantConfig> runtimeParticipants;
    const size_t totalCharacters = 1u + socialCharacters_.size();
    for (size_t i = 0; i < totalCharacters &&
                       i < socialParticipantConfigs_.size(); ++i) {
        runtimeParticipants.push_back(socialParticipantConfigs_[i]);
    }
    if (!socialRuntime_.reset(character_.skeleton(), editProfile_,
                              locomotionGround_, interactionEnvironment_,
                              runtimeParticipants, socialConfig_))
        return false;
    socialRuntime_.setSpeechCues(socialSpeechCues_);
    socialRuntime_.setEvents(socialEvents_);
    socialRuntime_.setPaused(false);
    refreshSocialPose();
    return true;
}

bool HumanCharacterStudioController::seekSocial(double animationTimeSeconds) {
    if (!configured_ || !socialRuntime_.configured()) return false;
    if (!socialRuntime_.seekTo(animationTimeSeconds)) return false;
    refreshSocialPose();
    return true;
}

const CharacterInstance& HumanCharacterStudioController::socialCharacter(
    size_t index) const {
    static const CharacterInstance kEmpty;
    if (index == 0u) return character_;
    if (index - 1u < socialCharacters_.size())
        return socialCharacters_[index - 1u];
    return kEmpty;
}

CharacterInstance& HumanCharacterStudioController::socialCharacter(
    size_t index) {
    if (index == 0u) return character_;
    if (index - 1u < socialCharacters_.size())
        return socialCharacters_[index - 1u];
    return character_;
}

const CharacterAnatomyProfile&
HumanCharacterStudioController::socialProfile(size_t index) const {
    static const CharacterAnatomyProfile kEmpty;
    if (index == 0u) return character_.anatomyProfile();
    if (index - 1u < socialCharacters_.size())
        return socialCharacters_[index - 1u].anatomyProfile();
    return kEmpty;
}

const CharacterSocialSample& HumanCharacterStudioController::socialSample(
    size_t index) const {
    static const CharacterSocialSample kEmpty;
    if (socialRuntime_.configured() &&
        index < socialRuntime_.participantCount())
        return socialRuntime_.participantSample(
            static_cast<uint32_t>(index));
    return kEmpty;
}

const CharacterSocialParticipantState&
HumanCharacterStudioController::socialState(size_t index) const {
    static const CharacterSocialParticipantState kEmpty;
    if (socialRuntime_.configured() &&
        index < socialRuntime_.participantCount())
        return socialRuntime_.participantState(
            static_cast<uint32_t>(index));
    return kEmpty;
}

void HumanCharacterStudioController::setSocialConfig(
    const CharacterSocialInteractionConfig& config) {
    socialConfig_ = config;
    socialConfig_.sanitize();
    if (socialRuntime_.configured())
        socialRuntime_.setInteractionConfig(socialConfig_);
}

bool HumanCharacterStudioController::setSocialParticipantProfile(
    size_t index, const CharacterSocialProfile& profile) {
    if (!configured_ || index >= socialParticipantCount()) return false;
    CharacterSocialProfile safe = profile;
    safe.sanitize();
    socialParticipantConfigs_[index].profile = safe;
    if (index == 0u) {
        editProfile_.social = safe;
        editProfile_.sanitize();
        std::string error;
        character_.setAnatomyProfile(editProfile_, &error, 0);
    } else if (index - 1u < socialCharacters_.size()) {
        socialEditProfiles_[index - 1u].social = safe;
        socialEditProfiles_[index - 1u].sanitize();
        std::string error;
        socialCharacters_[index - 1u].setAnatomyProfile(
            socialEditProfiles_[index - 1u], &error, 0);
    }
    if (socialRuntime_.configured()) {
        const uint32_t id = socialRuntime_.participantId(
            static_cast<uint32_t>(index));
        if (id != 0u) socialRuntime_.setParticipantProfile(id, safe);
    }
    return true;
}

bool HumanCharacterStudioController::triggerSocialAction(
    size_t participantIndex, CharacterSocialAction action, uint32_t targetId,
    uint32_t objectId) {
    if (!socialRuntime_.configured() ||
        participantIndex >= socialRuntime_.participantCount())
        return false;
    const uint32_t id = socialRuntime_.participantId(
        static_cast<uint32_t>(participantIndex));
    if (!socialRuntime_.applyAction(id, action, targetId, objectId))
        return false;
    refreshSocialPose();
    return true;
}

bool HumanCharacterStudioController::triggerSocialGesture(
    size_t participantIndex, CharacterSocialGesture gesture) {
    if (!socialRuntime_.configured() ||
        participantIndex >= socialRuntime_.participantCount())
        return false;
    const uint32_t id = socialRuntime_.participantId(
        static_cast<uint32_t>(participantIndex));
    if (!socialRuntime_.triggerGesture(id, gesture)) return false;
    refreshSocialPose();
    return true;
}

bool HumanCharacterStudioController::triggerSocialGreeting(
    size_t participantIndex, uint32_t targetId,
    CharacterSocialGreetingStyle style) {
    if (!socialRuntime_.configured() ||
        participantIndex >= socialRuntime_.participantCount())
        return false;
    const uint32_t id = socialRuntime_.participantId(
        static_cast<uint32_t>(participantIndex));
    if (!socialRuntime_.triggerGreeting(id, targetId, style)) return false;
    refreshSocialPose();
    return true;
}

bool HumanCharacterStudioController::setSocialParticipantAttention(
    size_t participantIndex, CharacterSocialAttentionTarget target,
    uint32_t targetId) {
    if (!socialRuntime_.configured() ||
        participantIndex >= socialRuntime_.participantCount())
        return false;
    const uint32_t id = socialRuntime_.participantId(
        static_cast<uint32_t>(participantIndex));
    if (!socialRuntime_.setParticipantAttention(id, target, targetId))
        return false;
    refreshSocialPose();
    return true;
}

bool HumanCharacterStudioController::setSocialParticipantExpression(
    size_t participantIndex, CharacterSocialExpression expression) {
    if (!socialRuntime_.configured() ||
        participantIndex >= socialRuntime_.participantCount())
        return false;
    const uint32_t id = socialRuntime_.participantId(
        static_cast<uint32_t>(participantIndex));
    if (!socialRuntime_.setParticipantExpression(id, expression))
        return false;
    refreshSocialPose();
    return true;
}

bool HumanCharacterStudioController::setSocialConversationEnabled(
    bool enabled) {
    if (!socialRuntime_.configured()) return false;
    socialRuntime_.setConversationEnabled(enabled);
    refreshSocialPose();
    return true;
}

bool HumanCharacterStudioController::startSocialConversation(
    uint32_t speakerId) {
    if (!socialRuntime_.configured()) return false;
    if (!socialRuntime_.startConversation(speakerId)) return false;
    refreshSocialPose();
    return true;
}

bool HumanCharacterStudioController::stopSocialConversation() {
    if (!socialRuntime_.configured()) return false;
    if (!socialRuntime_.stopConversation()) return false;
    refreshSocialPose();
    return true;
}

bool HumanCharacterStudioController::buildSocialDebugOverlay(
    CharacterSocialDebugOverlay& out) const {
    return socialRuntime_.buildDebugOverlay(out);
}

bool HumanCharacterStudioController::socialCharacterActive(
    size_t index) const {
    return index < socialCharacterActive_.size()
        ? socialCharacterActive_[index] : false;
}

void HumanCharacterStudioController::setSocialCharacterActive(size_t index,
                                                              bool active) {
    if (index >= socialCharacterActive_.size()) return;
    if (socialCharacterActive_[index] == active) return;
    socialCharacterActive_[index] = active;
    bodiesDirty_ = true;
}

bool HumanCharacterStudioController::addSocialParticipant(
    const CharacterSocialParticipantConfig& rawConfig) {
    if (!configured_ || !socialRuntime_.configured()) return false;
    if (socialParticipantCount() >= kCharacterSocialMaxParticipants)
        return false;
    CharacterSocialParticipantConfig cfg = rawConfig;
    cfg.sanitize();
    uint32_t nextId = 1u;
    for (const auto& existing : socialParticipantConfigs_)
        nextId = std::max(nextId, existing.id + 1u);
    if (cfg.id == 0u) cfg.id = nextId;
    if (cfg.name.empty())
        cfg.name = "Participant " +
                   std::to_string(socialParticipantConfigs_.size() + 1u);
    CharacterDefinition def = character_.definition();
    def.id = "character.social." + std::to_string(cfg.id);
    def.name = cfg.name;
    def.anatomy.social = cfg.profile;
    if (std::abs(cfg.heightScale - 1.0f) > 1.0e-4f) {
        def.anatomy.proportions.height = std::clamp(
            def.anatomy.proportions.height * cfg.heightScale, 1.35f, 2.15f);
    }
    if (cfg.skinMelanin >= 0.0f) def.anatomy.skin.melanin = cfg.skinMelanin;
    if (cfg.skinRoughness >= 0.0f)
        def.anatomy.skin.roughness = cfg.skinRoughness;
    def.anatomy.sanitize();
    CharacterInstance inst;
    std::string error;
    if (!inst.initialize(def, library_, &error)) {
        std::cerr << "[HumanCharacter] add social participant failed: "
                  << error << std::endl;
        return false;
    }
    SkeletonPose& pose = inst.pose();
    pose.rootPosition = cfg.initialPosition;
    pose.rootRotation = glm::angleAxis(glm::radians(cfg.initialYawDeg),
                                       glm::vec3(0.0f, 1.0f, 0.0f));
    pose.localRotations[static_cast<size_t>(CharacterBoneId::LeftShoulder)] =
        glm::angleAxis(0.075f, glm::vec3(0.0f, 0.0f, 1.0f));
    pose.localRotations[static_cast<size_t>(CharacterBoneId::RightShoulder)] =
        glm::angleAxis(-0.075f, glm::vec3(0.0f, 0.0f, 1.0f));
    pose.localRotations[static_cast<size_t>(CharacterBoneId::LeftElbow)] =
        glm::angleAxis(-0.18f, glm::vec3(1.0f, 0.0f, 0.0f));
    pose.localRotations[static_cast<size_t>(CharacterBoneId::RightElbow)] =
        glm::angleAxis(-0.18f, glm::vec3(1.0f, 0.0f, 0.0f));
    socialCharacters_.push_back(std::move(inst));
    socialEditProfiles_.push_back(def.anatomy);
    socialParticipantConfigs_.push_back(cfg);
    socialCharacterActive_.push_back(cfg.active);
    socialFaceHashes_.push_back(0u);
    if (!resetSocial()) return false;
    return true;
}

bool HumanCharacterStudioController::removeLastSocialParticipant() {
    if (!configured_ || socialCharacters_.empty()) return false;
    socialCharacters_.pop_back();
    if (!socialEditProfiles_.empty()) socialEditProfiles_.pop_back();
    if (socialParticipantConfigs_.size() > 1u)
        socialParticipantConfigs_.pop_back();
    if (socialCharacterActive_.size() > 1u)
        socialCharacterActive_.pop_back();
    if (socialFaceHashes_.size() > 1u) socialFaceHashes_.pop_back();
    if (!resetSocial()) return false;
    return true;
}

bool HumanCharacterStudioController::setSpeechEnabled(bool enabled) {
    if (!configured_ || !speechRuntime_.configured()) {
        speechEnabled_ = false;
        return false;
    }
    if (enabled == speechEnabled_) return true;
    speechEnabled_ = enabled;
    if (enabled) {
        speechRuntime_.setPaused(false);
        updateSpeechPositions();
        applySpeechToCharacters();
        refreshSocialPose();
    } else {
        speechRuntime_.stopConversation();
        applySocialRuntimeToCharacters();
        refreshSocialPose();
    }
    return true;
}

void HumanCharacterStudioController::setSpeechPaused(bool paused) {
    if (speechRuntime_.configured()) speechRuntime_.setPaused(paused);
}

bool HumanCharacterStudioController::resetSpeech() {
    if (!configured_ || !speechRuntime_.configured()) return false;
    std::vector<CharacterSpeechParticipantConfig> participants;
    const uint32_t count = speechRuntime_.participantCount();
    for (uint32_t i = 0; i < count; ++i) {
        CharacterSpeechParticipantConfig cfg;
        cfg.id = speechRuntime_.participantId(i);
        if (i < socialParticipantConfigs_.size()) {
            cfg.name = socialParticipantConfigs_[i].name;
            cfg.active = socialParticipantConfigs_[i].active;
            cfg.position = socialParticipantConfigs_[i].initialPosition;
            cfg.yawDeg = socialParticipantConfigs_[i].initialYawDeg;
        } else {
            cfg.name = "Participant " + std::to_string(i + 1u);
        }
        cfg.voice = i < speechVoiceProfiles_.size()
            ? speechVoiceProfiles_[i] : speechRuntime_.voiceProfile(i);
        cfg.sanitize();
        participants.push_back(std::move(cfg));
    }
    if (!speechRuntime_.reset(character_.skeleton(), editProfile_,
                              participants))
        return false;
    speechRuntime_.setSynthesisCacheDirectory(speechCacheDirectory_);
    speechRuntime_.setProvider(speechProvider_);
    speechRuntime_.setAudioBackend(speechAudioBackend_);
    speechRuntime_.setSocialRuntime(&socialRuntime_);
    auto scripted = std::make_shared<ScriptedDialogueController>();
    scripted->loadScript(speechSceneDialogue_);
    speechRuntime_.setDialogueController(scripted);
    speechRuntime_.setPaused(false);
    updateSpeechPositions();
    if (speechEnabled_) applySpeechToCharacters();
    refreshSocialPose();
    return true;
}

bool HumanCharacterStudioController::seekSpeech(double animationTimeSeconds) {
    if (!configured_ || !speechRuntime_.configured()) return false;
    if (!speechRuntime_.seekTo(animationTimeSeconds)) return false;
    if (speechEnabled_) applySpeechToCharacters();
    refreshSocialPose();
    return true;
}

void HumanCharacterStudioController::setSpeechAudioBackend(
    SpeechAudioBackend* backend) {
    speechAudioBackend_ = backend;
    if (speechRuntime_.configured())
        speechRuntime_.setAudioBackend(backend);
}

void HumanCharacterStudioController::setSpeechCacheDirectory(
    const std::string& directory) {
    speechCacheDirectory_ = directory;
    if (speechRuntime_.configured())
        speechRuntime_.setSynthesisCacheDirectory(directory);
}

void HumanCharacterStudioController::setSpeechProvider(const std::string& name) {
    speechProvider_ = name;
    if (speechRuntime_.configured()) speechRuntime_.setProvider(name);
}

std::string HumanCharacterStudioController::speechProvider() const {
    return speechRuntime_.configured() ? speechRuntime_.provider()
                                       : speechProvider_;
}

std::vector<std::string>
HumanCharacterStudioController::speechProviderNames() const {
    return speechRuntime_.configured() ? speechRuntime_.providerNames()
                                       : std::vector<std::string>{};
}

void HumanCharacterStudioController::setSpeechListener(
    const glm::vec3& position, const glm::vec3& forward,
    const glm::vec3& up) {
    if (speechRuntime_.configured())
        speechRuntime_.setListener(position, forward, up);
}

const CharacterVoiceProfile&
HumanCharacterStudioController::speechVoiceProfile(size_t index) const {
    static const CharacterVoiceProfile fallback;
    if (speechRuntime_.configured() && index < speechRuntime_.participantCount())
        return speechRuntime_.voiceProfile(static_cast<uint32_t>(index));
    return fallback;
}

bool HumanCharacterStudioController::setSpeechVoiceProfile(
    size_t index, const CharacterVoiceProfile& profile) {
    if (!configured_ || !speechRuntime_.configured() ||
        index >= speechRuntime_.participantCount())
        return false;
    CharacterVoiceProfile safe = profile;
    safe.sanitize();
    if (!safe.valid()) return false;
    const uint32_t id = speechRuntime_.participantId(
        static_cast<uint32_t>(index));
    if (!speechRuntime_.setVoiceProfile(id, safe)) return false;
    if (index < speechVoiceProfiles_.size())
        speechVoiceProfiles_[index] = safe;
    else
        speechVoiceProfiles_.push_back(safe);
    return true;
}

const CharacterSpeechSample& HumanCharacterStudioController::speechSample(
    size_t index) const {
    static const CharacterSpeechSample empty;
    if (speechRuntime_.configured() && index < speechRuntime_.participantCount())
        return speechRuntime_.sample(static_cast<uint32_t>(index));
    return empty;
}

const CharacterSpeechState& HumanCharacterStudioController::speechState(
    size_t index) const {
    static const CharacterSpeechState empty;
    if (speechRuntime_.configured() && index < speechRuntime_.participantCount())
        return speechRuntime_.state(static_cast<uint32_t>(index));
    return empty;
}

const CharacterSpeechUtterance* HumanCharacterStudioController::speechUtterance(
    uint64_t id) const {
    return speechRuntime_.configured() ? speechRuntime_.utterance(id)
                                       : nullptr;
}

uint64_t HumanCharacterStudioController::submitSpeech(
    size_t participantIndex, const std::string& text,
    VoiceExpression expression, float rateScale, float pitchScale,
    float volume, double startTime, bool interrupt,
    const std::vector<SpeechClipEvent>& events) {
    if (!configured_ || !speechRuntime_.configured() ||
        participantIndex >= speechRuntime_.participantCount())
        return 0u;
    if (!speechEnabled_) setSpeechEnabled(true);
    const uint32_t id = speechRuntime_.participantId(
        static_cast<uint32_t>(participantIndex));
    return speechRuntime_.submitSpeech(id, text, expression, rateScale,
                                       pitchScale, volume, startTime,
                                       interrupt, events);
}

bool HumanCharacterStudioController::submitDialogueLine(
    const DialogueLine& line) {
    if (!configured_ || !speechRuntime_.configured()) return false;
    if (!speechEnabled_) setSpeechEnabled(true);
    return speechRuntime_.submitDialogueLine(line);
}

bool HumanCharacterStudioController::submitDialogueText(
    size_t participantIndex, const std::string& text,
    VoiceExpression expression) {
    if (!configured_ || !speechRuntime_.configured() ||
        participantIndex >= speechRuntime_.participantCount())
        return false;
    if (!speechEnabled_) setSpeechEnabled(true);
    const uint32_t id = speechRuntime_.participantId(
        static_cast<uint32_t>(participantIndex));
    return speechRuntime_.submitDialogueText(id, text, expression);
}

bool HumanCharacterStudioController::submitRecognitionResult(
    const SpeechRecognitionResult& result) {
    if (!configured_ || !speechRuntime_.configured()) return false;
    if (!speechEnabled_) setSpeechEnabled(true);
    return speechRuntime_.submitRecognitionResult(result);
}

bool HumanCharacterStudioController::waitForSpeechSynthesis(
    uint64_t utteranceId, std::string* error) {
    if (!speechRuntime_.configured()) return false;
    const bool ok = speechRuntime_.waitForUtterance(utteranceId, error);
    if (ok && speechEnabled_) applySpeechToCharacters();
    return ok;
}

bool HumanCharacterStudioController::synthesizePendingSpeech(
    std::string* error) {
    if (!speechRuntime_.configured()) return false;
    const bool ok = speechRuntime_.synthesizePendingNow(error);
    if (ok && speechEnabled_) applySpeechToCharacters();
    return ok;
}

bool HumanCharacterStudioController::interruptSpeech(size_t participantIndex,
                                                     bool resumeAfter) {
    if (!speechRuntime_.configured() ||
        participantIndex >= speechRuntime_.participantCount())
        return false;
    const uint32_t id = speechRuntime_.participantId(
        static_cast<uint32_t>(participantIndex));
    if (!speechRuntime_.interruptSpeech(id, resumeAfter)) return false;
    if (speechEnabled_) applySpeechToCharacters();
    return true;
}

bool HumanCharacterStudioController::pauseSpeech(size_t participantIndex) {
    if (!speechRuntime_.configured() ||
        participantIndex >= speechRuntime_.participantCount())
        return false;
    const uint32_t id = speechRuntime_.participantId(
        static_cast<uint32_t>(participantIndex));
    if (!speechRuntime_.pauseSpeech(id)) return false;
    if (speechEnabled_) applySpeechToCharacters();
    return true;
}

bool HumanCharacterStudioController::resumeSpeech(size_t participantIndex) {
    if (!speechRuntime_.configured() ||
        participantIndex >= speechRuntime_.participantCount())
        return false;
    const uint32_t id = speechRuntime_.participantId(
        static_cast<uint32_t>(participantIndex));
    if (!speechRuntime_.resumeSpeech(id)) return false;
    if (speechEnabled_) applySpeechToCharacters();
    return true;
}

bool HumanCharacterStudioController::stopSpeech(size_t participantIndex) {
    if (!speechRuntime_.configured() ||
        participantIndex >= speechRuntime_.participantCount())
        return false;
    const uint32_t id = speechRuntime_.participantId(
        static_cast<uint32_t>(participantIndex));
    if (!speechRuntime_.stopSpeech(id)) return false;
    if (speechEnabled_) applySpeechToCharacters();
    return true;
}

bool HumanCharacterStudioController::setSpeechExpression(
    size_t participantIndex, VoiceExpression expression) {
    if (!speechRuntime_.configured() ||
        participantIndex >= speechRuntime_.participantCount())
        return false;
    const uint32_t id = speechRuntime_.participantId(
        static_cast<uint32_t>(participantIndex));
    if (!speechRuntime_.setExpression(id, expression)) return false;
    if (speechEnabled_) applySpeechToCharacters();
    return true;
}

bool HumanCharacterStudioController::triggerVocalization(
    size_t participantIndex, VocalizationType type) {
    if (!speechRuntime_.configured() ||
        participantIndex >= speechRuntime_.participantCount())
        return false;
    const uint32_t id = speechRuntime_.participantId(
        static_cast<uint32_t>(participantIndex));
    if (!speechRuntime_.triggerVocalization(id, type)) return false;
    if (speechEnabled_) applySpeechToCharacters();
    return true;
}

bool HumanCharacterStudioController::triggerSpeechEvent(
    size_t participantIndex, const SpeechClipEvent& event) {
    if (!speechRuntime_.configured() ||
        participantIndex >= speechRuntime_.participantCount())
        return false;
    const uint32_t id = speechRuntime_.participantId(
        static_cast<uint32_t>(participantIndex));
    if (!speechRuntime_.triggerDialogueEvent(id, event)) return false;
    if (speechEnabled_) applySpeechToCharacters();
    return true;
}

void HumanCharacterStudioController::setSpeechConversationEnabled(bool enabled) {
    if (speechRuntime_.configured())
        speechRuntime_.setConversationEnabled(enabled);
}

void HumanCharacterStudioController::setSpeechAllowOverlap(bool allow) {
    if (speechRuntime_.configured()) speechRuntime_.setAllowOverlap(allow);
}

void HumanCharacterStudioController::setSpeechBackchannelEnabled(bool enabled) {
    if (speechRuntime_.configured())
        speechRuntime_.setBackchannelEnabled(enabled);
}

void HumanCharacterStudioController::setSpeechTurnDuration(double seconds) {
    if (speechRuntime_.configured()) speechRuntime_.setTurnDuration(seconds);
}

bool HumanCharacterStudioController::startSpeechConversation(uint32_t speakerId) {
    if (!speechRuntime_.configured()) return false;
    if (!speechEnabled_) setSpeechEnabled(true);
    if (!speechRuntime_.startConversation(speakerId)) return false;
    refreshSocialPose();
    return true;
}

bool HumanCharacterStudioController::stopSpeechConversation() {
    if (!speechRuntime_.configured()) return false;
    if (!speechRuntime_.stopConversation()) return false;
    if (speechEnabled_) applySpeechToCharacters();
    refreshSocialPose();
    return true;
}

void HumanCharacterStudioController::setMicrophoneEnabled(bool enabled) {
    speechRecognition_.setMicrophoneEnabled(enabled);
}

bool HumanCharacterStudioController::startSpeechListening(
    const std::string& language, std::string* error) {
    if (!speechRecognition_.startListening(language, error)) return false;
    if (speechMicrophoneCapture_ && speechMicrophoneCapture_->available()) {
        if (!speechMicrophoneCapture_->start(48000)) {
            if (error) *error = "microphone capture failed to start";
            speechRecognition_.stopListening();
            return false;
        }
    }
    return true;
}

void HumanCharacterStudioController::stopSpeechListening() {
    speechRecognition_.stopListening();
    if (speechMicrophoneCapture_) speechMicrophoneCapture_->stop();
}

void HumanCharacterStudioController::pollSpeechCapture() {
    if (!speechMicrophoneCapture_ || !speechRecognition_.listening() ||
        !speechMicrophoneCapture_->capturing())
        return;
    std::vector<float> samples;
    int sampleRate = 48000;
    if (speechMicrophoneCapture_->read(samples, sampleRate) &&
        !samples.empty()) {
        std::string error;
        speechRecognition_.feedAudio(samples.data(), samples.size(),
                                     sampleRate, &error);
    }
}

bool HumanCharacterStudioController::feedSpeechRecognitionAudio(
    const float* pcm, size_t sampleCount, int sampleRate, std::string* error) {
    return speechRecognition_.feedAudio(pcm, sampleCount, sampleRate, error);
}

bool HumanCharacterStudioController::pollSpeechRecognition(
    SpeechRecognitionResult& out) {
    return speechRecognition_.poll(out);
}

void HumanCharacterStudioController::setSpeechRecognitionProvider(
    const std::string& name) {
    speechRecognition_.setProvider(name);
}

std::string HumanCharacterStudioController::speechRecognitionProvider() const {
    return speechRecognition_.providerName();
}

std::vector<std::string>
HumanCharacterStudioController::speechRecognitionProviderNames() const {
    return speechRecognition_.providerNames();
}

float HumanCharacterStudioController::breathingArgument() const {
    if (speechEnabled_ && speechRuntime_.configured() &&
        speechRuntime_.sample(0u).active)
        return clamp01(speechRuntime_.breath(0u));
    return breathingDriven_ ? clamp01(breathing_) : -1.0f;
}

float HumanCharacterStudioController::breathing() const {
    if (!configured_) return 0.0f;
    if (speechEnabled_ && speechRuntime_.configured() &&
        speechRuntime_.sample(0u).active)
        return clamp01(speechRuntime_.breath(0u));
    if (breathingDriven_) return clamp01(breathing_);
    const CharacterAnatomyProfile& profile = character_.anatomyProfile();
    if (!profile.microMotionEnabled) return 0.0f;
    const float phase = 2.0f * 3.14159265358979323846f *
                        profile.breathingRateHz * sceneTimeSeconds_;
    return clamp01((0.5f - 0.5f * std::cos(phase)) *
                   std::clamp(profile.breathingAmplitude, 0.0f, 1.0f));
}

float HumanCharacterStudioController::debugWorldScale() const {
    const CharacterAnatomyProfile& profile = character_.anatomyProfile();
    return profile.proportions.height / 1.75f;
}

void HumanCharacterStudioController::resetEditProfile() {
    editProfile_ = character_.anatomyProfile();
}

void HumanCharacterStudioController::commitPoseEdit() {
    if (!configured_) return;
    character_.skeleton().clampPose(character_.pose());
    poseDirty_ = true;
    bodiesDirty_ = true;
    refreshAfterEdit();
}

bool HumanCharacterStudioController::setJointConstraint(
    CharacterBoneId bone, const JointConstraint& joint) {
    if (!configured_) return false;
    if (!character_.setJointConstraint(bone, joint)) return false;
    poseDirty_ = true;
    bodiesDirty_ = true;
    refreshAfterEdit();
    return true;
}

bool HumanCharacterStudioController::commitMovementEdit() {
    if (!configured_) return false;
    editProfile_.sanitize();
    std::string error;
    if (!editProfile_.validate(&error)) {
        std::cerr << "[HumanCharacter] invalid movement profile: " << error
                  << std::endl;
        return false;
    }
    if (!character_.setAnatomyProfile(editProfile_, &error, 0)) {
        std::cerr << "[HumanCharacter] failed to apply movement profile: "
                  << error << std::endl;
        return false;
    }
    interactionRuntime_.synchronizeContext(character_.skeleton(),
                                           editProfile_, locomotionGround_,
                                           interactionEnvironment_);
    return true;
}

void HumanCharacterStudioController::setInspectedBone(int boneIndexOrMinusOne) {
    inspectedBone_ = boneIndexOrMinusOne >= 0 &&
        boneIndexOrMinusOne < static_cast<int>(kCharacterBoneCount)
        ? boneIndexOrMinusOne : -1;
    if (configured_) commitAnatomyEdit(0);
}

bool HumanCharacterStudioController::applySkeletalProfilePreset(
    SkeletalProfilePreset preset) {
    if (!configured_) return false;
    editProfile_.applySkeletalPreset(preset);
    const bool ok = commitAnatomyEdit(kAllCharacterRegionsMask);
    if (ok) {
        landmarks_ = AnatomicalLandmarkCatalogue::createDefaultHuman(
            character_.skeleton());
    }
    return ok;
}

bool HumanCharacterStudioController::commitAnatomyEdit(
    uint64_t dirtyRegionMask) {
    if (!configured_) return false;
    editProfile_.sanitize();
    std::string error;
    if (!editProfile_.validate(&error)) {
        std::cerr << "[HumanCharacter] invalid anatomy profile: " << error
                  << std::endl;
        return false;
    }
    if (!character_.setAnatomyProfile(editProfile_, &error, dirtyRegionMask)) {
        std::cerr << "[HumanCharacter] failed to apply anatomy profile: "
                  << error << std::endl;
        return false;
    }
    if (configured_)
        landmarks_ = AnatomicalLandmarkCatalogue::createDefaultHuman(
            character_.skeleton());
    jawOpen_ = editProfile_.face.jawOpen;
    leftEyeBlink_ = editProfile_.face.blinkLeft;
    rightEyeBlink_ = editProfile_.face.blinkRight;
    if (dirtyRegionMask != 0) profileDirty_ = true;
    bodiesDirty_ = true;
    refreshAfterEdit();
    return true;
}

bool HumanCharacterStudioController::commitSkinMaterialEdit(
    uint64_t dirtyRegionMask) {
    if (!configured_) return false;
    editProfile_.sanitize();
    std::string error;
    if (!editProfile_.validate(&error)) {
        std::cerr << "[HumanCharacter] invalid anatomy profile: " << error
                  << std::endl;
        return false;
    }
    if (bodies_.empty() || characterWords_.size() <
            CharacterSkinGpuSidecar::kTotalWords) {
        return commitAnatomyEdit(dirtyRegionMask);
    }
    DynamicSdfBodyGpu* primary = nullptr;
    for (DynamicSdfBodyGpu& body : bodies_) {
        if (body.meta.w == DynamicSdfBodyGpu::kCharacterField) {
            primary = &body;
            break;
        }
    }
    if (!primary || primary->cutMax.z < 0.5f)
        return commitAnatomyEdit(dirtyRegionMask);
    const uint32_t offset = static_cast<uint32_t>(primary->cutMax.z + 0.5f);
    if (static_cast<uint64_t>(offset) +
            CharacterSkinGpuSidecar::kTotalWords > characterWords_.size())
        return commitAnatomyEdit(dirtyRegionMask);
    std::array<CharacterNailFrame, CharacterSkinGpuSidecar::kNailFrameCount>
        nailFrames{};
    for (uint32_t i = 0; i < CharacterSkinGpuSidecar::kNailFrameCount; ++i) {
        if (!CharacterSkinGpuSidecar::decodeNailFrame(
                characterWords_, offset, i, nailFrames[i])) {
            return commitAnatomyEdit(dirtyRegionMask);
        }
    }
    if (!character_.setAnatomyProfile(editProfile_, &error, 0u)) {
        std::cerr << "[HumanCharacter] failed to apply skin material edit: "
                  << error << std::endl;
        return false;
    }
    const auto wrinkleDrivers = computeWrinkleDrivers(
        editProfile_, character_.skeleton(), character_.pose(),
        sceneTimeSeconds_);
    const std::array<float, 8> nailAppearance = {
        editProfile_.leftHand.nailRoughness,
        editProfile_.rightHand.nailRoughness,
        editProfile_.leftFoot.nailRoughness,
        editProfile_.rightFoot.nailRoughness,
        editProfile_.leftHand.nailLunulaVisibility,
        editProfile_.rightHand.nailLunulaVisibility,
        editProfile_.leftFoot.nailLunulaVisibility,
        editProfile_.rightFoot.nailLunulaVisibility};
    const uint32_t inspectionMode = characterVisualizationSkinInspectionMode(
        editProfile_.visualizationMode);
    if (!CharacterSkinGpuSidecar::overwrite(
            characterWords_, offset, editProfile_.skin, wrinkleDrivers,
            nailFrames, inspectionMode, &nailAppearance)) {
        return commitAnatomyEdit(dirtyRegionMask);
    }
    (void)dirtyRegionMask;
    poseDirty_ = false;
    profileDirty_ = false;
    activationDirty_ = false;
    bodiesDirty_ = false;
    // Geometry/model/nail frames are unchanged; the next renderer frame reads
    // the same word-vector pointer and sees the rewritten sidecar.
    ++diagnostics_.poseUpdateCount;
    updateDiagnostics();
    return true;
}

bool HumanCharacterStudioController::commitHairMaterialEdit() {
    if (!configured_) return false;
    editProfile_.sanitize();
    std::string error;
    if (!editProfile_.validate(&error)) {
        std::cerr << "[HumanCharacter] invalid hair profile: " << error
                  << std::endl;
        return false;
    }
    DynamicSdfBodyGpu* primary = nullptr;
    for (DynamicSdfBodyGpu& body : bodies_) {
        if (body.meta.w == DynamicSdfBodyGpu::kCharacterField) {
            primary = &body;
            break;
        }
    }
    if (!primary || primary->cutMax.z < 0.5f) {
        return commitAnatomyEdit(0u);
    }
    const uint32_t skinOffset =
        static_cast<uint32_t>(primary->cutMax.z + 0.5f);
    if (static_cast<uint64_t>(skinOffset) +
            CharacterSkinGpuSidecar::kTotalWords > characterWords_.size())
        return commitAnatomyEdit(0u);
    const uint32_t hairOffset =
        skinOffset + CharacterSkinGpuSidecar::kTotalWords;
    CharacterHairGpuHeader oldHeader;
    if (!CharacterHairGpuBuffer::decodeHeaderAfterSkin(
            characterWords_, skinOffset, oldHeader)) {
        return commitAnatomyEdit(0u);
    }
    // Primary hair block must be the trailing block for an in-place resize;
    // multi-character scenes with following social blocks fall back to the
    // existing body repack path.
    if (static_cast<uint64_t>(hairOffset) + oldHeader.totalWords !=
            characterWords_.size() &&
        characterWords_.size() > static_cast<size_t>(hairOffset) +
                                      oldHeader.totalWords) {
        if (!character_.setAnatomyProfile(editProfile_, &error, 0u)) {
            std::cerr << "[HumanCharacter] failed to apply hair edit: "
                      << error << std::endl;
            return false;
        }
        rebuildBodies();
        ++diagnostics_.hairIncrementalUpdateCount;
        return true;
    }

    const auto hb0 = std::chrono::steady_clock::now();
    std::vector<CharacterHairStrand> strands;
    uint32_t candidateCount = 0u;
    uint32_t rejectedCount = 0u;
    const uint64_t hairLayerMask = editProfile_.effectiveLayerMask();
    const bool hairVisible =
        (hairLayerMask & anatomicalLayerBit(AnatomicalLayer::HairClothing)) != 0u;
    if (hairVisible && configured_) {
        const auto& prims = character_.anatomyDeformer().primitives();
        const uint32_t availableWords = static_cast<uint32_t>(
            kCharacterSdfMaxWords - hairOffset);
        const uint32_t maxStrands =
            CharacterHairGpuBuffer::maxStrandsForWordBudget(availableWords);
        strands = CharacterHairSystem::generate(
            prims, editProfile_, character_.skeleton(),
            character_.pose(), sceneTimeSeconds_, maxStrands,
            &candidateCount, &rejectedCount);
    }
    const auto hb1 = std::chrono::steady_clock::now();
    const float hairBuildMs = std::chrono::duration<float, std::milli>(
        hb1 - hb0).count();

    std::vector<glm::vec4> rewritten;
    rewritten.reserve(static_cast<size_t>(hairOffset) +
                      CharacterHairGpuBuffer::kMaxWords);
    rewritten.insert(rewritten.end(), characterWords_.begin(),
                     characterWords_.begin() + hairOffset);
    uint32_t newOffset = 0u;
    if (!CharacterHairGpuBuffer::append(
            rewritten, strands, editProfile_.hair,
            characterVisualizationHairInspectionMode(
                editProfile_.visualizationMode),
            kCharacterSdfMaxWords, newOffset) ||
        newOffset != hairOffset) {
        return commitAnatomyEdit(0u);
    }
    if (!character_.setAnatomyProfile(editProfile_, &error, 0u)) {
        std::cerr << "[HumanCharacter] failed to apply hair material edit: "
                  << error << std::endl;
        return false;
    }
    characterWords_ = std::move(rewritten);
    CharacterHairGpuHeader newHeader;
    uint32_t strandCount = 0u;
    uint32_t nodeCount = 0u;
    uint32_t wordCount = 0u;
    if (CharacterHairGpuBuffer::decodeHeader(characterWords_, newOffset,
                                             newHeader)) {
        strandCount = newHeader.strandCount;
        nodeCount = newHeader.nodeCount;
        wordCount = newHeader.totalWords;
    }
    // Expand the primary body AABB to cover the regenerated strand extents.
    glm::vec3 bmin = glm::vec3(primary->boundsMin);
    glm::vec3 bmax = glm::vec3(primary->boundsMax);
    // Shrink bounds back to the SDF field first (stored field bounds are not
    // separately retained; keep existing union if hair shrank, which is safe
    // and conservative).
    for (const CharacterHairStrand& s : strands) {
        const float r = std::max({s.rootRadius, s.midRadius, s.tipRadius});
        bmin = glm::min(bmin, glm::min(s.root, glm::min(s.mid, s.tip)) -
                                 glm::vec3(r));
        bmax = glm::max(bmax, glm::max(s.root, glm::max(s.mid, s.tip)) +
                                 glm::vec3(r));
    }
    setBodyBounds(*primary, bmin, bmax);
    diagnostics_.hairStrandCount = strandCount;
    diagnostics_.hairCandidateCount = candidateCount;
    diagnostics_.hairRejectedCount = rejectedCount;
    diagnostics_.hairWordCount = wordCount;
    diagnostics_.hairBytes = wordCount * static_cast<uint32_t>(sizeof(glm::vec4));
    diagnostics_.hairBvhNodeCount = nodeCount;
    diagnostics_.lastHairBuildMs = hairBuildMs;
    diagnostics_.characterSdfWordCount =
        static_cast<uint32_t>(characterWords_.size());
    diagnostics_.gpuUploadBytes = static_cast<uint32_t>(
        bodies_.size() * sizeof(DynamicSdfBodyGpu) +
        characterWords_.size() * sizeof(glm::vec4) +
        sizeof(DynamicSdfParamsGpu));
    ++diagnostics_.poseUpdateCount;
    ++diagnostics_.hairIncrementalUpdateCount;
    poseDirty_ = false;
    profileDirty_ = false;
    activationDirty_ = false;
    bodiesDirty_ = false;
    return true;
}

void HumanCharacterStudioController::refreshAfterEdit() {
    if (!configured_) return;
    character_.updateAnatomy(&activation_, sceneTimeSeconds_,
                             breathingArgument(), false);
    rebuildBodies();
    analyzeSelfIntersections();
    poseDirty_ = false;
    profileDirty_ = false;
    activationDirty_ = false;
    bodiesDirty_ = false;
    lastUploadedVersion_ =
        character_.anatomyDeformer().diagnostics().version;
    lastUpdateTime_ = sceneTimeSeconds_;
}

bool HumanCharacterStudioController::initializeLocomotion() {
    if (!configured_) return false;
    interactionRuntime_.configure(1.0 / 120.0);
    locomotionIntent_.sanitize();
    locomotionGround_.sanitize();
    interactionIntent_.locomotion = locomotionIntent_;
    interactionIntent_.sanitize();
    if (!interactionRuntime_.reset(character_.skeleton(), editProfile_,
                                   locomotionGround_, interactionEnvironment_,
                                   interactionIntent_))
        return false;
    SkeletonPose pose;
    CharacterInteractionSample sample;
    if (!interactionRuntime_.currentPose(pose, sample)) return false;
    interactionSample_ = sample;
    locomotionSample_ = sample.locomotion;
    return true;
}

void HumanCharacterStudioController::applyLocomotionActivation(
    const CharacterLocomotionSample& sample) {
    auto setAlias = [&](const char* alias, float value) {
        std::string ids[6];
        const size_t count = MuscleActivationState::muscleIdsForChannelAlias(
            alias, ids, 6);
        if (count == 0) return;
        const float v = clamp01(value);
        activationChannelValues_[alias] = v;
        for (size_t i = 0; i < count; ++i) activation_.setActivation(ids[i], v);
    };
    setAlias("QuadricepsLeft", sample.leftQuadriceps);
    setAlias("QuadricepsRight", sample.rightQuadriceps);
    setAlias("HamstringsLeft", sample.leftHamstring);
    setAlias("HamstringsRight", sample.rightHamstring);
    setAlias("GastrocnemiusLeft", sample.leftCalf);
    setAlias("GastrocnemiusRight", sample.rightCalf);
    setAlias("SoleusLeft", sample.leftSoleus);
    setAlias("SoleusRight", sample.rightSoleus);
    setAlias("GluteusLeft", sample.leftGlute);
    setAlias("GluteusRight", sample.rightGlute);
    setAlias("DeltoidLeft", sample.leftDeltoid);
    setAlias("DeltoidRight", sample.rightDeltoid);
    setAlias("BicepsLeft", sample.leftBiceps);
    setAlias("BicepsRight", sample.rightBiceps);
    setAlias("TricepsLeft", sample.leftTriceps);
    setAlias("TricepsRight", sample.rightTriceps);
    setAlias("RectusAbdominis", sample.core);
    setAlias("ErectorSpinae", sample.erectorSpinae);
    setAlias("Trapezius", sample.trapezius);
    setAlias("LatissimusDorsi", sample.latissimus);
    setAlias("PectoralisMajor", sample.pectoralis);
    setAlias("Diaphragm", sample.diaphragm);
    setAlias("ThenarLeft", sample.leftThenar);
    setAlias("ThenarRight", sample.rightThenar);
    activationDirty_ = true;
}

void HumanCharacterStudioController::applyLocomotionSampleToPose() {
    SkeletonPose pose;
    CharacterInteractionSample sample;
    if (!interactionRuntime_.samplePose(pose, sample)) return;
    character_.pose() = pose;
    interactionSample_ = sample;
    locomotionSample_ = sample.locomotion;
    applyLocomotionActivation(sample.locomotion);
    poseDirty_ = true;
    bodiesDirty_ = true;
}

void HumanCharacterStudioController::setLocomotionIntent(
    const CharacterLocomotionIntent& intent) {
    CharacterLocomotionIntent safe = intent;
    safe.sanitize();
    locomotionIntent_ = safe;
    interactionIntent_.locomotion = locomotionIntent_;
    interactionIntent_.sanitize();
    if (configured_) interactionRuntime_.setInput(interactionIntent_);
}

void HumanCharacterStudioController::setInteractionIntent(
    const CharacterInteractionIntent& intent) {
    CharacterInteractionIntent safe = intent;
    safe.sanitize();
    interactionIntent_ = safe;
    locomotionIntent_ = interactionIntent_.locomotion;
    locomotionIntent_.sanitize();
    if (configured_) interactionRuntime_.setInput(interactionIntent_);
}

void HumanCharacterStudioController::setLocomotionGround(
    const CharacterGroundSurface& ground) {
    CharacterGroundSurface safe = ground;
    safe.sanitize();
    locomotionGround_ = safe;
    if (locomotionEnabled_ && configured_) resetLocomotion();
}

bool HumanCharacterStudioController::setLocomotionEnabled(bool enabled) {
    if (!configured_) {
        locomotionEnabled_ = false;
        return false;
    }
    if (enabled == locomotionEnabled_) return true;
    locomotionEnabled_ = enabled;
    if (enabled) {
        return resetLocomotion();
    }
    interactionRuntime_.setPaused(false);
    return true;
}

bool HumanCharacterStudioController::resetLocomotion() {
    if (!configured_ || !locomotionEnabled_) return false;
    if (!initializeLocomotion()) return false;
    applyLocomotionSampleToPose();
    refreshAfterEdit();
    return true;
}

void HumanCharacterStudioController::setLocomotionPaused(bool paused) {
    if (!configured_) return;
    interactionRuntime_.setPaused(paused);
}

bool HumanCharacterStudioController::seekLocomotion(
    double animationTimeSeconds) {
    if (!configured_ || !locomotionEnabled_) return false;
    const CharacterInteractionIntent held = interactionIntent_;
    const CharacterInteractionRuntime::InputProvider provider =
        [held](double) { return held; };
    if (!interactionRuntime_.seekTo(animationTimeSeconds,
                                    character_.skeleton(), editProfile_,
                                    locomotionGround_, interactionEnvironment_,
                                    provider))
        return false;
    applyLocomotionSampleToPose();
    refreshAfterEdit();
    return true;
}

void HumanCharacterStudioController::applyLocomotionBalanceImpulse(
    const glm::vec2& impulse) {
    if (!configured_) return;
    interactionRuntime_.synchronizeContext(character_.skeleton(), editProfile_,
                                           locomotionGround_,
                                           interactionEnvironment_);
    interactionRuntime_.applyBalanceImpulse(impulse);
    if (locomotionEnabled_) {
        applyLocomotionSampleToPose();
        refreshAfterEdit();
    }
}

void HumanCharacterStudioController::clearLocomotionBalancePerturbation() {
    if (!configured_) return;
    interactionRuntime_.synchronizeContext(character_.skeleton(), editProfile_,
                                           locomotionGround_,
                                           interactionEnvironment_);
    interactionRuntime_.clearBalancePerturbation();
    if (locomotionEnabled_) {
        applyLocomotionSampleToPose();
        refreshAfterEdit();
    }
}

void HumanCharacterStudioController::applySocialParticipantValues(
    uint32_t participantIndex, const std::string& suffix,
    const AnimationValue& value, bool& poseChanged, bool& profileChanged,
    uint64_t& dirtyMask) {
    (void)profileChanged;
    (void)dirtyMask;
    if (participantIndex == 0u ||
        participantIndex - 1u >= socialCharacters_.size())
        return;
    CharacterInstance& inst = socialCharacters_[participantIndex - 1u];
    if (suffix == "Active") {
        setSocialCharacterActive(participantIndex, value.boolValue());
        return;
    }
    if (suffix == "Root.Position") {
        inst.pose().rootPosition = value.vec3();
        poseChanged = true;
        return;
    }
    if (suffix == "Root.Rotation") {
        inst.pose().rootRotation = glm::normalize(value.quat());
        poseChanged = true;
        return;
    }
    if (suffix == "Pelvis.VerticalOffset") {
        inst.pose().localOffsets[static_cast<size_t>(
            CharacterBoneId::Pelvis)].y = value.component(0);
        poseChanged = true;
        return;
    }
    CharacterBoneId bone = CharacterBoneId::Root;
    if (CharacterPropertyChannels::boneFromPropertySuffix(suffix, bone)) {
        inst.pose().localRotations[static_cast<size_t>(bone)] =
            glm::normalize(value.quat());
        poseChanged = true;
        return;
    }
    if (suffix.rfind("Social.", 0) == 0) {
        socialPlaybackMeta_["Social.Participant." +
                            std::to_string(participantIndex) + "." +
                            suffix.substr(7)] = value;
        return;
    }
    static const char* const kMetaKeys[] = {
        "Phase", "Intent", "Expression", "Gesture", "AttentionTarget",
        "AttentionParticipantId", "AttentionObjectId", "GazeTarget",
        "EyeContact", "PersonalSpaceDistance", "ContactActive", "GazeYaw",
        "GazePitch", "HeadYaw", "HeadPitch", "BlinkLeft", "BlinkRight",
        "Speaking", "Listening"};
    for (const char* key : kMetaKeys) {
        if (suffix == key) {
            socialPlaybackMeta_["Social.Participant." +
                                std::to_string(participantIndex) + "." +
                                suffix] = value;
            return;
        }
    }
    // Face.* values are applied in a deterministic second pass.
}

void HumanCharacterStudioController::applyAnimationValues(
    const std::unordered_map<std::string, AnimationValue>& values) {
    if (!configured_) return;
    bool changedPose = false;
    bool poseBoneChanged = false;
    uint64_t dirtyMask = 0;
    bool profileChanged = false;
    bool gestureChanged[2] = {false, false};
    bool pulseBody = false;
    SkeletonPose& pose = character_.pose();
    std::array<float, kFacialExpressionCount> expressionWeights{};
    std::array<bool, kFacialExpressionCount> expressionSet{};
    std::array<float, kFacialActionCount> actionWeights{};
    std::array<bool, kFacialActionCount> actionSet{};
    bool hasExpressionTrack = false;
    bool hasActionTrack = false;
    bool explicitJawSet = false;
    bool explicitBlinkLeftSet = false;
    bool explicitBlinkRightSet = false;
    float explicitJaw = 0.0f;
    float explicitBlinkLeft = 0.0f;
    float explicitBlinkRight = 0.0f;
    bool speechLipContactSet = false;
    bool speechLabiodentalSet = false;
    bool speechTongueHeightSet = false;
    bool speechTongueTipSet = false;
    bool speechTongueRetractSet = false;
    bool speechTongueExtensionSet = false;
    bool speechTeethVisibleSet = false;
    float speechLipContact = 0.0f;
    float speechLabiodental = 0.0f;
    float speechTongueHeight = 0.0f;
    float speechTongueTip = 0.0f;
    float speechTongueRetract = 0.0f;
    float speechTongueExtension = 0.0f;
    float speechTeethVisible = 0.0f;
    bool locEnabledSet = false;
    bool locEnabled = locomotionEnabled_;
    bool locPausedSet = false;
    bool locPaused = interactionRuntime_.paused();
    bool locIntentSet = false;
    CharacterLocomotionIntent locIntent = locomotionIntent_;
    CharacterInteractionIntent interIntent = interactionIntent_;
    bool interIntentChanged = false;
    bool interactionOverridesChanged = false;
    bool socialEnabledSet = false;
    bool socialEnabledValue = socialEnabled_;
    bool socialPausedSet = false;
    bool socialPausedValue = socialRuntime_.paused();
    bool speechEnabledSet = false;
    bool speechEnabledValue = speechEnabled_;
    bool speechPausedSet = false;
    bool speechPausedValue = speechRuntime_.paused();
    bool speechConversationSet = false;
    bool speechConversationValue = speechRuntime_.conversationEnabled();
    for (const auto& [id, value] : values) {
        if (id.rfind("Character.", 0) != 0) continue;
        const std::string suffix = id.substr(10);
        if (suffix.rfind("Social.Participant.", 0) == 0) {
            const std::string rest0 = suffix.substr(19);
            const size_t dot = rest0.find('.');
            if (dot != std::string::npos && dot > 0) {
                const uint32_t totalIndex = static_cast<uint32_t>(
                    std::strtoul(rest0.substr(0, dot).c_str(), nullptr, 10));
                const std::string rest = rest0.substr(dot + 1);
                if (rest.rfind("Face.", 0) != 0) {
                    applySocialParticipantValues(totalIndex, rest, value,
                                                 changedPose, profileChanged,
                                                 dirtyMask);
                }
            }
            continue;
        }
        if (suffix.rfind("Social.", 0) == 0) {
            const std::string key = suffix.substr(7);
            socialPlaybackMeta_[suffix] = value;
            if (key == "Enabled") {
                socialEnabledSet = true;
                socialEnabledValue = value.boolValue();
            } else if (key == "Paused") {
                socialPausedSet = true;
                socialPausedValue = value.boolValue();
            } else if (key == "Active") {
                setSocialCharacterActive(0, value.boolValue());
            }
            continue;
        }
        if (suffix == "Root.Position") {
            pose.rootPosition = value.vec3();
            changedPose = true;
        } else if (suffix == "Root.Rotation") {
            pose.rootRotation = glm::normalize(value.quat());
            changedPose = true;
        } else if (suffix == "Pelvis.VerticalOffset") {
            pose.localOffsets[static_cast<size_t>(CharacterBoneId::Pelvis)].y =
                value.component(0);
            changedPose = true;
        } else if (suffix == "Body.Breathing") {
            breathing_ = clamp01(value.component(0));
            breathingDriven_ = true;
            pulseBody = true;
        } else if (suffix == "Body.Heartbeat") {
            editProfile_.heartbeatAmplitude =
                std::clamp(value.component(0), 0.0f, 1.0f);
            profileChanged = true;
            dirtyMask |= torsoMask();
        } else if (suffix == "Body.BreathRate") {
            editProfile_.breathingRateHz =
                std::clamp(value.component(0), 0.02f, 2.0f);
            profileChanged = true;
            dirtyMask |= torsoMask();
        } else if (suffix == "Body.PosturalSway") {
            editProfile_.posturalSwayAmplitude =
                std::clamp(value.component(0), 0.0f, 1.0f);
            profileChanged = true;
            dirtyMask |= upperBodyMask();
        } else if (suffix == "Body.Fat") {
            editProfile_.fat.overallBodyFat =
                std::clamp(value.component(0), 0.0f, 1.0f);
            profileChanged = true;
            dirtyMask |= allBodyMask();
        } else if (suffix == "Body.SubcutaneousFat") {
            editProfile_.fat.subcutaneous =
                std::clamp(value.component(0), 0.0f, 1.0f);
            profileChanged = true;
            dirtyMask |= allBodyMask();
        } else if (suffix == "Body.VisceralFat") {
            editProfile_.fat.visceral =
                std::clamp(value.component(0), 0.0f, 1.0f);
            profileChanged = true;
            dirtyMask |= characterRegionBit(CharacterRegion::Abdomen);
        } else if (suffix == "Body.MuscleVolume") {
            editProfile_.proportions.muscleVolumeScale =
                std::clamp(value.component(0), 0.45f, 1.85f);
            profileChanged = true;
            dirtyMask |= allBodyMask();
        } else if (suffix == "Body.Height") {
            editProfile_.proportions.height =
                std::clamp(value.component(0), 1.35f, 2.15f);
            profileChanged = true;
            dirtyMask |= allBodyMask();
        } else if (suffix == "Body.ShoulderWidth") {
            editProfile_.proportions.shoulderWidth =
                std::clamp(value.component(0), 0.28f, 0.58f);
            profileChanged = true;
            dirtyMask |= allBodyMask();
        } else if (suffix == "Body.ChestWidth") {
            editProfile_.proportions.chestWidth =
                std::clamp(value.component(0), 0.20f, 0.48f);
            profileChanged = true;
            dirtyMask |= allBodyMask();
        } else if (suffix == "Body.WaistWidth") {
            editProfile_.proportions.waistWidth =
                std::clamp(value.component(0), 0.18f, 0.52f);
            profileChanged = true;
            dirtyMask |= allBodyMask();
        } else if (suffix == "Body.HipWidth") {
            editProfile_.proportions.hipWidth =
                std::clamp(value.component(0), 0.22f, 0.52f);
            profileChanged = true;
            dirtyMask |= allBodyMask();
        } else if (suffix == "Body.Asymmetry") {
            editProfile_.proportions.naturalAsymmetry =
                std::clamp(value.component(0), -1.0f, 1.0f);
            editProfile_.fat.asymmetry = editProfile_.proportions.naturalAsymmetry;
            profileChanged = true;
            dirtyMask |= allBodyMask();
        } else if (suffix == "Face.Jaw.Open") {
            explicitJaw = clamp01(value.component(0));
            explicitJawSet = true;
        } else if (suffix == "Face.LeftEye.Blink") {
            explicitBlinkLeft = clamp01(value.component(0));
            explicitBlinkLeftSet = true;
        } else if (suffix == "Face.RightEye.Blink") {
            explicitBlinkRight = clamp01(value.component(0));
            explicitBlinkRightSet = true;
        } else if (suffix == "Face.Gaze.Yaw") {
            editProfile_.face.gazeYawDeg =
                std::clamp(value.component(0), -45.0f, 45.0f);
            profileChanged = true;
            dirtyMask |= characterRegionBit(CharacterRegion::LeftEye) |
                         characterRegionBit(CharacterRegion::RightEye);
        } else if (suffix == "Face.Gaze.Pitch") {
            editProfile_.face.gazePitchDeg =
                std::clamp(value.component(0), -35.0f, 35.0f);
            profileChanged = true;
            dirtyMask |= characterRegionBit(CharacterRegion::LeftEye) |
                         characterRegionBit(CharacterRegion::RightEye);
        } else if (suffix == "LeftShoulder.Abduction" ||
                   suffix == "RightShoulder.Abduction") {
            // Compatibility channel; rotation track owns abduction.
        } else if (suffix.rfind("Face.Expression.", 0) == 0) {
            bool valid = false;
            const FacialExpression expr = expressionFromSuffix(suffix, valid);
            if (valid) {
                const size_t index = static_cast<size_t>(expr);
                if (index < expressionWeights.size()) {
                    expressionWeights[index] = clamp01(value.component(0));
                    expressionSet[index] = true;
                    hasExpressionTrack = true;
                }
            } else {
                ++diagnostics_.ignoredPropertyCount;
            }
        } else if (suffix.rfind("Face.Action.", 0) == 0) {
            bool valid = false;
            const FacialAction action = facialActionFromSuffix(
                suffix.substr(strlen("Face.Action.")), valid);
            if (valid) {
                const size_t index = static_cast<size_t>(action);
                if (index < actionWeights.size()) {
                    actionWeights[index] = clamp01(value.component(0));
                    actionSet[index] = true;
                    hasActionTrack = true;
                }
            } else {
                ++diagnostics_.ignoredPropertyCount;
            }
        } else if (suffix.rfind("Face.Speech.", 0) == 0) {
            const std::string key = suffix.substr(strlen("Face.Speech."));
            const float v = clamp01(value.component(0));
            if (key == "LipContact") { speechLipContact = v; speechLipContactSet = true; }
            else if (key == "Labiodental") { speechLabiodental = v; speechLabiodentalSet = true; }
            else if (key == "Tongue.Height") { speechTongueHeight = v; speechTongueHeightSet = true; }
            else if (key == "Tongue.Tip") { speechTongueTip = v; speechTongueTipSet = true; }
            else if (key == "Tongue.Retract") { speechTongueRetract = v; speechTongueRetractSet = true; }
            else if (key == "Tongue.Extension") { speechTongueExtension = v; speechTongueExtensionSet = true; }
            else if (key == "TeethVisible") { speechTeethVisible = v; speechTeethVisibleSet = true; }
            else ++diagnostics_.ignoredPropertyCount;
        } else if (suffix.rfind("Speech.", 0) == 0) {
            const std::string key = suffix.substr(7);
            socialPlaybackMeta_[suffix] = value;
            if (key == "Enabled") {
                speechEnabledSet = true;
                speechEnabledValue = value.boolValue();
            } else if (key == "Paused") {
                speechPausedSet = true;
                speechPausedValue = value.boolValue();
            } else if (key == "ConversationEnabled") {
                speechConversationSet = true;
                speechConversationValue = value.boolValue();
            }
        } else if (suffix.rfind("LeftHand.Gesture.", 0) == 0 ||
                   suffix.rfind("RightHand.Gesture.", 0) == 0) {
            const bool left = suffix.rfind("LeftHand.", 0) == 0;
            const std::string gestureName = suffix.substr(
                left ? strlen("LeftHand.Gesture.") : strlen("RightHand.Gesture."));
            HandGesture gesture;
            if (handGestureFromKey(gestureName.c_str(), gesture)) {
                gestureWeights_[left ? 0 : 1][static_cast<size_t>(gesture)] =
                    clamp01(value.component(0));
                gestureChanged[left ? 0 : 1] = true;
            } else {
                ++diagnostics_.ignoredPropertyCount;
            }
        } else if (suffix == "LeftHand.ThumbOpposition" ||
                   suffix == "RightHand.ThumbOpposition") {
            const bool left = suffix.rfind("LeftHand.", 0) == 0;
            HandParameters& hand = left ? editProfile_.leftHand
                                        : editProfile_.rightHand;
            hand.thumbOpposition = clamp01(value.component(0));
            profileChanged = true;
            dirtyMask |= handRegionMask(left);
        } else if (suffix == "LeftHand.TendonVisibility" ||
                   suffix == "RightHand.TendonVisibility") {
            const bool left = suffix.rfind("LeftHand.", 0) == 0;
            HandParameters& hand = left ? editProfile_.leftHand
                                        : editProfile_.rightHand;
            hand.tendonVisibility = clamp01(value.component(0));
            profileChanged = true;
            dirtyMask |= handRegionMask(left);
        } else if (suffix == "LeftFoot.ToeCurl" ||
                   suffix == "RightFoot.ToeCurl") {
            const bool left = suffix.rfind("LeftFoot.", 0) == 0;
            FootParameters& foot = left ? editProfile_.leftFoot
                                        : editProfile_.rightFoot;
            const float curl = std::clamp(value.component(0), -0.15f, 1.15f);
            foot.toeCurl.fill(curl);
            profileChanged = true;
            dirtyMask |= footRegionMask(left);
        } else if (suffix == "LeftFoot.Arch" ||
                   suffix == "RightFoot.Arch") {
            const bool left = suffix.rfind("LeftFoot.", 0) == 0;
            FootParameters& foot = left ? editProfile_.leftFoot
                                        : editProfile_.rightFoot;
            foot.archHeight = clamp01(value.component(0));
            profileChanged = true;
            dirtyMask |= footRegionMask(left);
        } else if (suffix == "Posture.ForwardHead" ||
                   suffix == "Posture.RoundedShoulders" ||
                   suffix == "Posture.Kyphosis" ||
                   suffix == "Posture.Lordosis" ||
                   suffix == "Posture.PelvicTilt" ||
                   suffix == "Posture.KneeValgus" ||
                   suffix == "Posture.FootRotation") {
            PostureParameters& p = editProfile_.posture;
            const float v = value.component(0);
            if (suffix == "Posture.ForwardHead") p.forwardHeadDeg = v;
            else if (suffix == "Posture.RoundedShoulders") p.roundedShouldersDeg = v;
            else if (suffix == "Posture.Kyphosis") p.thoracicKyphosisDeg = v;
            else if (suffix == "Posture.Lordosis") p.lumbarLordosisDeg = v;
            else if (suffix == "Posture.PelvicTilt") p.pelvicTiltDeg = v;
            else if (suffix == "Posture.KneeValgus") p.kneeValgusDeg = v;
            else p.footRotationDeg = v;
            profileChanged = true;
            dirtyMask |= allBodyMask();
        } else if (suffix.rfind("Muscles.", 0) == 0 &&
                   suffix.size() > 21 &&
                   suffix.compare(suffix.size() - 11, 11, ".Activation") == 0) {
            const std::string alias =
                suffix.substr(8, suffix.size() - 8 - 11);
            std::string ids[6];
            const size_t count = MuscleActivationState::muscleIdsForChannelAlias(
                alias, ids, 6);
            if (count > 0) {
                const float v = clamp01(value.component(0));
                activationChannelValues_[alias] = v;
                for (size_t i = 0; i < count; ++i)
                    activation_.setActivation(ids[i], v);
                activationDirty_ = true;
            } else {
                ++diagnostics_.ignoredPropertyCount;
            }
        } else if (suffix.rfind("Interaction.Object.", 0) == 0) {
            const std::string rest = suffix.substr(19);
            const size_t dot = rest.find('.');
            if (dot != std::string::npos && dot > 0) {
                const uint32_t objectId = static_cast<uint32_t>(
                    std::strtoul(rest.substr(0, dot).c_str(), nullptr, 10));
                const std::string field = rest.substr(dot + 1);
                if (objectId != 0u &&
                    (field == "Position" || field == "Rotation")) {
                    auto it =
                        interactionObjectOverrides_.find(objectId);
                    if (it == interactionObjectOverrides_.end()) {
                        CharacterInteractionObjectState st;
                        st.id = objectId;
                        st.dynamic = true;
                        if (const CharacterInteractionObject* def =
                                interactionEnvironment_.object(objectId)) {
                            st.position = def->position;
                            st.orientation = def->orientation;
                        } else if (const CharacterInteractionObjectState* prev =
                                       [&]()
                                           -> const CharacterInteractionObjectState* {
                                       for (uint32_t i = 0;
                                            i < interactionSample_.objectCount;
                                            ++i)
                                           if (interactionSample_.objects[i].id ==
                                               objectId)
                                               return &interactionSample_.objects[i];
                                       return nullptr;
                                   }()) {
                            st.position = prev->position;
                            st.orientation = prev->orientation;
                        }
                        it = interactionObjectOverrides_
                                 .emplace(objectId, st)
                                 .first;
                    }
                    if (field == "Position") {
                        const glm::vec3 p = value.vec3();
                        if (std::isfinite(p.x) && std::isfinite(p.y) &&
                            std::isfinite(p.z)) {
                            it->second.position = p;
                            interactionOverridesChanged = true;
                        }
                    } else {
                        const glm::quat q =
                            glm::normalize(value.quat());
                        if (std::isfinite(q.w) && std::isfinite(q.x) &&
                            std::isfinite(q.y) && std::isfinite(q.z)) {
                            it->second.orientation = q;
                            interactionOverridesChanged = true;
                        }
                    }
                } else {
                    ++diagnostics_.ignoredPropertyCount;
                }
            }
        } else if (suffix.rfind("Interaction.", 0) == 0) {
            const std::string key = suffix.substr(12);
            if (key == "Enabled") {
                locEnabledSet = true;
                locEnabled = value.component(0) > 0.5f;
            } else if (key == "TargetObjectId") {
                interIntent.targetObjectId = static_cast<uint32_t>(
                    std::max(0, value.intValue()));
                interIntentChanged = true;
            } else if (key == "LeftObjectId") {
                interIntent.leftObjectId = static_cast<uint32_t>(
                    std::max(0, value.intValue()));
                interIntentChanged = true;
            } else if (key == "RightObjectId") {
                interIntent.rightObjectId = static_cast<uint32_t>(
                    std::max(0, value.intValue()));
                interIntentChanged = true;
            } else if (key == "UseLeftHand") {
                interIntent.useLeftHand = value.boolValue();
                interIntentChanged = true;
            } else if (key == "UseRightHand") {
                interIntent.useRightHand = value.boolValue();
                interIntentChanged = true;
            } else if (key == "TwoHanded") {
                interIntent.twoHanded = value.boolValue();
                interIntentChanged = true;
            } else if (key == "GraspFamily") {
                const int raw = value.intValue();
                if (raw >= 0 &&
                    raw < static_cast<int>(CharacterGraspFamily::Count))
                    interIntent.graspFamily =
                        static_cast<CharacterGraspFamily>(raw);
                interIntentChanged = true;
            } else if (key == "Action") {
                const int raw = value.intValue();
                if (raw >= 0 &&
                    raw < static_cast<int>(CharacterInteractionAction::Count))
                    interIntent.action = static_cast<CharacterInteractionAction>(raw);
                interIntentChanged = true;
            } else if (key == "ContactActive") {
                interIntent.contactActive = value.boolValue();
                interIntentChanged = true;
            } else if (key == "GraspActive") {
                interIntent.graspActive = value.boolValue();
                interIntentChanged = true;
            } else if (key == "ReleaseRequested") {
                interIntent.releaseRequested = value.boolValue();
                interIntentChanged = true;
            } else if (key == "HasReachTarget") {
                interIntent.hasReachTarget = value.boolValue();
                interIntentChanged = true;
            } else if (key == "ReachTarget") {
                interIntent.reachTargetWorld = value.vec3();
                interIntentChanged = true;
            } else if (key == "InteractionStrength") {
                interIntent.interactionStrength = value.component(0);
                interIntentChanged = true;
            } else if (key == "ObjectMassScale") {
                interIntent.objectMassScale = value.component(0);
                interIntentChanged = true;
            } else if (key == "EnvironmentalContact") {
                interIntent.environmentalContact = value.boolValue();
                interIntentChanged = true;
            } else if (key == "EnvironmentalObjectId") {
                interIntent.environmentalObjectId = static_cast<uint32_t>(
                    std::max(0, value.intValue()));
                interIntentChanged = true;
            } else {
                ++diagnostics_.ignoredPropertyCount;
            }
        } else if (suffix.rfind("Locomotion.", 0) == 0) {
            const std::string key = suffix.substr(11);
            if (key == "Enabled") {
                locEnabledSet = true;
                locEnabled = value.component(0) > 0.5f;
            } else if (key == "Paused") {
                locPausedSet = true;
                locPaused = value.component(0) > 0.5f;
            } else if (key == "ForwardSpeed") {
                locIntent.forwardSpeed = value.component(0);
                locIntentSet = true;
            } else if (key == "StrafeSpeed") {
                locIntent.strafeSpeed = value.component(0);
                locIntentSet = true;
            } else if (key == "TurnRate") {
                locIntent.turnRateDeg = value.component(0);
                locIntentSet = true;
            } else if (key == "Run") {
                locIntent.runRequested = value.component(0) > 0.5f;
                locIntentSet = true;
            } else if (key == "Sit") {
                locIntent.sitAmount = value.component(0);
                locIntentSet = true;
            } else if (key == "Squat") {
                locIntent.squatAmount = value.component(0);
                locIntentSet = true;
            } else if (key == "Kneel") {
                locIntent.kneelAmount = value.component(0);
                locIntentSet = true;
            } else if (key == "WeightShift") {
                locIntent.weightShift = value.component(0);
                locIntentSet = true;
            } else if (key == "SingleLeg") {
                locIntent.singleLegAmount = value.component(0);
                locIntentSet = true;
            } else if (key == "SingleLegSupportLeft") {
                locIntent.singleLegSupportLeft = value.component(0) > 0.5f;
                locIntentSet = true;
            } else if (key == "Gesture") {
                const int raw = static_cast<int>(std::lround(value.component(0)));
                if (raw >= 0 &&
                    raw < static_cast<int>(CharacterUpperBodyGesture::Count))
                    locIntent.gesture = static_cast<CharacterUpperBodyGesture>(raw);
                locIntentSet = true;
            } else if (key == "GestureWeight") {
                locIntent.gestureWeight = value.component(0);
                locIntentSet = true;
            } else if (key == "HasReachTarget") {
                locIntent.hasReachTarget = value.component(0) > 0.5f;
                locIntentSet = true;
            } else if (key == "ReachTarget") {
                locIntent.reachTargetWorld = value.vec3();
                locIntentSet = true;
            } else {
                ++diagnostics_.ignoredPropertyCount;
            }
        } else {
            CharacterBoneId bone = CharacterBoneId::Root;
            if (boneForPropertySuffix(suffix, bone)) {
                pose.localRotations[static_cast<size_t>(bone)] =
                    glm::normalize(value.quat());
                changedPose = true;
                poseBoneChanged = true;
            } else {
                ++diagnostics_.ignoredPropertyCount;
            }
        }
    }
    // Additional social participants: apply facial tracks in a deterministic
    // second pass (preset index, action index, explicit channels).
    for (size_t si = 0; si < socialCharacters_.size(); ++si) {
        const uint32_t totalIndex = static_cast<uint32_t>(si + 1u);
        const std::string prefix = "Character.Social.Participant." +
            std::to_string(totalIndex) + ".Face.";
        std::array<float, kFacialExpressionCount> ew{};
        std::array<bool, kFacialExpressionCount> es{};
        std::array<float, kFacialActionCount> aw{};
        std::array<bool, kFacialActionCount> as{};
        bool hasE = false, hasA = false;
        bool jawSet = false, blSet = false, brSet = false;
        bool gazeSet = false;
        float jaw = 0.0f, bl = 0.0f, br = 0.0f;
        float gazeYaw = 0.0f, gazePitch = 0.0f;
        bool spLipSet = false, spLabioSet = false, spTHSet = false,
             spTTSet = false, spTRSet = false, spTESet = false,
             spTeethSet = false;
        float spLip = 0.0f, spLabio = 0.0f, spTH = 0.0f, spTT = 0.0f,
              spTR = 0.0f, spTE = 0.0f, spTeeth = 0.0f;
        for (const auto& [id, value] : values) {
            if (id.rfind(prefix, 0) != 0) continue;
            const std::string sub = id.substr(prefix.size());
            if (sub.rfind("Expression.", 0) == 0) {
                bool valid = false;
                const FacialExpression expr =
                    expressionFromSuffix("Face." + sub, valid);
                if (valid) {
                    const size_t idx = static_cast<size_t>(expr);
                    if (idx < ew.size()) {
                        ew[idx] = clamp01(value.component(0));
                        es[idx] = true;
                        hasE = true;
                    }
                }
            } else if (sub.rfind("Action.", 0) == 0) {
                bool valid = false;
                const FacialAction action = facialActionFromSuffix(
                    sub.substr(std::strlen("Action.")), valid);
                if (valid) {
                    const size_t idx = static_cast<size_t>(action);
                    if (idx < aw.size()) {
                        aw[idx] = clamp01(value.component(0));
                        as[idx] = true;
                        hasA = true;
                    }
                }
            } else if (sub == "Gaze.Yaw") {
                gazeYaw = std::clamp(value.component(0), -45.0f, 45.0f);
                gazeSet = true;
            } else if (sub == "Gaze.Pitch") {
                gazePitch = std::clamp(value.component(0), -35.0f, 35.0f);
                gazeSet = true;
            } else if (sub == "LeftEye.Blink") {
                bl = clamp01(value.component(0));
                blSet = true;
            } else if (sub == "RightEye.Blink") {
                br = clamp01(value.component(0));
                brSet = true;
            } else if (sub == "Jaw.Open") {
                jaw = clamp01(value.component(0));
                jawSet = true;
            } else if (sub.rfind("Speech.", 0) == 0) {
                const std::string key = sub.substr(7);
                const float v = clamp01(value.component(0));
                if (key == "LipContact") { spLip = v; spLipSet = true; }
                else if (key == "Labiodental") { spLabio = v; spLabioSet = true; }
                else if (key == "Tongue.Height") { spTH = v; spTHSet = true; }
                else if (key == "Tongue.Tip") { spTT = v; spTTSet = true; }
                else if (key == "Tongue.Retract") { spTR = v; spTRSet = true; }
                else if (key == "Tongue.Extension") { spTE = v; spTESet = true; }
                else if (key == "TeethVisible") { spTeeth = v; spTeethSet = true; }
                else socialPlaybackMeta_["Social.Participant." +
                    std::to_string(totalIndex) + ".Face.Speech." + key] = value;
            }
        }
        if (hasE || hasA || jawSet || blSet || brSet || gazeSet ||
            spLipSet || spLabioSet || spTHSet || spTTSet || spTRSet ||
            spTESet || spTeethSet) {
            FacialParameters& face = socialEditProfiles_[si].face;
            if (hasE || hasA) face.resetExpressions();
            for (size_t i = 0; i < ew.size(); ++i)
                if (es[i])
                    face.blendExpression(static_cast<FacialExpression>(i),
                                         ew[i]);
            for (size_t i = 0; i < aw.size(); ++i)
                if (as[i])
                    face.blendFacialAction(static_cast<FacialAction>(i),
                                           aw[i]);
            if (jawSet) face.setFacialAction(FacialAction::JawOpen, jaw);
            if (blSet) face.setFacialAction(FacialAction::BlinkLeft, bl);
            if (brSet) face.setFacialAction(FacialAction::BlinkRight, br);
            if (gazeSet) {
                face.gazeYawDeg = gazeYaw;
                face.gazePitchDeg = gazePitch;
            }
            if (spLipSet) face.speechLipContact = spLip;
            if (spLabioSet) face.speechLabiodental = spLabio;
            if (spTHSet) face.speechTongueHeight = spTH;
            if (spTTSet) face.speechTongueTip = spTT;
            if (spTRSet) face.speechTongueRetract = spTR;
            if (spTESet) face.speechTongueExtension = spTE;
            if (spTeethSet) face.speechTeethVisible = spTeeth;
            face.sanitize();
            profileChanged = true;
            dirtyMask |= facialRegionMask();
        }
    }
    // Apply all facial tracks in a deterministic order (preset index, then
    // action index, then explicit jaw/blink channel overrides) so unordered
    // map iteration cannot change the result.
    const bool hasFacialTracks = hasExpressionTrack || hasActionTrack ||
                                 explicitJawSet || explicitBlinkLeftSet ||
                                 explicitBlinkRightSet;
    if (hasFacialTracks) {
        if (hasExpressionTrack || hasActionTrack)
            editProfile_.face.resetExpressions();
        for (size_t i = 0; i < expressionWeights.size(); ++i) {
            if (!expressionSet[i]) continue;
            editProfile_.face.blendExpression(
                static_cast<FacialExpression>(i), expressionWeights[i]);
        }
        for (size_t i = 0; i < actionWeights.size(); ++i) {
            if (!actionSet[i]) continue;
            editProfile_.face.blendFacialAction(
                static_cast<FacialAction>(i), actionWeights[i]);
        }
        if (explicitJawSet)
            editProfile_.face.setFacialAction(FacialAction::JawOpen,
                                              explicitJaw);
        if (explicitBlinkLeftSet)
            editProfile_.face.setFacialAction(FacialAction::BlinkLeft,
                                              explicitBlinkLeft);
        if (explicitBlinkRightSet)
            editProfile_.face.setFacialAction(FacialAction::BlinkRight,
                                              explicitBlinkRight);
        jawOpen_ = editProfile_.face.jawOpen;
        leftEyeBlink_ = editProfile_.face.blinkLeft;
        rightEyeBlink_ = editProfile_.face.blinkRight;
        profileChanged = true;
        uint64_t facialDirty = facialRegionMask();
        if (explicitBlinkLeftSet)
            facialDirty |= characterRegionBit(CharacterRegion::LeftEye);
        if (explicitBlinkRightSet)
            facialDirty |= characterRegionBit(CharacterRegion::RightEye);
        dirtyMask |= facialDirty;
    }
    if (speechLipContactSet) editProfile_.face.speechLipContact = speechLipContact;
    if (speechLabiodentalSet) editProfile_.face.speechLabiodental = speechLabiodental;
    if (speechTongueHeightSet) editProfile_.face.speechTongueHeight = speechTongueHeight;
    if (speechTongueTipSet) editProfile_.face.speechTongueTip = speechTongueTip;
    if (speechTongueRetractSet) editProfile_.face.speechTongueRetract = speechTongueRetract;
    if (speechTongueExtensionSet) editProfile_.face.speechTongueExtension = speechTongueExtension;
    if (speechTeethVisibleSet) editProfile_.face.speechTeethVisible = speechTeethVisible;
    if (speechLipContactSet || speechLabiodentalSet || speechTongueHeightSet ||
        speechTongueTipSet || speechTongueRetractSet ||
        speechTongueExtensionSet || speechTeethVisibleSet) {
        profileChanged = true;
        dirtyMask |= facialRegionMask();
    }
    // Choose the dominant gesture weight per hand.
    for (int side = 0; side < 2; ++side) {
        if (!gestureChanged[side]) continue;
        const auto& weights = gestureWeights_[side];
        float best = 0.0f;
        HandGesture bestGesture = side == 0 ? editProfile_.leftHand.gesture
                                            : editProfile_.rightHand.gesture;
        for (size_t g = 0; g < kHandGestureCount; ++g) {
            if (weights[g] > best) {
                best = weights[g];
                bestGesture = static_cast<HandGesture>(g);
            }
        }
        HandParameters& hand = side == 0 ? editProfile_.leftHand
                                         : editProfile_.rightHand;
        if (best > 0.0f) hand.setGesture(bestGesture);
        profileChanged = true;
        dirtyMask |= handRegionMask(side == 0);
    }
    if (locIntentSet) {
        locIntent.sanitize();
        locomotionIntent_ = locIntent;
        interactionIntent_.locomotion = locIntent;
    }
    if (interIntentChanged) {
        interIntent.locomotion = locomotionIntent_;
        interIntent.sanitize();
        interactionIntent_ = interIntent;
        locomotionIntent_ = interIntent.locomotion;
    }
    if (locEnabledSet) {
        if (locEnabled != locomotionEnabled_) {
            setLocomotionEnabled(locEnabled);
        } else if (locomotionEnabled_) {
            interactionRuntime_.setInput(interactionIntent_);
        }
    } else if ((locIntentSet || interIntentChanged) &&
               locomotionEnabled_) {
        interactionRuntime_.setInput(interactionIntent_);
    }
    if (locPausedSet) setLocomotionPaused(locPaused);
    if (socialEnabledSet) setSocialEnabled(socialEnabledValue);
    if (socialPausedSet) setSocialPaused(socialPausedValue);
    if (speechEnabledSet) setSpeechEnabled(speechEnabledValue);
    if (speechPausedSet) setSpeechPaused(speechPausedValue);
    if (speechConversationSet)
        setSpeechConversationEnabled(speechConversationValue);
    if (interactionOverridesChanged) bodiesDirty_ = true;
    if (changedPose) {
        character_.skeleton().clampPose(pose);
        for (CharacterInstance& inst : socialCharacters_)
            inst.skeleton().clampPose(inst.pose());
        poseDirty_ = true;
        if (poseBoneChanged) {
            // Mesh deformation is pose driven; no profile edit needed.
        }
    }
    if (profileChanged) {
        editProfile_.sanitize();
        std::string error;
        if (!character_.setAnatomyProfile(editProfile_, &error, dirtyMask)) {
            std::cerr << "[HumanCharacter] animation anatomy edit failed: "
                      << error << std::endl;
        } else {
            profileDirty_ = true;
            bodiesDirty_ = true;
        }
        for (size_t si = 0; si < socialCharacters_.size(); ++si) {
            socialEditProfiles_[si].sanitize();
            std::string socialError;
            if (!socialCharacters_[si].setAnatomyProfile(
                    socialEditProfiles_[si], &socialError,
                    facialRegionMask())) {
                std::cerr << "[HumanCharacter] social animation anatomy edit "
                             "failed: " << socialError << std::endl;
            } else {
                bodiesDirty_ = true;
            }
        }
    }
    if (speechLipContactSet || speechLabiodentalSet || speechTongueHeightSet ||
        speechTongueTipSet || speechTongueRetractSet ||
        speechTongueExtensionSet || speechTeethVisibleSet) {
        if (speechLipContactSet) editProfile_.face.speechLipContact = speechLipContact;
        if (speechLabiodentalSet) editProfile_.face.speechLabiodental = speechLabiodental;
        if (speechTongueHeightSet) editProfile_.face.speechTongueHeight = speechTongueHeight;
        if (speechTongueTipSet) editProfile_.face.speechTongueTip = speechTongueTip;
        if (speechTongueRetractSet) editProfile_.face.speechTongueRetract = speechTongueRetract;
        if (speechTongueExtensionSet) editProfile_.face.speechTongueExtension = speechTongueExtension;
        if (speechTeethVisibleSet) editProfile_.face.speechTeethVisible = speechTeethVisible;
        editProfile_.face.sanitize();
        std::string speechError;
        if (!character_.setAnatomyProfile(editProfile_, &speechError,
                                          facialRegionMask())) {
            std::cerr << "[HumanCharacter] speech animation anatomy edit failed: "
                      << speechError << std::endl;
        } else {
            profileDirty_ = true;
            bodiesDirty_ = true;
        }
    }
    (void)pulseBody;
}

void HumanCharacterStudioController::setMuscleActivationByAlias(
    const std::string& alias, float value) {
    std::string ids[6];
    const size_t count =
        MuscleActivationState::muscleIdsForChannelAlias(alias, ids, 6);
    if (count == 0) return;
    const float v = clamp01(value);
    activationChannelValues_[alias] = v;
    for (size_t i = 0; i < count; ++i) activation_.setActivation(ids[i], v);
    activationDirty_ = true;
    bodiesDirty_ = true;
    if (configured_) refreshAfterEdit();
}

float HumanCharacterStudioController::muscleActivationByAlias(
    const std::string& alias) const {
    const auto it = activationChannelValues_.find(alias);
    return it != activationChannelValues_.end() ? it->second : 0.0f;
}

void HumanCharacterStudioController::setMuscleActivation(
    const std::string& muscleId, float value) {
    if (muscleId.empty()) return;
    const float v = clamp01(value);
    activation_.setActivation(muscleId, v);
    activationDirty_ = true;
    bodiesDirty_ = true;
    if (configured_) refreshAfterEdit();
}

float HumanCharacterStudioController::muscleActivation(
    const std::string& muscleId) const {
    return activation_.hasActivation(muscleId)
        ? activation_.activation(muscleId) : 0.0f;
}

void HumanCharacterStudioController::update(float sceneTimeSeconds) {
    sceneTimeSeconds_ = sceneTimeSeconds;
    diagnostics_.sceneTimeSeconds = sceneTimeSeconds;
    if (!configured_) {
        diagnostics_.configured = false;
        return;
    }
    diagnostics_.configured = true;
    float frameDelta = 0.0f;
    if (lastUpdateTime_ > -1.0e8f && sceneTimeSeconds > lastUpdateTime_)
        frameDelta = std::min(sceneTimeSeconds - lastUpdateTime_, 0.25f);
    if (socialEnabled_ && socialRuntime_.configured() &&
        !socialRuntime_.paused()) {
        if (frameDelta > 1.0e-7f) {
            if (socialRuntime_.advance(frameDelta)) {
                applySocialRuntimeToCharacters();
            }
        }
    } else if (locomotionEnabled_ && !interactionRuntime_.paused()) {
        if (frameDelta > 1.0e-7f) {
            interactionIntent_.locomotion = locomotionIntent_;
            interactionIntent_.sanitize();
            interactionRuntime_.setInput(interactionIntent_);
            if (interactionRuntime_.advance(frameDelta, character_.skeleton(),
                                            editProfile_, locomotionGround_,
                                            interactionEnvironment_)) {
                applyLocomotionSampleToPose();
            }
        }
    }
    if (speechEnabled_ && speechRuntime_.configured() &&
        !speechRuntime_.paused()) {
        if (frameDelta > 1.0e-7f) speechRuntime_.advance(frameDelta);
        updateSpeechPositions();
        applySpeechToCharacters();
    }
    pollSpeechCapture();
    const bool timeChanged =
        std::abs(sceneTimeSeconds - lastUpdateTime_) > 1.0e-6f;
    if ((socialEnabled_ || speechEnabled_) && timeChanged) bodiesDirty_ = true;
    if (poseDirty_ || profileDirty_ || activationDirty_ || bodiesDirty_ ||
        timeChanged) {
        const bool hadGeometryDirty =
            poseDirty_ || profileDirty_ || activationDirty_ || bodiesDirty_;
        character_.updateAnatomy(&activation_, sceneTimeSeconds,
                                 breathingArgument(), false);
        for (size_t i = 0; i < socialCharacters_.size(); ++i) {
            if (i + 1u < socialCharacterActive_.size() &&
                !socialCharacterActive_[i + 1u])
                continue;
            const float breath = speechEnabled_ && speechRuntime_.configured()
                ? speechRuntime_.breath(static_cast<uint32_t>(i + 1u))
                : -1.0f;
            socialCharacters_[i].updateAnatomy(nullptr, sceneTimeSeconds,
                                               breath, false);
        }
        const uint64_t version =
            character_.anatomyDeformer().diagnostics().version;
        const bool timeGeometry =
            timeChanged && editProfile_.microMotionEnabled;
        if (version != lastUploadedVersion_ || hadGeometryDirty ||
            timeGeometry || lastUploadedVersion_ == ~uint64_t{0}) {
            rebuildBodies();
        }
        poseDirty_ = false;
        profileDirty_ = false;
        activationDirty_ = false;
        bodiesDirty_ = false;
        lastUploadedVersion_ = version;
        lastUpdateTime_ = sceneTimeSeconds;
    }
    updateDiagnostics();
}

bool HumanCharacterStudioController::currentPropertyValue(
    const std::string& id, AnimationValue& out) const {
    if (!configured_ || id.rfind("Character.", 0) != 0) return false;
    const std::string suffix = id.substr(10);
    const SkeletonPose& pose = character_.pose();
    const CharacterAnatomyProfile& profile = character_.anatomyProfile();
    auto socialValue = [&](uint32_t index, const std::string& key,
                           AnimationValue& value) -> bool {
        const CharacterSocialSample& s = socialSample(index);
        if (key == "Active") {
            value = AnimationValue::fromBool(socialCharacterActive(index));
            return true;
        }
        if (key == "Phase") {
            value = AnimationValue::fromInt(static_cast<int>(s.phase));
            return true;
        }
        if (key == "Intent") {
            value = AnimationValue::fromInt(static_cast<int>(s.intent));
            return true;
        }
        if (key == "Expression") {
            value = AnimationValue::fromInt(static_cast<int>(s.expression));
            return true;
        }
        if (key == "Gesture") {
            value = AnimationValue::fromInt(static_cast<int>(s.gesture));
            return true;
        }
        if (key == "AttentionTarget") {
            value = AnimationValue::fromInt(static_cast<int>(s.attention));
            return true;
        }
        if (key == "AttentionParticipantId") {
            value = AnimationValue::fromInt(
                static_cast<int>(s.attentionParticipantId));
            return true;
        }
        if (key == "AttentionObjectId") {
            value = AnimationValue::fromInt(
                static_cast<int>(s.attentionObjectId));
            return true;
        }
        if (key == "GazeTarget") {
            value = AnimationValue::fromVec3(s.gazeTargetWorld);
            return true;
        }
        if (key == "EyeContact") {
            value = AnimationValue::fromBool(s.eyeContact);
            return true;
        }
        if (key == "PersonalSpaceDistance") {
            value = AnimationValue::fromFloat(s.personalSpaceDistance);
            return true;
        }
        if (key == "ContactActive") {
            value = AnimationValue::fromBool(s.contactActive);
            return true;
        }
        if (key == "GazeYaw") {
            value = AnimationValue::fromFloat(s.gazeYawDeg);
            return true;
        }
        if (key == "GazePitch") {
            value = AnimationValue::fromFloat(s.gazePitchDeg);
            return true;
        }
        if (key == "HeadYaw") {
            value = AnimationValue::fromFloat(s.headYawDeg);
            return true;
        }
        if (key == "HeadPitch") {
            value = AnimationValue::fromFloat(s.headPitchDeg);
            return true;
        }
        if (key == "BlinkLeft") {
            value = AnimationValue::fromFloat(s.blinkLeft);
            return true;
        }
        if (key == "BlinkRight") {
            value = AnimationValue::fromFloat(s.blinkRight);
            return true;
        }
        if (key == "Speaking") {
            value = AnimationValue::fromBool(s.speaking);
            return true;
        }
        if (key == "Listening") {
            value = AnimationValue::fromBool(s.listening);
            return true;
        }
        if (key == "ActiveSpeakerId") {
            value = AnimationValue::fromInt(
                static_cast<int>(socialRuntime_.activeSpeakerId()));
            return true;
        }
        if (key == "ConversationActive") {
            value = AnimationValue::fromBool(
                socialRuntime_.conversationActive());
            return true;
        }
        if (key == "Root.Position") {
            value = AnimationValue::fromVec3(socialCharacter(index).pose().rootPosition);
            return true;
        }
        if (key == "Root.Rotation") {
            value = AnimationValue::fromQuat(socialCharacter(index).pose().rootRotation);
            return true;
        }
        CharacterBoneId bone = CharacterBoneId::Root;
        if (CharacterPropertyChannels::boneFromPropertySuffix(key, bone)) {
            value = AnimationValue::fromQuat(
                socialCharacter(index).pose().localRotations[
                    static_cast<size_t>(bone)]);
            return true;
        }
        return false;
    };
    if (suffix.rfind("Social.Participant.", 0) == 0) {
        const std::string rest0 = suffix.substr(19);
        const size_t dot = rest0.find('.');
        if (dot != std::string::npos && dot > 0) {
            const uint32_t totalIndex = static_cast<uint32_t>(
                std::strtoul(rest0.substr(0, dot).c_str(), nullptr, 10));
            const std::string rest = rest0.substr(dot + 1);
            const auto metaIt = socialPlaybackMeta_.find(suffix);
            if (metaIt != socialPlaybackMeta_.end()) {
                out = metaIt->second;
                return true;
            }
            if (socialValue(totalIndex, rest, out)) return true;
        }
        return false;
    }
    if (suffix.rfind("Social.", 0) == 0) {
        const std::string key = suffix.substr(7);
        const auto metaIt = socialPlaybackMeta_.find(suffix);
        if (metaIt != socialPlaybackMeta_.end()) {
            out = metaIt->second;
            return true;
        }
        if (key == "Enabled") {
            out = AnimationValue::fromBool(socialEnabled_);
            return true;
        }
        if (key == "Paused") {
            out = AnimationValue::fromBool(socialRuntime_.paused());
            return true;
        }
        if (socialValue(0u, key, out)) return true;
        return false;
    }
    if (suffix.rfind("Interaction.", 0) == 0) {
        const std::string key = suffix.substr(12);
        if (key == "Enabled") {
            out = AnimationValue::fromBool(locomotionEnabled_);
            return true;
        }
        if (key == "Paused") {
            out = AnimationValue::fromBool(interactionRuntime_.paused());
            return true;
        }
        if (key == "TargetObjectId") {
            out = AnimationValue::fromInt(
                static_cast<int>(interactionIntent_.targetObjectId));
            return true;
        }
        if (key == "LeftObjectId") {
            out = AnimationValue::fromInt(
                static_cast<int>(interactionIntent_.leftObjectId));
            return true;
        }
        if (key == "RightObjectId") {
            out = AnimationValue::fromInt(
                static_cast<int>(interactionIntent_.rightObjectId));
            return true;
        }
        if (key == "UseLeftHand") {
            out = AnimationValue::fromBool(interactionIntent_.useLeftHand);
            return true;
        }
        if (key == "UseRightHand") {
            out = AnimationValue::fromBool(interactionIntent_.useRightHand);
            return true;
        }
        if (key == "TwoHanded") {
            out = AnimationValue::fromBool(interactionIntent_.twoHanded);
            return true;
        }
        if (key == "GraspFamily") {
            out = AnimationValue::fromInt(
                static_cast<int>(interactionIntent_.graspFamily));
            return true;
        }
        if (key == "Action") {
            out = AnimationValue::fromInt(
                static_cast<int>(interactionIntent_.action));
            return true;
        }
        if (key == "ContactActive") {
            out = AnimationValue::fromBool(interactionIntent_.contactActive);
            return true;
        }
        if (key == "GraspActive") {
            out = AnimationValue::fromBool(interactionIntent_.graspActive);
            return true;
        }
        if (key == "ReleaseRequested") {
            out = AnimationValue::fromBool(
                interactionIntent_.releaseRequested);
            return true;
        }
        if (key == "HasReachTarget") {
            out = AnimationValue::fromBool(
                interactionIntent_.hasReachTarget);
            return true;
        }
        if (key == "ReachTarget") {
            out = AnimationValue::fromVec3(
                interactionIntent_.reachTargetWorld);
            return true;
        }
        if (key == "InteractionStrength") {
            out = AnimationValue::fromFloat(
                interactionIntent_.interactionStrength);
            return true;
        }
        if (key == "ObjectMassScale") {
            out = AnimationValue::fromFloat(
                interactionIntent_.objectMassScale);
            return true;
        }
        if (key == "EnvironmentalContact") {
            out = AnimationValue::fromBool(
                interactionIntent_.environmentalContact);
            return true;
        }
        if (key == "EnvironmentalObjectId") {
            out = AnimationValue::fromInt(
                static_cast<int>(interactionIntent_.environmentalObjectId));
            return true;
        }
        if (key == "HeldObjectId") {
            out = AnimationValue::fromInt(
                static_cast<int>(interactionSample_.heldObjectId));
            return true;
        }
        if (key == "GraspStable") {
            out = AnimationValue::fromBool(interactionSample_.graspStable);
            return true;
        }
        if (key == "LoadKg") {
            out = AnimationValue::fromFloat(interactionSample_.loadKg);
            return true;
        }
        if (key == "BalanceMargin") {
            out = AnimationValue::fromFloat(interactionSample_.balanceMargin);
            return true;
        }
        if (key == "ContactCount") {
            out = AnimationValue::fromInt(
                static_cast<int>(interactionSample_.contactCount));
            return true;
        }
        if (key == "ReachErrorLeft") {
            out = AnimationValue::fromFloat(
                interactionSample_.handReachError[0]);
            return true;
        }
        if (key == "ReachErrorRight") {
            out = AnimationValue::fromFloat(
                interactionSample_.handReachError[1]);
            return true;
        }
        return false;
    }
    if (suffix.rfind("Locomotion.", 0) == 0) {
        const std::string key = suffix.substr(11);
        if (key == "Enabled") {
            out = AnimationValue::fromBool(locomotionEnabled_);
            return true;
        }
        if (key == "Paused") {
            out = AnimationValue::fromBool(interactionRuntime_.paused());
            return true;
        }
        if (key == "ForwardSpeed") {
            out = AnimationValue::fromFloat(locomotionIntent_.forwardSpeed);
            return true;
        }
        if (key == "StrafeSpeed") {
            out = AnimationValue::fromFloat(locomotionIntent_.strafeSpeed);
            return true;
        }
        if (key == "TurnRate") {
            out = AnimationValue::fromFloat(locomotionIntent_.turnRateDeg);
            return true;
        }
        if (key == "Run") {
            out = AnimationValue::fromBool(locomotionIntent_.runRequested);
            return true;
        }
        if (key == "Sit") {
            out = AnimationValue::fromFloat(locomotionIntent_.sitAmount);
            return true;
        }
        if (key == "Squat") {
            out = AnimationValue::fromFloat(locomotionIntent_.squatAmount);
            return true;
        }
        if (key == "Kneel") {
            out = AnimationValue::fromFloat(locomotionIntent_.kneelAmount);
            return true;
        }
        if (key == "WeightShift") {
            out = AnimationValue::fromFloat(locomotionIntent_.weightShift);
            return true;
        }
        if (key == "SingleLeg") {
            out = AnimationValue::fromFloat(locomotionIntent_.singleLegAmount);
            return true;
        }
        if (key == "SingleLegSupportLeft") {
            out = AnimationValue::fromBool(
                locomotionIntent_.singleLegSupportLeft);
            return true;
        }
        if (key == "Gesture") {
            out = AnimationValue::fromInt(
                static_cast<int>(locomotionIntent_.gesture));
            return true;
        }
        if (key == "GestureWeight") {
            out = AnimationValue::fromFloat(locomotionIntent_.gestureWeight);
            return true;
        }
        if (key == "HasReachTarget") {
            out = AnimationValue::fromBool(locomotionIntent_.hasReachTarget);
            return true;
        }
        if (key == "ReachTarget") {
            out = AnimationValue::fromVec3(locomotionIntent_.reachTargetWorld);
            return true;
        }
        return false;
    }
    if (suffix == "Root.Position") {
        out = AnimationValue::fromVec3(pose.rootPosition);
        return true;
    }
    if (suffix == "Root.Rotation") {
        out = AnimationValue::fromQuat(pose.rootRotation);
        return true;
    }
    if (suffix == "Pelvis.VerticalOffset") {
        out = AnimationValue::fromFloat(
            pose.localOffsets[static_cast<size_t>(CharacterBoneId::Pelvis)].y);
        return true;
    }
    if (suffix == "Body.Breathing") {
        out = AnimationValue::fromFloat(breathing());
        return true;
    }
    if (suffix == "Body.Heartbeat") {
        out = AnimationValue::fromFloat(profile.heartbeatAmplitude);
        return true;
    }
    if (suffix == "Body.BreathRate") {
        out = AnimationValue::fromFloat(profile.breathingRateHz);
        return true;
    }
    if (suffix == "Body.PosturalSway") {
        out = AnimationValue::fromFloat(profile.posturalSwayAmplitude);
        return true;
    }
    if (suffix == "Body.Fat") {
        out = AnimationValue::fromFloat(profile.fat.overallBodyFat);
        return true;
    }
    if (suffix == "Body.SubcutaneousFat") {
        out = AnimationValue::fromFloat(profile.fat.subcutaneous);
        return true;
    }
    if (suffix == "Body.VisceralFat") {
        out = AnimationValue::fromFloat(profile.fat.visceral);
        return true;
    }
    if (suffix == "Body.MuscleVolume") {
        out = AnimationValue::fromFloat(profile.proportions.muscleVolumeScale);
        return true;
    }
    if (suffix == "Body.Height") {
        out = AnimationValue::fromFloat(profile.proportions.height);
        return true;
    }
    if (suffix == "Body.ShoulderWidth") {
        out = AnimationValue::fromFloat(profile.proportions.shoulderWidth);
        return true;
    }
    if (suffix == "Body.ChestWidth") {
        out = AnimationValue::fromFloat(profile.proportions.chestWidth);
        return true;
    }
    if (suffix == "Body.WaistWidth") {
        out = AnimationValue::fromFloat(profile.proportions.waistWidth);
        return true;
    }
    if (suffix == "Body.HipWidth") {
        out = AnimationValue::fromFloat(profile.proportions.hipWidth);
        return true;
    }
    if (suffix == "Body.Asymmetry") {
        out = AnimationValue::fromFloat(profile.proportions.naturalAsymmetry);
        return true;
    }
    if (suffix == "Face.Jaw.Open") {
        out = AnimationValue::fromFloat(jawOpen_);
        return true;
    }
    if (suffix == "Face.LeftEye.Blink") {
        out = AnimationValue::fromFloat(leftEyeBlink_);
        return true;
    }
    if (suffix == "Face.RightEye.Blink") {
        out = AnimationValue::fromFloat(rightEyeBlink_);
        return true;
    }
    if (suffix == "Face.Gaze.Yaw") {
        out = AnimationValue::fromFloat(profile.face.gazeYawDeg);
        return true;
    }
    if (suffix == "Face.Gaze.Pitch") {
        out = AnimationValue::fromFloat(profile.face.gazePitchDeg);
        return true;
    }
    if (suffix.rfind("Face.Expression.", 0) == 0) {
        bool valid = false;
        const FacialExpression expr = expressionFromSuffix(suffix, valid);
        if (valid) {
            out = AnimationValue::fromFloat(
                expressionValueFromFace(profile.face, expr));
            return true;
        }
    }
    if (suffix.rfind("Face.Action.", 0) == 0) {
        bool valid = false;
        const FacialAction action = facialActionFromSuffix(
            suffix.substr(strlen("Face.Action.")), valid);
        if (valid) {
            out = AnimationValue::fromFloat(profile.face.facialAction(action));
            return true;
        }
    }
    if (suffix.rfind("Face.Speech.", 0) == 0) {
        const std::string key = suffix.substr(strlen("Face.Speech."));
        if (key == "LipContact") {
            out = AnimationValue::fromFloat(profile.face.speechLipContact);
            return true;
        }
        if (key == "Labiodental") {
            out = AnimationValue::fromFloat(profile.face.speechLabiodental);
            return true;
        }
        if (key == "Tongue.Height") {
            out = AnimationValue::fromFloat(profile.face.speechTongueHeight);
            return true;
        }
        if (key == "Tongue.Tip") {
            out = AnimationValue::fromFloat(profile.face.speechTongueTip);
            return true;
        }
        if (key == "Tongue.Retract") {
            out = AnimationValue::fromFloat(profile.face.speechTongueRetract);
            return true;
        }
        if (key == "Tongue.Extension") {
            out = AnimationValue::fromFloat(profile.face.speechTongueExtension);
            return true;
        }
        if (key == "TeethVisible") {
            out = AnimationValue::fromFloat(profile.face.speechTeethVisible);
            return true;
        }
    }
    if (suffix.rfind("Speech.", 0) == 0) {
        const std::string key = suffix.substr(7);
        const CharacterSpeechSample& s = speechSample(0u);
        if (key == "Enabled") {
            out = AnimationValue::fromBool(speechEnabled_);
            return true;
        }
        if (key == "Paused") {
            out = AnimationValue::fromBool(speechRuntime_.paused());
            return true;
        }
        if (key == "Speaking") {
            out = AnimationValue::fromBool(s.speaking);
            return true;
        }
        if (key == "Listening") {
            out = AnimationValue::fromBool(s.listening);
            return true;
        }
        if (key == "Expression") {
            out = AnimationValue::fromInt(static_cast<int>(s.expression));
            return true;
        }
        if (key == "Phoneme") {
            out = AnimationValue::fromInt(static_cast<int>(s.phoneme));
            return true;
        }
        if (key == "Viseme") {
            out = AnimationValue::fromInt(static_cast<int>(s.viseme));
            return true;
        }
        if (key == "Breath") {
            out = AnimationValue::fromFloat(s.breath);
            return true;
        }
        if (key == "Vocalization") {
            out = AnimationValue::fromInt(static_cast<int>(s.vocalization));
            return true;
        }
        if (key == "PlaybackState") {
            out = AnimationValue::fromInt(static_cast<int>(s.playbackState));
            return true;
        }
        if (key == "AlignmentSource") {
            out = AnimationValue::fromInt(static_cast<int>(s.alignmentSource));
            return true;
        }
        if (key == "AlignmentConfidence") {
            out = AnimationValue::fromFloat(s.alignmentConfidence);
            return true;
        }
        if (key == "ActiveSpeakerId") {
            out = AnimationValue::fromInt(
                static_cast<int>(speechRuntime_.activeSpeakerId()));
            return true;
        }
        if (key == "ConversationEnabled") {
            out = AnimationValue::fromBool(speechRuntime_.conversationEnabled());
            return true;
        }
        if (key == "SpeakingCount") {
            out = AnimationValue::fromInt(
                static_cast<int>(speechRuntime_.speakingCount()));
            return true;
        }
        if (key == "ListeningCount") {
            out = AnimationValue::fromInt(
                static_cast<int>(speechRuntime_.listeningCount()));
            return true;
        }
    }
    if (suffix.rfind("LeftHand.Gesture.", 0) == 0 ||
        suffix.rfind("RightHand.Gesture.", 0) == 0) {
        const bool left = suffix.rfind("LeftHand.", 0) == 0;
        const std::string name = suffix.substr(
            left ? strlen("LeftHand.Gesture.") : strlen("RightHand.Gesture."));
        HandGesture gesture;
        if (handGestureFromKey(name.c_str(), gesture)) {
            out = AnimationValue::fromFloat(
                gestureWeights_[left ? 0 : 1][static_cast<size_t>(gesture)]);
            return true;
        }
    }
    if (suffix == "LeftHand.ThumbOpposition" ||
        suffix == "RightHand.ThumbOpposition") {
        const bool left = suffix.rfind("LeftHand.", 0) == 0;
        const HandParameters& hand = left ? profile.leftHand : profile.rightHand;
        out = AnimationValue::fromFloat(hand.thumbOpposition);
        return true;
    }
    if (suffix == "LeftHand.TendonVisibility" ||
        suffix == "RightHand.TendonVisibility") {
        const bool left = suffix.rfind("LeftHand.", 0) == 0;
        const HandParameters& hand = left ? profile.leftHand : profile.rightHand;
        out = AnimationValue::fromFloat(hand.tendonVisibility);
        return true;
    }
    if (suffix == "LeftFoot.ToeCurl" || suffix == "RightFoot.ToeCurl") {
        const bool left = suffix.rfind("LeftFoot.", 0) == 0;
        const FootParameters& foot = left ? profile.leftFoot : profile.rightFoot;
        out = AnimationValue::fromFloat(foot.toeCurl[0]);
        return true;
    }
    if (suffix == "LeftFoot.Arch" || suffix == "RightFoot.Arch") {
        const bool left = suffix.rfind("LeftFoot.", 0) == 0;
        const FootParameters& foot = left ? profile.leftFoot : profile.rightFoot;
        out = AnimationValue::fromFloat(foot.archHeight);
        return true;
    }
    if (suffix == "Posture.ForwardHead") {
        out = AnimationValue::fromFloat(profile.posture.forwardHeadDeg);
        return true;
    }
    if (suffix == "Posture.RoundedShoulders") {
        out = AnimationValue::fromFloat(profile.posture.roundedShouldersDeg);
        return true;
    }
    if (suffix == "Posture.Kyphosis") {
        out = AnimationValue::fromFloat(profile.posture.thoracicKyphosisDeg);
        return true;
    }
    if (suffix == "Posture.Lordosis") {
        out = AnimationValue::fromFloat(profile.posture.lumbarLordosisDeg);
        return true;
    }
    if (suffix == "Posture.PelvicTilt") {
        out = AnimationValue::fromFloat(profile.posture.pelvicTiltDeg);
        return true;
    }
    if (suffix == "Posture.KneeValgus") {
        out = AnimationValue::fromFloat(profile.posture.kneeValgusDeg);
        return true;
    }
    if (suffix == "Posture.FootRotation") {
        out = AnimationValue::fromFloat(profile.posture.footRotationDeg);
        return true;
    }
    if (suffix.rfind("Muscles.", 0) == 0 &&
        suffix.size() > 21 &&
        suffix.compare(suffix.size() - 11, 11, ".Activation") == 0) {
        const std::string alias = suffix.substr(8, suffix.size() - 8 - 11);
        std::string ids[6];
        if (MuscleActivationState::muscleIdsForChannelAlias(alias, ids, 6) > 0) {
            const auto it = activationChannelValues_.find(alias);
            out = AnimationValue::fromFloat(
                it != activationChannelValues_.end() ? it->second : 0.0f);
            return true;
        }
    }
    if (suffix == "LeftShoulder.Abduction") {
        out = AnimationValue::fromFloat(0.075f);
        return true;
    }
    if (suffix == "RightShoulder.Abduction") {
        out = AnimationValue::fromFloat(0.075f);
        return true;
    }
    CharacterBoneId bone = CharacterBoneId::Root;
    if (boneForPropertySuffix(suffix, bone)) {
        out = AnimationValue::fromQuat(
            pose.localRotations[static_cast<size_t>(bone)]);
        return true;
    }
    return false;
}

bool HumanCharacterStudioController::setRegionVisible(CharacterRegion region,
                                                       bool visible) {
    if (!configured_) return false;
    const bool changed = character_.setRegionVisible(region, visible);
    if (changed) {
        bodiesDirty_ = true;
        rebuildBodies();
        poseDirty_ = false;
        profileDirty_ = false;
        activationDirty_ = false;
        bodiesDirty_ = false;
        lastUploadedVersion_ =
            character_.anatomyDeformer().diagnostics().version;
    }
    return changed;
}

bool HumanCharacterStudioController::isRegionVisible(
    CharacterRegion region) const {
    return character_.isRegionVisible(region);
}

bool HumanCharacterStudioController::setVisualizationMode(
    CharacterVisualizationMode mode) {
    if (!configured_) return false;
    if (static_cast<uint32_t>(mode) >= kCharacterVisualizationModeCount)
        return false;
    editProfile_.visualizationMode = mode;
    // Ensure mode-selected newly appended anatomical layers are visible even
    // when the loaded scene profile carries a legacy pre-Task-13 layer mask.
    editProfile_.visibleLayerMask =
        (editProfile_.visibleLayerMask |
         characterVisualizationLayerMask(mode)) & kAllAnatomicalLayersMask;
    std::cout << "[HumanCharacter] anatomy mode=\""
              << characterVisualizationModeKey(mode) << "\" profileLayers=0x"
              << std::hex << editProfile_.effectiveLayerMask()
              << " captureExtraLayers=0x" << captureExtraLayerMask_
              << " effectiveLayers=0x"
              << (editProfile_.effectiveLayerMask() | captureExtraLayerMask_)
              << std::dec << std::endl;
    return commitAnatomyEdit(0);
}

bool HumanCharacterStudioController::setVisualizationLayers(
    CharacterVisualizationMode mode, uint64_t additionalLayerMask) {
    if (!configured_) return false;
    if (static_cast<uint32_t>(mode) >= kCharacterVisualizationModeCount)
        return false;
    const uint64_t modeMask = characterVisualizationLayerMask(mode);
    editProfile_.visualizationMode = mode;
    editProfile_.visibleLayerMask = (additionalLayerMask == 0u
        ? modeMask
        : (modeMask & additionalLayerMask)) & kAllAnatomicalLayersMask;
    return commitAnatomyEdit(0);
}

void HumanCharacterStudioController::setCaptureExtraLayerMask(uint64_t mask) {
    mask &= kAllAnatomicalLayersMask;
    if (mask == captureExtraLayerMask_) return;
    captureExtraLayerMask_ = mask;
    bodiesDirty_ = true;
    refreshAfterEdit();
}

bool HumanCharacterStudioController::clearMuscleActivationOverrides() {
    if (!configured_) return false;
    activation_.clear();
    activationChannelValues_.clear();
    activationDirty_ = true;
    bodiesDirty_ = true;
    refreshAfterEdit();
    return true;
}

bool HumanCharacterStudioController::resetBiomechanicsControls() {
    if (!configured_) return false;
    editProfile_.biomechanics = CharacterBiomechanicsProfile{};
    activation_.clear();
    activationChannelValues_.clear();
    activationDirty_ = true;
    bodiesDirty_ = true;
    return commitAnatomyEdit(kAllCharacterRegionsMask);
}

void HumanCharacterStudioController::analyzeSelfIntersections() {
    if (!configured_) {
        intersectionReport_.clear();
        return;
    }
    using Clock = std::chrono::steady_clock;
    const auto start = Clock::now();
    const CharacterAnatomyProfile& profile = character_.anatomyProfile();
    const SkeletonPose effective = CharacterAnatomyBuilder::effectivePose(
        character_.skeleton(), profile, character_.pose(), sceneTimeSeconds_);
    intersectionReport_ = CharacterIntersectionDetector::analyze(
        character_.anatomyDeformer().primitives(), &character_.skeleton(),
        &effective, 1.0f);
    diagnostics_.lastIntersectionAnalysisMs =
        std::chrono::duration<float, std::milli>(Clock::now() - start).count();
    diagnostics_.intersectionIssueCount =
        static_cast<uint32_t>(intersectionReport_.issues.size());
    diagnostics_.intersectionMaxPenetrationMm = static_cast<uint32_t>(
        std::max(0.0f, intersectionReport_.maxPenetration) * 1000.0f + 0.5f);
    uint32_t corrections = 0u;
    (void)BiomechanicalPoseSolver::solve(character_.skeleton(), profile,
                                         character_.pose(), &corrections);
    lastPoseCorrectionCount_ = corrections;
    diagnostics_.lastPoseCorrectionCount = corrections;
}

float HumanCharacterStudioController::effectiveMuscleActivation(
    const std::string& muscleId) const {
    if (!configured_ || muscleId.empty()) return 0.0f;
    return character_.anatomyDeformer().effectiveActivation().activation(
        muscleId);
}

float HumanCharacterStudioController::effectiveMuscleActivationByAlias(
    const std::string& alias) const {
    if (!configured_) return 0.0f;
    std::string ids[6];
    const size_t count =
        MuscleActivationState::muscleIdsForChannelAlias(alias, ids, 6);
    if (count == 0) return 0.0f;
    float sum = 0.0f;
    for (size_t i = 0; i < count; ++i)
        sum += effectiveMuscleActivation(ids[i]);
    return sum / static_cast<float>(count);
}

bool HumanCharacterStudioController::setLayerVisible(AnatomicalLayer layer,
                                                      bool visible) {
    if (!configured_) return false;
    editProfile_.setLayerVisible(layer, visible);
    return commitAnatomyEdit(0);
}

bool HumanCharacterStudioController::isLayerVisible(
    AnatomicalLayer layer) const {
    return character_.anatomyProfile().layerVisible(layer);
}

bool HumanCharacterStudioController::setBodyType(BodyTypePreset preset) {
    if (!configured_) return false;
    editProfile_.applyBodyType(preset);
    return commitAnatomyEdit(kAllCharacterRegionsMask);
}

bool HumanCharacterStudioController::applyPosePreset(PosePreset preset) {
    if (!configured_) return false;
    PosePresetCatalogue::apply(preset, character_.pose(),
                               &editProfile_.leftHand,
                               &editProfile_.rightHand, &editProfile_.face);
    if (hasShoulderMotion_) {
        character_.pose() = CharacterShoulderGirdleArticulation::apply(
            character_.skeleton(), character_.anatomyProfile(),
            character_.pose(), shoulderMotion_, true, true);
    }
    if (hasUpperLimbMotion_) {
        character_.pose() = CharacterUpperLimbArticulation::apply(
            character_.skeleton(), character_.anatomyProfile(),
            character_.pose(), upperLimbMotion_, true, true);
    }
    if (hasLowerLimbMotion_) {
        character_.pose() = CharacterLowerLimbArticulation::apply(
            character_.skeleton(), character_.anatomyProfile(),
            character_.pose(), lowerLimbMotion_, true, true);
    }
    jawOpen_ = editProfile_.face.jawOpen;
    leftEyeBlink_ = editProfile_.face.blinkLeft;
    rightEyeBlink_ = editProfile_.face.blinkRight;
    poseDirty_ = true;
    return commitAnatomyEdit(kAllCharacterRegionsMask);
}

bool HumanCharacterStudioController::setExpression(FacialExpression expression,
                                                    float weight) {
    if (!configured_) return false;
    editProfile_.face.setExpression(expression, clamp01(weight));
    jawOpen_ = editProfile_.face.jawOpen;
    leftEyeBlink_ = editProfile_.face.blinkLeft;
    rightEyeBlink_ = editProfile_.face.blinkRight;
    return commitAnatomyEdit(facialRegionMask());
}

bool HumanCharacterStudioController::setFacialAction(FacialAction action,
                                                     float weight) {
    if (!configured_) return false;
    editProfile_.face.setFacialAction(action, clamp01(weight));
    jawOpen_ = editProfile_.face.jawOpen;
    leftEyeBlink_ = editProfile_.face.blinkLeft;
    rightEyeBlink_ = editProfile_.face.blinkRight;
    return commitAnatomyEdit(facialRegionMask());
}

bool HumanCharacterStudioController::resetFacialExpressions() {
    if (!configured_) return false;
    editProfile_.face.resetExpressions();
    jawOpen_ = editProfile_.face.jawOpen;
    leftEyeBlink_ = editProfile_.face.blinkLeft;
    rightEyeBlink_ = editProfile_.face.blinkRight;
    return commitAnatomyEdit(facialRegionMask());
}

bool HumanCharacterStudioController::setHandGesture(bool left,
                                                     HandGesture gesture) {
    if (!configured_) return false;
    HandParameters& hand = left ? editProfile_.leftHand : editProfile_.rightHand;
    hand.setGesture(gesture);
    return commitAnatomyEdit(handRegionMask(left));
}

bool HumanCharacterStudioController::setValidationCamera(const std::string& key) {
    for (size_t i = 0; i < cameras_.size(); ++i) {
        if (cameras_[i].key == key) {
            validationCameraIndex_ = static_cast<int>(i);
            return true;
        }
    }
    return false;
}

glm::vec3 HumanCharacterStudioController::landmarkWorldPosition(
    const char* key) const {
    if (!configured_) return glm::vec3(0.0f);
    const AnatomicalLandmark* landmark =
        AnatomicalLandmarkCatalogue::find(landmarks_, key);
    if (!landmark) return glm::vec3(0.0f);
    const SkeletonPose effective = CharacterAnatomyBuilder::effectivePose(
        character_.skeleton(), character_.anatomyProfile(),
        character_.pose(), sceneTimeSeconds_);
    const auto world = character_.skeleton().evaluateWorld(effective);
    const size_t bi = static_cast<size_t>(landmark->bone);
    const glm::vec4 p = world[bi] * glm::vec4(landmark->localPosition, 1.0f);
    return glm::vec3(p) * debugWorldScale();
}

glm::vec3 HumanCharacterStudioController::boneWorldPosition(
    CharacterBoneId bone) const {
    if (!configured_) return glm::vec3(0.0f);
    const SkeletonPose effective = CharacterAnatomyBuilder::effectivePose(
        character_.skeleton(), character_.anatomyProfile(),
        character_.pose(), sceneTimeSeconds_);
    const auto world = character_.skeleton().evaluateWorld(effective);
    return character_.skeleton().boneWorldPosition(world, bone) *
           debugWorldScale();
}

glm::quat HumanCharacterStudioController::boneWorldRotation(
    CharacterBoneId bone) const {
    if (!configured_) return glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    const SkeletonPose effective = CharacterAnatomyBuilder::effectivePose(
        character_.skeleton(), character_.anatomyProfile(),
        character_.pose(), sceneTimeSeconds_);
    const auto rotations =
        character_.skeleton().evaluateWorldRotations(effective);
    return rotations[static_cast<size_t>(bone)];
}

std::array<glm::vec3, 3> HumanCharacterStudioController::boneWorldAxes(
    CharacterBoneId bone) const {
    const glm::quat q = boneWorldRotation(bone);
    const auto local = PostureParameters::anatomicalAxes();
    return {q * local[0], q * local[1], q * local[2]};
}

void HumanCharacterStudioController::rebuildBodies() {
    using Clock = std::chrono::steady_clock;
    const Clock::time_point start = Clock::now();
    bodies_.clear();
    characterWords_.clear();
    characterFieldModel_.clear();
    if (!configured_) {
        poseDirty_ = false;
        updateDiagnostics();
        return;
    }
    const CharacterAnatomyProfile& profile = character_.anatomyProfile();

    PackedCharacterBodyInfo primaryInfo;
    appendCharacterFieldBody(character_, profile, character_.pose(),
                             sceneTimeSeconds_, characterWords_, bodies_,
                             &primaryInfo, inspectedBone_,
                             captureExtraLayerMask_, isolatedVertebraBone_,
                             isolatedThoraxBone_, isolatedThoraxRibLevel_,
                             isolatedThoraxSide_, isolatedPelvisBone_,
                             isolatedPelvisRegion_, isolatedPelvisSide_,
                             isolatedShoulderBone_, isolatedShoulderRegion_,
                             isolatedShoulderSide_, shoulderCrossSection_,
                             isolatedUpperLimbBone_, isolatedUpperLimbRegion_,
                             isolatedUpperLimbSide_, isolatedUpperLimbDigit_,
                             upperLimbElbowCrossSection_,
                             upperLimbWristCrossSection_,
                             upperLimbCarpalTunnel_,
                             isolatedLowerLimbBone_, isolatedLowerLimbRegion_,
                             isolatedLowerLimbSide_, isolatedLowerLimbDigit_,
                             lowerLimbHipCrossSection_,
                             lowerLimbKneeCrossSection_,
                             lowerLimbAnkleCrossSection_,
                             lowerLimbFootCrossSection_,
                             isolatedSkullBone_, isolatedSkullRegion_,
                             isolatedSkullSide_);
    const CharacterSdfModel& model = primaryInfo.model;
    characterFieldModel_ = model;
    const uint32_t surfaceGroupCount = primaryInfo.surfaceGroupCount;
    const uint32_t domainCount = primaryInfo.domainCount;
    const uint32_t primitiveNodeCount = primaryInfo.primitiveNodeCount;
    const uint32_t groupNodeCount = primaryInfo.groupNodeCount;
    const uint32_t sweptCount = primaryInfo.sweptCount;
    const uint32_t curvedPlateCount = primaryInfo.curvedPlateCount;

    // Additional social participants share the same packed character word
    // buffer with independent field offsets and skin sidecars.
    for (size_t si = 0; si < socialCharacters_.size(); ++si) {
        const size_t totalIndex = si + 1u;
        if (totalIndex < socialCharacterActive_.size() &&
            !socialCharacterActive_[totalIndex])
            continue;
        CharacterInstance& inst = socialCharacters_[si];
        if (!inst.initialized()) continue;
        const CharacterAnatomyProfile& sp = inst.anatomyProfile();
        appendCharacterFieldBody(inst, sp, inst.pose(), sceneTimeSeconds_,
                                 characterWords_, bodies_, nullptr);
    }

    // Render dynamic interaction props (table/floor props, tools, crates) as
    // analytic DynamicSdfBodyGpu bodies. Static environment furniture/walls
    // are already authored scene objects; only renderAsDynamicBody entries
    // are emitted here so nothing is double-rendered.
    for (const CharacterInteractionObject& object :
         interactionEnvironment_.objects()) {
        if (!object.renderAsDynamicBody) continue;
        const SdfLocalGeometry& geometry =
            interactionEnvironment_.geometry(object.geometryId);
        glm::vec3 position = object.position;
        glm::quat orientation = object.orientation;
        if (const auto* overrideState =
                [&]() -> const CharacterInteractionObjectState* {
                    const auto it =
                        interactionObjectOverrides_.find(object.id);
                    return it != interactionObjectOverrides_.end()
                        ? &it->second : nullptr;
                }()) {
            position = overrideState->position;
            orientation = overrideState->orientation;
        } else {
            for (uint32_t i = 0; i < interactionSample_.objectCount; ++i) {
                if (interactionSample_.objects[i].id == object.id) {
                    position = interactionSample_.objects[i].position;
                    orientation = interactionSample_.objects[i].orientation;
                    break;
                }
            }
        }
        if (bodies_.size() >= kDynamicSdfMaxBodies) break;
        orientation = glm::normalize(orientation);
        DynamicSdfBodyGpu body{};
        body.posType = glm::vec4(position, 0.0f);
        body.rot = glm::vec4(orientation.x, orientation.y, orientation.z,
                             orientation.w);
        uint32_t type = DynamicSdfBodyGpu::kBox;
        glm::vec4 shape(0.0f);
        switch (geometry.type) {
            case SdfLocalShapeType::Sphere:
                type = DynamicSdfBodyGpu::kSphere;
                shape = glm::vec4(geometry.radius, 0.0f, 0.0f, 0.0f);
                break;
            case SdfLocalShapeType::Box:
                type = DynamicSdfBodyGpu::kBox;
                shape = glm::vec4(0.0f, geometry.halfExtents);
                break;
            case SdfLocalShapeType::RoundedBox:
                type = DynamicSdfBodyGpu::kRoundedBox;
                shape = glm::vec4(geometry.cornerRadius,
                                  geometry.halfExtents);
                break;
            case SdfLocalShapeType::Cylinder:
                type = DynamicSdfBodyGpu::kCapsule;
                shape = glm::vec4(geometry.radius, geometry.radius,
                                  std::max(0.0f, geometry.halfHeight -
                                                     geometry.radius),
                                  0.0f);
                break;
            case SdfLocalShapeType::Capsule:
                type = DynamicSdfBodyGpu::kCapsule;
                shape = glm::vec4(geometry.radius, geometry.radius,
                                  geometry.halfHeight, 0.0f);
                break;
            default:
                break;
        }
        body.shape = shape;
        const glm::vec3 localMin = geometry.localMin;
        const glm::vec3 localMax = geometry.localMax;
        glm::vec3 worldMin(std::numeric_limits<float>::max());
        glm::vec3 worldMax(-std::numeric_limits<float>::max());
        for (int corner = 0; corner < 8; ++corner) {
            const glm::vec3 local(
                (corner & 1) ? localMax.x : localMin.x,
                (corner & 2) ? localMax.y : localMin.y,
                (corner & 4) ? localMax.z : localMin.z);
            const glm::vec3 world = position + orientation * local;
            worldMin = glm::min(worldMin, world);
            worldMax = glm::max(worldMax, world);
        }
        setBodyBounds(body, worldMin, worldMax);
        body.wall0 = glm::vec4(1.0f, 1.0f, 1.0f, 0.5f);
        body.wall1 = glm::vec4(0.25f, 0.01f, 0.005f, 0.0f);
        body.home = glm::vec4(1000.0f, 0.0f, 0.0f, 0.0f);
        body.meta = glm::uvec4(object.id * 2654435761u, 0u, 0u, type);
        bodies_.push_back(body);
    }

    // Measured CPU mirror diagnostics on the exact acceleration data.
    diagnostics_.surfaceGroupCount = surfaceGroupCount;
    diagnostics_.activeSdfDomainCount = domainCount;
    diagnostics_.dynamicSweptTubeCount = sweptCount;
    diagnostics_.dynamicCurvedPlateCount = curvedPlateCount;
    diagnostics_.characterSdfWordCount =
        static_cast<uint32_t>(characterWords_.size());
    diagnostics_.hairStrandCount = primaryInfo.hairStrandCount;
    diagnostics_.hairCandidateCount = primaryInfo.hairCandidateCount;
    diagnostics_.hairRejectedCount = primaryInfo.hairRejectedCount;
    diagnostics_.hairWordCount = primaryInfo.hairWordCount;
    diagnostics_.hairBytes = primaryInfo.hairWordCount *
        static_cast<uint32_t>(sizeof(glm::vec4));
    diagnostics_.hairBvhNodeCount = primaryInfo.hairBvhNodeCount;
    diagnostics_.hairPeakCapacityStrands =
        CharacterHairGpuBuffer::kMaxStrands;
    diagnostics_.lastHairBuildMs = primaryInfo.hairBuildMs;
    diagnostics_.characterSdfBvhNodeCount = primitiveNodeCount;
    diagnostics_.characterSdfGroupNodeCount = groupNodeCount;
    if (model.valid()) {
        CharacterSdfQueryStats totalStats;
        const glm::vec3 bmin = model.boundsMin();
        const glm::vec3 bmax = model.boundsMax();
        const int sampleCount = 32;
        const Clock::time_point q0 = Clock::now();
        for (int i = 0; i < sampleCount; ++i) {
            const float u = (static_cast<float>((i * 37) % 32) + 0.5f) / 32.0f;
            const float v = (static_cast<float>((i * 53) % 32) + 0.5f) / 32.0f;
            const float w = (static_cast<float>((i * 19) % 32) + 0.5f) / 32.0f;
            const glm::vec3 p = glm::mix(bmin, bmax, glm::vec3(u, v, w));
            model.evaluate(p, kAllAnatomicalLayersMask, &totalStats);
        }
        const Clock::time_point q1 = Clock::now();
        const float queryMs = std::chrono::duration<float, std::milli>(
            q1 - q0).count() / static_cast<float>(sampleCount);
        diagnostics_.sdfQueryAverageMs = queryMs;
        diagnostics_.candidatePrimitiveAverage =
            static_cast<float>(totalStats.primitivesEvaluated) /
            static_cast<float>(sampleCount);
        diagnostics_.bvhTraversalAverage =
            static_cast<float>(totalStats.groupNodesVisited +
                               totalStats.primitiveNodesVisited) /
            static_cast<float>(sampleCount);
        glm::vec3 normal(0.0f);
        const glm::vec3 chestProbe(0.0f, 1.35f, 0.18f);
        const Clock::time_point n0 = Clock::now();
        model.evaluateNormal(chestProbe, normal, kAllAnatomicalLayersMask,
                             0.0005f);
        const Clock::time_point n1 = Clock::now();
        diagnostics_.normalEvaluationMs =
            std::chrono::duration<float, std::milli>(n1 - n0).count();
    } else {
        diagnostics_.candidatePrimitiveAverage = 0.0f;
        diagnostics_.bvhTraversalAverage = 0.0f;
        diagnostics_.normalEvaluationMs = 0.0f;
        diagnostics_.sdfQueryAverageMs = 0.0f;
    }

    poseDirty_ = false;
    const Clock::time_point end = Clock::now();
    const float elapsedMs = std::chrono::duration<float, std::milli>(
        end - start).count();
    ++diagnostics_.poseUpdateCount;
    diagnostics_.lastPoseUpdateMs = elapsedMs;
    diagnostics_.accumulatedPoseUpdateMs += elapsedMs;
    diagnostics_.dynamicCapsuleCount = primaryInfo.capsuleCount;
    diagnostics_.dynamicEllipsoidCount = primaryInfo.ellipsoidCount;
    diagnostics_.dynamicRoundedBoxCount = primaryInfo.roundedBoxCount;
    diagnostics_.visibleAnatomyPrimitiveCount =
        primaryInfo.visiblePrimitiveCount;
    updateDiagnostics();
}

void HumanCharacterStudioController::updateDiagnostics() {
    diagnostics_.configured = configured_;
    uint32_t activeCharacters = configured_ ? 1u : 0u;
    for (size_t i = 0; i < socialCharacters_.size(); ++i) {
        if (i + 1u < socialCharacterActive_.size() &&
            socialCharacterActive_[i + 1u])
            ++activeCharacters;
    }
    diagnostics_.characterCount = activeCharacters;
    diagnostics_.regionCount = static_cast<uint32_t>(kCharacterRegionCount);
    uint32_t visibleRegions = 0u;
    for (size_t i = 0; i < kCharacterRegionCount; ++i) {
        if (character_.isRegionVisible(static_cast<CharacterRegion>(i)))
            ++visibleRegions;
    }
    diagnostics_.visibleRegionCount = visibleRegions;
    diagnostics_.boneCount = static_cast<uint32_t>(kCharacterBoneCount);
    diagnostics_.uniqueTemplateCount =
        static_cast<uint32_t>(library_.uniqueTemplateCount());
    diagnostics_.regionInstanceCount =
        static_cast<uint32_t>(kCharacterRegionCount);
    diagnostics_.templateReuseRatio =
        library_.reuseRatio(kCharacterRegionCount);
    diagnostics_.dynamicBodyCount = static_cast<uint32_t>(bodies_.size());
    diagnostics_.dynamicBodyCapacity = kDynamicSdfMaxBodies;
    diagnostics_.gpuUploadBytes = static_cast<uint32_t>(
        bodies_.size() * sizeof(DynamicSdfBodyGpu) +
        characterWords_.size() * sizeof(glm::vec4) +
        sizeof(DynamicSdfParamsGpu));
    if (configured_) {
        const CharacterAnatomyProfile& profile = character_.anatomyProfile();
        const CharacterAnatomyDeformerDiagnostics& dd =
            character_.anatomyDeformer().diagnostics();
        diagnostics_.anatomyPrimitiveCount = dd.totalPrimitiveCount;
        diagnostics_.anatomyLayerCounts = dd.layerCounts;
        diagnostics_.muscleCount = static_cast<uint32_t>(muscles_.size());
        diagnostics_.tendonCount = static_cast<uint32_t>(tendons_.size());
        diagnostics_.fasciaCount = static_cast<uint32_t>(fascia_.size());
        diagnostics_.landmarkCount = static_cast<uint32_t>(landmarks_.size());
        diagnostics_.deformerVersion = dd.version;
        diagnostics_.deformerUpdateCount = dd.updateCount;
        diagnostics_.deformerTotalRegionRebuilds = dd.totalRegionRebuilds;
        diagnostics_.lastRebuiltRegionCount = dd.lastRebuiltRegionCount;
        diagnostics_.currentVisualizationMode =
            static_cast<uint32_t>(profile.visualizationMode);
        diagnostics_.activeLayerMask = profile.effectiveLayerMask();
        diagnostics_.lastDeformerUpdateMs = dd.lastUpdateMs;
        diagnostics_.lastRegionBuildMs = dd.lastRegionBuildMs;
        diagnostics_.lastModelBuildMs = dd.lastModelBuildMs;
        diagnostics_.fullUnitaryRebuilds = dd.fullUnitaryRebuilds;
        diagnostics_.partialPoseRebuilds = dd.partialPoseRebuilds;
        diagnostics_.automaticActivationCount =
            dd.lastActivationResolvedCount;
        diagnostics_.intersectionIssueCount =
            static_cast<uint32_t>(intersectionReport_.issues.size());
        diagnostics_.intersectionMaxPenetrationMm = static_cast<uint32_t>(
            std::max(0.0f, intersectionReport_.maxPenetration) * 1000.0f +
            0.5f);
        diagnostics_.locomotionEnabled = locomotionEnabled_;
        diagnostics_.locomotionMode =
            static_cast<uint32_t>(locomotionSample_.mode);
        diagnostics_.locomotionStepCount =
            static_cast<uint32_t>(interactionRuntime_.stepCount());
        diagnostics_.locomotionSpeed = locomotionSample_.currentSpeed;
        diagnostics_.locomotionGaitPhase = locomotionSample_.gaitPhase;
        diagnostics_.locomotionBalanceMargin =
            locomotionSample_.balanceMargin;
        diagnostics_.locomotionLeftPenetration =
            locomotionSample_.leftSolePenetration;
        diagnostics_.locomotionRightPenetration =
            locomotionSample_.rightSolePenetration;
        diagnostics_.locomotionLeftIkResidual =
            locomotionSample_.leftIkResidual;
        diagnostics_.locomotionRightIkResidual =
            locomotionSample_.rightIkResidual;
        diagnostics_.interactionAction =
            static_cast<uint32_t>(interactionSample_.action);
        diagnostics_.interactionHeldObjectId =
            interactionSample_.heldObjectId;
        diagnostics_.interactionContactCount =
            interactionSample_.contactCount;
        diagnostics_.interactionIntentionalContactCount =
            interactionSample_.intentionalContactCount;
        diagnostics_.interactionFingerContactCount =
            interactionSample_.fingerContactCount;
        diagnostics_.interactionEnvironmentalContactCount =
            interactionSample_.environmentalContactCount;
        diagnostics_.interactionGraspStable =
            interactionSample_.graspStable;
        diagnostics_.interactionFallbackUsed =
            interactionSample_.fallbackUsed;
        diagnostics_.interactionTargetConflict =
            interactionSample_.targetConflict;
        diagnostics_.interactionLoadKg =
            interactionSample_.loadKg;
        diagnostics_.interactionBalanceMargin =
            interactionSample_.balanceMargin;
        diagnostics_.interactionMaxFingerPenetration =
            interactionSample_.maxFingerPenetration;
        diagnostics_.interactionMaxHandPenetration =
            interactionSample_.maxHandPenetration;
        diagnostics_.interactionMaxObjectPenetration =
            interactionSample_.maxObjectEnvironmentPenetration;
        diagnostics_.interactionGripForceN =
            interactionSample_.gripForceN;
        diagnostics_.interactionGripStability =
            interactionSample_.gripStability;
        diagnostics_.interactionObjectCount =
            interactionSample_.objectCount;
        diagnostics_.interactionEnvironmentObjectCount =
            interactionEnvironment_.objectCount();
        diagnostics_.interactionTargetObjectId =
            interactionIntent_.targetObjectId;
    }
    diagnostics_.socialEnabled = socialEnabled_;
    diagnostics_.socialParticipantCount =
        socialRuntime_.configured() ? socialRuntime_.participantCount() : 0u;
    if (socialRuntime_.configured()) {
        const CharacterSocialState& ss = socialRuntime_.state();
        diagnostics_.socialActiveContactCount = ss.activeContactCount;
        diagnostics_.socialMaxHandPenetration = ss.maxHandPenetration;
        diagnostics_.socialMaxBodyOverlap = ss.maxBodyOverlap;
        diagnostics_.socialMinPersonalSpace = ss.minPersonalSpace;
        diagnostics_.socialActiveGazeCount = ss.activeGazeCount;
        diagnostics_.socialEventCount = ss.eventCount;
        if (socialRuntime_.participantCount() > 0u) {
            const CharacterSocialSample& s =
                socialRuntime_.participantSample(0u);
            diagnostics_.socialPhase = static_cast<uint32_t>(s.phase);
            diagnostics_.socialExpression =
                static_cast<uint32_t>(s.expression);
            diagnostics_.socialGesture = static_cast<uint32_t>(s.gesture);
            diagnostics_.socialAttentionTarget =
                static_cast<uint32_t>(s.attention);
            diagnostics_.socialEyeContact = s.eyeContact;
            diagnostics_.socialPersonalSpaceDistance =
                s.personalSpaceDistance;
        }
    }
    diagnostics_.speechEnabled = speechEnabled_;
    diagnostics_.speechParticipantCount =
        speechRuntime_.configured() ? speechRuntime_.participantCount() : 0u;
    diagnostics_.speechMicrophoneEnabled = speechRecognition_.microphoneEnabled();
    diagnostics_.speechInputListening = speechRecognition_.listening();
    diagnostics_.speechMicrophoneCapturing = speechMicrophoneCapturing();
    diagnostics_.speechRecognitionPartials = speechRecognition_.partialCount();
    diagnostics_.speechRecognitionFinals = speechRecognition_.finalCount();
    if (speechRuntime_.configured()) {
        diagnostics_.speechSpeakingCount = speechRuntime_.speakingCount();
        diagnostics_.speechListeningCount = speechRuntime_.listeningCount();
        diagnostics_.speechActiveSpeakerId = speechRuntime_.activeSpeakerId();
        diagnostics_.speechSynthesisLatencyMs = static_cast<float>(
            speechRuntime_.lastSynthesisLatencyMs());
        diagnostics_.speechPlaybackLatencyMs = static_cast<float>(
            speechRuntime_.lastPlaybackLatencyMs());
        diagnostics_.speechCacheHits = speechRuntime_.cacheHits();
        diagnostics_.speechCacheMisses = speechRuntime_.cacheMisses();
        diagnostics_.speechPendingSynthesis =
            speechRuntime_.pendingSynthesisCount();
        diagnostics_.speechInterruptions = speechRuntime_.interruptionCount();
        diagnostics_.speechBackchannels = speechRuntime_.backchannelCount();
        diagnostics_.speechVocalizations = speechRuntime_.vocalizationCount();
        diagnostics_.speechEvents = speechRuntime_.eventCount();
        if (speechRuntime_.participantCount() > 0u) {
            const CharacterSpeechSample& s = speechRuntime_.sample(0u);
            diagnostics_.speechActiveUtteranceId = s.utteranceId;
            diagnostics_.speechPhoneme = static_cast<uint32_t>(s.phoneme);
            diagnostics_.speechViseme = static_cast<uint32_t>(s.viseme);
            diagnostics_.speechExpression = static_cast<uint32_t>(s.expression);
            diagnostics_.speechPlaybackState =
                static_cast<uint32_t>(s.playbackState);
            diagnostics_.speechAlignmentSource =
                static_cast<uint32_t>(s.alignmentSource);
            diagnostics_.speechAlignmentConfidence = s.alignmentConfidence;
            diagnostics_.speechBreath = s.breath;
            diagnostics_.speechVocalization =
                static_cast<uint32_t>(s.vocalization);
            diagnostics_.speechVocalizationBlend = s.vocalizationBlend;
            diagnostics_.speechLipContact = s.articulation.lipContact;
            diagnostics_.speechTongueHeight = s.articulation.tongueHeight;
            diagnostics_.speechTongueTip = s.articulation.tongueTip;
            diagnostics_.speechTongueExtension = s.articulation.tongueExtension;
        }
    }
}
