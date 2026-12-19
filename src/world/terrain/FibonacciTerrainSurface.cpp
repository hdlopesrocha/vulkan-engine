#include "src/world/terrain/FibonacciTerrainSurface.hpp"

#include <algorithm>
#include <cmath>

#include <stb/stb_perlin.h>

FibonacciTerrainSurface::FibonacciTerrainSurface()
    : FibonacciTerrainSurface(FibonacciTerrainParameters{}) {}

FibonacciTerrainSurface::FibonacciTerrainSurface(
    const FibonacciTerrainParameters& parameters)
    : SignedDistanceFunction(
          glm::vec3(0.0f, parameters.validated().baseElevation, 0.0f),
          Transformation()),
      params_(parameters.validated()),
      network_(params_, glm::vec2(0.0f)) {
    fallbackSlopeBound_ = computeFallbackSlopeBound();
}

FibonacciTerrainSurface::FibonacciTerrainSurface(
    const FibonacciTerrainParameters& parameters,
    const BoundingBox& mapBounds,
    float columnStep)
    : SignedDistanceFunction(
          glm::vec3(
              mapBounds.getCenter().x,
              parameters.validated().baseElevation,
              mapBounds.getCenter().z),
          Transformation()),
      params_(parameters.validated()),
      network_(params_,
               glm::vec2(mapBounds.getCenter().x, mapBounds.getCenter().z)) {
    fallbackSlopeBound_ = computeFallbackSlopeBound();
    const float step = columnStep > 0.0f
        ? columnStep
        : params_.columnSamplingResolution;
    grid_.bake(mapBounds, step, *this);
}

float FibonacciTerrainSurface::openFieldMask(float x, float z) const {
    if (!(params_.biomeInfluence > 0.0f)) return 0.0f;
    const float f = std::max(params_.flattenBiomeScale, 1.0e-8f);
    const float seed = params_.flattenBiomeSeed;
    const float ox = seed * 137.31f;
    const float oz = -seed * 73.17f;
    const float n0 = stb_perlin_noise3(x * f + ox, seed * 0.37f,
                                      z * f + oz, 0, 0, 0);
    const float n1 = stb_perlin_noise3(x * f * 2.03f - ox * 0.7f,
                                      seed * 0.71f + 11.3f,
                                      z * f * 2.03f + oz * 0.5f, 0, 0, 0);
    const float n2 = stb_perlin_noise3(x * f * 4.11f + 31.7f,
                                      seed * 0.19f - 7.9f,
                                      z * f * 4.11f - 19.3f, 0, 0, 0);
    const float n = std::clamp(0.60f * n0 + 0.28f * n1 + 0.12f * n2,
                               -1.0f, 1.0f);
    const float value = std::clamp(0.5f + 0.5f * n, 0.0f, 1.0f);
    const float blend = std::max(params_.flattenBiomeBlend, 1.0e-4f);
    const float lo = params_.flattenBiomeThreshold - blend;
    const float hi = params_.flattenBiomeThreshold + blend;
    const float t = std::clamp((value - lo) / std::max(hi - lo, 1.0e-5f),
                               0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

float FibonacciTerrainSurface::finalizeTopHeight(float x, float z,
                                                 float rawHeight) const {
    float height = std::min(rawHeight, params_.maxHeight);
    const float influence = std::clamp(params_.biomeInfluence, 0.0f, 1.0f);
    if (influence <= 0.0f) return height;
    const float waterLevel = params_.waterLevel;
    if (height > waterLevel) {
        const float field = openFieldMask(x, z) * influence;
        if (field > 0.0f) {
            const float target = waterLevel + params_.flattenTargetOffset;
            const float edge = std::max(params_.flattenEdgeSoftness, 0.0f);
            const float rise = edge > 1.0e-4f
                ? std::clamp((height - waterLevel) / edge, 0.0f, 1.0f)
                : 1.0f;
            const float blend = field * rise * rise * (3.0f - 2.0f * rise);
            height = height + (target - height) * blend;
        }
    }
    return std::min(height, params_.maxHeight);
}

float FibonacciTerrainSurface::getHeightAt(float x, float z) const {
    if (!grid_.empty()) {
        float height = 0.0f;
        if (grid_.heightAt(x, z, height)) return height;
    }
    return finalizeTopHeight(x, z, network_.heightAt(x, z));
}

float FibonacciTerrainSurface::computeFallbackSlopeBound() const {
    // Sum of conservative per-curve slope magnitudes plus the valley carve:
    // larger than any local derivative so the unbaked/outside-grid fallback
    // never overestimates distance. Default bounded scenes use the much
    // tighter baked grid slope envelope instead.
    const float minWidth = std::max(params_.minimumFeatureWidth, 1.0f);
    float bound = std::max(
        4.0f,
        params_.valleyDepth * params_.amplitude /
            std::max(params_.valleyWidth, minWidth));
    for (const FibonacciTerrainCurve& curve : network_.curves()) {
        const float width = std::max(curve.width, minWidth);
        bound += 6.0f * curve.amplitude * params_.amplitude / width;
    }
    return std::isfinite(bound) ? bound : 1.0e4f;
}

float FibonacciTerrainSurface::fallbackSlopeBound() const {
    if (grid_.hasSlopeBounds()) {
        return grid_.globalMaxSlope() + 1.0f;
    }
    return fallbackSlopeBound_;
}

float FibonacciTerrainSurface::distance(const glm::vec3& p) const {
    if (!grid_.empty()) {
        float height = 0.0f;
        float slope = 0.0f;
        if (grid_.columnAt(p.x, p.z, height, slope)) {
            const float gap = p.y - height;
            const float scaled =
                std::abs(gap) / std::sqrt(1.0f + slope * slope);
            const float magnitude = std::min(scaled, grid_.probeRadius());
            return gap >= 0.0f ? magnitude : -magnitude;
        }
    }

    // Unbounded construction or a query outside the baked map rectangle: use
    // the raw height function with a conservative global slope bound. The
    // Open World scene clips the heightfield with the map box, so this outside
    // fallback never leaves a hole inside the scene domain.
    const float height = finalizeTopHeight(p.x, p.z, network_.heightAt(p.x, p.z));
    const float slope = fallbackSlopeBound();
    const float radius = grid_.empty()
        ? 4.0f * std::max(params_.columnSamplingResolution, 1.0f)
        : grid_.probeRadius();
    const float gap = p.y - height;
    const float scaled = std::abs(gap) / std::sqrt(1.0f + slope * slope);
    const float magnitude = std::min(scaled, radius);
    return gap >= 0.0f ? magnitude : -magnitude;
}

ContainmentType FibonacciTerrainSurface::check(const BoundingCube& cube) const {
    (void)cube;
    return ContainmentType::Intersects;
}

bool FibonacciTerrainSurface::isContained(const BoundingCube& cube) const {
    (void)cube;
    return false;
}
