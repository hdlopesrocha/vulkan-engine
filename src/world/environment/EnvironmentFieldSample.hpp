#pragma once

#include <cstdint>

#include <glm/glm.hpp>

#include "src/world/environment/EnvironmentProperty.hpp"
#include "src/world/environment/GeologicalClass.hpp"
#include "src/world/environment/GeologicalFormationSample.hpp"
#include "src/world/environment/SoilClass.hpp"
#include "src/world/hydrology/HydrologySample.hpp"
#include "src/world/climate/ClimateSample.hpp"

// Value sampled at one world XZ position. Units:
//   elevationMeters           world metres (same value as HeightFunction)
//   slope                     |grad_xz H|, dimensionless rise/run (>= 0)
//   normal                    unit upward surface normal
//   aspectRadians             steepest-descent azimuth from +X toward +Z in
//                             [0, 2*pi); 0 on flat terrain
//   curvaturePerMeter         signed mean curvature, 1/m; positive in
//                             concave-up valleys/bowls, negative on convex ridges
//   ridgeScore / valleyScore  [0,1] curvature-derived morphology scores
//   rockExposure              [0,1] exposed-bedrock fraction estimate
//   lithologyId               0..7 deterministic layer id (not a material id)
//   rockHardness              [0,1], 1 = resistant
//   soilDepthMeters           [0, maxSoilDepthMeters]
//   moisture                  [0,1] static terrain/soil/water baseline; not a
//                             live weather simulation
// properties lists which outputs were requested/computed. Unrequested outputs
// remain default-initialized and must not be interpreted by consumers.
struct EnvironmentFieldSample {
    float elevationMeters = 0.0f;
    float slope = 0.0f;
    glm::vec3 normal{0.0f, 1.0f, 0.0f};
    float aspectRadians = 0.0f;
    float curvaturePerMeter = 0.0f;
    float ridgeScore = 0.0f;
    float valleyScore = 0.0f;
    GeologicalClass geologicalClass = GeologicalClass::Unknown;
    float rockExposure = 0.0f;
    std::uint8_t lithologyId = 0u;
    float rockHardness = 0.5f;
    SoilClass soilClass = SoilClass::Bedrock;
    float soilDepthMeters = 0.0f;
    float moisture = 0.0f;
    // Phase 2 formation metadata: neutral/Unknown when formation is disabled
    // or its properties were not requested.
    GeologicalFormationSample geologicalFormation;
    // Phase 5 hydrology-derived sample (neutral defaults when no hydrology
    // field is attached to the EnvironmentalField).
    HydrologySample hydrology;
    bool hydrologyAvailable = false;
    // Phase 8 climate-derived sample (neutral defaults when no ClimateField
    // is attached to the EnvironmentalField).
    ClimateSample climate;
    bool climateAvailable = false;
    EnvironmentProperty properties = EnvironmentProperty::None;

    bool operator==(const EnvironmentFieldSample&) const = default;
};
