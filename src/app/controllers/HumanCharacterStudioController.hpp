#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/core/animation/AnimationValue.hpp"
#include "src/core/character/AnatomicalLandmark.hpp"
#include "src/core/character/CharacterAnatomyProfile.hpp"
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
#include "src/render/passes/octree/DynamicSdfRecord.hpp"
#include "src/world/characters/CharacterDiagnostics.hpp"
#include "src/world/characters/CharacterInstance.hpp"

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
    void resetEditProfile();
    void commitPoseEdit();
    bool setJointConstraint(CharacterBoneId bone,
                            const JointConstraint& joint);

    const std::vector<DynamicSdfBodyGpu>& bodies() const { return bodies_; }
    const CharacterDiagnostics& diagnostics() const { return diagnostics_; }

    // Applies Character.* timeline values (stable semantic property ids).
    void applyAnimationValues(
        const std::unordered_map<std::string, AnimationValue>& values);
    // Rebuilds the compact dynamic-body snapshot when pose/visibility changed.
    void update(float sceneTimeSeconds);

    bool setRegionVisible(CharacterRegion region, bool visible);
    bool isRegionVisible(CharacterRegion region) const;
    bool setVisualizationMode(CharacterVisualizationMode mode);
    CharacterVisualizationMode visualizationMode() const {
        return character_.anatomyProfile().visualizationMode;
    }
    bool setLayerVisible(AnatomicalLayer layer, bool visible);
    bool isLayerVisible(AnatomicalLayer layer) const;
    bool setBodyType(BodyTypePreset preset);
    bool applyPosePreset(PosePreset preset);

    // Direct editor actions (also used by widget buttons and tests).
    bool setExpression(FacialExpression expression, float weight);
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
    float breathingArgument() const;
    float debugWorldScale() const;

    CharacterGeometryLibrary library_;
    CharacterInstance character_;
    CharacterAnatomyProfile editProfile_;
    std::vector<DynamicSdfBodyGpu> bodies_;
    CharacterDiagnostics diagnostics_;
    const SceneDocument* document_ = nullptr;
    bool configured_ = false;
    bool poseDirty_ = true;
    bool profileDirty_ = false;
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
