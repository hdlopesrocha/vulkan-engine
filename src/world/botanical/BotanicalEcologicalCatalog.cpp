#include "src/world/botanical/BotanicalEcologicalCatalog.hpp"

#include <algorithm>
#include <vector>

namespace {

BotanicalEcologicalProfile base(const char* id, const char* sci,
                                BotanicalStratum stratum,
                                BotanicalBiome biome,
                                BotanicalRegenerationStrategy regen) {
    BotanicalEcologicalProfile p;
    p.speciesId = id; p.scientificName = sci;
    p.stratum = stratum; p.typicalBiome = biome; p.regeneration = regen;
    return p;
}

const std::vector<BotanicalEcologicalProfile>& builtProfiles() {
    static const std::vector<BotanicalEcologicalProfile> profiles = [] {
        std::vector<BotanicalEcologicalProfile> v;
        auto add = [&](BotanicalEcologicalProfile p) { v.push_back(std::move(p)); };
        using S = BotanicalStratum;
        using B = BotanicalBiome;
        using R = BotanicalRegenerationStrategy;

        { // Cork oak
            auto p = base("quercus-suber", "Quercus suber", S::Canopy,
                          B::CorkOakWoodland, R::SeedAndResprout);
            p.temperatureMinC = 2; p.temperaturePreferredMinC = 12;
            p.temperaturePreferredMaxC = 25; p.temperatureMaxC = 36;
            p.precipitationMinMm = 300; p.precipitationPreferredMinMm = 450;
            p.precipitationPreferredMaxMm = 1000; p.precipitationMaxMm = 1400;
            p.moistureMin = .12f; p.moisturePreferredMin = .25f;
            p.moisturePreferredMax = .62f; p.moistureMax = .85f;
            p.soilDepthMin = .25f; p.fertilityMin = .15f;
            p.shadeTolerance = .25f; p.droughtTolerance = .82f;
            p.rockTolerance = .45f; p.slopeMax = .55f;
            p.matureHeightMeters = 14; p.matureCrownRadiusMeters = 6.5f;
            p.maturityYears = 35; p.growthRate = .45f; p.baseDensity = .52f;
            p.litterProduction = .72f; p.fireSensitivity = .55f;
            p.resproutProbability = .65f; p.pioneerAffinity = .10f;
            p.climaxAffinity = .72f; p.clumping = .55f;
            add(p);
        }
        { // Holm oak
            auto p = base("quercus-ilex", "Quercus ilex", S::Canopy,
                          B::HolmOakWoodland, R::SeedAndResprout);
            p.temperatureMinC = 1; p.temperaturePreferredMinC = 12;
            p.temperaturePreferredMaxC = 27; p.temperatureMaxC = 38;
            p.precipitationMinMm = 220; p.precipitationPreferredMinMm = 350;
            p.precipitationPreferredMaxMm = 850; p.precipitationMaxMm = 1200;
            p.moistureMin = .10f; p.moisturePreferredMin = .20f;
            p.moisturePreferredMax = .55f; p.moistureMax = .80f;
            p.soilDepthMin = .20f; p.shadeTolerance = .40f;
            p.droughtTolerance = .88f; p.rockTolerance = .55f; p.slopeMax = .60f;
            p.matureHeightMeters = 11; p.matureCrownRadiusMeters = 5.2f;
            p.maturityYears = 40; p.growthRate = .38f; p.baseDensity = .58f;
            p.litterProduction = .70f; p.fireSensitivity = .45f;
            p.resproutProbability = .70f; p.climaxAffinity = .75f;
            p.clumping = .50f;
            add(p);
        }
        { // Olive
            auto p = base("olea-europaea", "Olea europaea", S::Subcanopy,
                          B::MediterraneanScrubland, R::SeedAndResprout);
            p.temperatureMinC = 3; p.temperaturePreferredMinC = 13;
            p.temperaturePreferredMaxC = 27; p.temperatureMaxC = 40;
            p.precipitationMinMm = 180; p.precipitationPreferredMinMm = 300;
            p.precipitationPreferredMaxMm = 750; p.precipitationMaxMm = 1000;
            p.moistureMin = .08f; p.moisturePreferredMin = .18f;
            p.moisturePreferredMax = .48f; p.moistureMax = .72f;
            p.soilDepthMin = .15f; p.rockTolerance = .70f; p.slopeMax = .55f;
            p.droughtTolerance = .90f; p.maturityYears = 30;
            p.matureHeightMeters = 7; p.matureCrownRadiusMeters = 4.2f;
            p.baseDensity = .38f; p.growthRate = .40f; p.litterProduction = .45f;
            p.resproutProbability = .60f; p.clumping = .40f;
            add(p);
        }
        { // Maritime pine
            auto p = base("pinus-pinaster", "Pinus pinaster", S::Canopy,
                          B::MaritimePineForest, R::WindSeed);
            p.temperatureMinC = 0; p.temperaturePreferredMinC = 10;
            p.temperaturePreferredMaxC = 24; p.temperatureMaxC = 35;
            p.precipitationMinMm = 400; p.precipitationPreferredMinMm = 550;
            p.precipitationPreferredMaxMm = 1200; p.precipitationMaxMm = 1800;
            p.moistureMin = .15f; p.moisturePreferredMin = .28f;
            p.moisturePreferredMax = .66f; p.moistureMax = .88f;
            p.soilDepthMin = .30f; p.shadeTolerance = .18f;
            p.droughtTolerance = .60f; p.rockTolerance = .35f; p.slopeMax = .70f;
            p.matureHeightMeters = 20; p.matureCrownRadiusMeters = 4.2f;
            p.maturityYears = 25; p.growthRate = .62f; p.baseDensity = .50f;
            p.litterProduction = .66f; p.fireSensitivity = .75f;
            p.windThrowRisk = .42f; p.pioneerAffinity = .55f;
            p.climaxAffinity = .35f;
            add(p);
        }
        { // Stone pine
            auto p = base("pinus-pinea", "Pinus pinea", S::Canopy,
                          B::StonePineWoodland, R::WindSeed);
            p.temperatureMinC = 3; p.temperaturePreferredMinC = 13;
            p.temperaturePreferredMaxC = 27; p.temperatureMaxC = 38;
            p.precipitationMinMm = 300; p.precipitationPreferredMinMm = 450;
            p.precipitationPreferredMaxMm = 950; p.precipitationMaxMm = 1300;
            p.moistureMin = .10f; p.moisturePreferredMin = .22f;
            p.moisturePreferredMax = .55f; p.moistureMax = .80f;
            p.soilDepthMin = .35f; p.shadeTolerance = .20f;
            p.droughtTolerance = .78f; p.rockTolerance = .30f; p.slopeMax = .50f;
            p.matureHeightMeters = 16; p.matureCrownRadiusMeters = 7.5f;
            p.maturityYears = 35; p.growthRate = .45f; p.baseDensity = .42f;
            p.litterProduction = .75f; p.pioneerAffinity = .20f;
            p.climaxAffinity = .55f;
            add(p);
        }
        { // Arbutus unedo (understory)
            auto p = base("arbutus-unedo", "Arbutus unedo", S::UnderstoryShrub,
                          B::MediterraneanWoodland, R::SeedAndResprout);
            p.temperatureMinC = 2; p.temperaturePreferredMinC = 11;
            p.temperaturePreferredMaxC = 25; p.temperatureMaxC = 36;
            p.precipitationMinMm = 350; p.precipitationPreferredMinMm = 500;
            p.precipitationPreferredMaxMm = 1100; p.precipitationMaxMm = 1500;
            p.moistureMin = .18f; p.moisturePreferredMin = .30f;
            p.moisturePreferredMax = .68f; p.moistureMax = .88f;
            p.soilDepthMin = .12f; p.shadeTolerance = .58f;
            p.droughtTolerance = .62f; p.rockTolerance = .42f; p.slopeMax = .60f;
            p.matureHeightMeters = 4.5f; p.matureCrownRadiusMeters = 2.3f;
            p.maturityYears = 12; p.growthRate = .50f; p.baseDensity = .34f;
            p.litterProduction = .48f; p.pioneerAffinity = .30f;
            p.climaxAffinity = .52f; p.resproutProbability = .78f;
            add(p);
        }
        { // Erica arborea / heather understory
            auto p = base("erica-arborea", "Erica arborea", S::UnderstoryShrub,
                          B::MediterraneanScrubland, R::SeedAndResprout);
            p.temperatureMinC = 0; p.temperaturePreferredMinC = 9;
            p.temperaturePreferredMaxC = 23; p.temperatureMaxC = 34;
            p.precipitationMinMm = 350; p.precipitationPreferredMinMm = 500;
            p.precipitationPreferredMaxMm = 1400; p.precipitationMaxMm = 1900;
            p.moistureMin = .18f; p.moisturePreferredMin = .32f;
            p.moisturePreferredMax = .72f; p.moistureMax = .90f;
            p.soilDepthMin = .12f; p.shadeTolerance = .40f;
            p.droughtTolerance = .55f; p.rockTolerance = .52f; p.slopeMax = .75f;
            p.matureHeightMeters = 3.0f; p.matureCrownRadiusMeters = 1.8f;
            p.maturityYears = 10; p.growthRate = .50f; p.baseDensity = .36f;
            p.litterProduction = .40f; p.pioneerAffinity = .42f;
            p.climaxAffinity = .38f; p.resproutProbability = .72f;
            add(p);
        }
        { // Salix alba (riparian)
            auto p = base("salix-alba", "Salix alba", S::Canopy,
                          B::RiparianWoodland, R::Resprout);
            p.temperatureMinC = -2; p.temperaturePreferredMinC = 9;
            p.temperaturePreferredMaxC = 24; p.temperatureMaxC = 34;
            p.precipitationMinMm = 400; p.precipitationPreferredMinMm = 600;
            p.precipitationPreferredMaxMm = 1500; p.precipitationMaxMm = 2200;
            p.moistureMin = .42f; p.moisturePreferredMin = .62f;
            p.moisturePreferredMax = .92f; p.moistureMax = 1.0f;
            p.soilDepthMin = .30f; p.shadeTolerance = .22f;
            p.droughtTolerance = .15f; p.rockTolerance = .25f; p.slopeMax = .35f;
            p.waterProximityPreference = .90f;
            p.matureHeightMeters = 16; p.matureCrownRadiusMeters = 5.5f;
            p.maturityYears = 20; p.growthRate = .70f; p.baseDensity = .46f;
            p.litterProduction = .62f; p.pioneerAffinity = .58f;
            p.climaxAffinity = .30f; p.resproutProbability = .85f;
            add(p);
        }
        { // Betula pendula (moist woodland pioneer)
            auto p = base("betula-pendula", "Betula pendula", S::Canopy,
                          B::MoistWoodland, R::WindSeed);
            p.temperatureMinC = -8; p.temperaturePreferredMinC = 5;
            p.temperaturePreferredMaxC = 20; p.temperatureMaxC = 30;
            p.precipitationMinMm = 450; p.precipitationPreferredMinMm = 650;
            p.precipitationPreferredMaxMm = 1500; p.precipitationMaxMm = 2000;
            p.moistureMin = .28f; p.moisturePreferredMin = .45f;
            p.moisturePreferredMax = .82f; p.moistureMax = .95f;
            p.soilDepthMin = .20f; p.shadeTolerance = .18f;
            p.droughtTolerance = .35f; p.slopeMax = .55f;
            p.matureHeightMeters = 20; p.matureCrownRadiusMeters = 3.5f;
            p.maturityYears = 22; p.growthRate = .72f; p.baseDensity = .40f;
            p.litterProduction = .58f; p.pioneerAffinity = .75f;
            p.climaxAffinity = .20f;
            add(p);
        }
        { // Castanea sativa (moist woodland)
            auto p = base("castanea-sativa", "Castanea sativa", S::Canopy,
                          B::MoistWoodland, R::SeedAndResprout);
            p.temperatureMinC = -2; p.temperaturePreferredMinC = 9;
            p.temperaturePreferredMaxC = 23; p.temperatureMaxC = 34;
            p.precipitationMinMm = 500; p.precipitationPreferredMinMm = 700;
            p.precipitationPreferredMaxMm = 1500; p.precipitationMaxMm = 2000;
            p.moistureMin = .30f; p.moisturePreferredMin = .45f;
            p.moisturePreferredMax = .80f; p.moistureMax = .94f;
            p.soilDepthMin = .40f; p.fertilityMin = .35f;
            p.shadeTolerance = .35f; p.droughtTolerance = .35f;
            p.slopeMax = .55f;
            p.matureHeightMeters = 24; p.matureCrownRadiusMeters = 7.0f;
            p.maturityYears = 30; p.growthRate = .62f; p.baseDensity = .48f;
            p.litterProduction = .76f; p.resproutProbability = .82f;
            p.pioneerAffinity = .20f; p.climaxAffinity = .60f;
            add(p);
        }
        { // Populus nigra (riparian)
            auto p = base("populus-nigra", "Populus nigra", S::Canopy,
                          B::RiparianWoodland, R::Resprout);
            p.temperatureMinC = -3; p.temperaturePreferredMinC = 9;
            p.temperaturePreferredMaxC = 26; p.temperatureMaxC = 36;
            p.precipitationMinMm = 350; p.precipitationPreferredMinMm = 550;
            p.precipitationPreferredMaxMm = 1400; p.precipitationMaxMm = 2000;
            p.moistureMin = .38f; p.moisturePreferredMin = .58f;
            p.moisturePreferredMax = .90f; p.moistureMax = 1.0f;
            p.soilDepthMin = .28f; p.shadeTolerance = .14f;
            p.droughtTolerance = .18f; p.slopeMax = .35f;
            p.waterProximityPreference = .85f;
            p.matureHeightMeters = 22; p.matureCrownRadiusMeters = 6.0f;
            p.maturityYears = 18; p.growthRate = .75f; p.baseDensity = .44f;
            p.litterProduction = .60f; p.pioneerAffinity = .68f;
            p.resproutProbability = .88f;
            add(p);
        }
        // Ground species (compact trait overlays; morphological data lives in
        // BotanicalGroundCatalog).
        auto ground = [&](const char* id, const char* sci, S stratum, B biome,
                          R regen, float tempMin, float tempPrefMin,
                          float tempPrefMax, float tempMax, float moistMin,
                          float moistPrefMin, float moistPrefMax, float moistMax,
                          float shade, float rock, float slopeMax, float h,
                          float density, float pioneer, float climax) {
            auto p = base(id, sci, stratum, biome, regen);
            p.temperatureMinC = tempMin; p.temperaturePreferredMinC = tempPrefMin;
            p.temperaturePreferredMaxC = tempPrefMax; p.temperatureMaxC = tempMax;
            p.moistureMin = moistMin; p.moisturePreferredMin = moistPrefMin;
            p.moisturePreferredMax = moistPrefMax; p.moistureMax = moistMax;
            p.precipitationMinMm = 150; p.precipitationPreferredMinMm = 350;
            p.precipitationPreferredMaxMm = 1200; p.precipitationMaxMm = 1900;
            p.shadeTolerance = shade; p.rockTolerance = rock;
            p.slopeMax = slopeMax; p.matureHeightMeters = h;
            p.matureCrownRadiusMeters = std::max(0.15f, h * 0.5f);
            p.maturityYears = 3; p.growthRate = 0.70f; p.baseDensity = density;
            p.pioneerAffinity = pioneer; p.climaxAffinity = climax;
            p.litterProduction = 0.30f;
            add(p);
        };
        ground("cistus-ladanifer", "Cistus ladanifer", S::UnderstoryShrub,
               B::MediterraneanScrubland, R::SeedAndResprout, 2, 12, 26, 38,
               .05f, .15f, .42f, .65f, .08f, .70f, .80f, 1.0f, .34f, .80f, .20f);
        ground("erica-australis", "Erica australis", S::UnderstoryShrub,
               B::MediterraneanScrubland, R::Resprout, 0, 9, 23, 35,
               .10f, .22f, .52f, .72f, .22f, .55f, .75f, 1.0f, .28f, .65f, .25f);
        ground("lavandula-stoechas", "Lavandula stoechas", S::Herbaceous,
               B::MediterraneanScrubland, R::Seed, 3, 12, 26, 38,
               .05f, .15f, .42f, .62f, .10f, .60f, .75f, 0.55f, .30f, .72f, .22f);
        ground("salvia-rosmarinus", "Salvia rosmarinus", S::UnderstoryShrub,
               B::MediterraneanScrubland, R::Seed, 2, 12, 26, 39,
               .04f, .14f, .40f, .60f, .12f, .74f, .75f, 0.95f, .28f, .70f, .25f);
        ground("thymus-mastichina", "Thymus mastichina", S::Ground,
               B::MediterraneanScrubland, R::Seed, 2, 12, 25, 38,
               .08f, .16f, .42f, .62f, .12f, .70f, .70f, 0.32f, .32f, .70f, .20f);
        ground("genista-spp", "Genista spp.", S::UnderstoryShrub,
               B::MediterraneanScrubland, R::SeedAndResprout, 2, 11, 25, 38,
               .06f, .18f, .45f, .66f, .16f, .64f, .75f, 1.2f, .25f, .72f, .18f);
        ground("pteridium-aquilinum", "Pteridium aquilinum", S::Herbaceous,
               B::MoistWoodland, R::Rhizome, -2, 9, 22, 33,
               .25f, .42f, .80f, .95f, .72f, .25f, .60f, 1.1f, .32f, .35f, .55f);
        ground("asparagus-acutifolius", "Asparagus acutifolius", S::Herbaceous,
               B::MediterraneanWoodland, R::SeedAndResprout, 3, 12, 26, 38,
               .08f, .20f, .52f, .72f, .46f, .50f, .65f, 0.8f, .18f, .45f, .45f);
        ground("rubus-ulmifolius", "Rubus ulmifolius", S::UnderstoryShrub,
               B::RiparianWoodland, R::Resprout, 0, 10, 25, 36,
               .22f, .40f, .80f, .95f, .62f, .28f, .60f, 1.2f, .30f, .55f, .35f);
        ground("dactylis-glomerata", "Dactylis glomerata", S::Herbaceous,
               B::Grassland, R::Seed, -5, 8, 23, 34,
               .22f, .42f, .82f, .95f, .45f, .22f, .55f, 0.65f, .45f, .55f, .20f);
        ground("brachypodium-retusum", "Brachypodium retusum", S::Herbaceous,
               B::Grassland, R::Rhizome, 2, 12, 27, 40,
               .05f, .16f, .46f, .68f, .22f, .58f, .80f, 0.35f, .46f, .62f, .25f);
        ground("sedum-sediforme", "Sedum sediforme", S::Ground,
               B::RockyVegetation, R::Seed, 4, 13, 28, 42,
               .03f, .10f, .35f, .55f, .05f, .86f, .95f, 0.20f, .28f, .55f, .30f);
        return v;
    }();
    return profiles;
}

const BotanicalEcologicalProfile& fallbackProfile() {
    static const BotanicalEcologicalProfile fallback = [] {
        BotanicalEcologicalProfile p;
        p.speciesId = "generic";
        p.scientificName = "Generic plant";
        return p;
    }();
    return fallback;
}

} // namespace

std::span<const BotanicalEcologicalProfile> BotanicalEcologicalCatalog::profiles() {
    const auto& v = builtProfiles();
    return std::span<const BotanicalEcologicalProfile>(v.data(), v.size());
}
const BotanicalEcologicalProfile* BotanicalEcologicalCatalog::find(
    std::string_view id) {
    for (const BotanicalEcologicalProfile& p : builtProfiles())
        if (p.speciesId == id) return &p;
    return nullptr;
}
const BotanicalEcologicalProfile& BotanicalEcologicalCatalog::profileFor(
    std::string_view id) {
    if (const BotanicalEcologicalProfile* p = find(id)) return *p;
    return fallbackProfile();
}
bool BotanicalEcologicalCatalog::validateAll(std::string* error) {
    for (const BotanicalEcologicalProfile& p : builtProfiles())
        if (!p.validate(error)) return false;
    return true;
}
