#pragma once

#include <glm/glm.hpp>

#include "src/world/planetary/EarthSurfaceClass.hpp"

// One deterministic procedural Earth surface sample in planet-fixed
// coordinates. `elevationMeters` is relative to the ~6,371 km reference
// sphere (negative below sea level), `surfacePoint` lies on the zero set of
// EarthTerrainSdf, `normal` is the stable outward unit surface normal and
// `surfaceClass` is the land/ocean/biome material id. All values are
// procedural: no measured Earth dataset is loaded or implied.
struct EarthSurfaceSample {
    float elevationMeters = 0.0f;
    float surfaceRadiusMeters = 6371000.0f;
    glm::vec3 surfacePoint{0.0f, 0.0f, 6371000.0f};
    glm::vec3 normal{0.0f, 0.0f, 1.0f};
    EarthSurfaceClass surfaceClass = EarthSurfaceClass::Ocean;
    bool isLand = false;
    bool isWater = true;
    float waterDepthMeters = 0.0f;
    float moisture = 0.5f;
};
