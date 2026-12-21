#pragma once

#include <string>

// Geographic hemisphere used to interpret the profile latitude and seasonal
// daylight behaviour. Equatorial keeps the signed latitude as authored near the
// equator and avoids forcing a polar seasonal inversion.
enum class ClimateHemisphere { Northern = 0, Southern, Equatorial, Count };

inline constexpr const char* kClimateHemisphereNames[] = {
    "North", "South", "Equatorial"};
inline constexpr int kClimateHemisphereCount =
    static_cast<int>(ClimateHemisphere::Count);

const char* climateHemisphereName(ClimateHemisphere value);
bool climateHemisphereFromName(const std::string& name, ClimateHemisphere& out);
