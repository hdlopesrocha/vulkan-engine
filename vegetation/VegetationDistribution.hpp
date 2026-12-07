#pragma once

#include <cstdint>
#include <vector>

#include <glm/glm.hpp>

#include "../materials/MaterialMixEvaluator.hpp"
#include "MaterialVegetationRules.hpp"
#include "VegetationType.hpp"

// Material-driven vegetation distribution. Consumes the same two-level blend
// result as the terrain shader (MaterialMixSampleCpu) and turns it into
// per-type densities, a dominant type, a colour tint and the forest
// configuration that governs tree placement.
//
// This is a pure CPU evaluator: the live placement path samples it at node /
// chunk level, so vegetation never recalculates the material mix per pixel.
// The GPU placement shader evaluates the identical rules through
// MaterialMixCore.glsl for the retained GPU path.
class VegetationDistribution {
public:
    struct Sample {
        // x = grass, y = bush, z = ground cover, w = trees.
        glm::vec4 density = glm::vec4(0.0f);
        float canopyCoverage = 0.0f;
        VegetationType dominantType = VegetationType::Grass;
        glm::vec3 tint = glm::vec3(1.0f);
        // Strongest tree-bearing group's forest configuration (null when the
        // mixed surface grows no trees).
        const ForestConfiguration* forest = nullptr;
    };

    VegetationDistribution() = default;
    explicit VegetationDistribution(std::vector<MaterialVegetationRules> rules);

    void setRules(std::vector<MaterialVegetationRules> rules);
    [[nodiscard]] const std::vector<MaterialVegetationRules>& rules() const { return rules_; }
    [[nodiscard]] const MaterialVegetationRules* rulesForGroup(uint32_t group) const;

    [[nodiscard]] Sample sample(const MaterialMixSampleCpu& mix,
                                const glm::vec3& position,
                                const glm::vec3& normal) const;

    // Deterministic candidate gate: returns false inside a configured clearing
    // or when the clustering field rejects the spot. Spacing/collision checks
    // remain the placement caller's responsibility. The result depends only on
    // the world position, the forest seed and the configuration.
    [[nodiscard]] bool treeCandidateAccepted(const glm::vec3& position,
                                             const ForestConfiguration& forest,
                                             uint32_t seed) const;

private:
    std::vector<MaterialVegetationRules> rules_;
    // Group id -> index into rules_ (-1 = no rules).
    std::vector<int32_t> groupToRule_;
};
