#pragma once

// Honest capability classification of one historical building typology.
enum class BuildingCapabilityState {
    Supported = 0,  // real generator + valid programme for the typology
    Partial,        // generator exists but the typology programme is incomplete
    Unsupported     // no appropriate generator/programme exists
};

const char* buildingCapabilityStateName(BuildingCapabilityState state);
