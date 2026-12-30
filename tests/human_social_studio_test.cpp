// CPU integration test for Human Character Studio ownership of the
// multi-character social interaction runtime, scene parsing, multi-character
// packed SDF bodies, animation channels, debug overlay and authoring controls.
#include <cmath>
#include <cstdio>
#include <iostream>
#include <string>
#include <unordered_map>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/app/controllers/HumanCharacterStudioController.hpp"
#include "src/core/animation/AnimationValue.hpp"
#include "src/world/characters/CharacterPropertyChannels.hpp"
#include "src/render/passes/octree/DynamicSdfRecord.hpp"
#include "src/world/characters/CharacterSocialDebugOverlay.hpp"
#include "src/core/character/CharacterSocialGreetingStyle.hpp"
#include "src/world/characters/HumanSocialInteractionValidationProject.hpp"
#include "src/world/scenes/document/SceneDocument.hpp"
#include "src/world/scenes/document/SceneDocumentLibrary.hpp"

static int gChecks = 0;
static int gFailures = 0;

static void check(bool condition, const std::string& message) {
    ++gChecks;
    if (!condition) {
        ++gFailures;
        if (gFailures <= 80) std::cout << "FAIL: " << message << "\n";
    }
}

static bool finiteVec3(const glm::vec3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) &&
           std::isfinite(v.z);
}

int main() {
    const std::string scenePath =
        "assets/scenes/human-social-interaction-validation.vkscene";
    SceneDocument document;
    std::string loadError;
    check(document.loadFromFile(scenePath, &loadError),
          "studio test loads social validation scene: " + loadError);
    check(document.validate(&loadError),
          "social validation scene validates: " + loadError);

    SceneDocumentLibrary library;
    std::string libraryError;
    check(library.loadBuiltins(&libraryError),
          "built-in scene library loads: " + libraryError);
    check(library.documents().size() >= 45u,
          "built-in scene library includes at least 45 scenes (" +
              std::to_string(library.documents().size()) + ")");
    check(library.findByType("human-social-interaction-validation") != nullptr,
          "built-in scene library exposes social validation scene");

    HumanCharacterStudioController controller;
    check(controller.configure(&document),
          "studio controller configures from social scene document");
    check(controller.configured() &&
              controller.configuredDocument() == &document,
          "studio controller tracks configured scene document");
    check(controller.socialConfigured() && controller.socialEnabled(),
          "studio configures and enables social runtime for social scene");
    check(controller.socialParticipantCount() == 4u,
          "studio creates four social participants");
    check(controller.socialRuntime().participantCount() == 4u,
          "social runtime owns four participants");
    check(controller.bodies().size() == 4u,
          "studio publishes four combined character field bodies");
    check(controller.characterSdfWords().size() < kCharacterSdfMaxWords,
          "four-character packed word buffer fits GPU capacity");
    check(controller.diagnostics().characterCount == 4u &&
              controller.diagnostics().socialEnabled &&
              controller.diagnostics().socialParticipantCount == 4u,
          "studio diagnostics report four social characters");
    check(controller.diagnostics().socialPhase ==
              static_cast<uint32_t>(CharacterSocialPhase::Conversing),
          "studio diagnostics mirror primary social phase");

    for (size_t i = 0; i < 4u; ++i) {
        const auto& sample = controller.socialSample(i);
        check(sample.valid && sample.active,
              "social participant sample valid and active");
        check(sample.phase == CharacterSocialPhase::Conversing ||
                  sample.phase == CharacterSocialPhase::Listening ||
                  sample.phase == CharacterSocialPhase::Speaking,
              "social participant starts in conversation");
        check(finiteVec3(sample.rootPosition) &&
                  finiteVec3(sample.gazeTargetWorld),
              "social participant sample positions finite");
        const auto& profile = controller.socialProfile(i);
        check(profile.social.valid() &&
                  profile.social.variationSeed ==
                      static_cast<uint32_t>(11u * (i + 1u)),
              "social participant profile variation preserved");
    }
    check(controller.socialCharacter(0u).initialized() &&
              controller.socialCharacter(1u).initialized() &&
              controller.socialCharacter(2u).initialized() &&
              controller.socialCharacter(3u).initialized(),
          "all social character instances initialized");

    // Advance live runtime.
    float time = 0.0f;
    for (int i = 0; i < 3; ++i) {
        time += 1.0f / 60.0f;
        controller.update(time);
    }
    check(controller.socialRuntime().simulationTime() > 0.03,
          "studio update advances social fixed-step runtime");
    check(controller.socialRuntime().activeSpeakerId() != 0u &&
              controller.socialRuntime().conversationActive(),
          "studio social conversation has an active speaker");
    check(controller.bodies().size() == 4u &&
              controller.characterSdfWords().size() < kCharacterSdfMaxWords,
          "studio keeps four character bodies after live update");
    check(controller.diagnostics().socialActiveGazeCount >= 2u,
          "studio diagnostics count active social gaze targets");

    // Authoring controls.
    check(controller.triggerSocialGesture(
              0u, CharacterSocialGesture::GreetingWave),
          "studio triggers social gesture");
    check(controller.socialSample(0u).gesture ==
              CharacterSocialGesture::GreetingWave ||
              controller.socialState(0u).gesture ==
                  CharacterSocialGesture::GreetingWave,
          "triggered gesture stored in social state");
    check(controller.setSocialParticipantExpression(
              1u, CharacterSocialExpression::Happy),
          "studio sets social expression");
    check(controller.socialSample(1u).expression ==
              CharacterSocialExpression::Happy,
          "social expression applied to participant");
    check(controller.setSocialParticipantAttention(
              0u, CharacterSocialAttentionTarget::Object, 1u),
          "studio sets social attention target");
    check(controller.socialSample(0u).attention ==
              CharacterSocialAttentionTarget::Object,
          "social attention target applied");
    check(controller.triggerSocialGreeting(
              0u, controller.socialRuntime().participantId(1u),
              CharacterSocialGreetingStyle::Handshake),
          "studio triggers social greeting");
    check(controller.socialState(0u).phase ==
              CharacterSocialPhase::Greeting,
          "social greeting enters Greeting phase");
    check(controller.startSocialConversation(
              controller.socialRuntime().participantId(2u)),
          "studio starts conversation with selected speaker");
    check(controller.socialRuntime().activeSpeakerId() ==
              controller.socialRuntime().participantId(2u),
          "started conversation selects requested speaker");
    check(controller.stopSocialConversation() &&
              !controller.socialRuntime().conversationActive(),
          "studio stops social conversation");
    check(controller.seekSocial(1.0) &&
              std::abs(controller.socialRuntime().simulationTime() - 1.0) <
                  0.02,
          "studio seeks social runtime deterministically");
    check(controller.resetSocial() &&
              controller.socialRuntime().simulationTime() < 0.02,
          "studio resets social runtime");

    // Debug overlay.
    CharacterSocialInteractionConfig cfg = controller.socialConfig();
    cfg.debugGaze = true;
    cfg.debugRelationships = true;
    cfg.debugPersonalSpace = true;
    cfg.debugConstraints = true;
    controller.setSocialConfig(cfg);
    CharacterSocialDebugOverlay overlay;
    check(controller.buildSocialDebugOverlay(overlay),
          "studio builds social debug overlay");
    check(overlay.primitives.size() >= 8u,
          "social debug overlay contains gaze, relationship and space primitives");
    bool hasLine = false, hasCircle = false, hasPoint = false;
    for (const auto& prim : overlay.primitives) {
        if (prim.kind == CharacterSocialDebugPrimitive::Kind::Line)
            hasLine = true;
        if (prim.kind == CharacterSocialDebugPrimitive::Kind::Circle)
            hasCircle = true;
        if (prim.kind == CharacterSocialDebugPrimitive::Kind::Point)
            hasPoint = true;
    }
    check(hasLine && hasCircle && hasPoint,
          "social debug overlay includes lines, circles and points");

    // Animation channels for additional participants and baked playback.
    std::unordered_map<std::string, AnimationValue> values;
    values["Character.Social.Enabled"] = AnimationValue::fromBool(false);
    values["Character.Social.Paused"] = AnimationValue::fromBool(false);
    values["Character.Social.Phase"] =
        AnimationValue::fromInt(static_cast<int>(
            CharacterSocialPhase::Listening));
    values["Character.Social.Participant.1.Active"] =
        AnimationValue::fromBool(false);
    values["Character.Social.Participant.1.Root.Position"] =
        AnimationValue::fromVec3(glm::vec3(2.0f, 0.0f, 3.0f));
    values["Character.Social.Participant.1.Root.Rotation"] =
        AnimationValue::fromQuat(glm::angleAxis(
            glm::radians(45.0f), glm::vec3(0.0f, 1.0f, 0.0f)));
    const std::string shoulderChannel =
        "Character.Social.Participant.1." +
        CharacterPropertyChannels::compactBoneName(
            CharacterBoneId::LeftShoulder) +
        ".Rotation";
    const glm::quat shoulderRot = glm::angleAxis(
        glm::radians(20.0f), glm::vec3(0.0f, 0.0f, 1.0f));
    values[shoulderChannel] = AnimationValue::fromQuat(shoulderRot);
    values["Character.Social.Participant.1.Face.Action.smile-left"] =
        AnimationValue::fromFloat(0.75f);
    values["Character.Social.Participant.1.Face.Action.cheek-raise-left"] =
        AnimationValue::fromFloat(0.40f);
    values["Character.Social.Participant.1.Face.Gaze.Yaw"] =
        AnimationValue::fromFloat(12.0f);
    values["Character.Social.Participant.1.Face.Gaze.Pitch"] =
        AnimationValue::fromFloat(-4.0f);
    values["Character.Social.Participant.1.Face.LeftEye.Blink"] =
        AnimationValue::fromFloat(0.25f);
    values["Character.Social.Participant.1.Face.RightEye.Blink"] =
        AnimationValue::fromFloat(0.10f);
    values["Character.Social.Participant.1.Face.Jaw.Open"] =
        AnimationValue::fromFloat(0.30f);
    values["Character.Social.Participant.1.Phase"] =
        AnimationValue::fromInt(static_cast<int>(
            CharacterSocialPhase::Speaking));
    controller.applyAnimationValues(values);
    check(!controller.socialEnabled(),
          "Character.Social.Enabled false disables live social runtime");
    check(!controller.socialCharacterActive(1u),
          "participant Active track toggles additional character visibility");
    const SkeletonPose& p1Pose = controller.socialCharacter(1u).pose();
    check(glm::length(p1Pose.rootPosition - glm::vec3(2.0f, 0.0f, 3.0f)) <
              1.0e-4f,
          "participant Root.Position track applied to additional character");
    check(std::abs(glm::angle(p1Pose.rootRotation) - glm::radians(45.0f)) <
              0.02f,
          "participant Root.Rotation track applied to additional character");
    check(glm::dot(p1Pose.localRotations[static_cast<size_t>(
                       CharacterBoneId::LeftShoulder)],
                   shoulderRot) > 0.999f,
          "participant bone rotation track applied to additional character");
    const CharacterAnatomyProfile& p1Profile = controller.socialProfile(1u);
    check(p1Profile.face.facialAction(FacialAction::SmileLeft) > 0.7f &&
              p1Profile.face.facialAction(FacialAction::CheekRaiseLeft) >
                  0.35f,
          "participant facial action tracks applied to additional character");
    check(std::abs(p1Profile.face.gazeYawDeg - 12.0f) < 0.1f &&
              std::abs(p1Profile.face.gazePitchDeg + 4.0f) < 0.1f,
          "participant gaze tracks applied to additional character");
    check(p1Profile.face.facialAction(FacialAction::BlinkLeft) > 0.2f &&
              p1Profile.face.facialAction(FacialAction::BlinkRight) > 0.05f &&
              p1Profile.face.facialAction(FacialAction::JawOpen) > 0.25f,
          "participant blink and jaw tracks applied to additional character");
    // Update rebuilds bodies: participant 1 inactive -> 3 bodies.
    time += 1.0f / 60.0f;
    controller.update(time);
    check(controller.bodies().size() == 3u,
          "inactive additional participant is omitted from packed bodies");
    // Re-enable participant 1 and check bodies return to four.
    values.clear();
    values["Character.Social.Participant.1.Active"] =
        AnimationValue::fromBool(true);
    controller.applyAnimationValues(values);
    time += 1.0f / 60.0f;
    controller.update(time);
    check(controller.bodies().size() == 4u,
          "re-enabled additional participant returns to packed bodies");
    // Baked playback does not advance social runtime.
    const double frozenTime = controller.socialRuntime().simulationTime();
    time += 0.1f;
    controller.update(time);
    check(std::abs(controller.socialRuntime().simulationTime() - frozenTime) <
              1.0e-9,
          "disabled social runtime does not advance during baked playback");
    // Current property values expose social metadata and participant channels.
    AnimationValue out;
    check(controller.currentPropertyValue("Character.Social.Enabled", out) &&
              !out.boolValue(),
          "currentPropertyValue reports social enabled state");
    check(controller.currentPropertyValue("Character.Social.Phase", out) &&
              out.intValue() ==
                  static_cast<int>(CharacterSocialPhase::Listening),
          "currentPropertyValue reports primary social metadata track");
    check(controller.currentPropertyValue(
              "Character.Social.Participant.1.Phase", out) &&
              out.intValue() ==
                  static_cast<int>(CharacterSocialPhase::Speaking),
          "currentPropertyValue reports participant social metadata track");
    check(controller.currentPropertyValue(
              "Character.Social.Participant.1.Root.Position", out) &&
              glm::length(out.vec3() - glm::vec3(2.0f, 0.0f, 3.0f)) <
                  1.0e-4f,
          "currentPropertyValue reports participant root position");
    check(controller.currentPropertyValue(
              "Character.Social.Participant.1.Active", out) &&
              out.boolValue(),
          "currentPropertyValue reports participant active state");
    // Re-enable live social runtime and pause/resume.
    values.clear();
    values["Character.Social.Enabled"] = AnimationValue::fromBool(true);
    values["Character.Social.Paused"] = AnimationValue::fromBool(true);
    controller.applyAnimationValues(values);
    check(controller.socialEnabled() && controller.socialPaused(),
          "social runtime can be re-enabled and paused through tracks");
    const double pausedTime = controller.socialRuntime().simulationTime();
    time += 0.1f;
    controller.update(time);
    check(std::abs(controller.socialRuntime().simulationTime() - pausedTime) <
              1.0e-9,
          "paused social runtime does not advance");
    controller.setSocialPaused(false);

    // Spawn and remove participants.
    CharacterSocialParticipantConfig extra;
    extra.name = "Extra";
    extra.role = CharacterSocialRole::GroupMember;
    extra.initialPosition = glm::vec3(1.2f, 0.0f, 0.0f);
    extra.initialYawDeg = 90.0f;
    extra.profile.variationSeed = 77u;
    extra.initialPhase = CharacterSocialPhase::Conversing;
    extra.initialIntent = CharacterSocialIntent::Converse;
    extra.autoEngage = true;
    check(controller.addSocialParticipant(extra),
          "studio spawns an additional social participant");
    check(controller.socialParticipantCount() == 5u &&
              controller.socialRuntime().participantCount() == 5u,
          "spawned participant is registered in controller and runtime");
    check(controller.removeLastSocialParticipant() &&
              controller.socialParticipantCount() == 4u,
          "studio removes last social participant");

    // Validation project metadata accessible from Studio test.
    using Project = HumanSocialInteractionValidationProject;
    check(Project::sequenceKeys().size() == 48u &&
              Project::isAutotestMode("human_social_interaction_validation"),
          "social validation project metadata available");

    std::cout << "human_social_studio_test: " << gChecks << " checks, "
              << gFailures << " failures\n";
    return gFailures == 0 ? 0 : 1;
}
