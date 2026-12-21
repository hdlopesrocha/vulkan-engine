#pragma once

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/terrain/FibonacciTerrainParameters.hpp"
#include "src/world/terrain/OpenWorldSurface.hpp"
#include "src/world/terrain/OpenWorldTerrainAlgorithm.hpp"

// Per-Open-World-scene terrain selection and independent parameter blocks.
// The default constructor initializes ClassicFbm from
// OpenWorldTerrainConfig::terrainParameters() and FibonacciCurves from
// OpenWorldTerrainConfig::fibonacciParameters(), so Classic fBM remains the
// default and existing Open World terrain is unchanged. Editing one algorithm
// block never modifies the other block.
struct OpenWorldTerrainSettings {
    OpenWorldTerrainAlgorithm algorithm = OpenWorldTerrainAlgorithm::ClassicFbm;
    OpenWorldSurface::Parameters classicFbm;
    FibonacciTerrainParameters fibonacci;

    OpenWorldTerrainSettings();

    // Clamps/repairs non-finite or out-of-range values in both blocks without
    // altering valid defaults. FibonacciCurves is validated independently.
    void sanitize();

    // `.vkscene` terrainConfiguration JSON codec. Read applies any present
    // fields over the current defaults, then sanitizes; Write emits both
    // independent algorithm blocks deterministically.
    void readConfiguration(const geojson::Value& node);
    geojson::Value writeConfiguration() const;
};
