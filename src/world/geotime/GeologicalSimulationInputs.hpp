#pragma once

#include "src/world/climate/ClimateConfig.hpp"
#include "src/world/erosion/ErosionConfig.hpp"
#include "src/world/hydrology/HydrologyConfig.hpp"
#include "src/world/environment/EnvironmentFieldConfig.hpp"

class ClimateField;
class EnvironmentalField;
class HydrologyField;

// Inputs borrowed from the existing World Genesis/Open World systems for one
// geological time simulation. The simulator builds temporary EnvironmentalField
// and HydrologyField wrappers over the evolved state heightfield and delegates
// erosion/weathering/river-incision steps to the existing ErosionField solver.
struct GeologicalSimulationInputs {
    const EnvironmentalField* environment = nullptr;
    const ClimateField* climate = nullptr;
    const HydrologyField* hydrology = nullptr;
    HydrologyConfig hydrologyConfig;
    EnvironmentFieldConfig environmentConfig;
    ErosionConfig erosionConfig;
};
