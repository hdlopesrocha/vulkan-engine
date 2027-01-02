#pragma once

#include <array>
#include <cstddef>
#include <vector>

#include <glm/glm.hpp>

#include "src/geometry/sdf/core/SignedDistanceFunction.hpp"
#include "src/world/planetary/MoonTerrainCrater.hpp"
#include "src/world/planetary/MoonTerrainParameters.hpp"

// Deterministic procedural lunar surface as a pure Moon-local signed distance
// field. The field is a radial graph over the sphere:
//
//   f(p) = (|p| - R_moon - h(normalize(p))) / L
//
// where h combines lowland/maria basins, highlands, ridged mountains, bounded
// deterministic impact craters (bowl depression + raised rim), broad surface
// roughness and fine-scale displacement, all evaluated from MoonTerrainSdf's
// own deterministic hash seed and existing CPU Perlin noise. Dividing by the
// conservative Lipschitz factor L guarantees |grad f| <= 1, so existing sphere
// tracing, octree half-diagonal pruning and SDF corner interpolation remain
// valid. No triangle mesh is generated or consulted.
class MoonTerrainSdf : public SignedDistanceFunction {
public:
    explicit MoonTerrainSdf(const MoonTerrainParameters& parameters = {});

    float distance(const glm::vec3& p) const override;
    ContainmentType check(const BoundingCube& cube) const override;
    bool isContained(const BoundingCube& cube) const override;

    // Surface elevation in metres above the reference sphere along `direction`
    // (a non-unit direction is normalized).
    float elevationAtDirection(const glm::vec3& direction) const;
    float surfaceRadiusAtDirection(const glm::vec3& direction) const;
    glm::vec3 surfacePointAtDirection(const glm::vec3& direction) const;

    const MoonTerrainParameters& parameters() const { return parameters_; }
    const std::vector<MoonTerrainCrater>& craters() const { return craters_; }
    float baseRadiusMeters() const { return baseRadius_; }
    float maxReliefMeters() const { return maxAbsRelief_; }
    float minReliefMeters() const { return -maxAbsRelief_; }
    float maxSlopeBound() const { return maxSlope_; }
    float lipschitzFactor() const { return lipschitzFactor_; }

private:
    struct NoiseOctave {
        float frequency = 1.0f;
        float amplitude = 0.0f;
        glm::vec3 offset{0.0f};
    };

    float craterElevation(const glm::vec3& unitDirection) const;
    float noiseFbm(const glm::vec3& unitDirection,
                   const std::vector<NoiseOctave>& octaves) const;
    float ridgeFbm(const glm::vec3& unitDirection,
                   const std::vector<NoiseOctave>& octaves) const;
    void buildCraters();
    void buildNoiseAndSlopeBounds();

    MoonTerrainParameters parameters_{};
    float baseRadius_ = 1737400.0f;
    float maxAbsRelief_ = 0.0f;
    float maxSlope_ = 0.0f;
    float lipschitzFactor_ = 1.0f;
    std::vector<MoonTerrainCrater> craters_;
    std::vector<NoiseOctave> baseOctaves_;
    std::vector<NoiseOctave> ridgeOctaves_;
    std::vector<NoiseOctave> fineOctaves_;
    glm::vec3 mareOffset_{0.0f};
    float mareBiasMeters_ = -1100.0f;
};
