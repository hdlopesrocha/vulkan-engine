#pragma once

#include "src/world/botanical/BotanicalHabitatSample.hpp"
#include "src/world/botanical/BotanicalPlanetaryCoordinate.hpp"

// Procedural planetary climate/habitat sampling. Uses 3D spherical trig so
// longitude wrap (±180°) and poles are continuous; consumes coordinates only,
// producing the shared BotanicalHabitatSample seam for the ecology layer.
class BotanicalPlanetaryClimate {
public:
    double planetRadiusMeters = 6371000.0;
    float baseTemperatureC = 27.0f;
    float latitudeLapseC = 55.0f;
    float elevationLapseCPerKm = 6.5f;
    float seaLevelMeters = 0.0f;
    float basePrecipitationMm = 900.0f;
    float precipitationLatitudeDrop = 0.55f;
    float orographicStrength = 0.35f;
    float rotationPhaseDeg = 0.0f;

    BotanicalHabitatSample habitatAt(double latitudeDeg, double longitudeDeg,
                                     double elevationMeters) const;
    BotanicalHabitatSample habitatAt(
        const BotanicalPlanetaryCoordinate& coordinate) const;
};
