#include "src/world/botanical/BotanicalPlantBridge.hpp"

#include <optional>
#include <string>
#include <string_view>

#include "src/world/botanical/BotanicalMaterialCatalog.hpp"
#include "src/world/botanical/BotanicalSeed.hpp"
#include "src/world/trees/species/TreeSpeciesPresets.hpp"

namespace {

bool canonicalIdWithPrefix(const std::string& id, std::string_view prefix) {
    return id.size() > prefix.size() &&
           std::string_view(id).substr(0, prefix.size()) == prefix &&
           BotanicalMaterialCatalog::isCanonicalId(id);
}

std::optional<std::string> canonicalRootBarkId(const std::string& profile) {
    if (profile.rfind("root-bark.", 0) == 0) {
        if (BotanicalMaterialCatalog::isCanonicalId(profile)) return profile;
        return std::nullopt;
    }
    if (profile.rfind("root.", 0) == 0) {
        std::string candidate = "root-bark." + profile.substr(5);
        if (BotanicalMaterialCatalog::isCanonicalId(candidate))
            return candidate;
    }
    return std::nullopt;
}

} // namespace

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
        if (const auto rootBark = canonicalRootBarkId(roots->materialProfile))
            params.materials.rootBark = *rootBark;
    }
    if (const BotanicalLayerConfig* foliage =
            plant.layer(BotanicalLayerType::Foliage)) {
        if (!foliage->enabled) params.foliage.enabled = false;
        if (foliage->materialIndex >= 0)
            params.foliage.materialIndex = foliage->materialIndex;
        // leaf.<slug> remains a foliage/layer concern, not a wood slot.
    }
    if (const BotanicalLayerConfig* bark =
            plant.layer(BotanicalLayerType::BarkSurface)) {
        if (bark->materialIndex >= 0)
            params.barkMaterialBase = bark->materialIndex;
        if (canonicalIdWithPrefix(bark->materialProfile, "bark.")) {
            params.materials.trunkBark = bark->materialProfile;
            params.materials.branchBark = bark->materialProfile;
        }
    }
    if (const BotanicalLayerConfig* structural =
            plant.layer(BotanicalLayerType::StructuralSystem)) {
        if (canonicalIdWithPrefix(structural->materialProfile, "wood.")) {
            params.materials.exposedRoot = structural->materialProfile;
            params.materials.deadwood = structural->materialProfile;
            params.materials.detailWood = structural->materialProfile;
        }
    }
    if (const BotanicalLayerConfig* reproductive =
            plant.layer(BotanicalLayerType::Reproductive)) {
        if (!reproductive->enabled) {
            params.flowersEnabled = false;
            params.fruitsEnabled = false;
        }
        // reproductive.<slug> remains a layer concern, not a wood slot.
    }
    return params;
}
