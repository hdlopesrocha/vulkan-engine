#pragma once

// Bounded deterministic environmental modifiers for root growth. Terrain
// height/slope/soil/resistance/moisture/obstacles live in BotanicalRootTerrain;
// this carries site-level context without duplicating climate simulation.
struct BotanicalRootEnvironment {
    float moistureScale = 1.0f;
    float nutrientAvailability = 0.55f;
    float competition = 0.25f;
    float windExposure = 0.35f;
    float damage = 0.0f;
    float soilDepthScale = 1.0f;
    float soilResistanceScale = 1.0f;
};
