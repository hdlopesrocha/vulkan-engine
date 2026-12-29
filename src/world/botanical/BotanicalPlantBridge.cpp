#include "src/world/botanical/BotanicalPlantBridge.hpp"

#include "src/world/botanical/BotanicalSeed.hpp"
#include "src/world/trees/species/TreeSpeciesPresets.hpp"

tree::TreeParameters BotanicalPlantBridge::toTreeParameters(
    const BotanicalPlant& plant, const BotanicalSpeciesDefinition& species,
    tree::TreeSeason season) {
    const int seed = BotanicalSeed::toTreeSeed(plant.seed);
    tree::TreeParameters params = tree::treeSpecimenParameters(
        species.legacySpecies, plant.growthStage, seed, season,
        plant.variationIntensity);

    if (const BotanicalLayerConfig* roots =
            plant.layer(BotanicalLayerType::Roots)) {
        if (!roots->enabled) params.rootsEnabled = false;
    }
    if (const BotanicalLayerConfig* foliage =
            plant.layer(BotanicalLayerType::Foliage)) {
        if (!foliage->enabled) params.foliage.enabled = false;
        if (foliage->materialIndex >= 0)
            params.foliage.materialIndex = foliage->materialIndex;
    }
    if (const BotanicalLayerConfig* bark =
            plant.layer(BotanicalLayerType::BarkSurface)) {
        if (bark->materialIndex >= 0)
            params.barkMaterialBase = bark->materialIndex;
    }
    if (const BotanicalLayerConfig* reproductive =
            plant.layer(BotanicalLayerType::Reproductive)) {
        if (!reproductive->enabled) {
            params.flowersEnabled = false;
            params.fruitsEnabled = false;
        }
    }
    return params;
}
