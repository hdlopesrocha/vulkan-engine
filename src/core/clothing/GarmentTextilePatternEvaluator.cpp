#include "src/core/clothing/GarmentTextilePatternEvaluator.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace {

constexpr float kPi = 3.14159265358979323846f;

float fract(float value) { return value - std::floor(value); }

float hash2(int x, int y, uint32_t seed = 0x9e3779b9u) {
    uint32_t h = static_cast<uint32_t>(x) * 374761393u ^
                 static_cast<uint32_t>(y) * 668265263u ^ seed;
    h = (h ^ (h >> 13u)) * 1274126177u;
    h ^= h >> 16u;
    return static_cast<float>(h & 0x00FFFFFFu) / 16777215.0f;
}

float valueNoise(float x, float y, uint32_t seed) {
    const int ix = static_cast<int>(std::floor(x));
    const int iy = static_cast<int>(std::floor(y));
    const float fx = fract(x);
    const float fy = fract(y);
    const float sx = fx * fx * (3.0f - 2.0f * fx);
    const float sy = fy * fy * (3.0f - 2.0f * fy);
    const float a = hash2(ix, iy, seed);
    const float b = hash2(ix + 1, iy, seed);
    const float c = hash2(ix, iy + 1, seed);
    const float d = hash2(ix + 1, iy + 1, seed);
    return (a + (b - a) * sx) + ((c + (d - c) * sx) - (a + (b - a) * sx)) * sy;
}

float cellularGrain(float x, float y, float scale) {
    const float gx = x * scale;
    const float gy = y * scale;
    const int cx = static_cast<int>(std::floor(gx));
    const int cy = static_cast<int>(std::floor(gy));
    float nearest = 1.0e9f;
    for (int oy = -1; oy <= 1; ++oy) {
        for (int ox = -1; ox <= 1; ++ox) {
            const int ix = cx + ox;
            const int iy = cy + oy;
            const float jx = ix + hash2(ix, iy, 0x1234567u);
            const float jy = iy + hash2(ix, iy, 0x89abcdefu);
            const float dx = jx - gx;
            const float dy = jy - gy;
            nearest = std::min(nearest, dx * dx + dy * dy);
        }
    }
    return std::sqrt(nearest);
}

float patternHeight(GarmentFabricPattern pattern, float x, float y,
                    float scale) {
    const float u = x * scale;
    const float v = y * scale;
    switch (pattern) {
        case GarmentFabricPattern::PlainWeave: {
            const float cx = std::floor(u);
            const float cy = std::floor(v);
            const float fx = fract(u) - 0.5f;
            const float fy = fract(v) - 0.5f;
            const float checker = std::fmod(cx + cy + 1000.0f, 2.0f) < 1.0f
                                      ? 1.0f : -1.0f;
            const float warp = std::cos(kPi * fx);
            const float weft = std::cos(kPi * fy);
            return 0.5f + 0.28f * checker * warp * weft +
                   0.12f * (warp + weft) * 0.5f;
        }
        case GarmentFabricPattern::TwillWeave: {
            const float diag = 0.5f + 0.5f * std::sin(2.0f * kPi * (u + v) * 0.5f);
            const float ribs = 0.5f + 0.5f * std::cos(2.0f * kPi * (u - v));
            return 0.45f + 0.35f * diag + 0.20f * ribs;
        }
        case GarmentFabricPattern::KnitStitch: {
            const float row = std::floor(v);
            const float fx = fract(u + 0.5f * std::fmod(row, 2.0f)) - 0.5f;
            const float fy = fract(v) - 0.5f;
            const float loopX = 1.0f - std::min(1.0f, std::abs(fx) * 2.0f);
            const float loopY = std::cos(kPi * fy);
            return 0.45f + 0.40f * loopX * (0.55f + 0.45f * loopY) +
                   0.08f * std::sin(kPi * fx);
        }
        case GarmentFabricPattern::RibKnit: {
            const float rib = 0.5f + 0.5f * std::cos(2.0f * kPi * u);
            const float stitch = 0.5f + 0.5f *
                std::sin(2.0f * kPi * v * 0.35f + 0.3f * rib);
            return 0.35f + 0.45f * rib + 0.12f * stitch;
        }
        case GarmentFabricPattern::SyntheticWeave: {
            const float weave = std::sin(2.0f * kPi * u) *
                                std::sin(2.0f * kPi * v);
            const float fine = 0.5f + 0.5f *
                std::sin(2.0f * kPi * (u + v) * 2.0f);
            return 0.5f + 0.16f * weave + 0.10f * fine;
        }
        case GarmentFabricPattern::LeatherGrain: {
            const float grain = cellularGrain(x, y, scale);
            const float crease = 1.0f - std::min(1.0f, grain * 2.2f);
            const float noise = valueNoise(x * scale * 3.0f,
                                           y * scale * 3.0f, 0x51ed270bu);
            return std::clamp(0.25f + 0.45f * (1.0f - crease) +
                                  0.25f * noise, 0.0f, 1.0f);
        }
        case GarmentFabricPattern::FibreIrregularity: {
            const float large = valueNoise(x * scale * 0.4f, y * scale * 1.8f,
                                           0x27d4eb2fu);
            const float fine = valueNoise(x * scale * 2.4f, y * scale * 0.8f,
                                          0x165667b1u);
            const float fuzz = valueNoise(x * scale * 7.0f, y * scale * 7.0f,
                                          0x9e3779b9u);
            return std::clamp(0.35f + 0.30f * large + 0.22f * fine +
                                  0.13f * fuzz, 0.0f, 1.0f);
        }
        case GarmentFabricPattern::Count:
            break;
    }
    return 0.5f;
}

struct HeightSample {
    float height = 0.5f;
};

HeightSample samplePattern(GarmentFabricPattern pattern, float u, float v,
                           float scale, float orientationDeg) {
    const float angle = orientationDeg * kPi / 180.0f;
    const float c = std::cos(angle);
    const float s = std::sin(angle);
    const float x = c * u - s * v;
    const float y = s * u + c * v;
    return {std::clamp(patternHeight(pattern, x, y, scale), 0.0f, 1.0f)};
}

float patternRoughnessVariation(GarmentFabricPattern pattern, float height,
                                float u, float v) {
    const float base = (height - 0.5f) * 1.5f;
    switch (pattern) {
        case GarmentFabricPattern::LeatherGrain:
            return std::clamp(base * 0.8f + 0.18f *
                (valueNoise(u * 23.0f, v * 23.0f, 0x7f4a7c15u) - 0.5f),
                -1.0f, 1.0f);
        case GarmentFabricPattern::FibreIrregularity:
            return std::clamp(base + 0.20f *
                (valueNoise(u * 31.0f, v * 17.0f, 0x3c6ef372u) - 0.5f),
                -1.0f, 1.0f);
        default:
            return std::clamp(base, -1.0f, 1.0f);
    }
}

}  // namespace

void GarmentTextilePatternEvaluator::evaluate(
    GarmentFabricPattern pattern, float u, float v, float scale,
    float orientationDeg, float contrast, float& outHeight,
    float& outNormalX, float& outNormalY, float& outRoughnessVariation,
    float& outColorVariation, float& outAo) {
    const float safeScale = std::max(0.01f, std::isfinite(scale) ? scale : 1.0f);
    const float safeContrast =
        std::clamp(std::isfinite(contrast) ? contrast : 0.0f, 0.0f, 2.0f);
    const HeightSample center =
        samplePattern(pattern, u, v, safeScale, orientationDeg);
    const float eps = 0.25f / safeScale;
    const float hx0 = samplePattern(pattern, u - eps, v, safeScale,
                                    orientationDeg).height;
    const float hx1 = samplePattern(pattern, u + eps, v, safeScale,
                                    orientationDeg).height;
    const float hy0 = samplePattern(pattern, u, v - eps, safeScale,
                                    orientationDeg).height;
    const float hy1 = samplePattern(pattern, u, v + eps, safeScale,
                                    orientationDeg).height;
    outHeight = center.height;
    const float dhdx = (hx1 - hx0) / (2.0f * eps);
    const float dhdy = (hy1 - hy0) / (2.0f * eps);
    const float norm = std::max(1.0e-4f, safeScale * 0.03f);
    outNormalX = std::clamp(-dhdx * norm * safeContrast, -1.0f, 1.0f);
    outNormalY = std::clamp(-dhdy * norm * safeContrast, -1.0f, 1.0f);
    outRoughnessVariation =
        std::clamp(patternRoughnessVariation(pattern, center.height, u, v) *
                       safeContrast,
                   -1.0f, 1.0f);
    outColorVariation =
        std::clamp((center.height - 0.5f) * 1.2f * safeContrast, -1.0f, 1.0f);
    outAo = std::clamp(1.0f - (1.0f - center.height) * 0.35f * safeContrast,
                       0.0f, 1.0f);
}

void GarmentTextilePatternEvaluator::evaluateWear(
    float u, float v, float scale, float wearAmount, float fadeAmount,
    float& outWear, float& outFade, float& outStitch) {
    const float safeScale = std::max(0.01f, std::isfinite(scale) ? scale : 1.0f);
    const float wear = std::clamp(std::isfinite(wearAmount) ? wearAmount : 0.0f,
                                  0.0f, 1.0f);
    const float fade = std::clamp(std::isfinite(fadeAmount) ? fadeAmount : 0.0f,
                                  0.0f, 1.0f);
    const float patches = valueNoise(u * safeScale * 0.15f,
                                     v * safeScale * 0.15f, 0x6a09e667u);
    const float edges = valueNoise(u * safeScale * 0.8f,
                                   v * safeScale * 0.8f, 0xbb67ae85u);
    outWear = std::clamp(wear * std::max(0.0f, patches - 0.35f) * 1.6f,
                         0.0f, 1.0f);
    outFade = std::clamp(fade * (0.35f + 0.65f * edges), 0.0f, 1.0f);
    // Reusable stitch dash pattern (no thread geometry): narrow periodic dashes.
    const float dash = fract(v * safeScale * 0.5f);
    const float across = std::abs(fract(u * safeScale * 0.5f) - 0.5f);
    outStitch = (dash < 0.55f && across < 0.08f) ? 1.0f : 0.0f;
}

float GarmentTextilePatternEvaluator::detailLodWeight(float distanceMeters,
                                                      float detailScale) {
    const float scale = std::clamp(std::isfinite(detailScale) ? detailScale
                                                              : 1.0f,
                                   0.25f, 3.0f);
    const float d = std::max(0.0f, std::isfinite(distanceMeters)
                                       ? distanceMeters : 0.0f);
    const float nearDistance = 0.8f * scale;
    const float farDistance = 14.0f * scale;
    const float t = std::clamp((d - nearDistance) /
                                   std::max(0.01f, farDistance - nearDistance),
                               0.0f, 1.0f);
    const float smooth = t * t * (3.0f - 2.0f * t);
    return 1.0f - 0.75f * smooth;
}

float GarmentTextilePatternEvaluator::detailNormalScale(float distanceMeters,
                                                        float detailScale) {
    return detailLodWeight(distanceMeters, detailScale);
}
