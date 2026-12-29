#pragma once

// Bounded deterministic growth-environment inputs for branch architecture.
// No full climate/wind simulation: values in [0,1] influence growth rules only.
struct BotanicalBranchEnvironment {
    float lightExposure = 0.7f;
    float windExposure = 0.4f;
    float competition = 0.25f;
    float slope = 0.15f;
    float availableSpace = 0.8f;
    float waterAvailability = 0.55f;
    float damage = 0.0f;
    float pruning = 0.0f;
};
