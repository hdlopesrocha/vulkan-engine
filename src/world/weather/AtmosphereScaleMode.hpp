#pragma once

#include <string>

// Operating scale for the atmosphere/sky model.
//   LocalWorld  = existing flat local-world path (legacy compatibility;
//                 physical LUT still sampled with the current spherical bake,
//                 analytic flat fog/aerial perspective unchanged)
//   PlanetScale = curvature-aware spherical shell geometry for sky/horizon/
//                 space transition with configurable planet radius and
//                 atmosphere thickness (terrain renderer unchanged).
enum class AtmosphereScaleMode : int {
    LocalWorld = 0,
    PlanetScale = 1,
    Count
};

inline constexpr int kAtmosphereScaleModeCount =
    static_cast<int>(AtmosphereScaleMode::Count);

const char* atmosphereScaleModeName(AtmosphereScaleMode mode);
const char* atmosphereScaleModeDisplayName(AtmosphereScaleMode mode);
bool atmosphereScaleModeFromString(const std::string& text,
                                   AtmosphereScaleMode& out);
