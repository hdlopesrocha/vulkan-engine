#include "src/app/controllers/HumanCharacterStudioController.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <iostream>
#include <string>

#include <glm/gtc/quaternion.hpp>

#include "src/core/character/AnatomicalLandmarkCatalogue.hpp"
#include "src/core/character/CharacterAnatomyValidation.hpp"
#include "src/core/character/CharacterBoneId.hpp"
#include "src/core/character/PosePresetCatalogue.hpp"
#include "src/core/io/DocumentJson.hpp"
#include "src/geometry/character/CharacterAnatomyBuilder.hpp"
#include "src/geometry/character/CharacterGeometryTemplate.hpp"
#include "src/world/scenes/document/SceneDocument.hpp"

namespace {

float clamp01(float v) {
    if (!std::isfinite(v)) return 0.0f;
    return std::clamp(v, 0.0f, 1.0f);
}

std::string compactBoneName(CharacterBoneId bone) {
    const char* display = characterBoneDisplayName(bone);
    std::string compact;
    for (const char* p = display; *p; ++p) {
        if (*p != ' ' && *p != '_' && *p != '-') compact.push_back(*p);
    }
    return compact;
}

bool boneForPropertySuffix(const std::string& suffix, CharacterBoneId& out) {
    // Preserve the original explicit names (compact display names already
    // cover all of them) plus generic "Bone.<stable-key>.Rotation".
    if (suffix.rfind("Bone.", 0) == 0 &&
        suffix.size() > 14 &&
        suffix.compare(suffix.size() - 9, 9, ".Rotation") == 0) {
        const std::string middle =
            suffix.substr(5, suffix.size() - 5 - 9);
        const std::string key = "skeleton." + middle;
        return characterBoneFromKey(key.c_str(), out);
    }
    constexpr const char* kRotationSuffix = ".Rotation";
    constexpr size_t kSuffixLen = 9;
    if (suffix.size() <= kSuffixLen ||
        suffix.compare(suffix.size() - kSuffixLen, kSuffixLen,
                       kRotationSuffix) != 0)
        return false;
    std::string compact;
    const size_t end = suffix.size() - kSuffixLen;
    for (size_t i = 0; i < end; ++i) {
        const char c = suffix[i];
        if (c != '.' && c != '_' && c != '-') compact.push_back(c);
    }
    for (size_t i = 0; i < kCharacterBoneCount; ++i) {
        const auto bone = static_cast<CharacterBoneId>(i);
        if (compactBoneName(bone) == compact) {
            out = bone;
            return true;
        }
    }
    return false;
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
        default:
            return true;
    }
}

FacialExpression expressionFromSuffix(const std::string& suffix,
                                      bool& valid) {
    valid = true;
    if (suffix == "Face.Expression.Smile") return FacialExpression::Smile;
    if (suffix == "Face.Expression.Frown") return FacialExpression::Frown;
    if (suffix == "Face.Expression.Surprise") return FacialExpression::Surprise;
    if (suffix == "Face.Expression.Anger") return FacialExpression::Anger;
    if (suffix == "Face.Expression.Sadness") return FacialExpression::Sadness;
    if (suffix == "Face.Expression.Squint") return FacialExpression::Squint;
    if (suffix == "Face.Expression.Speak") return FacialExpression::Speak;
    if (suffix == "Face.Expression.Chew") return FacialExpression::Chew;
    valid = false;
    return FacialExpression::Neutral;
}

void assignExpressionGroups(FacialParameters& face,
                            FacialExpression expression, float weight) {
    const float w = clamp01(weight);
    switch (expression) {
        case FacialExpression::Smile:
            face.zygomaticusMajor = 0.80f * w;
            face.zygomaticusMinor = 0.35f * w;
            face.risorius = 0.40f * w;
            face.buccinator = 0.15f * w;
            break;
        case FacialExpression::Frown:
            face.depressorAnguliOris = 0.75f * w;
            face.mentalis = 0.45f * w;
            face.orbicularisOris = 0.20f * w;
            break;
        case FacialExpression::Surprise:
            face.frontalis = 0.90f * w;
            face.orbicularisOculi = 0.30f * w;
            break;
        case FacialExpression::Anger:
            face.masseter = 0.65f * w;
            face.temporalis = 0.30f * w;
            face.orbicularisOculi = 0.35f * w;
            face.nasalis = 0.40f * w;
            break;
        case FacialExpression::Sadness:
            face.frontalis = 0.45f * w;
            face.depressorAnguliOris = 0.55f * w;
            face.mentalis = 0.30f * w;
            break;
        case FacialExpression::Squint:
            face.squint = w;
            face.orbicularisOculi = 0.55f * w;
            break;
        case FacialExpression::Speak:
            face.speak = w;
            face.orbicularisOris = 0.30f * w;
            break;
        case FacialExpression::Chew:
            face.chew = w;
            face.masseter = 0.50f * w;
            face.temporalis = 0.25f * w;
            break;
        default:
            break;
    }
}

float expressionValueFromFace(const FacialParameters& face,
                              FacialExpression expression) {
    switch (expression) {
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
        case FacialExpression::Squint:
            return clamp01(face.squint);
        case FacialExpression::Speak:
            return clamp01(face.speak);
        case FacialExpression::Chew:
            return clamp01(face.chew);
        case FacialExpression::BlinkLeft:
            return clamp01(face.blinkLeft);
        case FacialExpression::BlinkRight:
            return clamp01(face.blinkRight);
        case FacialExpression::Neutral:
            return 0.0f;
        case FacialExpression::Count:
            break;
    }
    return 0.0f;
}

void setBodyBounds(DynamicSdfBodyGpu& body, const glm::vec3& minPoint,
                   const glm::vec3& maxPoint) {
    body.boundsMin = glm::vec4(minPoint, 0.0f);
    body.boundsMax = glm::vec4(maxPoint, 0.0f);
}

}  // namespace

HumanCharacterStudioController::HumanCharacterStudioController() = default;
HumanCharacterStudioController::~HumanCharacterStudioController() = default;

void HumanCharacterStudioController::clear() {
    character_ = CharacterInstance{};
    library_.clear();
    bodies_.clear();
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
    configured_ = true;
    poseDirty_ = true;
    profileDirty_ = true;
    bodiesDirty_ = true;
    refreshAfterEdit();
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

float HumanCharacterStudioController::breathingArgument() const {
    return breathingDriven_ ? clamp01(breathing_) : -1.0f;
}

float HumanCharacterStudioController::breathing() const {
    if (!configured_) return 0.0f;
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
    if (dirtyRegionMask != 0) profileDirty_ = true;
    bodiesDirty_ = true;
    refreshAfterEdit();
    return true;
}

void HumanCharacterStudioController::refreshAfterEdit() {
    if (!configured_) return;
    character_.updateAnatomy(&activation_, sceneTimeSeconds_,
                             breathingArgument(), false);
    rebuildBodies();
    poseDirty_ = false;
    profileDirty_ = false;
    activationDirty_ = false;
    bodiesDirty_ = false;
    lastUploadedVersion_ =
        character_.anatomyDeformer().diagnostics().version;
    lastUpdateTime_ = sceneTimeSeconds_;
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
    for (const auto& [id, value] : values) {
        if (id.rfind("Character.", 0) != 0) continue;
        const std::string suffix = id.substr(10);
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
            jawOpen_ = clamp01(value.component(0));
            editProfile_.face.jawOpen = jawOpen_;
            profileChanged = true;
            dirtyMask |= facialRegionMask();
        } else if (suffix == "Face.LeftEye.Blink") {
            leftEyeBlink_ = clamp01(value.component(0));
            editProfile_.face.blinkLeft = leftEyeBlink_;
            profileChanged = true;
            dirtyMask |= characterRegionBit(CharacterRegion::LeftEye) |
                         characterRegionBit(CharacterRegion::Face);
        } else if (suffix == "Face.RightEye.Blink") {
            rightEyeBlink_ = clamp01(value.component(0));
            editProfile_.face.blinkRight = rightEyeBlink_;
            profileChanged = true;
            dirtyMask |= characterRegionBit(CharacterRegion::RightEye) |
                         characterRegionBit(CharacterRegion::Face);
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
                assignExpressionGroups(editProfile_.face, expr,
                                       value.component(0));
                profileChanged = true;
                dirtyMask |= facialRegionMask();
            } else {
                ++diagnostics_.ignoredPropertyCount;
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
    if (changedPose) {
        character_.skeleton().clampPose(pose);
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
    const bool timeChanged =
        std::abs(sceneTimeSeconds - lastUpdateTime_) > 1.0e-6f;
    if (poseDirty_ || profileDirty_ || activationDirty_ || bodiesDirty_ ||
        timeChanged) {
        character_.updateAnatomy(&activation_, sceneTimeSeconds,
                                 breathingArgument(), false);
        const uint64_t version =
            character_.anatomyDeformer().diagnostics().version;
        if (version != lastUploadedVersion_ || bodiesDirty_ || timeChanged) {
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
    return commitAnatomyEdit(0);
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
    if (!configured_) {
        poseDirty_ = false;
        updateDiagnostics();
        return;
    }
    const CharacterAnatomyProfile& profile = character_.anatomyProfile();
    const uint32_t layerMask = profile.effectiveLayerMask();
    const CharacterVisualizationMode mode = profile.visualizationMode;
    const CharacterAnatomyDeformer& deformer = character_.anatomyDeformer();
    const auto& primitives = deformer.primitives();
    uint32_t capsuleCount = 0u;
    uint32_t ellipsoidCount = 0u;
    uint32_t roundedBoxCount = 0u;
    uint32_t visibleCount = 0u;
    for (size_t pi = 0; pi < primitives.size(); ++pi) {
        const CharacterPrimitive& prim = primitives[pi];
        const size_t layerIndex = static_cast<size_t>(prim.layer);
        if (layerIndex >= kAnatomicalLayerCount) continue;
        if ((layerMask & anatomicalLayerBit(prim.layer)) == 0u) continue;
        if (!character_.isRegionVisible(prim.region)) continue;
        if (!regionAllowedByVisualization(mode, prim.region)) continue;
        ++visibleCount;
        if (bodies_.size() >= kDynamicSdfMaxBodies) break;
        glm::vec3 boundsMin(0.0f), boundsMax(0.0f);
        CharacterGeometryTemplate::computePrimitiveBounds(prim, boundsMin,
                                                           boundsMax);
        DynamicSdfBodyGpu body{};
        body.posType = glm::vec4(prim.center, 0.0f);
        body.rot = glm::vec4(prim.rotation.x, prim.rotation.y,
                             prim.rotation.z, prim.rotation.w);
        const glm::vec3 pad(0.003f);
        setBodyBounds(body, boundsMin - pad, boundsMax + pad);
        const uint32_t seed =
            (0x9e3779b9u ^ (static_cast<uint32_t>(prim.region) * 131u) ^
             (static_cast<uint32_t>(pi) * 17u) ^
             (static_cast<uint32_t>(prim.layer) * 7u));
        uint32_t type = DynamicSdfBodyGpu::kEllipsoid;
        if (prim.kind == CharacterPrimitiveKind::TaperedCapsule) {
            type = DynamicSdfBodyGpu::kCapsule;
            body.shape = glm::vec4(std::max(prim.radii.x, 0.0005f),
                                   std::max(prim.radii.y, 0.0005f),
                                   std::max(prim.radii.z, 0.002f), 0.0f);
            ++capsuleCount;
        } else if (prim.kind == CharacterPrimitiveKind::RoundedBox) {
            type = DynamicSdfBodyGpu::kRoundedBox;
            const glm::vec3 half = glm::max(prim.radii, glm::vec3(0.0005f));
            const float bevel = std::max(0.0f, prim.bevel);
            body.shape = glm::vec4(bevel, half.x, half.y, half.z);
            ++roundedBoxCount;
        } else {
            type = DynamicSdfBodyGpu::kEllipsoid;
            const glm::vec3 r = prim.kind == CharacterPrimitiveKind::Sphere
                ? glm::vec3(prim.radii.x) : prim.radii;
            body.shape = glm::vec4(glm::max(r, glm::vec3(0.0005f)), 0.0f);
            ++ellipsoidCount;
        }
        body.meta = glm::uvec4(seed, static_cast<uint32_t>(prim.region),
                               static_cast<uint32_t>(prim.style), type);
        bodies_.push_back(body);
    }
    poseDirty_ = false;
    const Clock::time_point end = Clock::now();
    const float elapsedMs = std::chrono::duration<float, std::milli>(
        end - start).count();
    ++diagnostics_.poseUpdateCount;
    diagnostics_.lastPoseUpdateMs = elapsedMs;
    diagnostics_.accumulatedPoseUpdateMs += elapsedMs;
    diagnostics_.dynamicCapsuleCount = capsuleCount;
    diagnostics_.dynamicEllipsoidCount = ellipsoidCount;
    diagnostics_.dynamicRoundedBoxCount = roundedBoxCount;
    diagnostics_.visibleAnatomyPrimitiveCount = visibleCount;
    updateDiagnostics();
}

void HumanCharacterStudioController::updateDiagnostics() {
    diagnostics_.configured = configured_;
    diagnostics_.characterCount = configured_ ? 1u : 0u;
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
    }
}
