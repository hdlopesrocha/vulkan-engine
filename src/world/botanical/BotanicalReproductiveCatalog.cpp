#include "src/world/botanical/BotanicalReproductiveCatalog.hpp"

#include <vector>

namespace {

BotanicalReproductiveProfile base(const char* id, const char* scientific,
                                  tree::TreeSpeciesId legacy) {
    BotanicalReproductiveProfile p;
    p.speciesId = id;
    p.scientificName = scientific;
    p.legacySpecies = legacy;
    p.materialProfile = std::string("reproductive.") + id;
    p.petalMaterialProfile = std::string("petal.") + id;
    p.seedMaterialProfile = std::string("seed.") + id;
    return p;
}

const std::vector<BotanicalReproductiveProfile>& builtProfiles() {
    static const std::vector<BotanicalReproductiveProfile> profiles = [] {
        std::vector<BotanicalReproductiveProfile> v;
        auto add = [&](BotanicalReproductiveProfile p) { v.push_back(std::move(p)); };

        { // Prunus dulcis: early five-petalled blossom -> green hull -> nut.
            auto p = base("prunus-dulcis", "Prunus dulcis",
                          tree::TreeSpeciesId::Almond);
            p.flowerModel = BotanicalFlowerModel::FivePetal;
            p.fruitModel = BotanicalFruitModel::Drupe;
            p.seedModel = BotanicalSeedModel::Nut;
            p.petalCount = 5; p.petalSpreadDeg = 72.0f; p.petalCurvature = 0.18f;
            p.flowerClusterCount = 5; p.flowerDiameter = 0.034f;
            p.flowerTranslucency = 0.42f;
            p.flowerColor = {0.96f, 0.82f, 0.86f};
            p.flowerCenterColor = {0.72f, 0.24f, 0.30f};
            p.fruitDiameter = 0.032f; p.fruitAspect = 1.15f;
            p.fruitHanging = false; p.seedsPerFruit = 1; p.seedSize = 0.018f;
            p.fruitGreenColor = {0.38f, 0.48f, 0.18f};
            p.fruitRipeningColor = {0.56f, 0.46f, 0.22f};
            p.fruitMatureColor = {0.62f, 0.48f, 0.26f};
            p.fruitDecayColor = {0.29f, 0.21f, 0.14f};
            p.seedColor = {0.58f, 0.39f, 0.22f};
            p.density = 0.55f; p.heightFraction = 0.55f; p.maxStructures = 128;
            p.budStart = 0.01f; p.flowerStart = 0.09f; p.flowerEnd = 0.21f;
            p.fruitSetStart = 0.24f; p.fruitDevelopStart = 0.30f;
            p.matureStart = 0.67f; p.seedMatureStart = 0.74f;
            p.dropStart = 0.84f; p.dropEnd = 0.93f;
            p.fruitWaxiness = 0.30f; p.fruitRoughness = 0.55f;
            add(p);
        }
        { // Arbutus unedo: hanging urn flowers, round fruit green->yellow->red.
            auto p = base("arbutus-unedo", "Arbutus unedo",
                          tree::TreeSpeciesId::StrawberryTree);
            p.flowerModel = BotanicalFlowerModel::BellHanging;
            p.fruitModel = BotanicalFruitModel::Berry;
            p.seedModel = BotanicalSeedModel::BerrySeed;
            p.petalCount = 5; p.petalSpreadDeg = 42.0f; p.petalCurvature = 0.55f;
            p.flowerHanging = true; p.flowerClusterCount = 7;
            p.flowerDiameter = 0.019f; p.flowerTranslucency = 0.30f;
            p.flowerColor = {0.95f, 0.90f, 0.82f};
            p.flowerCenterColor = {0.55f, 0.42f, 0.20f};
            p.fruitDiameter = 0.036f; p.fruitAspect = 1.0f;
            p.fruitHanging = true; p.seedsPerFruit = 5; p.seedSize = 0.004f;
            p.fruitGreenColor = {0.42f, 0.52f, 0.16f};
            p.fruitRipeningColor = {0.82f, 0.65f, 0.14f};
            p.fruitMatureColor = {0.74f, 0.13f, 0.10f};
            p.fruitDecayColor = {0.32f, 0.14f, 0.10f};
            p.seedColor = {0.80f, 0.68f, 0.36f};
            p.density = 0.60f; p.heightFraction = 0.58f; p.maxStructures = 110;
            p.persists = true; p.overwintering = true;
            p.budStart = 0.48f; p.flowerStart = 0.58f; p.flowerEnd = 0.72f;
            p.fruitSetStart = 0.74f; p.fruitDevelopStart = 0.80f;
            p.matureStart = 0.90f; p.seedMatureStart = 0.94f;
            p.dropStart = 0.97f; p.dropEnd = 0.995f;
            p.fruitWaxiness = 0.35f; p.fruitRoughness = 0.40f;
            add(p);
        }
        { // Olea europaea: small clustered white-green flowers -> drupe.
            auto p = base("olea-europaea", "Olea europaea",
                          tree::TreeSpeciesId::Olive);
            p.flowerModel = BotanicalFlowerModel::SmallCluster;
            p.fruitModel = BotanicalFruitModel::Drupe;
            p.seedModel = BotanicalSeedModel::DrupeStone;
            p.petalCount = 4; p.petalSpreadDeg = 58.0f; p.petalCurvature = 0.22f;
            p.flowerClusterCount = 12; p.flowerDiameter = 0.011f;
            p.flowerTranslucency = 0.34f;
            p.flowerColor = {0.86f, 0.87f, 0.70f};
            p.flowerCenterColor = {0.74f, 0.68f, 0.26f};
            p.fruitDiameter = 0.019f; p.fruitAspect = 1.30f;
            p.seedsPerFruit = 1; p.seedSize = 0.011f;
            p.fruitGreenColor = {0.36f, 0.48f, 0.20f};
            p.fruitRipeningColor = {0.48f, 0.40f, 0.18f};
            p.fruitMatureColor = {0.14f, 0.10f, 0.08f};
            p.fruitDecayColor = {0.20f, 0.15f, 0.11f};
            p.seedColor = {0.48f, 0.38f, 0.22f};
            p.density = 0.62f; p.heightFraction = 0.52f; p.maxStructures = 140;
            p.budStart = 0.06f; p.flowerStart = 0.16f; p.flowerEnd = 0.27f;
            p.fruitSetStart = 0.29f; p.fruitDevelopStart = 0.36f;
            p.matureStart = 0.72f; p.seedMatureStart = 0.80f;
            p.dropStart = 0.88f; p.dropEnd = 0.96f;
            p.fruitWaxiness = 0.42f; p.fruitRoughness = 0.38f;
            add(p);
        }
        { // Quercus suber: spring catkins -> acorn with cupule.
            auto p = base("quercus-suber", "Quercus suber",
                          tree::TreeSpeciesId::CorkOak);
            p.flowerModel = BotanicalFlowerModel::Catkin;
            p.fruitModel = BotanicalFruitModel::Acorn;
            p.seedModel = BotanicalSeedModel::Acorn;
            p.petalCount = 0; p.flowerHanging = true; p.flowerClusterCount = 6;
            p.flowerDiameter = 0.010f;
            p.flowerColor = {0.70f, 0.62f, 0.30f};
            p.flowerCenterColor = {0.52f, 0.46f, 0.22f};
            p.fruitDiameter = 0.029f; p.fruitAspect = 1.55f;
            p.seedsPerFruit = 1; p.seedSize = 0.024f;
            p.fruitGreenColor = {0.36f, 0.44f, 0.18f};
            p.fruitRipeningColor = {0.48f, 0.38f, 0.18f};
            p.fruitMatureColor = {0.44f, 0.29f, 0.13f};
            p.fruitDecayColor = {0.24f, 0.18f, 0.11f};
            p.seedColor = {0.46f, 0.30f, 0.15f};
            p.density = 0.45f; p.heightFraction = 0.60f; p.maxStructures = 96;
            p.budStart = 0.04f; p.flowerStart = 0.14f; p.flowerEnd = 0.25f;
            p.fruitSetStart = 0.27f; p.fruitDevelopStart = 0.34f;
            p.matureStart = 0.73f; p.seedMatureStart = 0.80f;
            p.dropStart = 0.86f; p.dropEnd = 0.94f;
            p.fruitRoughness = 0.72f; p.fruitWaxiness = 0.20f;
            add(p);
        }
        { // Quercus ilex: holm oak acorns/cupules, slightly later calendar.
            auto p = base("quercus-ilex", "Quercus ilex",
                          tree::TreeSpeciesId::HolmOak);
            p.flowerModel = BotanicalFlowerModel::Catkin;
            p.fruitModel = BotanicalFruitModel::Acorn;
            p.seedModel = BotanicalSeedModel::Acorn;
            p.petalCount = 0; p.flowerHanging = true; p.flowerClusterCount = 5;
            p.flowerDiameter = 0.009f;
            p.flowerColor = {0.72f, 0.66f, 0.34f};
            p.flowerCenterColor = {0.54f, 0.48f, 0.24f};
            p.fruitDiameter = 0.025f; p.fruitAspect = 1.45f;
            p.seedsPerFruit = 1; p.seedSize = 0.020f;
            p.fruitGreenColor = {0.34f, 0.42f, 0.17f};
            p.fruitRipeningColor = {0.45f, 0.34f, 0.16f};
            p.fruitMatureColor = {0.38f, 0.24f, 0.10f};
            p.fruitDecayColor = {0.22f, 0.16f, 0.10f};
            p.seedColor = {0.42f, 0.27f, 0.13f};
            p.density = 0.48f; p.heightFraction = 0.58f; p.maxStructures = 104;
            p.budStart = 0.06f; p.flowerStart = 0.18f; p.flowerEnd = 0.29f;
            p.fruitSetStart = 0.31f; p.fruitDevelopStart = 0.38f;
            p.matureStart = 0.77f; p.seedMatureStart = 0.83f;
            p.dropStart = 0.89f; p.dropEnd = 0.96f;
            p.fruitRoughness = 0.74f; p.fruitWaxiness = 0.18f;
            add(p);
        }
        { // Castanea sativa: spiny catkins/burs containing chestnuts.
            auto p = base("castanea-sativa", "Castanea sativa",
                          tree::TreeSpeciesId::Chestnut);
            p.flowerModel = BotanicalFlowerModel::SpinyCluster;
            p.fruitModel = BotanicalFruitModel::SpinyBur;
            p.seedModel = BotanicalSeedModel::SpinyBurNut;
            p.petalCount = 0; p.flowerHanging = true; p.flowerClusterCount = 8;
            p.flowerDiameter = 0.012f;
            p.flowerColor = {0.92f, 0.90f, 0.74f};
            p.flowerCenterColor = {0.62f, 0.52f, 0.22f};
            p.fruitDiameter = 0.048f; p.fruitAspect = 1.05f;
            p.spiny = true; p.spineLength = 0.010f;
            p.seedsPerFruit = 3; p.seedSize = 0.022f;
            p.fruitGreenColor = {0.32f, 0.46f, 0.16f};
            p.fruitRipeningColor = {0.54f, 0.46f, 0.18f};
            p.fruitMatureColor = {0.42f, 0.27f, 0.13f};
            p.fruitDecayColor = {0.23f, 0.17f, 0.10f};
            p.seedColor = {0.36f, 0.20f, 0.10f};
            p.density = 0.50f; p.heightFraction = 0.56f; p.maxStructures = 108;
            p.budStart = 0.12f; p.flowerStart = 0.26f; p.flowerEnd = 0.42f;
            p.fruitSetStart = 0.45f; p.fruitDevelopStart = 0.50f;
            p.matureStart = 0.79f; p.seedMatureStart = 0.85f;
            p.dropStart = 0.91f; p.dropEnd = 0.97f;
            p.fruitRoughness = 0.86f; p.fruitWaxiness = 0.10f;
            p.seedPodLength = 0.045f;
            add(p);
        }
        { // Ficus carica: syconium development green->dark purple.
            auto p = base("ficus-carica", "Ficus carica",
                          tree::TreeSpeciesId::Fig);
            p.flowerModel = BotanicalFlowerModel::Syconium;
            p.fruitModel = BotanicalFruitModel::Syconium;
            p.seedModel = BotanicalSeedModel::SyconiumSeed;
            p.petalCount = 0; p.flowerClusterCount = 1;
            p.flowerDiameter = 0.018f;
            p.flowerColor = {0.48f, 0.46f, 0.22f};
            p.flowerCenterColor = {0.38f, 0.32f, 0.16f};
            p.fruitDiameter = 0.036f; p.fruitAspect = 1.10f;
            p.fruitHanging = false; p.seedsPerFruit = 24; p.seedSize = 0.002f;
            p.fruitGreenColor = {0.36f, 0.46f, 0.16f};
            p.fruitRipeningColor = {0.50f, 0.36f, 0.16f};
            p.fruitMatureColor = {0.24f, 0.10f, 0.18f};
            p.fruitDecayColor = {0.20f, 0.12f, 0.10f};
            p.seedColor = {0.66f, 0.56f, 0.30f};
            p.density = 0.42f; p.heightFraction = 0.48f; p.maxStructures = 88;
            p.budStart = 0.20f; p.flowerStart = 0.30f; p.flowerEnd = 0.52f;
            p.fruitSetStart = 0.54f; p.fruitDevelopStart = 0.58f;
            p.matureStart = 0.76f; p.seedMatureStart = 0.84f;
            p.dropStart = 0.90f; p.dropEnd = 0.97f;
            p.fruitWaxiness = 0.22f; p.fruitRoughness = 0.42f;
            add(p);
        }
        { // Laurus novocanariensis: tiny greenish flowers -> dark berries.
            auto p = base("laurus-novocanariensis", "Laurus novocanariensis",
                          tree::TreeSpeciesId::CanaryLaurel);
            p.flowerModel = BotanicalFlowerModel::TinyGreenish;
            p.fruitModel = BotanicalFruitModel::Berry;
            p.seedModel = BotanicalSeedModel::BerrySeed;
            p.petalCount = 0; p.flowerClusterCount = 10;
            p.flowerDiameter = 0.012f;
            p.flowerColor = {0.76f, 0.80f, 0.52f};
            p.flowerCenterColor = {0.52f, 0.56f, 0.26f};
            p.fruitDiameter = 0.018f; p.fruitAspect = 1.15f;
            p.seedsPerFruit = 1; p.seedSize = 0.011f;
            p.fruitGreenColor = {0.30f, 0.42f, 0.16f};
            p.fruitRipeningColor = {0.34f, 0.26f, 0.14f};
            p.fruitMatureColor = {0.12f, 0.10f, 0.15f};
            p.fruitDecayColor = {0.18f, 0.14f, 0.10f};
            p.seedColor = {0.26f, 0.18f, 0.12f};
            p.density = 0.52f; p.heightFraction = 0.52f; p.maxStructures = 100;
            p.budStart = 0.05f; p.flowerStart = 0.14f; p.flowerEnd = 0.25f;
            p.fruitSetStart = 0.27f; p.fruitDevelopStart = 0.34f;
            p.matureStart = 0.72f; p.seedMatureStart = 0.79f;
            p.dropStart = 0.86f; p.dropEnd = 0.94f;
            p.fruitWaxiness = 0.48f; p.fruitRoughness = 0.34f;
            add(p);
        }
        return v;
    }();
    return profiles;
}

const BotanicalReproductiveProfile& fallbackProfile() {
    static const BotanicalReproductiveProfile fallback = [] {
        BotanicalReproductiveProfile p;
        p.speciesId = "generic";
        p.scientificName = "Generic broadleaf";
        p.materialProfile = "reproductive.generic";
        p.petalMaterialProfile = "petal.generic";
        p.seedMaterialProfile = "seed.generic";
        return p;
    }();
    return fallback;
}

} // namespace

std::span<const BotanicalReproductiveProfile>
BotanicalReproductiveCatalog::profiles() {
    const auto& v = builtProfiles();
    return std::span<const BotanicalReproductiveProfile>(v.data(), v.size());
}

const BotanicalReproductiveProfile* BotanicalReproductiveCatalog::find(
    std::string_view speciesId) {
    for (const BotanicalReproductiveProfile& p : builtProfiles())
        if (p.speciesId == speciesId) return &p;
    return nullptr;
}

const BotanicalReproductiveProfile& BotanicalReproductiveCatalog::profileFor(
    std::string_view speciesId) {
    if (const BotanicalReproductiveProfile* p = find(speciesId)) return *p;
    return fallbackProfile();
}

bool BotanicalReproductiveCatalog::validateAll(std::string* error) {
    for (const BotanicalReproductiveProfile& p : builtProfiles())
        if (!p.validate(error)) return false;
    return true;
}
