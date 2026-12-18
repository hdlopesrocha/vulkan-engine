#pragma once

#include <cstdint>

#include <glm/glm.hpp>

#include "src/core/math/NoiseFieldCpu.hpp"
#include "src/geometry/materials/MaterialMixLibrary.hpp"
#include "src/geometry/materials/MaterialMixSampleCpu.hpp"

// CPU evaluation of the exact same two-level mixing hierarchy the terrain
// shader runs. Vegetation distribution, tooling and the unit tests use it so
// placement follows the mixed surface rather than just the dominant brush
// index. It samples the same precomputed noise slices (NoiseFieldCpu mirrors
// the GPU array), so level-1/level-2 masks agree with the rendered surface.
class MaterialMixEvaluator {
public:
    MaterialMixEvaluator(const MaterialMixLibrary& library,
                         const NoiseFieldCpu& noise)
        : library_(library), noise_(noise) {}

    [[nodiscard]] MaterialMixSampleCpu evaluate(uint32_t brush,
                                                const glm::vec3& position,
                                                const glm::vec3& normal) const;

    // Level-2 partition weights of the brush's terrain mixer.
    [[nodiscard]] glm::vec4 terrainGroupWeights(uint32_t brush,
                                                const glm::vec3& position,
                                                const glm::vec3& normal) const;
    // Level-1 variation weights of the primary group.
    [[nodiscard]] glm::vec4 groupVariationWeights(uint32_t brush,
                                                  const glm::vec3& position,
                                                  const glm::vec3& normal) const;
    // {grass, bush, ground, tree} density from the material group table.
    [[nodiscard]] glm::vec4 vegetationDensity(uint32_t brush,
                                              const glm::vec3& position,
                                              const glm::vec3& normal) const;

private:
    [[nodiscard]] float shapedNoise(const glm::vec3& position,
                                    const glm::vec3& normal,
                                    const GroupMixerSettings& mixer,
                                    float coordIndex) const;
    void partition(float a, float b, int count, float out[4]) const;
    void accumulate(MaterialMixSampleCpu& out, uint32_t material, int group,
                    float weight, float scale) const;
    void evaluateGroup(uint32_t groupId, uint32_t pin,
                       const glm::vec3& position, const glm::vec3& normal,
                       float terrainWeight, MaterialMixSampleCpu& out) const;

    const MaterialMixLibrary& library_;
    const NoiseFieldCpu& noise_;
};
