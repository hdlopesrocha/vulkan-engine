#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/geometry/character/CharacterSdfModel.hpp"
#include "src/core/animation/AnimationValue.hpp"
#include "src/core/character/AnatomicalLandmark.hpp"
#include "src/core/character/CharacterAnatomyProfile.hpp"
#include "src/core/character/ShoulderGirdleMotion.hpp"
#include "src/core/character/UpperLimbMotion.hpp"
#include "src/core/character/LowerLimbMotion.hpp"
#include "src/core/character/CharacterDefinition.hpp"
#include "src/core/character/CharacterRegion.hpp"
#include "src/core/character/CharacterValidationCamera.hpp"
#include "src/core/character/FasciaDefinition.hpp"
#include "src/core/character/FasciaCatalogue.hpp"
#include "src/core/character/HandGesture.hpp"
#include "src/core/character/MuscleActivationState.hpp"
#include "src/core/character/MuscleDefinition.hpp"
#include "src/core/character/MuscleCatalogue.hpp"
#include "src/core/character/PosePreset.hpp"
#include "src/core/character/TendonDefinition.hpp"
#include "src/core/character/TendonCatalogue.hpp"
#include "src/geometry/character/CharacterGeometryLibrary.hpp"
#include "src/geometry/character/CharacterIntersectionReport.hpp"
#include "src/render/passes/octree/DynamicSdfRecord.hpp"
#include "src/world/characters/CharacterDiagnostics.hpp"
#include "src/world/characters/CharacterGroundSurface.hpp"
#include "src/world/characters/CharacterInstance.hpp"
#include "src/world/characters/CharacterInteractionEnvironment.hpp"
#include "src/world/characters/CharacterInteractionIntent.hpp"
#include "src/world/characters/CharacterInteractionRuntime.hpp"
#include "src/world/characters/CharacterInteractionSample.hpp"
#include "src/world/characters/CharacterLocomotionIntent.hpp"
#include "src/world/characters/CharacterLocomotionSample.hpp"
#include "src/world/characters/CharacterSocialAction.hpp"
#include "src/world/characters/CharacterSocialDebugOverlay.hpp"
#include "src/world/characters/CharacterSocialEvent.hpp"
#include "src/world/characters/CharacterSocialExpression.hpp"
#include "src/world/characters/CharacterSocialGesture.hpp"
#include "src/core/character/CharacterSocialGreetingStyle.hpp"
#include "src/world/characters/CharacterSocialInteractionConfig.hpp"
#include "src/world/characters/CharacterSocialParticipantConfig.hpp"
#include "src/world/characters/CharacterSocialRuntime.hpp"
#include "src/world/characters/CharacterSocialSpeechCue.hpp"
#include "src/core/voice/CharacterVoiceProfile.hpp"
#include "src/core/voice/DialogueLine.hpp"
#include "src/core/voice/SpeechAudioBackend.hpp"
#include "src/core/voice/SpeechClipEvent.hpp"
#include "src/core/voice/SpeechRecognitionResult.hpp"
#include "src/core/voice/SpeechMicrophoneCapture.hpp"
#include "src/core/voice/SpeechRecognitionService.hpp"
#include "src/core/voice/VocalizationType.hpp"
#include "src/core/voice/VoiceExpression.hpp"
#include "src/world/characters/CharacterSpeechRuntime.hpp"
#include "src/world/characters/CharacterSpeechSample.hpp"
#include "src/world/characters/CharacterSpeechState.hpp"
#include "src/world/characters/CharacterSpeechUtterance.hpp"

class SceneDocument;

// Application-side owner of the Human Character Studio runtime for the active
// scene: shared geometry library, character instance/skeleton pose, detailed
// multilayer anatomy deformer, compact dynamic SDF body snapshot, anatomy
// editor profile, validation camera data and animation property application.
// The controller never rebuilds an octree per frame; it publishes analytic
// SDF primitives through the existing octree raymarch dynamic-body path.
class HumanCharacterStudioController {
public:
    HumanCharacterStudioController();
    ~HumanCharacterStudioController();

    bool configure(const SceneDocument* document);
    void clear();
    bool configured() const { return configured_; }
    const SceneDocument* configuredDocument() const { return document_; }

    const CharacterInstance& character() const { return character_; }
    CharacterInstance& character() { return character_; }
    const CharacterGeometryLibrary& geometryLibrary() const {
        return library_;
    }
    const CharacterDefinition& definition() const {
        return character_.definition();
    }
    const CharacterAnatomyProfile& anatomyProfile() const {
        return character_.anatomyProfile();
    }
    // Mutable working copy edited by the widget; call commitAnatomyEdit() to
    // validate/apply and trigger incremental dirty-region rebuilds.
    CharacterAnatomyProfile& editProfile() { return editProfile_; }
    const CharacterAnatomyProfile& editProfile() const { return editProfile_; }
    bool commitAnatomyEdit(uint64_t dirtyRegionMask =
                               kAllCharacterRegionsMask);
    // Sidecar-only commit for purely material/skin-appearance edits: validates
    // the working profile, updates the character profile without marking
    // geometry dirty, rewrites the existing version-3 skin sidecar in place
    // (preserving geometry words, nail frames and the 192 B body record) and
    // returns true when the next renderer update sees the new parameters.
    // Falls back to commitAnatomyEdit() if no published sidecar exists.
    bool commitSkinMaterialEdit(uint64_t dirtyRegionMask =
                                    kAllCharacterRegionsMask);
    // Incremental hair-only commit: validates the prototype hair profile,
    // regenerates the compact strand block from the current posed deformer
    // primitives (no geometry model/deformer/skin-sidecar rebuild) and
    // rewrites the appended hair block in place. Falls back to a body rebuild
    // only when another character word block follows the primary hair block
    // (or no hair block exists yet). Scalp cap shape controls still require
    // commitAnatomyEdit().
    bool commitHairMaterialEdit();
    // Applies a centralized skeletal morphology preset (Male/Female/Custom),
    // rebuilds the authoritative skeleton/landmarks/geometry and persists the
    // resulting profile through the normal edit pipeline.
    bool applySkeletalProfilePreset(SkeletalProfilePreset preset);
    // Optional single-bone inspection filter (index into the skeleton or -1
    // for all bones), applied on top of the active visualization mode.
    void setInspectedBone(int boneIndexOrMinusOne);
    int inspectedBone() const { return inspectedBone_; }
    // Lightweight commit for persistent movement-only edits: validates and
    // updates the character profile without rebuilding anatomy geometry.
    bool commitMovementEdit();
    void resetEditProfile();
    void commitPoseEdit();
    bool setJointConstraint(CharacterBoneId bone,
                            const JointConstraint& joint);

    const std::vector<DynamicSdfBodyGpu>& bodies() const { return bodies_; }
    // Body SDF model of the currently published visible anatomy layers, used
    // by garment deformation clearance correction against the real character.
    const CharacterSdfModel& characterFieldModel() const {
        return characterFieldModel_;
    }
    const std::vector<glm::vec4>& characterSdfWords() const {
        return characterWords_;
    }
    const CharacterDiagnostics& diagnostics() const { return diagnostics_; }

    // Unified deterministic fixed-step locomotion + human-environment
    // interaction runtime (opt-in movement source driven by the locomotion
    // and interaction intent controls).
    CharacterInteractionRuntime& interactionRuntime() {
        return interactionRuntime_;
    }
    const CharacterInteractionRuntime& interactionRuntime() const {
        return interactionRuntime_;
    }
    const CharacterLocomotionIntent& locomotionIntent() const {
        return locomotionIntent_;
    }
    void setLocomotionIntent(const CharacterLocomotionIntent& intent);
    const CharacterInteractionIntent& interactionIntent() const {
        return interactionIntent_;
    }
    void setInteractionIntent(const CharacterInteractionIntent& intent);
    const CharacterInteractionEnvironment& interactionEnvironment() const {
        return interactionEnvironment_;
    }
    const CharacterInteractionSample& interactionSample() const {
        return interactionSample_;
    }
    const CharacterLocomotionState& locomotionState() const {
        return interactionRuntime_.locomotionController().state();
    }
    const CharacterGroundSurface& locomotionGround() const {
        return locomotionGround_;
    }
    void setLocomotionGround(const CharacterGroundSurface& ground);
    bool setLocomotionEnabled(bool enabled);
    bool locomotionEnabled() const { return locomotionEnabled_; }
    bool resetLocomotion();
    void setLocomotionPaused(bool paused);
    bool locomotionPaused() const {
        return interactionRuntime_.paused();
    }
    bool seekLocomotion(double animationTimeSeconds);
    void applyLocomotionBalanceImpulse(const glm::vec2& impulse);
    void clearLocomotionBalancePerturbation();
    const CharacterLocomotionSample& locomotionSample() const {
        return locomotionSample_;
    }

    // Multi-character social interaction runtime and authoring controls.
    CharacterSocialRuntime& socialRuntime() { return socialRuntime_; }
    const CharacterSocialRuntime& socialRuntime() const {
        return socialRuntime_;
    }
    bool socialConfigured() const { return socialRuntime_.configured(); }
    bool socialEnabled() const { return socialEnabled_; }
    bool setSocialEnabled(bool enabled);
    bool socialPaused() const { return socialRuntime_.paused(); }
    void setSocialPaused(bool paused);
    bool resetSocial();
    bool seekSocial(double animationTimeSeconds);
    uint32_t socialParticipantCount() const {
        return 1u + static_cast<uint32_t>(socialCharacters_.size());
    }
    const CharacterInstance& socialCharacter(size_t index) const;
    CharacterInstance& socialCharacter(size_t index);
    const CharacterAnatomyProfile& socialProfile(size_t index) const;
    const CharacterSocialSample& socialSample(size_t index) const;
    const CharacterSocialParticipantState& socialState(size_t index) const;
    const CharacterSocialInteractionConfig& socialConfig() const {
        return socialConfig_;
    }
    void setSocialConfig(const CharacterSocialInteractionConfig& config);
    bool setSocialParticipantProfile(size_t index,
                                     const CharacterSocialProfile& profile);
    bool triggerSocialAction(size_t participantIndex,
                             CharacterSocialAction action,
                             uint32_t targetId = 0u,
                             uint32_t objectId = 0u);
    bool triggerSocialGesture(size_t participantIndex,
                              CharacterSocialGesture gesture);
    bool triggerSocialGreeting(size_t participantIndex, uint32_t targetId,
                               CharacterSocialGreetingStyle style);
    bool setSocialParticipantAttention(
        size_t participantIndex, CharacterSocialAttentionTarget target,
        uint32_t targetId = 0u);
    bool setSocialParticipantExpression(
        size_t participantIndex, CharacterSocialExpression expression);
    bool setSocialConversationEnabled(bool enabled);
    bool startSocialConversation(uint32_t speakerId = 0u);
    bool stopSocialConversation();
    bool buildSocialDebugOverlay(CharacterSocialDebugOverlay& out) const;
    bool socialCharacterActive(size_t index) const;
    void setSocialCharacterActive(size_t index, bool active);
    bool addSocialParticipant(const CharacterSocialParticipantConfig& config);
    bool removeLastSocialParticipant();

    // Voice, speech, lip-synchronization and conversation runtime.
    CharacterSpeechRuntime& speechRuntime() { return speechRuntime_; }
    const CharacterSpeechRuntime& speechRuntime() const {
        return speechRuntime_;
    }
    SpeechRecognitionService& speechRecognition() {
        return speechRecognition_;
    }
    const SpeechRecognitionService& speechRecognition() const {
        return speechRecognition_;
    }
    bool speechConfigured() const { return speechRuntime_.configured(); }
    bool speechEnabled() const { return speechEnabled_; }
    bool setSpeechEnabled(bool enabled);
    bool speechPaused() const { return speechRuntime_.paused(); }
    void setSpeechPaused(bool paused);
    bool resetSpeech();
    bool seekSpeech(double animationTimeSeconds);
    void setSpeechAudioBackend(SpeechAudioBackend* backend);
    SpeechAudioBackend* speechAudioBackend() const {
        return speechAudioBackend_;
    }
    void setSpeechCacheDirectory(const std::string& directory);
    const std::string& speechCacheDirectory() const {
        return speechCacheDirectory_;
    }
    void setSpeechProvider(const std::string& name);
    std::string speechProvider() const;
    std::vector<std::string> speechProviderNames() const;
    void setSpeechListener(const glm::vec3& position, const glm::vec3& forward,
                           const glm::vec3& up);
    uint32_t speechParticipantCount() const {
        return speechRuntime_.configured()
            ? speechRuntime_.participantCount() : 0u;
    }
    const CharacterVoiceProfile& speechVoiceProfile(size_t index) const;
    bool setSpeechVoiceProfile(size_t index,
                               const CharacterVoiceProfile& profile);
    const CharacterSpeechSample& speechSample(size_t index) const;
    const CharacterSpeechState& speechState(size_t index) const;
    const CharacterSpeechUtterance* speechUtterance(uint64_t id) const;
    const std::vector<CharacterSpeechUtterance>& speechUtterances() const {
        return speechRuntime_.utterances();
    }
    uint64_t submitSpeech(size_t participantIndex, const std::string& text,
                          VoiceExpression expression =
                              VoiceExpression::Neutral,
                          float rateScale = 1.0f, float pitchScale = 1.0f,
                          float volume = 1.0f, double startTime = -1.0,
                          bool interrupt = false,
                          const std::vector<SpeechClipEvent>& events = {});
    bool submitDialogueLine(const DialogueLine& line);
    bool submitDialogueText(size_t participantIndex, const std::string& text,
                            VoiceExpression expression =
                                VoiceExpression::Neutral);
    bool submitRecognitionResult(const SpeechRecognitionResult& result);
    bool waitForSpeechSynthesis(uint64_t utteranceId,
                                std::string* error = nullptr);
    bool synthesizePendingSpeech(std::string* error = nullptr);
    bool interruptSpeech(size_t participantIndex, bool resumeAfter = false);
    bool pauseSpeech(size_t participantIndex);
    bool resumeSpeech(size_t participantIndex);
    bool stopSpeech(size_t participantIndex);
    bool setSpeechExpression(size_t participantIndex,
                             VoiceExpression expression);
    bool triggerVocalization(size_t participantIndex, VocalizationType type);
    bool triggerSpeechEvent(size_t participantIndex,
                            const SpeechClipEvent& event);
    void setSpeechConversationEnabled(bool enabled);
    bool speechConversationEnabled() const {
        return speechRuntime_.conversationEnabled();
    }
    void setSpeechAllowOverlap(bool allow);
    void setSpeechBackchannelEnabled(bool enabled);
    void setSpeechTurnDuration(double seconds);
    bool startSpeechConversation(uint32_t speakerId = 0u);
    bool stopSpeechConversation();
    void setMicrophoneEnabled(bool enabled);
    bool microphoneEnabled() const {
        return speechRecognition_.microphoneEnabled();
    }
    void setSpeechMicrophoneCapture(SpeechMicrophoneCapture* capture) {
        speechMicrophoneCapture_ = capture;
    }
    bool speechMicrophoneCaptureAvailable() const {
        return speechMicrophoneCapture_ &&
               speechMicrophoneCapture_->available();
    }
    bool speechMicrophoneCapturing() const {
        return speechMicrophoneCapture_ &&
               speechMicrophoneCapture_->capturing();
    }
    void pollSpeechCapture();
    bool startSpeechListening(const std::string& language = "en",
                              std::string* error = nullptr);
    void stopSpeechListening();
    bool feedSpeechRecognitionAudio(const float* pcm, size_t sampleCount,
                                    int sampleRate,
                                    std::string* error = nullptr);
    bool pollSpeechRecognition(SpeechRecognitionResult& out);
    void setSpeechRecognitionProvider(const std::string& name);
    std::string speechRecognitionProvider() const;
    std::vector<std::string> speechRecognitionProviderNames() const;

    // Applies Character.* timeline values (stable semantic property ids).
    void applyAnimationValues(
        const std::unordered_map<std::string, AnimationValue>& values);
    // Rebuilds the compact dynamic-body snapshot when pose/visibility changed.
    void update(float sceneTimeSeconds);

    bool setRegionVisible(CharacterRegion region, bool visible);
    bool isRegionVisible(CharacterRegion region) const;
    bool setVisualizationMode(CharacterVisualizationMode mode);
    bool setVisualizationLayers(CharacterVisualizationMode mode,
                                uint64_t additionalLayerMask);
    // Capture-only layer union used by headless validation evidence (normally
    // zero; not serialized and not exposed in the Studio UI).
    void setCaptureExtraLayerMask(uint64_t mask);
    uint64_t captureExtraLayerMask() const {
        return captureExtraLayerMask_;
    }
    // Capture-only isolation of one vertebral bone group (index of a
    // CharacterBoneId in the vertebral column); -1 disables isolation.
    void setIsolatedVertebraBone(int boneValue) {
        isolatedVertebraBone_ = boneValue;
        bodiesDirty_ = true;
        refreshAfterEdit();
    }
    int isolatedVertebraBone() const { return isolatedVertebraBone_; }
    // Capture-only thoracic cage isolation (bone index, rib level 1..12 and/or
    // side +1 left / -1 right). -1/0 disable the respective filter.
    void setIsolatedThoraxBone(int boneValue) {
        isolatedThoraxBone_ = boneValue;
        bodiesDirty_ = true;
        refreshAfterEdit();
    }
    int isolatedThoraxBone() const { return isolatedThoraxBone_; }
    void setIsolatedThoraxRibLevel(int level) {
        isolatedThoraxRibLevel_ = level;
        bodiesDirty_ = true;
        refreshAfterEdit();
    }
    int isolatedThoraxRibLevel() const { return isolatedThoraxRibLevel_; }
    void setIsolatedThoraxSide(int side) {
        isolatedThoraxSide_ = side;
        bodiesDirty_ = true;
        refreshAfterEdit();
    }
    int isolatedThoraxSide() const { return isolatedThoraxSide_; }
    // Capture-only pelvic-girdle isolation (exact bone, region 1=ilium,
    // 2=ischium, 3=pubis, 4=symphysis, and/or side +1 left / -1 right).
    void setIsolatedPelvisBone(int boneValue) {
        isolatedPelvisBone_ = boneValue;
        bodiesDirty_ = true;
        refreshAfterEdit();
    }
    int isolatedPelvisBone() const { return isolatedPelvisBone_; }
    void setIsolatedPelvisRegion(int region) {
        isolatedPelvisRegion_ = region;
        bodiesDirty_ = true;
        refreshAfterEdit();
    }
    int isolatedPelvisRegion() const { return isolatedPelvisRegion_; }
    void setIsolatedPelvisSide(int side) {
        isolatedPelvisSide_ = side;
        bodiesDirty_ = true;
        refreshAfterEdit();
    }
    int isolatedPelvisSide() const { return isolatedPelvisSide_; }
    // Capture-only shoulder-girdle isolation (exact bone, region 1=clavicle,
    // 2=scapula, 3=acromion, 4=coracoid, 5=glenoid, 6=scapular spine, and/or
    // side +1 left / -1 right).
    void setIsolatedShoulderBone(int boneValue) {
        isolatedShoulderBone_ = boneValue;
        bodiesDirty_ = true;
        refreshAfterEdit();
    }
    int isolatedShoulderBone() const { return isolatedShoulderBone_; }
    void setIsolatedShoulderRegion(int region) {
        isolatedShoulderRegion_ = region;
        bodiesDirty_ = true;
        refreshAfterEdit();
    }
    int isolatedShoulderRegion() const { return isolatedShoulderRegion_; }
    void setIsolatedShoulderSide(int side) {
        isolatedShoulderSide_ = side;
        bodiesDirty_ = true;
        refreshAfterEdit();
    }
    int isolatedShoulderSide() const { return isolatedShoulderSide_; }
    // Capture-only craniofacial isolation (exact skull bone, region 1=vault,
    // 2=viscerocranium, 3=mandible, 4=hyoid, 5=ossicles, 6=basicranium, and/or
    // side +1 left / -1 right for paired structures).
    void setIsolatedSkullBone(int boneValue) {
        isolatedSkullBone_ = boneValue;
        bodiesDirty_ = true;
        refreshAfterEdit();
    }
    int isolatedSkullBone() const { return isolatedSkullBone_; }
    void setIsolatedSkullRegion(int region) {
        isolatedSkullRegion_ = region;
        bodiesDirty_ = true;
        refreshAfterEdit();
    }
    int isolatedSkullRegion() const { return isolatedSkullRegion_; }
    void setIsolatedSkullSide(int side) {
        isolatedSkullSide_ = side;
        bodiesDirty_ = true;
        refreshAfterEdit();
    }
    int isolatedSkullSide() const { return isolatedSkullSide_; }
    void setShoulderCrossSection(bool enabled) {
        shoulderCrossSection_ = enabled;
        bodiesDirty_ = true;
        refreshAfterEdit();
    }
    bool shoulderCrossSection() const { return shoulderCrossSection_; }
    bool resetBiomechanicsControls();
    bool clearMuscleActivationOverrides();
    void analyzeSelfIntersections();
    const CharacterIntersectionReport& intersectionReport() const {
        return intersectionReport_;
    }
    float effectiveMuscleActivation(const std::string& muscleId) const;
    float effectiveMuscleActivationByAlias(const std::string& alias) const;
    uint32_t lastPoseCorrectionCount() const {
        return lastPoseCorrectionCount_;
    }
    CharacterVisualizationMode visualizationMode() const {
        return character_.anatomyProfile().visualizationMode;
    }
    bool setLayerVisible(AnatomicalLayer layer, bool visible);
    bool isLayerVisible(AnatomicalLayer layer) const;
    bool setBodyType(BodyTypePreset preset);
    bool applyPosePreset(PosePreset preset);

    // Direct editor actions (also used by widget buttons and tests).
    bool setExpression(FacialExpression expression, float weight);
    bool setFacialAction(FacialAction action, float weight);
    bool resetFacialExpressions();
    bool setHandGesture(bool left, HandGesture gesture);
    void setMuscleActivationByAlias(const std::string& alias, float value);
    float muscleActivationByAlias(const std::string& alias) const;
    void setMuscleActivation(const std::string& muscleId, float value);
    float muscleActivation(const std::string& muscleId) const;

    // Validation cameras, landmarks and joint axes.
    const std::vector<CharacterValidationCamera>& validationCameras() const {
        return cameras_;
    }
    int validationCameraIndex() const { return validationCameraIndex_; }
    bool setValidationCamera(const std::string& key);
    const std::vector<AnatomicalLandmark>& landmarks() const {
        return landmarks_;
    }
    glm::vec3 landmarkWorldPosition(const char* key) const;
    glm::vec3 boneWorldPosition(CharacterBoneId bone) const;
    glm::quat boneWorldRotation(CharacterBoneId bone) const;
    std::array<glm::vec3, 3> boneWorldAxes(CharacterBoneId bone) const;

    const std::vector<MuscleDefinition>& muscleCatalogue() const {
        return muscles_;
    }
    const std::vector<TendonDefinition>& tendonCatalogue() const {
        return tendons_;
    }
    const std::vector<FasciaDefinition>& fasciaCatalogue() const {
        return fascia_;
    }
    const MuscleActivationState& activationState() const { return activation_; }

    bool currentPropertyValue(const std::string& id,
                              AnimationValue& out) const;

    float jawOpen() const { return jawOpen_; }
    float leftEyeBlink() const { return leftEyeBlink_; }
    float rightEyeBlink() const { return rightEyeBlink_; }
    float breathing() const;

private:
    void rebuildBodies();
    void updateDiagnostics();
    void refreshAfterEdit();
    void configureSocial(const SceneDocument* document);
    void configureSpeech(const SceneDocument* document);
    void applySocialRuntimeToCharacters();
    void applySpeechToCharacters();
    void updateSpeechPositions();
    void refreshSocialPose();
    void applySocialParticipantValues(uint32_t participantIndex,
                                      const std::string& suffix,
                                      const AnimationValue& value,
                                      bool& poseChanged,
                                      bool& profileChanged,
                                      uint64_t& dirtyMask);
    bool initializeLocomotion();
    void applyLocomotionSampleToPose();
    void applyLocomotionActivation(
        const CharacterLocomotionSample& sample);
    float breathingArgument() const;
    float debugWorldScale() const;

    CharacterGeometryLibrary library_;
    CharacterInstance character_;
    CharacterAnatomyProfile editProfile_;
    uint64_t captureExtraLayerMask_ = 0u;
    int isolatedVertebraBone_ = -1;
    int isolatedThoraxBone_ = -1;
    int isolatedThoraxRibLevel_ = 0;
    int isolatedThoraxSide_ = 0;
    int isolatedPelvisBone_ = -1;
    int isolatedPelvisRegion_ = 0;
    int isolatedPelvisSide_ = 0;
    int isolatedShoulderBone_ = -1;
    int isolatedShoulderRegion_ = 0;
    int isolatedShoulderSide_ = 0;
    int isolatedSkullBone_ = -1;
    int isolatedSkullRegion_ = 0;
    int isolatedSkullSide_ = 0;
    bool shoulderCrossSection_ = false;
    ShoulderGirdleMotion shoulderMotion_{};
    bool hasShoulderMotion_ = false;
    int isolatedUpperLimbBone_ = -1;
    int isolatedUpperLimbRegion_ = 0;
    int isolatedUpperLimbSide_ = 0;
    int isolatedUpperLimbDigit_ = -1;
    bool upperLimbElbowCrossSection_ = false;
    bool upperLimbWristCrossSection_ = false;
    bool upperLimbCarpalTunnel_ = false;
    UpperLimbMotion upperLimbMotion_{};
    bool hasUpperLimbMotion_ = false;
    int isolatedLowerLimbBone_ = -1;
    int isolatedLowerLimbRegion_ = 0;
    int isolatedLowerLimbSide_ = 0;
    int isolatedLowerLimbDigit_ = -1;
    bool lowerLimbHipCrossSection_ = false;
    bool lowerLimbKneeCrossSection_ = false;
    bool lowerLimbAnkleCrossSection_ = false;
    bool lowerLimbFootCrossSection_ = false;
    LowerLimbMotion lowerLimbMotion_{};
    bool hasLowerLimbMotion_ = false;
    std::vector<DynamicSdfBodyGpu> bodies_;
    std::vector<glm::vec4> characterWords_;
    CharacterSdfModel characterFieldModel_;
    CharacterDiagnostics diagnostics_;
    const SceneDocument* document_ = nullptr;
    bool configured_ = false;
    bool poseDirty_ = true;
    bool profileDirty_ = false;
    int inspectedBone_ = -1;
    bool activationDirty_ = false;
    bool bodiesDirty_ = true;
    bool breathingDriven_ = false;
    float breathing_ = 0.0f;
    float jawOpen_ = 0.0f;
    float leftEyeBlink_ = 0.0f;
    float rightEyeBlink_ = 0.0f;
    float sceneTimeSeconds_ = 0.0f;
    float lastUpdateTime_ = -1.0e9f;
    uint64_t lastUploadedVersion_ = ~uint64_t{0};
    CharacterIntersectionReport intersectionReport_;
    uint32_t lastPoseCorrectionCount_ = 0;

    CharacterInteractionRuntime interactionRuntime_;
    CharacterInteractionIntent interactionIntent_;
    CharacterInteractionEnvironment interactionEnvironment_;
    CharacterInteractionSample interactionSample_{};
    CharacterLocomotionIntent locomotionIntent_;
    CharacterGroundSurface locomotionGround_;
    CharacterLocomotionSample locomotionSample_{};
    std::unordered_map<uint32_t, CharacterInteractionObjectState>
        interactionObjectOverrides_;
    bool locomotionEnabled_ = false;

    // Multi-character social interaction state.
    std::vector<CharacterInstance> socialCharacters_;
    std::vector<CharacterAnatomyProfile> socialEditProfiles_;
    std::vector<CharacterSocialParticipantConfig> socialParticipantConfigs_;
    std::vector<bool> socialCharacterActive_;
    std::vector<uint64_t> socialFaceHashes_;
    CharacterSocialInteractionConfig socialConfig_;
    CharacterSocialRuntime socialRuntime_;
    std::vector<CharacterSocialSpeechCue> socialSpeechCues_;
    std::vector<CharacterSocialEvent> socialEvents_;
    std::unordered_map<std::string, AnimationValue> socialPlaybackMeta_;
    bool socialEnabled_ = false;

    // Voice/speech runtime state.
    CharacterSpeechRuntime speechRuntime_;
    SpeechRecognitionService speechRecognition_;
    SpeechAudioBackend* speechAudioBackend_ = nullptr;
    SpeechMicrophoneCapture* speechMicrophoneCapture_ = nullptr;
    std::string speechCacheDirectory_;
    std::string speechProvider_ = "builtin";
    std::vector<CharacterVoiceProfile> speechVoiceProfiles_;
    std::vector<DialogueLine> speechSceneDialogue_;
    bool speechEnabled_ = false;
    bool speechSceneConfigured_ = false;

    MuscleActivationState activation_;
    std::unordered_map<std::string, float> activationChannelValues_;
    std::array<std::array<float, kHandGestureCount>, 2> gestureWeights_{};
    std::vector<MuscleDefinition> muscles_;
    std::vector<TendonDefinition> tendons_;
    std::vector<FasciaDefinition> fascia_;
    std::vector<AnatomicalLandmark> landmarks_;
    std::vector<CharacterValidationCamera> cameras_;
    int validationCameraIndex_ = 0;
};
