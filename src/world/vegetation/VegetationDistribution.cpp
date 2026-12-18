#include "src/world/vegetation/VegetationDistribution.hpp"

#include <algorithm>
#include <cmath>

namespace {

float smoothstep01(float e0, float e1, float x) {
    if (e1 <= e0 + 1.0e-6f) return x >= e1 ? 1.0f : 0.0f;
    const float t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

bool typeIsGrass(VegetationType t) {
    return t == VegetationType::Grass || t == VegetationType::WildGrass;
}
bool typeIsGround(VegetationType t) {
    return t == VegetationType::GroundPlant || t == VegetationType::Fern ||
           t == VegetationType::Moss;
}

uint32_t hashPos(glm::vec3 p, uint32_t seed) {
    const int32_t x = static_cast<int32_t>(std::lround(p.x * 4.0f));
    const int32_t y = static_cast<int32_t>(std::lround(p.y * 4.0f));
    const int32_t z = static_cast<int32_t>(std::lround(p.z * 4.0f));
    uint32_t h = seed;
    h ^= static_cast<uint32_t>(x) * 1640531513u;
    h ^= static_cast<uint32_t>(y) * 2246822519u;
    h ^= static_cast<uint32_t>(z) * 3266489917u;
    h ^= h >> 13;
    h *= 0x45d9f3bu;
    h ^= h >> 16;
    return h;
}

// Coherent value noise in [0,1] for groves/clearings (independent of the
// material mix noise; this is placement-scale, not texture-scale).
float placementNoise(glm::vec2 xz, float scale, uint32_t seed) {
    const glm::vec2 p = xz * scale;
    const glm::vec2 i = glm::floor(p);
    const glm::vec2 f = p - i;
    const glm::vec2 u = f * f * (3.0f - 2.0f * f);
    auto cell = [&](int32_t x, int32_t y) {
        uint32_t h = hashPos(glm::vec3(static_cast<float>(x), 0.0f,
                                       static_cast<float>(y)), seed);
        return static_cast<float>(h & 0x00ffffffu) / 16777216.0f;
    };
    const int32_t ix = static_cast<int32_t>(i.x);
    const int32_t iy = static_cast<int32_t>(i.y);
    const float a = cell(ix, iy);
    const float b = cell(ix + 1, iy);
    const float c = cell(ix, iy + 1);
    const float d = cell(ix + 1, iy + 1);
    return (a + (b - a) * u.x) + ((c + (d - c) * u.x) - (a + (b - a) * u.x)) * u.y;
}

} // namespace

VegetationDistribution::VegetationDistribution(std::vector<MaterialVegetationRules> rules) {
    setRules(std::move(rules));
}

void VegetationDistribution::setRules(std::vector<MaterialVegetationRules> rules) {
    rules_ = std::move(rules);
    uint32_t maxGroup = 0;
    for (const MaterialVegetationRules& r : rules_) maxGroup = std::max(maxGroup, r.group);
    groupToRule_.assign(maxGroup + 1u, -1);
    for (size_t i = 0; i < rules_.size(); ++i) {
        const uint32_t g = rules_[i].group;
        if (g < groupToRule_.size()) groupToRule_[g] = static_cast<int32_t>(i);
    }
}

const MaterialVegetationRules* VegetationDistribution::rulesForGroup(uint32_t group) const {
    if (group >= groupToRule_.size()) return nullptr;
    const int32_t index = groupToRule_[group];
    return index >= 0 ? &rules_[static_cast<size_t>(index)] : nullptr;
}

VegetationSample VegetationDistribution::sample(
    const MaterialMixSampleCpu& mix, const glm::vec3& position,
    const glm::vec3& normal) const {
    VegetationSample out;
    const float ny = std::clamp(normal.y, 0.0f, 1.0f);
    float bestTreeWeight = 0.0f;
    float tintWeight = 0.0f;

    for (int c = 0; c < mix.count; ++c) {
        const MaterialMixContributionCpu& contribution = mix.contributions[c];
        if (contribution.group < 0) continue;
        const MaterialVegetationRules* rules =
            rulesForGroup(static_cast<uint32_t>(contribution.group));
        if (rules == nullptr) continue;

        const float groupWeight = contribution.weight;
        const ForestConfiguration& forest = rules->forest;

        for (const VegetationRule& rule : rules->rules) {
            if (rule.density <= 0.0f) continue;
            const float start = std::clamp(rule.minContribution, 0.0f, 0.999f);
            float strength = smoothstep01(start, 1.0f, groupWeight);
            strength = std::pow(strength, std::max(rule.transitionSharpness, 1.0e-3f));
            if (strength <= 0.0f) continue;

            // Terrain orientation and height gates.
            // Lower edge starts at minSlope, upper edge starts at maxSlope, so
            // the default [0,1] range leaves a flat surface at full density.
            const float slopeGate =
                smoothstep01(rule.minSlope - 0.05f, rule.minSlope + 0.05f, ny) *
                (1.0f - smoothstep01(rule.maxSlope, rule.maxSlope + 0.05f, ny));
            const float heightGate =
                smoothstep01(rule.minHeight - 1.0f, rule.minHeight + 1.0f, position.y) *
                (1.0f - smoothstep01(rule.maxHeight - 1.0f, rule.maxHeight + 1.0f,
                                     position.y));
            const float gate = slopeGate * heightGate;
            if (gate <= 0.0f) continue;

            // Per-group overall scales suppress one kind without editing every
            // rule (0 disables that kind for the group).
            float scale = 1.0f;
            if (typeIsGrass(rule.type)) scale = std::max(rules->grassScale, 0.0f);
            else if (rule.type == VegetationType::Bush) scale = std::max(rules->bushScale, 0.0f);
            else if (typeIsGround(rule.type)) scale = std::max(rules->groundScale, 0.0f);
            else if (rule.type == VegetationType::Tree) scale = std::max(rules->treeScale, 0.0f);
            const float amount = groupWeight * rule.density * strength * gate * scale;
            if (typeIsGrass(rule.type)) out.density.x += amount;
            else if (rule.type == VegetationType::Bush) out.density.y += amount;
            else if (typeIsGround(rule.type)) out.density.z += amount;
            else if (rule.type == VegetationType::Tree) {
                out.density.w += amount;
                if (amount > bestTreeWeight) {
                    bestTreeWeight = amount;
                    out.forest = &forest;
                }
            }
            const float tintW = amount * std::max(rule.colourInfluence, 0.0f);
            out.tint += rule.tint * tintW * rules->tint;
            tintWeight += tintW;
        }
    }

    // Forest configuration shapes the understory balance. The canopy
    // attenuates exposed grass more than shade-tolerant ground cover.
    if (out.forest != nullptr) {
        const ForestConfiguration& forest = *out.forest;
        out.canopyCoverage = std::clamp(forest.canopyCoverage, 0.0f, 1.0f);
        out.density.w *= std::max(forest.treeDensity, 0.0f);
        out.density.y *= std::max(forest.bushDensity, 0.0f);
        out.density.z *= std::max(forest.groundDensity, 0.0f) *
                         std::clamp(forest.forestFloorCoverage, 0.0f, 1.0f);
        out.density.x *= std::max(forest.grassDensity, 0.0f);
        const float attenuation =
            std::clamp(forest.canopyAttenuation, 0.0f, 1.0f) * out.canopyCoverage;
        out.density.x *= 1.0f - attenuation;
        out.density.z *= 1.0f - attenuation * 0.5f;
    }

    out.density = glm::clamp(out.density, glm::vec4(0.0f), glm::vec4(1.0f));
    if (tintWeight > 1.0e-6f)
        out.tint = glm::clamp(out.tint / tintWeight, glm::vec3(0.0f), glm::vec3(4.0f));
    else
        out.tint = glm::vec3(1.0f);

    // Dominant kind for debug views and simple consumers.
    if (out.density.w >= out.density.x && out.density.w >= out.density.y &&
        out.density.w >= out.density.z)
        out.dominantType = VegetationType::Tree;
    else if (out.density.y >= out.density.x && out.density.y >= out.density.z)
        out.dominantType = VegetationType::Bush;
    else if (out.density.z >= out.density.x)
        out.dominantType = VegetationType::GroundPlant;
    else
        out.dominantType = VegetationType::Grass;

    return out;
}

bool VegetationDistribution::treeCandidateAccepted(
    const glm::vec3& position, const ForestConfiguration& forest,
    uint32_t seed) const {
    // Grove feature size follows the configuration's maximum spacing, so a
    // wide-spacing forest also produces wider, smoother clusters.
    const float clusterScale =
        1.0f / std::max(forest.maxSpacing, 1.0f);
    const float cluster = placementNoise(glm::vec2(position.x, position.z),
                                         clusterScale, seed ^ 0x9e3779b9u);
    const float threshold = 0.5f - 0.5f * std::clamp(forest.clustering, 0.0f, 1.0f);
    if (cluster < threshold * 0.5f) return false;

    if (forest.clearingChance > 0.0f) {
        const float clear = placementNoise(glm::vec2(position.x, position.z),
                                           std::max(forest.clearingScale, 1.0e-5f),
                                           seed ^ 0x85ebca6bu);
        if (clear < forest.clearingChance) return false;
    }
    return true;
}
