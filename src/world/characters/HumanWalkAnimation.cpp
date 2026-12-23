#include "src/world/characters/HumanWalkAnimation.hpp"

#include <cmath>
#include <string>
#include <utility>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/core/animation/AnimationSequence.hpp"
#include "src/core/animation/OverlayLayer.hpp"
#include "src/core/animation/AnimationTrack.hpp"
#include "src/core/animation/AnimationValue.hpp"
#include "src/core/character/CharacterBoneId.hpp"
#include "src/core/character/CharacterSkeleton.hpp"
#include "src/core/io/DocumentJson.hpp"
#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/characters/CharacterGait.hpp"

namespace {

struct BoneTrackSpec {
    const char* id;
    const char* displayName;
    CharacterBoneId bone;
};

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

}  // namespace

AnimationProject HumanWalkAnimation::buildProject(
    const std::string& scenePath, const CharacterGaitParameters& gait,
    bool inPlace, const RenderSettings& renderSettings) {
    static const BoneTrackSpec kBonetracks[] = {
        {"Character.Pelvis.Rotation", "Pelvis Rotation", CharacterBoneId::Pelvis},
        {"Character.Spine.Rotation", "Spine Rotation", CharacterBoneId::Spine},
        {"Character.Chest.Rotation", "Chest Rotation", CharacterBoneId::Chest},
        {"Character.Neck.Rotation", "Neck Rotation", CharacterBoneId::Neck},
        {"Character.Head.Rotation", "Head Rotation", CharacterBoneId::Head},
        {"Character.LeftHip.Rotation", "Left Hip Rotation", CharacterBoneId::LeftHip},
        {"Character.LeftKnee.Rotation", "Left Knee Rotation", CharacterBoneId::LeftKnee},
        {"Character.LeftAnkle.Rotation", "Left Ankle Rotation", CharacterBoneId::LeftAnkle},
        {"Character.RightHip.Rotation", "Right Hip Rotation", CharacterBoneId::RightHip},
        {"Character.RightKnee.Rotation", "Right Knee Rotation", CharacterBoneId::RightKnee},
        {"Character.RightAnkle.Rotation", "Right Ankle Rotation", CharacterBoneId::RightAnkle},
        {"Character.LeftShoulder.Rotation", "Left Shoulder Rotation", CharacterBoneId::LeftShoulder},
        {"Character.LeftElbow.Rotation", "Left Elbow Rotation", CharacterBoneId::LeftElbow},
        {"Character.LeftWrist.Rotation", "Left Wrist Rotation", CharacterBoneId::LeftWrist},
        {"Character.RightShoulder.Rotation", "Right Shoulder Rotation", CharacterBoneId::RightShoulder},
        {"Character.RightElbow.Rotation", "Right Elbow Rotation", CharacterBoneId::RightElbow},
        {"Character.RightWrist.Rotation", "Right Wrist Rotation", CharacterBoneId::RightWrist},
    };

    AnimationProject project;
    project.name = inPlace ? "Human Walk In-Place (4 s)"
                           : "Human Walk Forward (4 s)";
    project.description =
        "Deterministic four-second humanoid walking cycle generated from the "
        "CharacterGait solver and editable through stable Character.* property "
        "tracks in Animation Studio (120 frames at 30 FPS).";
    project.sceneRecipe.sceneType = "referenced";
    project.sceneRecipe.sceneName = "Human Character";
    project.setSceneReference(scenePath, "Human Character", 0);
    project.sceneRecipe.requiredFeatures =
        {"sdf", "raymarch", "dynamic-sdf", "character",
         "human-character", "character-skin"};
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
    for (const BoneTrackSpec& spec : kBonetracks) {
        ensureTrack(seq, spec.id, spec.displayName,
                    InterpolationMode::Linear);
    }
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
    const size_t boneTrackCount = sizeof(kBonetracks) / sizeof(kBonetracks[0]);
    std::vector<AnimationTrack*> boneTracks;
    boneTracks.reserve(boneTrackCount);
    for (const BoneTrackSpec& spec : kBonetracks) {
        boneTracks.push_back(seq.findTrack(spec.id));
    }

    CharacterSkeleton skeleton;
    const int frameCount =
        static_cast<int>(std::lround(kDurationSeconds * kFrameRate));
    for (int frame = 0; frame <= frameCount; ++frame) {
        const double t = static_cast<double>(frame) / kFrameRate;
        SkeletonPose pose;
        if (!CharacterGait::evaluate(skeleton, gait, static_cast<float>(t),
                                     pose)) {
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
                    pose.localRotations[static_cast<size_t>(
                        kBonetracks[i].bone)]),
                InterpolationMode::Linear);
        }
    }

    addConstTrack(seq, "Character.Face.Jaw.Open", "Jaw Open",
                  AnimationValue::fromFloat(0.0f));
    addConstTrack(seq, "Character.Face.LeftEye.Blink", "Left Eye Blink",
                  AnimationValue::fromFloat(0.0f));
    addConstTrack(seq, "Character.Face.RightEye.Blink", "Right Eye Blink",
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
