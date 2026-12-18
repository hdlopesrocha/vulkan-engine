#include "src/geometry/materials/MaterialMixEvaluator.hpp"
#include "src/core/types/BrushIndex.hpp"

#include <algorithm>
#include <cmath>

namespace {

constexpr int kMaxContributions = 4;

glm::vec2 noiseProject(const glm::vec3& position, const glm::vec3& normal) {
    const glm::vec3 a = glm::abs(normal);
    if (a.y >= a.x && a.y >= a.z) return glm::vec2(position.x, position.z);
    if (a.x >= a.z) return glm::vec2(position.z, position.y);
    return glm::vec2(position.x, position.y);
}

// CPU twin of mixVoronoiHash / mixVoronoiValue in MixNoise.glsl.
float voronoiHash(glm::vec2 cell, float seed) {
    glm::vec3 p = glm::fract(glm::vec3(cell.x, cell.y, cell.x) *
                                 glm::vec3(0.1031f, 0.1030f, 0.0973f) + seed);
    p += glm::dot(p, glm::vec3(p.y, p.z, p.x) + 33.33f);
    return glm::fract((p.x + p.y) * p.z);
}

float voronoiValue(glm::vec2 p, const GroupMixerSettings& m, float seed) {
    glm::vec2 q = p * std::max(m.voronoiCellScale, 1.0e-5f) +
                  glm::vec2(seed * 13.17f, seed * -7.31f);
    glm::vec2 base = glm::floor(q);
    float best = 8.0f;
    for (int j = -1; j <= 1; ++j) {
        for (int i = -1; i <= 1; ++i) {
            glm::vec2 cell = base + glm::vec2(static_cast<float>(i), static_cast<float>(j));
            glm::vec2 h(voronoiHash(cell, seed),
                        voronoiHash(cell + glm::vec2(17.3f, 9.7f), seed));
            glm::vec2 site = cell + 0.5f + (h - 0.5f) *
                             std::clamp(m.voronoiJitter, 0.0f, 1.0f);
            glm::vec2 d = glm::abs(q - site);
            const float dist = m.voronoiMetric != 0u ? d.x + d.y : glm::length(d);
            best = std::min(best, dist);
        }
    }
    const float half = std::clamp(m.voronoiBorder, 0.01f, 1.0f) * 0.5f;
    const float t = std::clamp((best - (0.5f - half)) / std::max(half * 2.0f, 1.0e-6f),
                               0.0f, 1.0f);
    return 1.0f - t * t * (3.0f - 2.0f * t);
}

float heightGate(const GroupMixerSettings& m, float worldY) {
    if (m.heightInfluence <= 0.0f) return 1.0f;
    const float denom = std::max(m.heightMax, m.heightMin + 1.0e-3f);
    const float t = std::clamp((worldY - m.heightMin) / (denom - m.heightMin),
                               0.0f, 1.0f);
    const float g = t * t * (3.0f - 2.0f * t);
    return 1.0f + (g - 1.0f) * std::clamp(m.heightInfluence, 0.0f, 1.0f);
}

} // namespace

float MaterialMixEvaluator::shapedNoise(const glm::vec3& position,
                                        const glm::vec3& normal,
                                        const GroupMixerSettings& mixer,
                                        float coordIndex) const {
    glm::vec2 p = noiseProject(position, normal) * std::max(mixer.noiseScale, 1.0e-5f) +
                  mixer.noiseOffset;
    p += glm::vec2(coordIndex * 37.17f, coordIndex * -19.31f);

    float n = 0.0f;
    if (mixer.noiseType == MixingNoiseType::Voronoi) {
        n = voronoiValue(p, mixer, static_cast<float>(mixer.noiseLayer) +
                                       coordIndex * 3.7f);
    } else {
        const uint32_t layerCount = std::max(1u, noise_.sliceCount());
        const uint32_t layer = std::min(mixer.noiseLayer, layerCount - 1u);
        const int octaves = std::clamp(static_cast<int>(mixer.octaves), 1, 4);
        const float resolution = static_cast<float>(noise_.resolution());

        float sum = 0.0f;
        float norm = 0.0f;
        float amplitude = 1.0f;
        float frequency = 1.0f;
        for (int i = 0; i < 4; ++i) {
            if (i >= octaves) break;
            // Pixel coordinates because NoiseFieldCpu wraps at texel resolution.
            const glm::vec2 texel = p * frequency * resolution;
            sum += amplitude * noise_.sample(layer, texel.x, texel.y);
            norm += amplitude;
            frequency *= 2.03f;
            amplitude *= std::clamp(mixer.persistence, 0.0f, 1.0f);
        }
        n = sum / std::max(norm, 1.0e-5f);
    }
    n = std::clamp((n - 0.5f) * std::max(mixer.blendContrast, 0.0f) + 0.5f,
                   0.0f, 1.0f);
    const float halfWidth = std::clamp(mixer.blendWidth, 0.001f, 1.0f) * 0.5f;
    const float lo = 0.5f - halfWidth;
    const float hi = 0.5f + halfWidth;
    const float t = std::clamp((n - lo) / std::max(hi - lo, 1.0e-6f), 0.0f, 1.0f);
    n = t * t * (3.0f - 2.0f * t);
    return std::clamp(n * std::clamp(mixer.blendIntensity, 0.0f, 1.0f), 0.0f, 1.0f);
}

void MaterialMixEvaluator::partition(float a, float b, int count,
                                     float out[4]) const {
    out[0] = 1.0f; out[1] = 0.0f; out[2] = 0.0f; out[3] = 0.0f;
    if (count <= 1) return;
    if (count == 2) {
        out[0] = 1.0f - a;
        out[1] = a;
    } else if (count == 3) {
        out[0] = 1.0f - a;
        out[1] = a * (1.0f - b);
        out[2] = a * b;
    } else {
        out[0] = (1.0f - a) * (1.0f - b);
        out[1] = a * (1.0f - b);
        out[2] = (1.0f - a) * b;
        out[3] = a * b;
    }
}

void MaterialMixEvaluator::accumulate(MaterialMixSampleCpu& out,
                                      uint32_t material, int group,
                                      float weight, float scale) const {
    if (weight <= 1.0e-5f) return;
    if (out.count < kMaxContributions) {
        out.contributions[out.count] = {material, group, weight, scale};
        ++out.count;
        return;
    }
    int weakest = 0;
    for (int i = 1; i < kMaxContributions; ++i)
        if (out.contributions[i].weight < out.contributions[weakest].weight)
            weakest = i;
    if (weight <= out.contributions[weakest].weight) return;
    out.contributions[weakest] = {material, group, weight, scale};
}

void MaterialMixEvaluator::evaluateGroup(uint32_t groupId, uint32_t pin,
                                         const glm::vec3& position,
                                         const glm::vec3& normal,
                                         float terrainWeight,
                                         MaterialMixSampleCpu& out) const {
    if (groupId >= library_.groupCount()) return;
    const MaterialGroup& g = library_.group(groupId);
    const int count = std::clamp(static_cast<int>(g.variations.size()), 1,
                                 static_cast<int>(MaterialGroup::kMaxVariations));

    float w[4] = {1.0f, 0.0f, 0.0f, 0.0f};
    if (g.mixer.active() && count > 1) {
        const float a = shapedNoise(position, normal, g.mixer, 0.0f);
        const float b = count > 2 ? shapedNoise(position, normal, g.mixer, 1.0f)
                                  : 0.0f;
        partition(a, b, count, w);
    }
    for (int i = 0; i < count; ++i) {
        const MaterialVariation& v = g.variations[i];
        w[i] *= std::max(v.weight, 0.0f) *
                std::exp2(std::clamp(v.bias, -1.0f, 1.0f) * 2.0f);
    }

    int primary = 0;
    if (pin != 0u) {
        for (int i = 0; i < count; ++i)
            if (g.variations[i].materialIndex == pin) primary = i;
    }
    const float influence = std::clamp(g.variationInfluence, 0.0f, 1.0f);
    const float pinned = std::max(w[primary], 0.5f);
    float sum = pinned;
    for (int i = 0; i < count; ++i) {
        if (i != primary) {
            w[i] *= influence;
            sum += w[i];
        }
    }
    sum = std::max(sum, 1.0e-6f);

    const float gate = heightGate(g.mixer, position.y);
    const float scale = std::max(g.textureScale, 1.0e-4f);
    for (int i = 0; i < count; ++i) {
        const float cw = terrainWeight * ((i == primary ? pinned : w[i]) / sum) * gate;
        if (cw > 0.0f)
            accumulate(out, g.variations[i].materialIndex,
                       static_cast<int>(groupId), cw, scale);
    }
}

MaterialMixSampleCpu MaterialMixEvaluator::evaluate(uint32_t brush,
                                                    const glm::vec3& position,
                                                    const glm::vec3& normal) const {
    MaterialMixSampleCpu out;
    const uint32_t baseBrush = static_cast<uint32_t>(
        brushBaseIndex(static_cast<int>(brush)));
    const MaterialMixReference ref = library_.resolve(baseBrush);
    if (ref.mode == MaterialMixMode::Direct) {
        accumulate(out, ref.primary != 0u ? ref.primary : baseBrush, -1, 1.0f, 1.0f);
        return out;
    }
    if (ref.mode == MaterialMixMode::Group) {
        evaluateGroup(ref.index, ref.primary, position, normal, 1.0f, out);
        if (out.count == 0) accumulate(out, ref.primary != 0u ? ref.primary : baseBrush,
                                       static_cast<int>(ref.index), 1.0f, 1.0f);
        float sum = 0.0f;
        for (int i = 0; i < out.count; ++i) sum += out.contributions[i].weight;
        if (sum > 1.0e-6f)
            for (int i = 0; i < out.count; ++i) out.contributions[i].weight /= sum;
        return out;
    }
    if (ref.mode == MaterialMixMode::TextureMix) {
        if (ref.index >= library_.textureMixerCount()) {
            accumulate(out, ref.primary != 0u ? ref.primary : baseBrush, -1, 1.0f, 1.0f);
            return out;
        }
        const TextureMaterialMixer& mixer = library_.textureMixer(ref.index);
        float total = 0.0f;
        for (const TextureMaterialMixer::Entry& entry : mixer.entries)
            total += std::max(entry.weight, 0.0f);
        if (total <= 1.0e-6f) {
            accumulate(out, ref.primary != 0u ? ref.primary : baseBrush, -1, 1.0f, 1.0f);
            return out;
        }
        for (const TextureMaterialMixer::Entry& entry : mixer.entries)
            accumulate(out, entry.material, static_cast<int>(entry.group),
                       std::max(entry.weight, 0.0f) / total, 1.0f);
        return out;
    }

    if (ref.index >= library_.terrainMixerCount()) {
        accumulate(out, ref.primary != 0u ? ref.primary : baseBrush, -1, 1.0f, 1.0f);
        return out;
    }
    const TerrainGroupMixer& mixer = library_.terrainMixer(ref.index);
    const int groupCount = std::clamp(static_cast<int>(mixer.groups.size()), 1,
                                      static_cast<int>(TerrainGroupMixer::kMaxGroups));
    float w[4] = {1.0f, 0.0f, 0.0f, 0.0f};
    if (mixer.mixer.active() && groupCount > 1) {
        const float a = shapedNoise(position, normal, mixer.mixer, 0.0f);
        const float b = groupCount > 2
                            ? shapedNoise(position, normal, mixer.mixer, 1.0f)
                            : 0.0f;
        partition(a, b, groupCount, w);
    }
    float total = 0.0f;
    for (int i = 0; i < groupCount; ++i)
        total += w[i] * std::max(mixer.groups[i].weight, 0.0f);
    if (total <= 1.0e-5f) {
        accumulate(out, mixer.groups[0].primaryMaterial != 0u
                            ? mixer.groups[0].primaryMaterial
                            : (ref.primary != 0u ? ref.primary : baseBrush),
                   -1, 1.0f, 1.0f);
        return out;
    }
    const float gate = heightGate(mixer.mixer, position.y);
    for (int i = 0; i < groupCount; ++i) {
        const float gw = w[i] * std::max(mixer.groups[i].weight, 0.0f) / total * gate;
        if (gw <= 0.0f) continue;
        evaluateGroup(mixer.groups[i].group, mixer.groups[i].primaryMaterial,
                      position, normal, gw, out);
    }
    if (out.count == 0)
        accumulate(out, ref.primary != 0u ? ref.primary : baseBrush,
                   static_cast<int>(ref.index), 1.0f, 1.0f);
    float sum = 0.0f;
    for (int i = 0; i < out.count; ++i) sum += out.contributions[i].weight;
    if (sum > 1.0e-6f)
        for (int i = 0; i < out.count; ++i) out.contributions[i].weight /= sum;
    return out;
}

glm::vec4 MaterialMixEvaluator::terrainGroupWeights(
    uint32_t brush, const glm::vec3& position, const glm::vec3& normal) const {
    const MaterialMixReference ref = library_.resolve(static_cast<uint32_t>(brushBaseIndex(static_cast<int>(brush))));
    if (ref.mode != MaterialMixMode::TerrainMix ||
        ref.index >= library_.terrainMixerCount())
        return glm::vec4(0.0f);
    const TerrainGroupMixer& mixer = library_.terrainMixer(ref.index);
    const int count = std::clamp(static_cast<int>(mixer.groups.size()), 1,
                                 static_cast<int>(TerrainGroupMixer::kMaxGroups));
    float w[4] = {1.0f, 0.0f, 0.0f, 0.0f};
    if (mixer.mixer.active() && count > 1) {
        const float a = shapedNoise(position, normal, mixer.mixer, 0.0f);
        const float b = count > 2 ? shapedNoise(position, normal, mixer.mixer, 1.0f)
                                  : 0.0f;
        partition(a, b, count, w);
    }
    float total = 0.0f;
    for (int i = 0; i < count; ++i) total += w[i] * std::max(mixer.groups[i].weight, 0.0f);
    if (total <= 1.0e-6f) return glm::vec4(0.0f);
    return glm::vec4(w[0], w[1], w[2], w[3]) / total;
}

glm::vec4 MaterialMixEvaluator::groupVariationWeights(
    uint32_t brush, const glm::vec3& position, const glm::vec3& normal) const {
    const MaterialMixReference ref = library_.resolve(static_cast<uint32_t>(brushBaseIndex(static_cast<int>(brush))));
    uint32_t groupId = 0;
    uint32_t pin = 0;
    if (ref.mode == MaterialMixMode::Group) {
        groupId = ref.index;
        pin = ref.primary;
    } else if (ref.mode == MaterialMixMode::TerrainMix &&
               ref.index < library_.terrainMixerCount()) {
        const TerrainGroupMixer& mixer = library_.terrainMixer(ref.index);
        if (mixer.groups.empty()) return glm::vec4(0.0f);
        groupId = mixer.groups[0].group;
        pin = mixer.groups[0].primaryMaterial;
    } else {
        return glm::vec4(0.0f);
    }
    if (groupId >= library_.groupCount()) return glm::vec4(0.0f);
    const MaterialGroup& g = library_.group(groupId);
    const int count = std::clamp(static_cast<int>(g.variations.size()), 1,
                                 static_cast<int>(MaterialGroup::kMaxVariations));
    float w[4] = {1.0f, 0.0f, 0.0f, 0.0f};
    if (g.mixer.active() && count > 1) {
        const float a = shapedNoise(position, normal, g.mixer, 0.0f);
        const float b = count > 2 ? shapedNoise(position, normal, g.mixer, 1.0f)
                                  : 0.0f;
        partition(a, b, count, w);
    }
    for (int i = 0; i < count; ++i)
        w[i] *= std::max(g.variations[i].weight, 0.0f) *
                std::exp2(std::clamp(g.variations[i].bias, -1.0f, 1.0f) * 2.0f);
    int primary = 0;
    if (pin != 0u)
        for (int i = 0; i < count; ++i)
            if (g.variations[i].materialIndex == pin) primary = i;
    const float influence = std::clamp(g.variationInfluence, 0.0f, 1.0f);
    const float pinned = std::max(w[primary], 0.5f);
    float sum = pinned;
    for (int i = 0; i < count; ++i) {
        if (i != primary) {
            w[i] *= influence;
            sum += w[i];
        }
    }
    sum = std::max(sum, 1.0e-6f);
    glm::vec4 out(0.0f);
    for (int i = 0; i < count; ++i)
        out[i] = (i == primary ? pinned : w[i]) / sum;
    return out;
}

glm::vec4 MaterialMixEvaluator::vegetationDensity(uint32_t brush,
                                                  const glm::vec3& position,
                                                  const glm::vec3& normal) const {
    const MaterialMixSampleCpu sample = evaluate(brush, position, normal);
    glm::vec4 density(0.0f);
    for (int i = 0; i < sample.count; ++i) {
        const int g = sample.contributions[i].group;
        if (g < 0 || static_cast<uint32_t>(g) >= library_.groupCount()) continue;
        density += library_.group(static_cast<uint32_t>(g)).vegetationDensity *
                   sample.contributions[i].weight;
    }
    return density;
}
