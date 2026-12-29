#pragma once

// Bounded local ecological impact of insects, earthworms, soil organisms and
// fungi on one existing EcologicalWorld cell. Demands are in kilograms or
// normalized units; the ecological world clamps them against actual local
// biomass/pools and returns the total organic material consumed/decomposed.
// No terrain SDF or GPU resource is touched.
struct EcologicalInvertebrateImpact {
    float leafDemandKg = 0.0f;         // foliar herbivory
    float flowerDemandKg = 0.0f;       // flower consumption (reduces seed bank)
    float fruitDemandKg = 0.0f;        // fruit/seed consumption
    float rootDamage = 0.0f;           // [0,1] bounded root/plant stress
    float decomposeLitterKg = 0.0f;    // litter broken down by decomposers
    float decomposeDeadwoodKg = 0.0f;  // deadwood broken down
    float nutrientMineralizedKg = 0.0f;
    float organicCarbonDepositKg = 0.0f;
    float soilDisturbance = 0.0f;      // [0,1] earthworm/ant/root bioturbation
    float mycorrhizalNutrientBoost = 0.0f;
    float plantHealthBoost = 0.0f;     // bounded mycorrhizal host benefit
};
