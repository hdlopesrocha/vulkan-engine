#pragma once

// Bounded spatially aggregated animal impact applied to an existing
// EcologicalWorld cell. Demands are in kilograms or normalized units; the
// ecological world clamps them against actual local state and returns the
// biomass actually consumed. No terrain SDF or GPU resource is touched.
struct EcologicalAnimalImpact {
    float grazeDemandKg = 0.0f;
    float browseDemandKg = 0.0f;
    float seedDepositAmount = 0.0f;
    int seedSpeciesIndex = -1;
    float nutrientDepositKg = 0.0f;
    float soilDisturbance = 0.0f;
    float pollinationBoost = 0.0f;
    float litterDepositKg = 0.0f;
};
