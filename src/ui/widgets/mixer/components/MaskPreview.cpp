#include "src/ui/widgets/mixer/components/MaskPreview.hpp"

#include <algorithm>
#include <cmath>

#include <glm/glm.hpp>

namespace {

float smoothstep(float lo, float hi, float value) {
    const float t = std::clamp((value - lo) / std::max(hi - lo, 1.0e-6f), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

float hash(glm::vec2 cell, float seed) {
    const float h = std::sin(cell.x * 127.1f + cell.y * 311.7f + seed * 74.7f) * 43758.5453123f;
    return h - std::floor(h);
}

float voronoi(glm::vec2 p, const GroupMixerSettings& mask, float seed) {
    glm::vec2 q = p * std::max(mask.voronoiCellScale, 0.01f)
                + glm::vec2(seed * 13.17f, seed * -7.31f);
    const glm::vec2 base = glm::floor(q);
    float best = 8.0f;
    for (int y = -1; y <= 1; ++y) {
        for (int x = -1; x <= 1; ++x) {
            const glm::vec2 cell = base + glm::vec2(static_cast<float>(x), static_cast<float>(y));
            const glm::vec2 site = cell + 0.5f
                + (glm::vec2(hash(cell, seed), hash(cell + glm::vec2(17.3f, 9.7f), seed))
                   - 0.5f) * std::clamp(mask.voronoiJitter, 0.0f, 1.0f);
            const glm::vec2 d = glm::abs(q - site);
            const float dist = mask.voronoiMetric > 0 ? d.x + d.y : glm::length(d);
            best = std::min(best, dist);
        }
    }
    const float halfBorder = std::clamp(mask.voronoiBorder, 0.01f, 1.0f) * 0.5f;
    return 1.0f - smoothstep(0.5f - halfBorder, 0.5f + halfBorder, best);
}

float sampleMask(const GroupMixerSettings& mask, const NoiseFieldCpu& noise,
                 MaskHeightCache& heights, uint32_t source, uint32_t target,
                 float u, float v) {
    float n = 0.5f;
    if (!noise.valid()) return n;

    if (mask.blendMode == MixerBlendMode::Bump) {
        const float hs = heights.sample(source, u, v);
        const float ht = heights.sample(target, u, v);
        const float d = std::clamp(0.5f + (ht - hs) * 4.0f, 0.0f, 1.0f);
        const float halfWidth = std::clamp(mask.regionWidth, 0.01f, 1.0f) * 0.5f;
        n = smoothstep(mask.regionCenter - halfWidth, mask.regionCenter + halfWidth, d)
            * std::clamp(mask.bumpInfluence, 0.0f, 1.0f);
    } else if (mask.noiseType == MixingNoiseType::Voronoi) {
        n = voronoi(glm::vec2(u, v), mask, static_cast<float>(mask.noiseLayer));
    } else {
        const float frequency = std::max(mask.noiseScale * 256.0f, 0.01f);
        const uint32_t layer = std::min(mask.noiseLayer, noise.sliceCount() - 1u);
        const int octaves = std::clamp(static_cast<int>(mask.octaves), 1, 4);
        float sum = 0.0f, norm = 0.0f, amplitude = 1.0f, f = 1.0f;
        for (int i = 0; i < octaves; ++i) {
            sum += amplitude * noise.sample(layer, u * frequency * f, v * frequency * f);
            norm += amplitude;
            f *= 2.03f;
            amplitude *= std::clamp(mask.persistence, 0.0f, 1.0f);
        }
        n = sum / std::max(norm, 1.0e-5f);
    }

    n = std::clamp((n - 0.5f) * std::max(mask.blendContrast, 0.0f) + 0.5f, 0.0f, 1.0f);
    const float halfWidth = std::clamp(mask.blendWidth, 0.01f, 1.0f) * 0.5f;
    n = smoothstep(0.5f - halfWidth, 0.5f + halfWidth, n);
    return std::clamp(n * std::clamp(mask.blendIntensity, 0.0f, 1.0f), 0.0f, 1.0f);
}

} // namespace

namespace MaskPreview {

void drawTile(ImDrawList* drawList, const ImVec2& pos, const ImVec2& max,
              const GroupMixerSettings& mask, const NoiseFieldCpu& noise,
              MaskHeightCache& heights, uint32_t source, uint32_t target) {
    const float dim = max.x - pos.x;
    const int cells = dim >= 80 ? 64 : 32;
    const float cell = dim / cells;
    drawList->PushClipRect(pos, max, true);
    for (int y = 0; y < cells; ++y) {
        for (int x = 0; x < cells; ++x) {
            const float value = sampleMask(mask, noise, heights, source, target,
                                           static_cast<float>(x) / cells,
                                           static_cast<float>(y) / cells);
            const int c = std::clamp(static_cast<int>(value * 255.0f + 0.5f), 0, 255);
            drawList->AddRectFilled(ImVec2(pos.x + x * cell, pos.y + y * cell),
                                    ImVec2(pos.x + (x + 1) * cell + 0.5f,
                                           pos.y + (y + 1) * cell + 0.5f),
                                    IM_COL32(c, c, c, 255));
        }
    }
    drawList->PopClipRect();
}

void draw(const char* id, const GroupMixerSettings& mask,
          const NoiseFieldCpu& noise, MaskHeightCache& heights,
          uint32_t source, uint32_t target, float size) {
    const float dim = std::max(32.0f, size);
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    const ImVec2 max(pos.x + dim, pos.y + dim);
    ImGui::InvisibleButton(id, ImVec2(dim, dim));
    drawTile(ImGui::GetWindowDrawList(), pos, max, mask, noise, heights, source, target);
}

} // namespace MaskPreview
