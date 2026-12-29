#pragma once

#include "src/world/climate/ClimateConfig.hpp"
#include "src/world/environment/EnvironmentFieldConfig.hpp"
#include "src/world/erosion/ErosionConfig.hpp"
#include "src/world/hydrology/HydrologyConfig.hpp"

class ClimateField;
class EnvironmentalField;
class GeologicalState;
class HydrologyField;

// Borrowed existing-system inputs for dynamic hydrological evolution. The
// simulator builds temporary existing EnvironmentalField/HydrologyField/
// ErosionField objects over its current terrain grid and delegates channel
// incision/hillslope processes to the existing ErosionField; it never owns
// or mutates the borrowed pointers.
struct HydrologyEvolutionInput {
    const ClimateField* climate = nullptr;
    const EnvironmentalField* environment = nullptr;
    const HydrologyField* initialHydrology = nullptr;
    const GeologicalState* geologicalState = nullptr;
    HydrologyConfig hydrologyConfig;
    EnvironmentFieldConfig environmentConfig;
    ErosionConfig erosionConfig;
    ClimateConfig climateConfig;
    float waterLevelMeters = 0.0f;
};
