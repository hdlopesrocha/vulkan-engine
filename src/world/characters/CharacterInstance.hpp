#pragma once

#include <array>
#include <string>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/core/character/CharacterAnatomyProfile.hpp"
#include "src/core/character/CharacterDefinition.hpp"
#include "src/core/character/CharacterRegion.hpp"
#include "src/core/character/CharacterSkeleton.hpp"
#include "src/core/character/GeometryTemplateKey.hpp"
#include "src/core/character/MuscleActivationState.hpp"
#include "src/core/character/SkeletonPose.hpp"
#include "src/geometry/character/CharacterAnatomyDeformer.hpp"
#include "src/geometry/character/CharacterGeometryLibrary.hpp"

// One runtime character instance: binds persistent region template keys into
// the shared geometry library (reference-counted), owns its independent pose,
// and evaluates the combined articulated SDF. In addition it owns a
// multilayer CharacterAnatomyDeformer for the detailed anatomy profile
// (skeleton/muscle/tendon/fascia/fat/skin/face/hand/foot layers) with
// incremental per-region rebuilds. No mutable global state and no octree
// rebuilds are required per pose update.
class CharacterInstance {
public:
    CharacterInstance() = default;
    ~CharacterInstance();
    CharacterInstance(const CharacterInstance& other);
    CharacterInstance& operator=(const CharacterInstance& other);
    CharacterInstance(CharacterInstance&& other) noexcept;
    CharacterInstance& operator=(CharacterInstance&& other) noexcept;

    bool initialize(const CharacterDefinition& definition,
                    CharacterGeometryLibrary& library,
                    std::string* error = nullptr);
    void shutdown();
    bool initialized() const { return library_ != nullptr; }

    const CharacterDefinition& definition() const { return definition_; }
    const CharacterSkeleton& skeleton() const { return definition_.skeleton; }
    CharacterGeometryLibrary* library() const { return library_; }

    const SkeletonPose& pose() const { return pose_; }
    SkeletonPose& pose() { return pose_; }
    void resetPose();

    const GeometryTemplateKey& regionTemplate(CharacterRegion region) const;
    bool setRegionTemplate(CharacterRegion region,
                           const GeometryTemplateKey& key);
    bool setRegionVisible(CharacterRegion region, bool visible);
    bool isRegionVisible(CharacterRegion region) const;

    float worldScale() const { return definition_.heightScale; }
    float evaluateSdf(const glm::vec3& worldPoint) const;
    bool evaluateNormal(const glm::vec3& worldPoint, glm::vec3& outNormal) const;
    float conservativeStep(float approximateDistance, float errorBound,
                           float lipschitzBound) const;

    // ── Multilayer anatomy integration ─────────────────────────────────
    const CharacterAnatomyProfile& anatomyProfile() const {
        return definition_.anatomy;
    }
    bool setAnatomyProfile(const CharacterAnatomyProfile& profile,
                           std::string* error = nullptr,
                           uint64_t dirtyRegionMask = kAllCharacterRegionsMask);
    bool setJointConstraint(CharacterBoneId bone, const JointConstraint& joint);
    CharacterAnatomyDeformer& anatomyDeformer() { return anatomyDeformer_; }
    const CharacterAnatomyDeformer& anatomyDeformer() const {
        return anatomyDeformer_;
    }
    bool updateAnatomy(const MuscleActivationState* activation = nullptr,
                       float timeSeconds = 0.0f, float breathing = -1.0f,
                       bool forceAll = false);
    float evaluateAnatomySdf(const glm::vec3& worldPoint,
                             uint32_t layerMask = kAllAnatomicalLayersMask) const;
    float evaluateAnatomyLayerSdf(const glm::vec3& worldPoint,
                                  AnatomicalLayer layer) const;
    bool evaluateAnatomyNormal(const glm::vec3& worldPoint,
                               glm::vec3& outNormal,
                               uint32_t layerMask = kAllAnatomicalLayersMask) const;
    float conservativeAnatomyStep(float approximateDistance, float errorBound,
                                  float lipschitzBound) const;

private:
    void retainTemplates();
    void releaseTemplates();
    bool resolveAndAcquire(size_t regionIndex,
                           const GeometryTemplateKey& key,
                           GeometryTemplateKey& resolved);

    CharacterDefinition definition_;
    SkeletonPose pose_;
    CharacterGeometryLibrary* library_ = nullptr;
    std::array<GeometryTemplateKey, kCharacterRegionCount> boundKeys_;
    std::array<bool, kCharacterRegionCount> acquired_{};
    std::array<bool, kCharacterRegionCount> regionVisible_{};
    CharacterAnatomyDeformer anatomyDeformer_;
};
