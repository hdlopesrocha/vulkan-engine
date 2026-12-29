#include "src/world/botanical/BotanicalGroundCatalog.hpp"

#include <vector>

namespace {

BotanicalGroundSpeciesProfile base(const char* id, const char* scientific,
                                   const char* common,
                                   BotanicalGroundCategory category) {
    BotanicalGroundSpeciesProfile p;
    p.id = id; p.scientificName = scientific; p.commonName = common;
    p.category = category;
    p.materialProfile = std::string("ground.") + id;
    p.flowerMaterialProfile = std::string("ground-flower.") + id;
    return p;
}

using C = BotanicalGroundCategory;

const std::vector<BotanicalGroundSpeciesProfile>& builtProfiles() {
    static const std::vector<BotanicalGroundSpeciesProfile> profiles = [] {
        std::vector<BotanicalGroundSpeciesProfile> v;
        auto add = [&](BotanicalGroundSpeciesProfile p) { v.push_back(std::move(p)); };

        { // Cistus ladanifer: sunny dry evergreen Mediterranean shrub.
            auto p = base("cistus-ladanifer", "Cistus ladanifer", "Gum rockrose", C::LowShrubs);
            p.woody = true; p.evergreen = true; p.flowering = true;
            p.heightMin = 0.5f; p.heightMax = 1.6f; p.spread = 0.8f;
            p.stemsPerClump = 4; p.leafCount = 18; p.leafLength = 0.07f;
            p.leafWidth = 0.02f; p.petals = 5; p.flowerDiameter = 0.08f;
            p.flowerColor = {0.95f, 0.94f, 0.90f}; p.leafColor = {0.25f, 0.34f, 0.16f};
            p.moistureMin = 0.05f; p.moisturePreferredMin = 0.18f;
            p.moisturePreferredMax = 0.50f; p.moistureMax = 0.72f;
            p.sunMin = 0.55f; p.sunPreferredMin = 0.70f; p.shadeTolerance = 0.10f;
            p.rockTolerance = 0.55f; p.soilDepthMin = 0.12f; p.density = 0.36f;
            p.clumpRadius = 0.65f; p.floweringStart = 0.20f; p.floweringEnd = 0.44f;
            p.springScale = 0.82f; p.summerScale = 1.0f; p.autumnScale = 0.80f;
            p.winterScale = 0.72f; p.droughtDryness = 0.45f;
            p.windFlexibility = 0.45f; p.windFrequency = 2.0f; p.lodMinDetail = 0;
            add(p);
        }
        { // Erica arborea: tall heath shrub, moderate moisture/sun.
            auto p = base("erica-arborea", "Erica arborea", "Tree heath", C::LowShrubs);
            p.woody = true; p.evergreen = true; p.flowering = true;
            p.heightMin = 0.7f; p.heightMax = 2.4f; p.spread = 0.7f;
            p.stemsPerClump = 5; p.leafCount = 24; p.leafLength = 0.025f;
            p.leafWidth = 0.004f; p.needleLike = true; p.petals = 0;
            p.flowerDiameter = 0.012f; p.flowerColor = {0.88f, 0.84f, 0.80f};
            p.leafColor = {0.18f, 0.30f, 0.14f};
            p.moistureMin = 0.15f; p.moisturePreferredMin = 0.30f;
            p.moisturePreferredMax = 0.62f; p.moistureMax = 0.80f;
            p.sunMin = 0.35f; p.sunPreferredMin = 0.55f; p.shadeTolerance = 0.32f;
            p.rockTolerance = 0.42f; p.soilDepthMin = 0.15f; p.density = 0.28f;
            p.clumpRadius = 0.8f; p.floweringStart = 0.10f; p.floweringEnd = 0.34f;
            p.winterScale = 0.78f; p.springScale = 0.88f;
            p.windFlexibility = 0.48f; p.windFrequency = 2.3f;
            add(p);
        }
        { // Erica australis: heath shrub, slightly drier/more exposed.
            auto p = base("erica-australis", "Erica australis", "Spanish heath", C::LowShrubs);
            p.woody = true; p.evergreen = true; p.flowering = true;
            p.heightMin = 0.4f; p.heightMax = 1.4f; p.spread = 0.6f;
            p.stemsPerClump = 5; p.leafCount = 20; p.leafLength = 0.02f;
            p.leafWidth = 0.005f; p.needleLike = true; p.petals = 0;
            p.flowerDiameter = 0.010f; p.flowerColor = {0.82f, 0.38f, 0.45f};
            p.leafColor = {0.22f, 0.31f, 0.13f};
            p.moistureMin = 0.10f; p.moisturePreferredMin = 0.22f;
            p.moisturePreferredMax = 0.52f; p.moistureMax = 0.72f;
            p.sunMin = 0.40f; p.sunPreferredMin = 0.60f; p.shadeTolerance = 0.22f;
            p.rockTolerance = 0.50f; p.soilDepthMin = 0.10f; p.density = 0.26f;
            p.clumpRadius = 0.7f; p.floweringStart = 0.12f; p.floweringEnd = 0.36f;
            p.windFlexibility = 0.40f; p.windFrequency = 2.1f;
            add(p);
        }
        { // Lavandula stoechas: dry sunny aromatic shrub, purple flowers.
            auto p = base("lavandula-stoechas", "Lavandula stoechas",
                          "French lavender", C::LowShrubs);
            p.woody = true; p.evergreen = true; p.flowering = true;
            p.heightMin = 0.25f; p.heightMax = 0.75f; p.spread = 0.45f;
            p.stemsPerClump = 8; p.leafCount = 16; p.leafLength = 0.035f;
            p.leafWidth = 0.005f; p.petals = 5; p.flowerDiameter = 0.018f;
            p.flowerColor = {0.45f, 0.24f, 0.58f};
            p.leafColor = {0.32f, 0.40f, 0.24f};
            p.moistureMin = 0.06f; p.moisturePreferredMin = 0.18f;
            p.moisturePreferredMax = 0.45f; p.moistureMax = 0.65f;
            p.sunMin = 0.55f; p.sunPreferredMin = 0.72f; p.shadeTolerance = 0.12f;
            p.rockTolerance = 0.55f; p.soilDepthMin = 0.10f; p.density = 0.34f;
            p.clumpRadius = 0.45f; p.floweringStart = 0.16f; p.floweringEnd = 0.46f;
            p.windFlexibility = 0.50f; p.windFrequency = 2.7f;
            add(p);
        }
        { // Salvia rosmarinus (syn. Rosmarinus officinalis).
            auto p = base("salvia-rosmarinus", "Salvia rosmarinus", "Rosemary", C::LowShrubs);
            p.synonym = "Rosmarinus officinalis";
            p.woody = true; p.evergreen = true; p.flowering = true;
            p.heightMin = 0.5f; p.heightMax = 1.5f; p.spread = 0.6f;
            p.stemsPerClump = 6; p.leafCount = 30; p.leafLength = 0.032f;
            p.leafWidth = 0.004f; p.needleLike = true; p.petals = 2;
            p.flowerDiameter = 0.012f; p.flowerColor = {0.35f, 0.48f, 0.78f};
            p.leafColor = {0.20f, 0.32f, 0.18f};
            p.moistureMin = 0.04f; p.moisturePreferredMin = 0.15f;
            p.moisturePreferredMax = 0.42f; p.moistureMax = 0.62f;
            p.sunMin = 0.50f; p.sunPreferredMin = 0.70f; p.shadeTolerance = 0.15f;
            p.rockTolerance = 0.70f; p.soilDepthMin = 0.08f; p.density = 0.32f;
            p.clumpRadius = 0.55f; p.floweringStart = 0.10f; p.floweringEnd = 0.38f;
            p.windFlexibility = 0.42f; p.windFrequency = 2.2f;
            add(p);
        }
        { // Thymus mastichina: low dry aromatic subshrub, white flowers.
            auto p = base("thymus-mastichina", "Thymus mastichina", "Mastic thyme", C::LowShrubs);
            p.woody = true; p.evergreen = true; p.flowering = true;
            p.heightMin = 0.15f; p.heightMax = 0.45f; p.spread = 0.30f;
            p.stemsPerClump = 10; p.leafCount = 18; p.leafLength = 0.015f;
            p.leafWidth = 0.004f; p.petals = 5; p.flowerDiameter = 0.008f;
            p.flowerColor = {0.93f, 0.92f, 0.86f}; p.leafColor = {0.30f, 0.38f, 0.24f};
            p.moistureMin = 0.08f; p.moisturePreferredMin = 0.20f;
            p.moisturePreferredMax = 0.45f; p.moistureMax = 0.65f;
            p.sunMin = 0.50f; p.sunPreferredMin = 0.70f; p.shadeTolerance = 0.14f;
            p.rockTolerance = 0.65f; p.soilDepthMin = 0.06f; p.density = 0.36f;
            p.clumpRadius = 0.35f; p.floweringStart = 0.18f; p.floweringEnd = 0.50f;
            p.windFlexibility = 0.48f; p.windFrequency = 3.0f;
            add(p);
        }
        { // Genista sp.: Mediterranean broom, yellow flowers, poor soil.
            auto p = base("genista-spp", "Genista spp.", "Mediterranean broom", C::LowShrubs);
            p.woody = true; p.evergreen = true; p.flowering = true;
            p.heightMin = 0.5f; p.heightMax = 1.8f; p.spread = 0.55f;
            p.stemsPerClump = 8; p.leafCount = 12; p.leafLength = 0.015f;
            p.leafWidth = 0.004f; p.needleLike = true; p.petals = 5;
            p.flowerDiameter = 0.016f; p.flowerColor = {0.92f, 0.78f, 0.16f};
            p.leafColor = {0.24f, 0.34f, 0.16f};
            p.moistureMin = 0.08f; p.moisturePreferredMin = 0.20f;
            p.moisturePreferredMax = 0.48f; p.moistureMax = 0.68f;
            p.sunMin = 0.45f; p.sunPreferredMin = 0.65f; p.shadeTolerance = 0.18f;
            p.rockTolerance = 0.60f; p.soilDepthMin = 0.10f; p.density = 0.28f;
            p.clumpRadius = 0.6f; p.floweringStart = 0.18f; p.floweringEnd = 0.44f;
            p.windFlexibility = 0.50f; p.windFrequency = 2.4f;
            add(p);
        }
        { // Pteridium aquilinum: shade/moisture-loving fern.
            auto p = base("pteridium-aquilinum", "Pteridium aquilinum",
                          "Bracken fern", C::Ferns);
            p.heightMin = 0.6f; p.heightMax = 1.8f; p.spread = 1.0f;
            p.stemsPerClump = 4; p.leafCount = 18; p.leafLength = 0.55f;
            p.leafWidth = 0.16f; p.frondLike = true; p.leafAngleDeg = 35.0f;
            p.droop = 0.55f; p.petals = 0; p.flowerColor = {0.8f, 0.8f, 0.7f};
            p.leafColor = {0.22f, 0.40f, 0.14f};
            p.moistureMin = 0.25f; p.moisturePreferredMin = 0.42f;
            p.moisturePreferredMax = 0.80f; p.moistureMax = 0.96f;
            p.sunMin = 0.10f; p.sunPreferredMin = 0.25f; p.sunPreferredMax = 0.65f;
            p.shadeTolerance = 0.78f; p.soilDepthMin = 0.25f; p.rockTolerance = 0.22f;
            p.density = 0.25f; p.clumpRadius = 0.9f; p.clumpStrength = 0.7f;
            p.springScale = 0.70f; p.summerScale = 1.0f; p.autumnScale = 0.78f;
            p.winterScale = 0.25f; p.droughtDryness = 0.55f;
            p.windFlexibility = 0.62f; p.windFrequency = 2.0f;
            add(p);
        }
        { // Asparagus acutifolius: dry Mediterranean perennial climber.
            auto p = base("asparagus-acutifolius", "Asparagus acutifolius",
                          "Wild asparagus", C::Wildflowers);
            p.evergreen = true; p.woody = false; p.flowering = true;
            p.heightMin = 0.4f; p.heightMax = 1.2f; p.spread = 0.5f;
            p.stemsPerClump = 5; p.leafCount = 20; p.leafLength = 0.03f;
            p.leafWidth = 0.004f; p.needleLike = true; p.petals = 6;
            p.flowerDiameter = 0.007f; p.flowerColor = {0.84f, 0.82f, 0.56f};
            p.leafColor = {0.22f, 0.34f, 0.15f};
            p.moistureMin = 0.08f; p.moisturePreferredMin = 0.22f;
            p.moisturePreferredMax = 0.52f; p.moistureMax = 0.72f;
            p.sunMin = 0.30f; p.sunPreferredMin = 0.55f; p.shadeTolerance = 0.42f;
            p.rockTolerance = 0.50f; p.soilDepthMin = 0.10f; p.density = 0.20f;
            p.clumpRadius = 0.5f; p.floweringStart = 0.20f; p.floweringEnd = 0.38f;
            p.windFlexibility = 0.58f; p.windFrequency = 2.6f;
            add(p);
        }
        { // Rubus ulmifolius: moisture/shade tolerant bramble, flowering.
            auto p = base("rubus-ulmifolius", "Rubus ulmifolius",
                          "Elm-leaf blackberry", C::LowShrubs);
            p.woody = true; p.evergreen = false; p.flowering = true;
            p.heightMin = 0.5f; p.heightMax = 1.8f; p.spread = 1.2f;
            p.stemsPerClump = 6; p.leafCount = 15; p.leafLength = 0.08f;
            p.leafWidth = 0.05f; p.petals = 5; p.flowerDiameter = 0.02f;
            p.flowerColor = {0.92f, 0.86f, 0.88f}; p.leafColor = {0.21f, 0.36f, 0.15f};
            p.moistureMin = 0.22f; p.moisturePreferredMin = 0.40f;
            p.moisturePreferredMax = 0.80f; p.moistureMax = 0.95f;
            p.sunMin = 0.12f; p.sunPreferredMin = 0.32f; p.sunPreferredMax = 0.80f;
            p.shadeTolerance = 0.62f; p.soilDepthMin = 0.22f; p.rockTolerance = 0.25f;
            p.density = 0.26f; p.clumpRadius = 1.0f; p.clumpStrength = 0.8f;
            p.floweringStart = 0.30f; p.floweringEnd = 0.58f;
            p.autumnScale = 0.72f; p.winterScale = 0.10f;
            p.windFlexibility = 0.55f; p.windFrequency = 2.4f;
            add(p);
        }
        { // Dactylis glomerata: mesic orchard grass.
            auto p = base("dactylis-glomerata", "Dactylis glomerata",
                          "Orchard grass", C::Grasses);
            p.heightMin = 0.25f; p.heightMax = 0.9f; p.spread = 0.35f;
            p.stemsPerClump = 18; p.leafCount = 6; p.leafLength = 0.22f;
            p.leafWidth = 0.008f; p.droop = 0.40f; p.leafColor = {0.28f, 0.46f, 0.16f};
            p.moistureMin = 0.22f; p.moisturePreferredMin = 0.42f;
            p.moisturePreferredMax = 0.82f; p.moistureMax = 0.95f;
            p.sunMin = 0.25f; p.sunPreferredMin = 0.50f; p.shadeTolerance = 0.40f;
            p.soilDepthMin = 0.18f; p.rockTolerance = 0.20f; p.density = 0.48f;
            p.clumpRadius = 0.35f; p.clumpStrength = 0.45f;
            p.springScale = 0.82f; p.summerScale = 1.0f; p.autumnScale = 0.80f;
            p.winterScale = 0.22f; p.droughtDryness = 0.70f;
            p.windFlexibility = 0.75f; p.windFrequency = 3.4f; p.lodMinDetail = 1;
            add(p);
        }
        { // Brachypodium retusum: dry Mediterranean grass.
            auto p = base("brachypodium-retusum", "Brachypodium retusum",
                          "Mediterranean false brome", C::Grasses);
            p.heightMin = 0.12f; p.heightMax = 0.45f; p.spread = 0.30f;
            p.stemsPerClump = 14; p.leafCount = 5; p.leafLength = 0.12f;
            p.leafWidth = 0.004f; p.droop = 0.50f; p.leafColor = {0.30f, 0.42f, 0.16f};
            p.moistureMin = 0.05f; p.moisturePreferredMin = 0.16f;
            p.moisturePreferredMax = 0.46f; p.moistureMax = 0.68f;
            p.sunMin = 0.35f; p.sunPreferredMin = 0.58f; p.shadeTolerance = 0.25f;
            p.soilDepthMin = 0.06f; p.rockTolerance = 0.55f; p.density = 0.50f;
            p.clumpRadius = 0.30f; p.clumpStrength = 0.40f;
            p.springScale = 0.80f; p.summerScale = 0.95f; p.autumnScale = 0.68f;
            p.winterScale = 0.32f; p.droughtDryness = 0.85f;
            p.windFlexibility = 0.70f; p.windFrequency = 3.8f; p.lodMinDetail = 1;
            add(p);
        }
        { // Sedum sediforme: sun/rock/dry succulent stonecrop, flowers.
            auto p = base("sedum-sediforme", "Sedum sediforme",
                          "Pale stonecrop", C::Wildflowers);
            p.evergreen = true; p.flowering = true;
            p.heightMin = 0.08f; p.heightMax = 0.30f; p.spread = 0.22f;
            p.stemsPerClump = 8; p.leafCount = 14; p.leafLength = 0.018f;
            p.leafWidth = 0.008f; p.petals = 5; p.flowerDiameter = 0.010f;
            p.flowerColor = {0.86f, 0.82f, 0.32f};
            p.leafColor = {0.42f, 0.50f, 0.34f};
            p.moistureMin = 0.03f; p.moisturePreferredMin = 0.10f;
            p.moisturePreferredMax = 0.35f; p.moistureMax = 0.55f;
            p.sunMin = 0.55f; p.sunPreferredMin = 0.75f; p.shadeTolerance = 0.05f;
            p.rockTolerance = 0.86f; p.soilDepthMin = 0.03f; p.slopeMax = 0.95f;
            p.density = 0.30f; p.clumpRadius = 0.25f; p.floweringStart = 0.34f;
            p.floweringEnd = 0.56f; p.winterScale = 0.55f;
            p.windFlexibility = 0.25f; p.windFrequency = 2.0f; p.lodMinDetail = 1;
            add(p);
        }
        return v;
    }();
    return profiles;
}

const BotanicalGroundSpeciesProfile& fallbackProfile() {
    static const BotanicalGroundSpeciesProfile fallback = [] {
        BotanicalGroundSpeciesProfile p;
        p.id = "generic";
        p.scientificName = "Generic ground cover";
        p.commonName = "Generic ground cover";
        p.materialProfile = "ground.generic";
        p.flowerMaterialProfile = "ground-flower.generic";
        return p;
    }();
    return fallback;
}

} // namespace

std::span<const BotanicalGroundSpeciesProfile> BotanicalGroundCatalog::profiles() {
    const auto& v = builtProfiles();
    return std::span<const BotanicalGroundSpeciesProfile>(v.data(), v.size());
}
const BotanicalGroundSpeciesProfile* BotanicalGroundCatalog::find(
    std::string_view id) {
    for (const BotanicalGroundSpeciesProfile& p : builtProfiles())
        if (p.id == id) return &p;
    return nullptr;
}
const BotanicalGroundSpeciesProfile& BotanicalGroundCatalog::profileFor(
    std::string_view id) {
    if (const BotanicalGroundSpeciesProfile* p = find(id)) return *p;
    return fallbackProfile();
}
bool BotanicalGroundCatalog::validateAll(std::string* error) {
    for (const BotanicalGroundSpeciesProfile& p : builtProfiles())
        if (!p.validate(error)) return false;
    return true;
}
