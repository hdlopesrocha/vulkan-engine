#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/character/CharacterSkeleton.hpp"
#include "src/core/character/SkeletonPose.hpp"
#include "src/geometry/character/CharacterSdfModel.hpp"
#include "src/geometry/clothing/GarmentDeformationStats.hpp"
#include "src/geometry/clothing/GarmentGeometryTemplate.hpp"

// Skeleton-driven garment deformation using the existing character skeleton.
// Each component group deforms its bound primitives through weighted bone
// transforms (linear blend skinning with volume compensation). Incremental
// updates only re-deform component groups whose bound bones changed, reuse
// the immutable rest template and optionally apply bounded local clearance
// corrections against a posed body SDF. No cloth simulation, triangle mesh or
// second skeleton is introduced.
class GarmentDeformer {
public:
    GarmentDeformer() = default;

    bool configure(const GarmentGeometryTemplate& restTemplate,
                   const CharacterSkeleton& skeleton,
                   std::string* error = nullptr);
    bool configured() const { return configured_; }

    static bool validateAttachments(const GarmentGeometryTemplate& restTemplate,
                                    const CharacterSkeleton& skeleton,
                                    std::string* error = nullptr);

    // Evaluates the pose once through CharacterSkeleton::evaluateWorld() and
    // updates the deformed template. Caller must pass the final pose; no stale
    // joint transforms are kept inside the deformer.
    bool update(const SkeletonPose& pose, GarmentGeometryTemplate& outTemplate,
                const CharacterSdfModel* posedBody = nullptr,
                float clearanceMargin = 0.002f,
                std::string* error = nullptr);

    // Reuses final bone world matrices that the animation system already
    // evaluated (avoids duplicate skeleton evaluation).
    bool updateFromBoneTransforms(
        const std::array<glm::mat4, kCharacterBoneCount>& posedBoneWorld,
        GarmentGeometryTemplate& outTemplate,
        const CharacterSdfModel* posedBody = nullptr,
        float clearanceMargin = 0.002f, std::string* error = nullptr);

    // Local clearance correction on already deformed geometry. Probes outer
    // shell ring points of swept-tube garment components against a body SDF
    // and moves only affected stations along the body outward normal (bounded).
    static bool applyLocalClearanceCorrections(
        GarmentGeometryTemplate& garment, const CharacterSdfModel& posedBody,
        float margin, uint32_t* correctedSamples = nullptr,
        std::string* error = nullptr);

    void resetPoseCache();
    const GarmentGeometryTemplate& deformedTemplate() const {
        return deformed_;
    }
    const GarmentDeformationStats& stats() const { return stats_; }

private:
    struct BindingEntry {
        int boneIndex = -1;
        float weight = 0.0f;
    };

    bool applyPose(const std::array<glm::mat4, kCharacterBoneCount>& posedWorld,
                   const CharacterSdfModel* posedBody, float clearanceMargin,
                   GarmentGeometryTemplate& outTemplate, std::string* error);

    bool configured_ = false;
    CharacterSkeleton skeleton_;
    GarmentGeometryTemplate restTemplate_;
    std::array<glm::mat4, kCharacterBoneCount> restWorld_{};
    std::array<glm::mat4, kCharacterBoneCount> inverseRestWorld_{};
    std::array<glm::mat4, kCharacterBoneCount> previousPosedWorld_{};
    bool havePoseCache_ = false;
    std::array<glm::vec3, kCharacterBoneCount> restBonePositions_{};
    std::vector<std::vector<BindingEntry>> componentBindings_;
    std::vector<std::vector<size_t>> primitiveIndicesByGroup_;
    std::map<int, std::set<int>> boneToGroups_;
    std::vector<CharacterPrimitive> cachedPrimitives_;
    std::set<int> dirtyGroups_;
    GarmentGeometryTemplate deformed_;
    GarmentDeformationStats stats_;
};
