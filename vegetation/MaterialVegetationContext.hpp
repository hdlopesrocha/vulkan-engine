#pragma once

#include <cstdint>

#include <glm/glm.hpp>

#include "../materials/MaterialMixEvaluator.hpp"
#include "VegetationDistribution.hpp"

// Convenience binding of the two CPU-side pieces vegetation placement needs:
// the hierarchical material evaluator (same masks as the terrain shader) and
// the material-to-vegetation rules. Consumers such as tree placement pass one
// pointer instead of two, and every sample uses the same deterministic seed.
class MaterialVegetationContext {
public:
    MaterialVegetationContext(const MaterialMixEvaluator& evaluator,
                              const VegetationDistribution& distribution,
                              uint32_t seed = 1337u)
        : evaluator_(evaluator), distribution_(distribution), seed_(seed) {}

    [[nodiscard]] VegetationDistribution::Sample sampleAt(
        uint32_t brush, const glm::vec3& position, const glm::vec3& normal) const;

    // Deterministic clearing/clustering gate for tree placement.
    [[nodiscard]] bool treeCandidateAccepted(const glm::vec3& position,
                                             const ForestConfiguration& forest) const {
        return distribution_.treeCandidateAccepted(position, forest, seed_);
    }

    [[nodiscard]] uint32_t seed() const { return seed_; }
    void setSeed(uint32_t seed) { seed_ = seed; }

private:
    const MaterialMixEvaluator& evaluator_;
    const VegetationDistribution& distribution_;
    uint32_t seed_ = 1337u;
};
