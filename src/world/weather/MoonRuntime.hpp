#pragma once

#include <glm/glm.hpp>

#include "src/world/weather/MoonSettings.hpp"

struct AtmosphereSettings;

namespace weather {

// Per-frame CPU-derived Moon state shared by SkyUniform (sky/equirect/clouds/
// post), UniformObject::moonLight (terrain/vegetation/water) and the Moon tab
// readouts. The physical direction is authoritative for Moonlight and shadows;
// the apparent direction is the refraction-lifted visual direction. The
// artistic magnification is applied only to the disc/halo size and never enters
// the radiometric Moonlight formula.
struct MoonRuntime {
    glm::vec3 physicalDirection{0.0f, 0.0f, 1.0f}; // scene -> Moon (unit)
    glm::vec3 apparentDirection{0.0f, 0.0f, 1.0f}; // refraction-lifted sky direction
    glm::vec3 lightDirection{0.0f, 0.0f, -1.0f};  // Moon -> scene (lighting convention)
    float elevationDeg = 0.0f;
    float apparentElevationDeg = 0.0f;
    float currentDistanceKm = kMoonMeanDistanceKm;
    // Double-precision Earth->Moon orbital state derived from the same
    // sanitized MoonSettings orbit phase/distance fields above; used by the
    // multi-scale planetary coordinate layer without re-deriving the orbit.
    double physicalDistanceMeters = static_cast<double>(kMoonMeanDistanceKm) * 1000.0;
    glm::dvec3 relativeEarthCentredMeters{0.0};
    float physicalAngularRadiusRad = 0.0f;
    float physicalAngularDiameterDeg = 0.0f;
    float apparentMagnification = 1.0f;
    float apparentAngularDiameterDeg = 0.0f;
    float phaseAngleRad = 0.0f;
    float illuminatedFraction = 0.0f;
    float phaseFactor = 0.0f;
    float waxingSign = 0.0f; // >0 waxing, <0 waning
    float refractionOffsetRad = 0.0f;
    float verticalCompression = 1.0f; // 1 = round, <1 = vertically flattened
    float haze01 = 0.0f;
    float atmosphericTransmittanceLuma = 1.0f;
    glm::vec3 atmosphericTransmittance{1.0f};
    bool moonlightEnabled = false;
    bool castShadows = false;
    glm::vec3 moonlightColor{0.0f}; // final linear lunar radiance (rgb)
    float moonlightIntensity = 0.0f; // luminance of moonlightColor (debug/UI)
    float shadowSoftness = 16.0f;
    bool haloEnabled = false;
    float haloIntensity = 0.0f;
    float haloRadiusRad = 0.0f;
};

// Single calibration constant for engine-exposure Moonlight radiance. Full
// Moon at mean distance with default brightness and atmosphere gives roughly
// 0.55 * phase * atmosphericTransmittance * color.
inline constexpr float kMoonlightCalibration = 0.55f;

MoonRuntime computeMoonRuntime(const MoonSettings& moon,
                               const glm::vec3& sunDirToMoon,
                               const AtmosphereSettings& atmosphere);

// Human-readable phase name derived from the runtime geometry (for the Moon
// widget readout and debug logs).
const char* moonPhaseName(const MoonRuntime& runtime);

} // namespace weather

