#pragma once

#include <glm/glm.hpp>

#include "src/core/io/GeoJsonValue.hpp"

// Scene-level artistic controls for the reusable stadium procedural weathering
// hook. Packed into the three unused words of UniformObject.surfaceRuntime
// (uvec4 @2288: x remains the geometric Surface Effects gate) so no GPU layout
// or ProceduralTextureParamsGpu field changes. Defaults are subtle; every
// control is clampable to [0,1] and the shader fades detail with the existing
// Nyquist pixel-footprint budget.
struct StadiumWeatherControls {
    bool enabled = true;
    float intensity = 0.55f;
    float dust = 0.38f;
    float dirt = 0.35f;
    float moisture = 0.32f;
    float rain = 0.28f;
    float sun = 0.42f;
    float oxidation = 0.35f;
    float scratches = 0.30f;
    float wear = 0.38f;
    float variation = 0.50f;

    static StadiumWeatherControls defaults();
    // Reads the optional sceneConfiguration.proceduralWeathering object.
    // Missing fields keep defaults; invalid types leave the defaults intact.
    bool load(const geojson::Value& block);
    void sanitize();
    // Returns (surfaceRuntime.y, .z, .w) packed 8-bit controls plus flags.
    glm::uvec3 packedYZW() const;
};
