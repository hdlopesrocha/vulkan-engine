#include "src/world/characters/HumanWalkAnimation.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtx/quaternion.hpp>

#include "src/core/animation/AnimationSequence.hpp"
#include "src/core/animation/OverlayLayer.hpp"
#include "src/core/animation/AnimationTrack.hpp"
#include "src/core/animation/AnimationValue.hpp"
#include "src/core/character/CharacterBoneId.hpp"
#include "src/core/character/CharacterSkeleton.hpp"
#include "src/core/io/DocumentJson.hpp"
#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/characters/CharacterGait.hpp"
#include "src/world/characters/CharacterPropertyChannels.hpp"

namespace {

float clamp01(float value) {
    if (!std::isfinite(value)) return 0.0f;
    return std::clamp(value, 0.0f, 1.0f);
}

AnimationTrack& ensureTrack(AnimationSequence& sequence, const char* id,
                            const char* displayName,
                            InterpolationMode interpolation) {
    AnimationTrack& track = sequence.ensureTrack(id, interpolation);
    if (track.displayName.empty()) track.displayName = displayName;
    return track;
}

void addConstTrack(AnimationSequence& sequence, const char* id,
                   const char* displayName, const AnimationValue& value) {
    AnimationTrack& track =
        ensureTrack(sequence, id, displayName, InterpolationMode::Constant);
    track.addKeyframe(0.0, value, InterpolationMode::Constant);
    track.addKeyframe(HumanWalkAnimation::kDurationSeconds, value,
                      InterpolationMode::Constant);
}

void setJsonNumber(geojson::Value& object, const char* key, double value) {
    geojson::Value v;
    v.type = geojson::Value::Type::Number;
    v.number = value;
    documentJsonSetMember(object, key, std::move(v));
}

void setJsonBool(geojson::Value& object, const char* key, bool value) {
    geojson::Value v;
    v.type = geojson::Value::Type::Bool;
    v.boolean = value;
    documentJsonSetMember(object, key, std::move(v));
}

void appendFingerBones(std::vector<CharacterBoneId>& bones, bool left) {
    const CharacterBoneId thumbP = left
        ? CharacterBoneId::LeftThumbProximal
        : CharacterBoneId::RightThumbProximal;
    const CharacterBoneId thumbD = left
        ? CharacterBoneId::LeftThumbDistal
        : CharacterBoneId::RightThumbDistal;
    bones.push_back(thumbP);
    bones.push_back(thumbD);
    for (int digit = 0; digit < 4; ++digit) {
        const bool index = digit == 0;
        const bool middle = digit == 1;
        const bool ring = digit == 2;
        CharacterBoneId prox;
        CharacterBoneId mid;
        CharacterBoneId dist;
        if (left) {
            prox = index ? CharacterBoneId::LeftIndexProximal
                 : middle ? CharacterBoneId::LeftMiddleProximal
                 : ring ? CharacterBoneId::LeftRingProximal
                 : CharacterBoneId::LeftLittleProximal;
            mid = index ? CharacterBoneId::LeftIndexMiddle
                : middle ? CharacterBoneId::LeftMiddleMiddle
                : ring ? CharacterBoneId::LeftRingMiddle
                : CharacterBoneId::LeftLittleMiddle;
            dist = index ? CharacterBoneId::LeftIndexDistal
                 : middle ? CharacterBoneId::LeftMiddleDistal
                 : ring ? CharacterBoneId::LeftRingDistal
                 : CharacterBoneId::LeftLittleDistal;
        } else {
            prox = index ? CharacterBoneId::RightIndexProximal
                 : middle ? CharacterBoneId::RightMiddleProximal
                 : ring ? CharacterBoneId::RightRingProximal
                 : CharacterBoneId::RightLittleProximal;
            mid = index ? CharacterBoneId::RightIndexMiddle
                : middle ? CharacterBoneId::RightMiddleMiddle
                : ring ? CharacterBoneId::RightRingMiddle
                : CharacterBoneId::RightLittleMiddle;
            dist = index ? CharacterBoneId::RightIndexDistal
                 : middle ? CharacterBoneId::RightMiddleDistal
                 : ring ? CharacterBoneId::RightRingDistal
                 : CharacterBoneId::RightLittleDistal;
        }
        bones.push_back(prox);
        bones.push_back(mid);
        bones.push_back(dist);
    }
}

void appendToeBones(std::vector<CharacterBoneId>& bones, bool left) {
    const CharacterBoneId halluxP = left
        ? CharacterBoneId::LeftHalluxProximal
        : CharacterBoneId::RightHalluxProximal;
    const CharacterBoneId halluxD = left
        ? CharacterBoneId::LeftHalluxDistal
        : CharacterBoneId::RightHalluxDistal;
    bones.push_back(halluxP);
    bones.push_back(halluxD);
    for (int toe = 0; toe < 4; ++toe) {
        CharacterBoneId prox;
        CharacterBoneId mid;
        CharacterBoneId dist;
        if (left) {
            prox = toe == 0 ? CharacterBoneId::LeftToe2Proximal
                 : toe == 1 ? CharacterBoneId::LeftToe3Proximal
                 : toe == 2 ? CharacterBoneId::LeftToe4Proximal
                 : CharacterBoneId::LeftToe5Proximal;
            mid = toe == 0 ? CharacterBoneId::LeftToe2Middle
                : toe == 1 ? CharacterBoneId::LeftToe3Middle
                : toe == 2 ? CharacterBoneId::LeftToe4Middle
                : CharacterBoneId::LeftToe5Middle;
            dist = toe == 0 ? CharacterBoneId::LeftToe2Distal
                 : toe == 1 ? CharacterBoneId::LeftToe3Distal
                 : toe == 2 ? CharacterBoneId::LeftToe4Distal
                 : CharacterBoneId::LeftToe5Distal;
        } else {
            prox = toe == 0 ? CharacterBoneId::RightToe2Proximal
                 : toe == 1 ? CharacterBoneId::RightToe3Proximal
                 : toe == 2 ? CharacterBoneId::RightToe4Proximal
                 : CharacterBoneId::RightToe5Proximal;
            mid = toe == 0 ? CharacterBoneId::RightToe2Middle
                : toe == 1 ? CharacterBoneId::RightToe3Middle
                : toe == 2 ? CharacterBoneId::RightToe4Middle
                : CharacterBoneId::RightToe5Middle;
            dist = toe == 0 ? CharacterBoneId::RightToe2Distal
                 : toe == 1 ? CharacterBoneId::RightToe3Distal
                 : toe == 2 ? CharacterBoneId::RightToe4Distal
                 : CharacterBoneId::RightToe5Distal;
        }
        bones.push_back(prox);
        bones.push_back(mid);
        bones.push_back(dist);
    }
}

}  // namespace

std::vector<CharacterBoneId> HumanWalkAnimation::gaitDrivenBones() {
    std::vector<CharacterBoneId> bones;
    bones.reserve(86);
    // Primary trunk, legs and arms (17).
    for (CharacterBoneId bone : {
             CharacterBoneId::Pelvis, CharacterBoneId::Spine,
             CharacterBoneId::Chest, CharacterBoneId::Neck,
             CharacterBoneId::Head, CharacterBoneId::LeftHip,
             CharacterBoneId::LeftKnee, CharacterBoneId::LeftAnkle,
             CharacterBoneId::RightHip, CharacterBoneId::RightKnee,
             CharacterBoneId::RightAnkle, CharacterBoneId::LeftShoulder,
             CharacterBoneId::LeftElbow, CharacterBoneId::LeftWrist,
             CharacterBoneId::RightShoulder, CharacterBoneId::RightElbow,
             CharacterBoneId::RightWrist})
        bones.push_back(bone);
    // Detail vertebral segments (9) and shoulder girdle (4).
    for (CharacterBoneId bone : {
             CharacterBoneId::Lumbar1, CharacterBoneId::Lumbar2,
             CharacterBoneId::Lumbar3, CharacterBoneId::Thoracic1,
             CharacterBoneId::Thoracic2, CharacterBoneId::Thoracic3,
             CharacterBoneId::Cervical1, CharacterBoneId::Cervical2,
             CharacterBoneId::Cervical3, CharacterBoneId::LeftClavicle,
             CharacterBoneId::RightClavicle, CharacterBoneId::LeftScapula,
             CharacterBoneId::RightScapula})
        bones.push_back(bone);
    // Fingers/thumb (28) and toes (28).
    appendFingerBones(bones, true);
    appendFingerBones(bones, false);
    appendToeBones(bones, true);
    appendToeBones(bones, false);
    return bones;
}

AnimationProject HumanWalkAnimation::buildProject(
    const std::string& scenePath, const CharacterGaitParameters& gait,
    bool inPlace, const RenderSettings& renderSettings) {
    AnimationProject project;
    project.name = inPlace ? "Human Walk In-Place (4 s)"
                           : "Human Walk Forward (4 s)";
    project.description =
        "Deterministic four-second multilayer-anatomy humanoid walking cycle "
        "generated from the CharacterGait solver: full articulated skeleton "
        "(trunk/spine detail, pelvis/hips/knees/ankles/toes, clavicles/"
        "scapulae, shoulders/elbows/wrists, finger phalanges), pelvis weight "
        "transfer and hip rotation, head stabilization, toe/finger motion, "
        "gait-sampled muscle activations, breathing/heartbeat and soft-tissue "
        "channels; editable through stable Character.* tracks in Animation "
        "Studio (120 frames at 30 FPS).";
    project.sceneRecipe.sceneType = "referenced";
    project.sceneRecipe.sceneName = "Human Character";
    project.setSceneReference(scenePath, "Human Character", 0);
    project.sceneRecipe.requiredFeatures =
        {"sdf", "raymarch", "dynamic-sdf", "character",
         "human-character", "character-skin", "character-anatomy"};
    project.setFrameRate(kFrameRate);
    project.durationSeconds = kDurationSeconds;
    project.ensureDefaultSequence();
    AnimationSequence& seq = project.sequences[0];
    seq.name = inPlace ? "Walk In-Place" : "Walk Forward";
    seq.durationSeconds = kDurationSeconds;
    seq.transition.type = SequenceTransition::Type::Cut;
    seq.overlayLayers = OverlayLayer::brandingDefaults();
    seq.renderSettings = renderSettings;
    project.renderSettings = renderSettings;
    if (inPlace) {
        seq.renderSettings.videoPath = "human_walk_in_place_4s_banner.mp4";
        project.renderSettings.videoPath = "human_walk_in_place_4s_banner.mp4";
    }
    seq.camera.lookAtTargetActive = true;
    seq.camera.showPath = true;

    // Create every dynamic track first: AnimationSequence::tracks is a
    // std::vector, so cached references/pointers must be taken only after all
    // ensureTrack() calls that can reallocate it.
    ensureTrack(seq, "Character.Root.Position", "Root Position",
                InterpolationMode::Linear);
    ensureTrack(seq, "Character.Root.Rotation", "Root Rotation",
                InterpolationMode::Linear);
    ensureTrack(seq, "Character.Body.Breathing", "Breathing",
                InterpolationMode::Linear);
    ensureTrack(seq, "Character.Pelvis.VerticalOffset",
                "Pelvis Vertical Offset (m)", InterpolationMode::Linear);

    const std::vector<CharacterBoneId> boneIds = gaitDrivenBones();
    for (CharacterBoneId bone : boneIds) {
        const std::string id = CharacterPropertyChannels::bonePropertyId(bone);
        const std::string display =
            std::string(characterBoneDisplayName(bone)) + " Rotation";
        ensureTrack(seq, id.c_str(), display.c_str(), InterpolationMode::Linear);
    }

    const char* dynamicFloatChannels[] = {
        "Character.Body.Heartbeat",
        "Character.Body.Fat",
        "Character.Body.SubcutaneousFat",
        "Character.Body.VisceralFat",
        "Character.LeftFoot.ToeCurl",
        "Character.RightFoot.ToeCurl",
        "Character.LeftFoot.Arch",
        "Character.RightFoot.Arch",
        "Character.LeftHand.TendonVisibility",
        "Character.RightHand.TendonVisibility",
        "Character.LeftHand.ThumbOpposition",
        "Character.RightHand.ThumbOpposition",
        "Character.Muscles.QuadricepsLeft.Activation",
        "Character.Muscles.QuadricepsRight.Activation",
        "Character.Muscles.HamstringsLeft.Activation",
        "Character.Muscles.HamstringsRight.Activation",
        "Character.Muscles.GastrocnemiusLeft.Activation",
        "Character.Muscles.GastrocnemiusRight.Activation",
        "Character.Muscles.SoleusLeft.Activation",
        "Character.Muscles.SoleusRight.Activation",
        "Character.Muscles.GluteusLeft.Activation",
        "Character.Muscles.GluteusRight.Activation",
        "Character.Muscles.DeltoidLeft.Activation",
        "Character.Muscles.DeltoidRight.Activation",
        "Character.Muscles.BicepsLeft.Activation",
        "Character.Muscles.BicepsRight.Activation",
        "Character.Muscles.TricepsLeft.Activation",
        "Character.Muscles.TricepsRight.Activation",
        "Character.Muscles.RectusAbdominis.Activation",
        "Character.Muscles.ErectorSpinae.Activation",
        "Character.Muscles.Trapezius.Activation",
        "Character.Muscles.LatissimusDorsi.Activation",
        "Character.Muscles.PectoralisMajor.Activation",
        "Character.Muscles.Diaphragm.Activation",
        "Character.Muscles.ThenarLeft.Activation",
        "Character.Muscles.ThenarRight.Activation",
    };
    for (const char* id : dynamicFloatChannels) {
        ensureTrack(seq, id, id, InterpolationMode::Linear);
    }
    // Human-readable display names for the dynamic anatomy channels. The
    // fallback above used the id so every track is valid even if a rename
    // ever drifts; these match AnimationPropertyRegistry descriptors.
    auto setDisplay = [&](const char* id, const char* display) {
        if (AnimationTrack* track = seq.findTrack(id))
            track->displayName = display;
    };
    setDisplay("Character.Body.Heartbeat", "Heartbeat Amplitude");
    setDisplay("Character.Body.Fat", "Overall Body Fat");
    setDisplay("Character.Body.SubcutaneousFat", "Subcutaneous Fat");
    setDisplay("Character.Body.VisceralFat", "Visceral Fat");
    setDisplay("Character.LeftFoot.ToeCurl", "Left Foot Toe Curl");
    setDisplay("Character.RightFoot.ToeCurl", "Right Foot Toe Curl");
    setDisplay("Character.LeftFoot.Arch", "Left Foot Arch");
    setDisplay("Character.RightFoot.Arch", "Right Foot Arch");
    setDisplay("Character.LeftHand.TendonVisibility",
               "Left Hand Tendon Visibility");
    setDisplay("Character.RightHand.TendonVisibility",
               "Right Hand Tendon Visibility");
    setDisplay("Character.LeftHand.ThumbOpposition",
               "Left Thumb Opposition");
    setDisplay("Character.RightHand.ThumbOpposition",
               "Right Thumb Opposition");
    setDisplay("Character.Muscles.QuadricepsLeft.Activation",
               "Left Quadriceps Activation");
    setDisplay("Character.Muscles.QuadricepsRight.Activation",
               "Right Quadriceps Activation");
    setDisplay("Character.Muscles.HamstringsLeft.Activation",
               "Left Hamstrings Activation");
    setDisplay("Character.Muscles.HamstringsRight.Activation",
               "Right Hamstrings Activation");
    setDisplay("Character.Muscles.GastrocnemiusLeft.Activation",
               "Left Gastrocnemius Activation");
    setDisplay("Character.Muscles.GastrocnemiusRight.Activation",
               "Right Gastrocnemius Activation");
    setDisplay("Character.Muscles.SoleusLeft.Activation",
               "Left Soleus Activation");
    setDisplay("Character.Muscles.SoleusRight.Activation",
               "Right Soleus Activation");
    setDisplay("Character.Muscles.GluteusLeft.Activation",
               "Left Gluteus Activation");
    setDisplay("Character.Muscles.GluteusRight.Activation",
               "Right Gluteus Activation");
    setDisplay("Character.Muscles.DeltoidLeft.Activation",
               "Left Deltoid Activation");
    setDisplay("Character.Muscles.DeltoidRight.Activation",
               "Right Deltoid Activation");
    setDisplay("Character.Muscles.BicepsLeft.Activation",
               "Left Biceps Activation");
    setDisplay("Character.Muscles.BicepsRight.Activation",
               "Right Biceps Activation");
    setDisplay("Character.Muscles.TricepsLeft.Activation",
               "Left Triceps Activation");
    setDisplay("Character.Muscles.TricepsRight.Activation",
               "Right Triceps Activation");
    setDisplay("Character.Muscles.RectusAbdominis.Activation",
               "Rectus Abdominis Activation");
    setDisplay("Character.Muscles.ErectorSpinae.Activation",
               "Erector Spinae Activation");
    setDisplay("Character.Muscles.Trapezius.Activation",
               "Trapezius Activation");
    setDisplay("Character.Muscles.LatissimusDorsi.Activation",
               "Latissimus Dorsi Activation");
    setDisplay("Character.Muscles.PectoralisMajor.Activation",
               "Pectoralis Major Activation");
    setDisplay("Character.Muscles.Diaphragm.Activation",
               "Diaphragm Activation");
    setDisplay("Character.Muscles.ThenarLeft.Activation",
               "Left Thenar Activation");
    setDisplay("Character.Muscles.ThenarRight.Activation",
               "Right Thenar Activation");

    AnimationTrack* rootPositionPtr = seq.findTrack("Character.Root.Position");
    AnimationTrack* rootRotationPtr = seq.findTrack("Character.Root.Rotation");
    AnimationTrack* breathingPtr = seq.findTrack("Character.Body.Breathing");
    AnimationTrack* pelvisVerticalPtr =
        seq.findTrack("Character.Pelvis.VerticalOffset");
    if (!rootPositionPtr || !rootRotationPtr || !breathingPtr ||
        !pelvisVerticalPtr) return AnimationProject{};
    AnimationTrack& rootPosition = *rootPositionPtr;
    AnimationTrack& rootRotation = *rootRotationPtr;
    AnimationTrack& breathing = *breathingPtr;
    AnimationTrack& pelvisVertical = *pelvisVerticalPtr;

    std::vector<AnimationTrack*> boneTracks;
    boneTracks.reserve(boneIds.size());
    for (CharacterBoneId bone : boneIds) {
        AnimationTrack* track = seq.findTrack(
            CharacterPropertyChannels::bonePropertyId(bone));
        if (!track) return AnimationProject{};
        boneTracks.push_back(track);
    }
    std::unordered_map<std::string, AnimationTrack*> floatTracks;
    floatTracks.reserve(sizeof(dynamicFloatChannels) /
                        sizeof(dynamicFloatChannels[0]));
    for (const char* id : dynamicFloatChannels) {
        AnimationTrack* track = seq.findTrack(id);
        if (!track) return AnimationProject{};
        floatTracks.emplace(id, track);
    }

    CharacterSkeleton skeleton;
    const int frameCount =
        static_cast<int>(std::lround(kDurationSeconds * kFrameRate));
    for (int frame = 0; frame <= frameCount; ++frame) {
        const double t = static_cast<double>(frame) / kFrameRate;
        const float tf = static_cast<float>(t);
        SkeletonPose pose;
        GaitSample sample;
        if (!CharacterGait::evaluate(skeleton, gait, tf, pose, &sample)) {
            return AnimationProject{};
        }
        glm::vec3 root = pose.rootPosition;
        if (inPlace) root.z = 0.0f;
        rootPosition.addKeyframe(t, AnimationValue::fromVec3(root),
                                 InterpolationMode::Linear);
        rootRotation.addKeyframe(t, AnimationValue::fromQuat(pose.rootRotation),
                                 InterpolationMode::Linear);
        pelvisVertical.addKeyframe(
            t,
            AnimationValue::fromFloat(
                pose.localOffsets[static_cast<size_t>(
                    CharacterBoneId::Pelvis)].y),
            InterpolationMode::Linear);
        // One slow breath per 4 s cycle; integer periods keep a seamless loop.
        const double breathAngle =
            glm::two_pi<double>() * t / kDurationSeconds;
        const float breath =
            static_cast<float>(0.5 - 0.5 * std::cos(breathAngle));
        breathing.addKeyframe(t, AnimationValue::fromFloat(breath),
                              InterpolationMode::Linear);
        for (size_t i = 0; i < boneTracks.size(); ++i) {
            boneTracks[i]->addKeyframe(
                t,
                AnimationValue::fromQuat(
                    pose.localRotations[static_cast<size_t>(boneIds[i])]),
                InterpolationMode::Linear);
        }

        // ── New multilayer-anatomy channels coupled to the real gait ─────
        auto addFloat = [&](const char* id, float value) {
            auto it = floatTracks.find(id);
            if (it != floatTracks.end())
                it->second->addKeyframe(
                    t, AnimationValue::fromFloat(value),
                    InterpolationMode::Linear);
        };
        const float softTissueWave = 0.5f - 0.5f * std::cos(
            glm::two_pi<float>() * 2.0f * tf /
            static_cast<float>(kDurationSeconds));
        const float heartWave = 0.5f - 0.5f * std::cos(
            glm::two_pi<float>() * 5.0f * tf /
            static_cast<float>(kDurationSeconds));
        addFloat("Character.Body.Heartbeat", 0.12f + 0.05f * heartWave);
        // Soft-tissue envelope modulation: small deterministic step-frequency
        // volume shift on the fat layers (the skin/fat primitives also move
        // kinematically with the skeleton and breathing deformation).
        addFloat("Character.Body.Fat", 0.155f + 0.015f * softTissueWave);
        addFloat("Character.Body.SubcutaneousFat",
                 0.95f + 0.05f * softTissueWave);
        addFloat("Character.Body.VisceralFat",
                 0.235f + 0.030f * softTissueWave);
        addFloat("Character.LeftFoot.ToeCurl",
                 std::clamp(sample.leftToeFlexion, -0.15f, 1.15f));
        addFloat("Character.RightFoot.ToeCurl",
                 std::clamp(sample.rightToeFlexion, -0.15f, 1.15f));
        addFloat("Character.LeftFoot.Arch",
                 clamp01(0.50f + 0.18f * sample.leftToeOff -
                         0.10f * sample.leftHeelStrike));
        addFloat("Character.RightFoot.Arch",
                 clamp01(0.50f + 0.18f * sample.rightToeOff -
                         0.10f * sample.rightHeelStrike));
        const float leftCurl = clamp01(
            (sample.leftFingerCurl - 0.18f) / 0.24f);
        const float rightCurl = clamp01(
            (sample.rightFingerCurl - 0.18f) / 0.24f);
        addFloat("Character.LeftHand.TendonVisibility",
                 0.42f + 0.18f * leftCurl);
        addFloat("Character.RightHand.TendonVisibility",
                 0.42f + 0.18f * rightCurl);
        addFloat("Character.LeftHand.ThumbOpposition",
                 0.12f + 0.12f * leftCurl);
        addFloat("Character.RightHand.ThumbOpposition",
                 0.12f + 0.12f * rightCurl);

        // Gait-sampled leg/glute/deltoid activations.
        const float quadL = clamp01(sample.leftQuadricepsActivation);
        const float quadR = clamp01(sample.rightQuadricepsActivation);
        const float hamL = clamp01(sample.leftHamstringActivation);
        const float hamR = clamp01(sample.rightHamstringActivation);
        const float calfL = clamp01(sample.leftCalfActivation);
        const float calfR = clamp01(sample.rightCalfActivation);
        const float gluteL = clamp01(sample.leftGluteActivation);
        const float gluteR = clamp01(sample.rightGluteActivation);
        const float deltL = clamp01(sample.leftDeltoidActivation);
        const float deltR = clamp01(sample.rightDeltoidActivation);
        addFloat("Character.Muscles.QuadricepsLeft.Activation", quadL);
        addFloat("Character.Muscles.QuadricepsRight.Activation", quadR);
        addFloat("Character.Muscles.HamstringsLeft.Activation", hamL);
        addFloat("Character.Muscles.HamstringsRight.Activation", hamR);
        addFloat("Character.Muscles.GastrocnemiusLeft.Activation", calfL);
        addFloat("Character.Muscles.GastrocnemiusRight.Activation", calfR);
        addFloat("Character.Muscles.SoleusLeft.Activation",
                 clamp01(0.85f * calfL));
        addFloat("Character.Muscles.SoleusRight.Activation",
                 clamp01(0.85f * calfR));
        addFloat("Character.Muscles.GluteusLeft.Activation", gluteL);
        addFloat("Character.Muscles.GluteusRight.Activation", gluteR);
        addFloat("Character.Muscles.DeltoidLeft.Activation", deltL);
        addFloat("Character.Muscles.DeltoidRight.Activation", deltR);

        // Elbow flexion drives biceps/triceps; core and shoulder swing drive
        // trunk/scapular/pectoral recruitment so the upper body muscles
        // visibly co-contract through the arm swing.
        const float leftElbowFlex = std::abs(glm::eulerAngles(
            pose.localRotations[static_cast<size_t>(
                CharacterBoneId::LeftElbow)]).x);
        const float rightElbowFlex = std::abs(glm::eulerAngles(
            pose.localRotations[static_cast<size_t>(
                CharacterBoneId::RightElbow)]).x);
        const float maxElbowFlex =
            std::max(0.05f, gait.elbowBaseFlex + gait.elbowSwingFlex);
        const float leftFlexNorm = clamp01(leftElbowFlex / maxElbowFlex);
        const float rightFlexNorm = clamp01(rightElbowFlex / maxElbowFlex);
        addFloat("Character.Muscles.BicepsLeft.Activation",
                 clamp01(0.15f + 0.55f * leftFlexNorm));
        addFloat("Character.Muscles.BicepsRight.Activation",
                 clamp01(0.15f + 0.55f * rightFlexNorm));
        addFloat("Character.Muscles.TricepsLeft.Activation",
                 clamp01(0.10f + 0.45f * (1.0f - leftFlexNorm)));
        addFloat("Character.Muscles.TricepsRight.Activation",
                 clamp01(0.10f + 0.45f * (1.0f - rightFlexNorm)));
        const float core = clamp01(sample.coreActivation);
        const float meanDeltoid = 0.5f * (deltL + deltR);
        const float maxDeltoid = std::max(deltL, deltR);
        addFloat("Character.Muscles.RectusAbdominis.Activation", core);
        addFloat("Character.Muscles.ErectorSpinae.Activation",
                 clamp01(0.15f + 0.85f * core));
        addFloat("Character.Muscles.Trapezius.Activation",
                 clamp01(0.12f + 0.35f * meanDeltoid));
        addFloat("Character.Muscles.LatissimusDorsi.Activation",
                 clamp01(0.10f + 0.30f * maxDeltoid));
        addFloat("Character.Muscles.PectoralisMajor.Activation",
                 clamp01(0.08f + 0.28f * meanDeltoid + 0.12f * core));
        addFloat("Character.Muscles.Diaphragm.Activation",
                 clamp01(0.15f + 0.65f * breath));
        addFloat("Character.Muscles.ThenarLeft.Activation",
                 clamp01(0.10f + 0.35f * leftCurl));
        addFloat("Character.Muscles.ThenarRight.Activation",
                 clamp01(0.10f + 0.35f * rightCurl));
    }

    addConstTrack(seq, "Character.Body.BreathRate", "Breathing Rate (Hz)",
                  AnimationValue::fromFloat(0.25f));
    addConstTrack(seq, "Character.Body.PosturalSway",
                  "Postural Sway Amplitude", AnimationValue::fromFloat(0.25f));
    addConstTrack(seq, "Character.Face.Jaw.Open", "Jaw Open",
                  AnimationValue::fromFloat(0.0f));
    addConstTrack(seq, "Character.Face.LeftEye.Blink", "Left Eye Blink",
                  AnimationValue::fromFloat(0.0f));
    addConstTrack(seq, "Character.Face.RightEye.Blink", "Right Eye Blink",
                  AnimationValue::fromFloat(0.0f));
    addConstTrack(seq, "Character.Face.Gaze.Yaw", "Gaze Yaw (deg)",
                  AnimationValue::fromFloat(0.0f));
    addConstTrack(seq, "Character.Face.Gaze.Pitch", "Gaze Pitch (deg)",
                  AnimationValue::fromFloat(0.0f));
    addConstTrack(seq, "Character.LeftShoulder.Abduction",
                  "Left Shoulder Abduction",
                  AnimationValue::fromFloat(gait.armAbduction));
    addConstTrack(seq, "Character.RightShoulder.Abduction",
                  "Right Shoulder Abduction",
                  AnimationValue::fromFloat(gait.armAbduction));

    // Single continuous fixed oblique side/front shot: keeping the camera
    // stationary while the character travels 3 m forward across the textured
    // ground makes the root motion unmistakably visible; the path starts and
    // ends comfortably inside the 42-degree vertical field of view.
    const glm::vec3 cameraPos(3.60f, 1.50f, 0.90f);
    const glm::vec3 cameraTargetPos(0.0f, 0.95f, 0.0f);
    AnimationTrack& cameraPosition = ensureTrack(
        seq, "camera.position", "Camera Position", InterpolationMode::Linear);
    AnimationTrack& cameraTarget = ensureTrack(
        seq, "camera.target", "Camera Target", InterpolationMode::Linear);
    cameraPosition.addKeyframe(0.0, AnimationValue::fromVec3(cameraPos),
                               InterpolationMode::Linear);
    cameraPosition.addKeyframe(kDurationSeconds,
                               AnimationValue::fromVec3(cameraPos),
                               InterpolationMode::Linear);
    cameraTarget.addKeyframe(0.0, AnimationValue::fromVec3(cameraTargetPos),
                             InterpolationMode::Linear);
    cameraTarget.addKeyframe(kDurationSeconds,
                             AnimationValue::fromVec3(cameraTargetPos),
                             InterpolationMode::Linear);
    AnimationTrack& cameraFov = ensureTrack(seq, "camera.fov",
                                            "Camera FOV",
                                            InterpolationMode::Linear);
    cameraFov.addKeyframe(0.0, AnimationValue::fromFloat(42.0f));
    cameraFov.addKeyframe(kDurationSeconds, AnimationValue::fromFloat(42.0f));

    // Daylight environment tracks, matching the simulation block below so
    // deterministic host resets keep the same look.
    addConstTrack(seq, "environment.season", "Season (Spring)",
                  AnimationValue::fromFloat(0.0f));
    addConstTrack(seq, "environment.timeOfDay", "Time Of Day (Afternoon)",
                  AnimationValue::fromFloat(3.0f));
    addConstTrack(seq, "environment.weatherPreset",
                  "Weather (Partly Cloudy)", AnimationValue::fromFloat(1.0f));
    addConstTrack(seq, "environment.sunAzimuth", "Sun Azimuth",
                  AnimationValue::fromFloat(225.0f));
    addConstTrack(seq, "environment.sunElevation", "Sun Elevation",
                  AnimationValue::fromFloat(35.0f));
    addConstTrack(seq, "environment.sky.horizonColor", "Sky Horizon Color",
                  AnimationValue::fromVec3(glm::vec3(0.56f, 0.75f, 0.95f)));
    addConstTrack(seq, "environment.sky.zenithColor", "Sky Zenith Color",
                  AnimationValue::fromVec3(glm::vec3(0.07f, 0.24f, 0.58f)));
    addConstTrack(seq, "environment.sky.warmth", "Sky Warmth",
                  AnimationValue::fromFloat(0.08f));
    addConstTrack(seq, "environment.clouds.coverage", "Cloud Low Coverage",
                  AnimationValue::fromFloat(0.42f));
    addConstTrack(seq, "environment.clouds.midCoverage", "Cloud Mid Coverage",
                  AnimationValue::fromFloat(0.32f));
    addConstTrack(seq, "environment.clouds.highCoverage",
                  "Cloud High Coverage", AnimationValue::fromFloat(0.22f));
    addConstTrack(seq, "environment.clouds.exposure", "Cloud Exposure",
                  AnimationValue::fromFloat(1.0f));

    geojson::Value simWeather;
    simWeather.type = geojson::Value::Type::Object;
    setJsonBool(simWeather, "enabled", true);
    setJsonNumber(simWeather, "preset", 1.0);
    setJsonNumber(simWeather, "season", 0.0);
    setJsonNumber(simWeather, "timeOfDay", 3.0);
    setJsonNumber(simWeather, "snow", 0.0);
    setJsonNumber(simWeather, "temperatureC", 20.0);
    project.simulation.weather = std::move(simWeather);
    geojson::Value simSnow;
    simSnow.type = geojson::Value::Type::Object;
    setJsonBool(simSnow, "enabled", false);
    setJsonNumber(simSnow, "amount", 0.0);
    project.simulation.snow = std::move(simSnow);

    project.activeSequenceIndex = 0;
    project.syncSceneSourceMetadata();
    return project;
}

AnimationProject HumanWalkAnimation::buildProject(
    const std::string& scenePath, const CharacterGaitParameters& gait) {
    RenderSettings rs;
    rs.width = 1280;
    rs.height = 720;
    rs.outputDirectory = "output/animations";
    rs.manifestPath = "manifest.json";
    rs.videoPath = "human_walk_4s_banner.mp4";
    rs.outputMode = OutputMode::Mp4;
    rs.streamingEncode = false;
    rs.keepImageSequence = false;
    rs.imageFormat = ImageFormat::Png;
    rs.videoCodec = VideoCodec::H264;
    rs.crf = 18;
    rs.audioEnabled = false;
    rs.frameRangeAll = true;
    rs.frameStart = -1;
    rs.frameEnd = -1;
    rs.resume = false;
    rs.overwriteExisting = true;
    rs.motionBlur = false;
    rs.temporalSamples = 1;
    rs.qualityPreset = RenderQualityPreset::Custom;
    rs.overrideRaycastPixelSize = -1;
    rs.overrideSdfMaxSteps = -1;
    rs.overrideSdfSmokeSamples = -1;
    rs.overrideShadowMaxSteps = -1;
    rs.overrideVegetationRenderScalePercent = -1;
    rs.overrideCloudRaymarchSteps = -1;
    rs.overrideCloudLightSteps = -1;
    rs.overrideReflections = -1;
    rs.overrideRefractions = -1;
    rs.overrideShadows = -1;
    rs.overrideClouds = -1;
    rs.overrideVegetation = -1;
    rs.overrideRayMarching = -1;
    return buildProject(scenePath, gait, false, rs);
}
