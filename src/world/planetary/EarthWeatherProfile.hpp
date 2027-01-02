#pragma once

#include <glm/glm.hpp>

#include "src/world/planetary/EarthWeatherState.hpp"

// Continuous deterministic weather modulation derived from an
// EarthWeatherState (or a fractional interpolation of two adjacent states).
// It never stores generated cloud volumes or caches; it only scales the live
// WeatherSystem-authored atmosphere/cloud parameters.
struct EarthWeatherProfile {
    float cloudCoverageScale = 1.0f;
    float cloudDensityScale = 1.0f;
    float cloudAltitudeOffsetMeters = 0.0f;
    float hazeScale = 1.0f;
    float storminess = 0.0f;
    float precipitation = 0.0f;
    float sunIntensityScale = 1.0f;
    glm::vec3 sunTint{1.0f};
    float ambientScale = 1.0f;
    float windScale = 1.0f;

    bool operator==(const EarthWeatherProfile& other) const {
        return cloudCoverageScale == other.cloudCoverageScale &&
               cloudDensityScale == other.cloudDensityScale &&
               cloudAltitudeOffsetMeters == other.cloudAltitudeOffsetMeters &&
               hazeScale == other.hazeScale &&
               storminess == other.storminess &&
               precipitation == other.precipitation &&
               sunIntensityScale == other.sunIntensityScale &&
               sunTint == other.sunTint &&
               ambientScale == other.ambientScale &&
               windScale == other.windScale;
    }
    bool operator!=(const EarthWeatherProfile& other) const {
        return !(*this == other);
    }
};

EarthWeatherProfile earthWeatherProfile(EarthWeatherState state);
EarthWeatherProfile lerpEarthWeatherProfile(const EarthWeatherProfile& a,
                                            const EarthWeatherProfile& b,
                                            float t);
// Evaluates a fractional state coordinate [0, Count-1] by linearly blending
// the two adjacent discrete profiles (continuous, deterministic, seek-safe).
EarthWeatherProfile evaluateEarthWeatherProfile(float stateCoordinate);
