#pragma once

#include <vector>

#include "src/world/civilizations/BuildingRootBudget.hpp"
#include "src/world/civilizations/SettlementArea.hpp"
#include "src/world/civilizations/SettlementBlock.hpp"
#include "src/world/civilizations/SettlementLayoutConfig.hpp"

class EnvironmentalField;
class LinearFeatureNetwork;

// Explicit planner input. Terrain and road network are borrowed read-only from
// the caller (the planner never duplicates terrain/road evaluation and never
// mutates them). `suppliedBlocks`, when non-empty, are explicit block
// boundaries used instead of automatic roadside-strip blocks; `rootBudget` is
// reused verbatim for every produced A2 root group (default A2 512 m cap).
struct SettlementLayoutRequest {
    SettlementArea area;
    SettlementLayoutConfig config;
    const EnvironmentalField* environmentField = nullptr;
    const LinearFeatureNetwork* roadNetwork = nullptr;
    std::vector<SettlementBlock> suppliedBlocks;
    BuildingRootBudget rootBudget;
};
