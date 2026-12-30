#pragma once

#include <array>
#include <bitset>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/character/CharacterAnatomyProfile.hpp"
#include "src/core/character/CharacterRegion.hpp"
#include "src/core/character/CharacterSkeleton.hpp"
#include "src/core/character/MuscleActivationState.hpp"
#include "src/core/character/MuscleDefinition.hpp"
#include "src/core/character/TendonDefinition.hpp"
#include "src/core/character/FasciaDefinition.hpp"
#include "src/core/character/SkeletonPose.hpp"
#include "src/geometry/character/CharacterAnatomyDeformerDiagnostics.hpp"
#include "src/geometry/character/CharacterPrimitive.hpp"
#include "src/geometry/character/CharacterSdfModel.hpp"

// Multilayer anatomy evaluator/deformer. Caches per-region deformed
// primitives, rebuilds only dirty granular regions on profile edits (e.g.
// nose or fat) and tracks version counters/diagnostics. Pose, activation,
// breathing and micro-motion are applied by CharacterAnatomyBuilder.
class CharacterAnatomyDeformer {
public:
    CharacterAnatomyDeformer() = default;

    bool configure(const CharacterSkeleton& skeleton,
                   const CharacterAnatomyProfile& profile);
    bool configured() const { return configured_; }
    const CharacterSkeleton& skeleton() const { return skeleton_; }
    const CharacterAnatomyProfile& profile() const { return profile_; }

    // Replaces the persistent profile and marks only dirtyRegions for rebuild
    // (kAllCharacterRegionsMask rebuilds everything).
    void setProfile(const CharacterAnatomyProfile& profile,
                    uint64_t dirtyRegionMask = kAllCharacterRegionsMask);
    void setSkeleton(const CharacterSkeleton& skeleton);
    void invalidateRegion(CharacterRegion region);
    void invalidateAll();

    // Updates the deformed geometry. Only dirty regions (plus regions whose
    // pose/activation changed) are rebuilt. Returns true on success.
    bool update(const SkeletonPose& pose,
                const MuscleActivationState* activation = nullptr,
                float timeSeconds = 0.0f, float breathing = -1.0f,
                bool forceAll = false);

    const std::vector<CharacterPrimitive>& primitives() const {
        return allPrimitives_;
    }
    const std::vector<CharacterPrimitive>& regionPrimitives(
        CharacterRegion region) const;
    const CharacterAnatomyDeformerDiagnostics& diagnostics() const {
        return diagnostics_;
    }
    const MuscleActivationState& effectiveActivation() const {
        return resolvedActivation_;
    }
    const CharacterSdfModel& sdfModel() const { return model_; }
    uint32_t surfaceGroupCount() const { return model_.surfaceGroupCount(); }
    uint32_t domainCount() const { return model_.domainCount(); }

    // Layered SDF evaluation in character space (rest-walk metres, root at
    // pose root). Smooth union within a layer, hard min across layers.
    float evaluateSdf(const glm::vec3& point,
                      uint64_t layerMask = kAllAnatomicalLayersMask) const;
    float evaluateLayerSdf(const glm::vec3& point,
                           AnatomicalLayer layer) const;
    void evaluateLayerDistances(
        const glm::vec3& point,
        std::array<float, kAnatomicalLayerCount>& outDistances) const;
    bool evaluateNormal(const glm::vec3& point, glm::vec3& outNormal,
                        uint64_t layerMask = kAllAnatomicalLayersMask) const;
    static float conservativeStep(float approximateDistance, float errorBound,
                                  float lipschitzBound);

private:
    bool poseEquals(const SkeletonPose& a, const SkeletonPose& b) const;
    bool activationEquals(const MuscleActivationState* activation) const;

    bool configured_ = false;
    CharacterSkeleton skeleton_;
    CharacterAnatomyProfile profile_;
    SkeletonPose lastPose_;
    bool havePose_ = false;
    std::map<std::string, float> lastActivation_;
    float lastBreathing_ = -1.0f;
    float lastTime_ = 0.0f;
    uint64_t dirtyMask_ = kAllCharacterRegionsMask;
    std::array<std::vector<CharacterPrimitive>, kCharacterRegionCount>
        regionPrimitives_;
    std::array<std::bitset<kCharacterBoneCount>, kCharacterRegionCount>
        regionDependencies_;
    std::array<glm::mat4, kCharacterBoneCount> lastPoseWorld_{};
    bool havePoseWorld_ = false;
    MuscleActivationState resolvedActivation_;
    SkeletonPose lastEffectivePose_{};
    bool haveResolvedPose_ = false;
    std::vector<MuscleDefinition> muscles_;
    std::vector<TendonDefinition> tendons_;
    std::vector<FasciaDefinition> fascia_;
    std::map<std::string, CharacterRegion> muscleRegions_;
    std::map<std::string, float> lastResolvedActivation_;
    std::vector<CharacterPrimitive> allPrimitives_;
    CharacterSdfModel model_;
    CharacterAnatomyDeformerDiagnostics diagnostics_;
};
