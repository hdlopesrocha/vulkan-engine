#pragma once

// Stable physical identity for a celestial body supported by the multi-scale
// coordinate foundation. The identifiers never change with camera distance,
// reference frame or representation tier.
enum class PlanetaryBodyId {
    Earth = 0,
    Moon = 1,
};

// Physical reference radii in metres. Earth starts as a sphere (6,371 km);
// the Moon uses the same 1,737.4 km radius as kMoonRadiusKm in MoonSettings.
inline constexpr double kEarthPhysicalRadiusMeters = 6371000.0;
inline constexpr double kMoonPhysicalRadiusMeters = 1737400.0;

const char* planetaryBodyIdName(PlanetaryBodyId id);
bool planetaryBodyIdFromName(const char* name, PlanetaryBodyId& out);
