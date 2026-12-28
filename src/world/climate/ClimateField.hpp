#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/math/HeightFunction.hpp"
#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/world/climate/ClimateConfig.hpp"
#include "src/world/climate/ClimateQueryState.hpp"
#include "src/world/climate/ClimateRenderSettings.hpp"
#include "src/world/climate/ClimateSample.hpp"

class HydrologyField;
struct HydrologyRunoffInput;

// Deterministic, scene-local, CPU-baked spatial climate field over the
// existing terrain height surface. Static terrain-dependent fields (elevation,
// slope/normal, prevailing-wind orographic/rain-shadow factors, wind exposure,
// water proximity) are baked once on a world-space grid; season, weather and
// temporary overrides are evaluated analytically in O(1) samples without a
// rebake. Queries are chunk/LOD-independent, deterministic and finite outside
// the bounds (clamped boundary). This is a procedural climate approximation,
// not a meteorological or fluid simulation and owns no GPU resources.
class ClimateField {
public:
    ClimateField();
    ClimateField(std::shared_ptr<const HeightFunction> terrain,
                 const BoundingBox& bounds, float waterLevelMeters,
                 const ClimateConfig& config,
                 const HydrologyField* hydrology = nullptr);

    bool valid() const { return valid_; }
    const ClimateConfig& config() const { return config_; }
    const BoundingBox& bounds() const { return bounds_; }
    float waterLevelMeters() const { return waterLevel_; }
    float cellStepMeters() const { return step_; }
    int gridWidth() const { return cols_; }
    int gridHeight() const { return rows_; }
    std::size_t cellCount() const { return heights_.size(); }

    ClimateQueryState queryFromConfig() const;

    // Samples using the field's baked configuration query.
    bool sample(float x, float z, ClimateSample& out) const;
    // Samples with explicit runtime season/weather/overrides (no rebake).
    bool sample(float x, float z, const ClimateQueryState& query,
                ClimateSample& out) const;

    // Builds normalized climate runoff/soil-moisture inputs for a hydrology
    // grid of the same world bounds/resolution. Returns false when disabled,
    // invalid or dimensions are inconsistent.
    bool buildHydrologyRunoffInput(int gridCols, int gridRows,
                                   float cellStepMeters,
                                   const glm::vec2& gridOriginXZ,
                                   const ClimateQueryState& query,
                                   HydrologyRunoffInput& out) const;

    // Compact per-frame shading/SDF parameters for existing snow/wetness.
    ClimateRenderSettings renderSettings(const ClimateQueryState& query) const;

    // Precomputed summary readouts from the baked field (config query).
    float meanTemperatureC() const { return summaryMeanTemperatureC_; }
    float meanPrecipitationMmPerYear() const {
        return summaryMeanPrecipitationMmPerYear_;
    }
    float meanRainShadow() const { return summaryMeanRainShadow_; }
    float meanWindExposure() const { return summaryMeanWindExposure_; }
    float meanSnowlineMeters() const { return summaryMeanSnowlineMeters_; }
    std::size_t memoryBytes() const;

private:
    void build(std::shared_ptr<const HeightFunction> terrain,
               const HydrologyField* hydrology);
    void summarize();

    ClimateConfig config_;
    BoundingBox bounds_;
    float waterLevel_ = 0.0f;
    float step_ = 64.0f;
    int cols_ = 0;
    int rows_ = 0;
    bool valid_ = false;

    std::vector<float> heights_;
    std::vector<float> slope_;
    std::vector<float> normalX_;
    std::vector<float> normalY_;
    std::vector<float> normalZ_;
    std::vector<float> windward_;
    std::vector<float> rainShadow_;
    std::vector<float> windExposure_;
    std::vector<float> waterProximity_;

    float minHeight_ = 0.0f;
    float maxHeight_ = 0.0f;
    float relief_ = 1.0f;

    float summaryMeanTemperatureC_ = 0.0f;
    float summaryMeanPrecipitationMmPerYear_ = 0.0f;
    float summaryMeanRainShadow_ = 0.0f;
    float summaryMeanWindExposure_ = 0.0f;
    float summaryMeanSnowlineMeters_ = 0.0f;
};
