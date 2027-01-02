#pragma once

// Deterministic Animation Lab / headless parameter overrides for the Earth
// planetary atmosphere and cloud system. All fields default to the neutral
// authored/WeatherSystem-driven state; negative sentinels select automatic
// values. No generated cloud volume, GPU buffer or atmospheric cache lives
// here.
struct EarthAtmosphereOverrides {
    float atmosphereDensityScale = 1.0f;
    float visibilityKm = -1.0f;       // < 0 uses AtmosphereSettings::visibilityKm
    float cloudCoverageScale = 1.0f;
    float cloudAltitudeOffsetMeters = 0.0f;
    float cloudDensityScale = 1.0f;
    float weatherState = -1.0f;       // < 0 no explicit Earth weather state

    bool operator==(const EarthAtmosphereOverrides& other) const {
        return atmosphereDensityScale == other.atmosphereDensityScale &&
               visibilityKm == other.visibilityKm &&
               cloudCoverageScale == other.cloudCoverageScale &&
               cloudAltitudeOffsetMeters == other.cloudAltitudeOffsetMeters &&
               cloudDensityScale == other.cloudDensityScale &&
               weatherState == other.weatherState;
    }
    bool operator!=(const EarthAtmosphereOverrides& other) const {
        return !(*this == other);
    }
};
