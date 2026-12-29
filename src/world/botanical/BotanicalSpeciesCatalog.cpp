#include "src/world/botanical/BotanicalSpeciesCatalog.hpp"

#include <array>
#include <string>
#include <vector>

#include "src/world/botanical/BotanicalInvalidation.hpp"
#include "src/world/botanical/BotanicalLayerConfig.hpp"
#include "src/world/trees/species/TreeSpeciesRegistry.hpp"

namespace {

BotanicalLayerConfig makeLayer(BotanicalLayerType type, bool enabled,
                               const std::string& materialProfile,
                               int materialIndex) {
    BotanicalLayerConfig config = botanicalDefaultLayerConfig(type);
    config.enabled = enabled;
    config.materialProfile = materialProfile;
    config.materialIndex = materialIndex;
    return config;
}

BotanicalSpeciesDefinition makeSpecies(const char* id, const char* scientific,
                                       tree::TreeSpeciesId legacy,
                                       std::initializer_list<const char*> names,
                                       bool secondaryVegetation) {
    const tree::TreeSpeciesProfile& profile =
        tree::TreeSpeciesRegistry::profile(legacy);
    BotanicalSpeciesDefinition def;
    def.id = id;
    def.scientificName = scientific;
    def.legacySpecies = legacy;
    def.commonNames.assign(names.begin(), names.end());
    for (std::size_t i = 0; i < tree::kTreeAgeStageCount; ++i) {
        def.growthStages.push_back(static_cast<tree::TreeAgeStage>(i));
    }
    def.layers.push_back(makeLayer(BotanicalLayerType::Roots,
                                   profile.roots.enabled,
                                   std::string("root.") + id, -1));
    def.layers.push_back(makeLayer(BotanicalLayerType::StructuralSystem, true,
                                   std::string("wood.") + id,
                                   static_cast<int>(profile.bark.materialBase)));
    def.layers.push_back(makeLayer(BotanicalLayerType::BarkSurface, true,
                                   std::string("bark.") + id,
                                   static_cast<int>(profile.bark.materialBase)));
    def.layers.push_back(makeLayer(BotanicalLayerType::Foliage, true,
                                   std::string("leaf.") + id,
                                   profile.foliage.materialIndex));
    if (profile.features.flowersEnabled || profile.features.fruitsEnabled) {
        def.layers.push_back(makeLayer(BotanicalLayerType::Reproductive,
                                       true,
                                       std::string("reproductive.") + id, -1));
    }
    if (secondaryVegetation) {
        def.layers.push_back(makeLayer(BotanicalLayerType::SecondaryVegetation,
                                       false,
                                       std::string("secondary.") + id, -1));
    }
    return def;
}

const std::vector<BotanicalSpeciesDefinition>& builtCatalog() {
    static const std::vector<BotanicalSpeciesDefinition> catalog = [] {
        std::vector<BotanicalSpeciesDefinition> out;
        out.push_back(makeSpecies(
            "quercus-suber", "Quercus suber", tree::TreeSpeciesId::CorkOak,
            {"Cork Oak", "Cork oak", "Sobreiro"}, true));
        out.push_back(makeSpecies(
            "quercus-ilex", "Quercus ilex", tree::TreeSpeciesId::HolmOak,
            {"Holm Oak", "Holm oak", "Evergreen oak"}, false));
        out.push_back(makeSpecies(
            "olea-europaea", "Olea europaea", tree::TreeSpeciesId::Olive,
            {"Olive", "Common olive", "Oliveira"}, false));
        out.push_back(makeSpecies(
            "pinus-pinaster", "Pinus pinaster", tree::TreeSpeciesId::MaritimePine,
            {"Maritime Pine", "Cluster pine"}, false));
        out.push_back(makeSpecies(
            "pinus-pinea", "Pinus pinea", tree::TreeSpeciesId::StonePine,
            {"Stone Pine", "Umbrella pine", "Pinhão manso"}, false));
        out.push_back(makeSpecies(
            "arbutus-unedo", "Arbutus unedo", tree::TreeSpeciesId::StrawberryTree,
            {"Strawberry Tree", "Strawberry tree", "Medronheiro"}, true));
        out.push_back(makeSpecies(
            "erica-arborea", "Erica arborea",
            tree::TreeSpeciesId::MadeiraHeather,
            {"Madeira Heather", "Tree heath", "Urze"}, true));
        return out;
    }();
    return catalog;
}

} // namespace

std::span<const BotanicalSpeciesDefinition> BotanicalSpeciesCatalog::species() {
    const std::vector<BotanicalSpeciesDefinition>& catalog = builtCatalog();
    return std::span<const BotanicalSpeciesDefinition>(catalog.data(),
                                                       catalog.size());
}

const BotanicalSpeciesDefinition* BotanicalSpeciesCatalog::findById(
    std::string_view id) {
    for (const BotanicalSpeciesDefinition& def : builtCatalog()) {
        if (def.id == id) return &def;
    }
    return nullptr;
}

const BotanicalSpeciesDefinition* BotanicalSpeciesCatalog::findByScientificName(
    std::string_view scientificName) {
    for (const BotanicalSpeciesDefinition& def : builtCatalog()) {
        if (def.scientificName == scientificName) return &def;
    }
    return nullptr;
}

const BotanicalSpeciesDefinition* BotanicalSpeciesCatalog::findByLegacySpecies(
    tree::TreeSpeciesId species) {
    for (const BotanicalSpeciesDefinition& def : builtCatalog()) {
        if (def.legacySpecies == species) return &def;
    }
    return nullptr;
}

bool BotanicalSpeciesCatalog::validateAll(std::string* error) {
    for (const BotanicalSpeciesDefinition& def : builtCatalog()) {
        std::string localError;
        if (!def.validate(&localError)) {
            if (error) *error = def.id + ": " + localError;
            return false;
        }
    }
    return true;
}
