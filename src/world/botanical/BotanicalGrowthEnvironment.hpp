#pragma once

// Bounded deterministic growth-environment modifiers. No climate simulation:
// each [0,1] field scales development/geometry curves smoothly. preview time
// is intentionally separate from chronological years in the timeline API.
struct BotanicalGrowthEnvironment {
    float waterAvailability = 0.6f;
    float lightExposure = 0.7f;
    float soilQuality = 0.55f;
    float slope = 0.15f;
    float temperatureSuitability = 0.65f;
    float seasonProgress = 0.35f; // normalized year [0,1), 0.0=spring start
    float seasonStrength = 0.75f;
    float damage = 0.0f;
    float pruning = 0.0f;
};
