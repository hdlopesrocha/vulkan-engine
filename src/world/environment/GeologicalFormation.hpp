#pragma once

#include <cstddef>
#include <cstdint>

#include <glm/glm.hpp>

#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/world/environment/EnvironmentFieldConfig.hpp"
#include "src/world/environment/GeologicalFormationSample.hpp"

// Scene-local deterministic geological formation evaluator. It describes four
// coherent spatial bands (regional structure, major formations, medium
// geological detail, fine surface structure) using shared world-space
// functions. It is owned or shared by GeologicalTerrainSurface and
// EnvironmentalField; it is immutable after construction and has no global
// state. The object only evaluates formation offsets/metadata; the terrain
// wrapper applies the vertical offset and recomputes the conservative
// TerrainColumnGrid slope envelope.
class GeologicalFormation {
public:
    GeologicalFormation();
    GeologicalFormation(const EnvironmentFieldConfig& environmentConfig,
                        const BoundingBox& mapBounds,
                        float columnStepMeters);

    bool valid() const { return valid_; }
    const EnvironmentFieldConfig& environmentConfig() const {
        return config_;
    }
    const GeologicalFormationConfig& config() const {
        return config_.formation;
    }
    int effectiveRefinementBandCount() const {
        return valid_ ? config_.formation.effectiveRefinementLevel() : 0;
    }
    const glm::vec3& beddingNormal() const { return beddingNormal_; }

    // Bake-time horizontal displacement applied to the base generator sample
    // coordinates. Zero outside the map, near map edges, or when disabled.
    glm::vec2 horizontalWarpAt(float x, float z) const;

    // Vertical formation displacement (metres) at world (x,z). baseHeightMeters
    // is the pre-formation height used for the strata/layer coordinate. Returns
    // finite values and zero when disabled or invalid.
    float heightOffsetAt(float x, float z, float baseHeightMeters) const;

    // Formation metadata at world (x,z), using surfaceHeightMeters for the
    // analytic strata layer coordinate. Returns neutral defaults when disabled.
    GeologicalFormationSample sample(float x, float z,
                                     float surfaceHeightMeters) const;

    // Analytic layer identifier (0..15) at a surface point.
    std::uint8_t layerIdAt(float x, float elevation, float z) const;

    // Approximate owned memory (the evaluator stores only value fields).
    std::size_t memoryBytes() const { return sizeof(*this); }

private:
    struct Fields;
    Fields computeFields(float x, float z) const;
    float layerHardness(std::uint64_t layer) const;

    EnvironmentFieldConfig config_;
    BoundingBox bounds_;
    float columnStep_ = 16.0f;
    glm::vec3 beddingNormal_{0.0f, 1.0f, 0.0f};
    std::uint32_t seed_ = 0x5F1B0A21u;
    float strataThicknessMeters_ = 24.0f;
    float lambda0_ = 4096.0f;
    float lambda1_ = 1024.0f;
    float lambda2_ = 256.0f;
    float lambda3_ = 64.0f;
    float baseStrike_ = 0.0f;
    float warpWavelengthMeters_ = 2048.0f;
    float warpAmplitudeMeters_ = 0.0f;
    float warpEdgeFadeMeters_ = 256.0f;
    bool valid_ = false;
};
