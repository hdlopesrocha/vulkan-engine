#include "src/world/botanical/BotanicalRootCatalog.hpp"

#include <vector>

namespace {

BotanicalRootProfile base(const char* id, const char* scientific,
                          tree::TreeSpeciesId legacy, BotanicalRootModel model) {
    BotanicalRootProfile p;
    p.speciesId = id;
    p.scientificName = scientific;
    p.legacySpecies = legacy;
    p.model = model;
    p.outerMaterialProfile = std::string("root-bark.") + id;
    p.exposedMaterialProfile = std::string("wood.") + id;
    return p;
}

const std::vector<BotanicalRootProfile>& builtProfiles() {
    static const std::vector<BotanicalRootProfile> profiles = [] {
        std::vector<BotanicalRootProfile> v;
        auto add = [&](BotanicalRootProfile p) { v.push_back(std::move(p)); };

        { // Cork oak: extensive lateral structural roots + strong anchors.
            auto p = base("quercus-suber", "Quercus suber",
                          tree::TreeSpeciesId::CorkOak,
                          BotanicalRootModel::CorkOakExtensiveLateral);
            p.lateralSpread = 1.35f; p.maxDepth = 0.72f;
            p.shallowFraction = 0.68f; p.structuralRadiusRatio = 0.72f;
            p.primaryCount = 8; p.secondaryCount = 4; p.tertiaryCount = 2;
            p.lateralAngleDeg = 74.0f; p.gravitropism = 0.45f;
            p.hydrotropism = 0.25f; p.anchoringStrength = 0.82f;
            p.surfaceExposure = 0.35f; p.surfaceExposureSlopeThreshold = 0.16f;
            p.fineRootDensity = 0.62f; p.tortuosity = 0.28f;
            add(p);
        }
        { // Holm oak: extensive lateral + deep exploration dry adaptation.
            auto p = base("quercus-ilex", "Quercus ilex",
                          tree::TreeSpeciesId::HolmOak,
                          BotanicalRootModel::HolmOakDualDepth);
            p.lateralSpread = 1.18f; p.maxDepth = 0.95f;
            p.shallowFraction = 0.48f; p.structuralRadiusRatio = 0.62f;
            p.primaryCount = 6; p.secondaryCount = 4; p.tertiaryCount = 2;
            p.lateralAngleDeg = 62.0f; p.gravitropism = 0.62f;
            p.hydrotropism = 0.32f; p.anchoringStrength = 0.72f;
            p.surfaceExposure = 0.18f; p.fineRootDensity = 0.58f;
            p.moistureSeek = 0.38f;
            add(p);
        }
        { // Olive: irregular structural roots + exposed surface roots.
            auto p = base("olea-europaea", "Olea europaea",
                          tree::TreeSpeciesId::Olive,
                          BotanicalRootModel::OliveIrregularExposed);
            p.lateralSpread = 1.05f; p.maxDepth = 0.58f;
            p.shallowFraction = 0.76f; p.structuralRadiusRatio = 0.66f;
            p.primaryCount = 5; p.secondaryCount = 3; p.tertiaryCount = 2;
            p.lateralAngleDeg = 56.0f; p.gravitropism = 0.36f;
            p.hydrotropism = 0.30f; p.tortuosity = 0.65f;
            p.surfaceExposure = 0.68f; p.surfaceExposureSlopeThreshold = 0.10f;
            p.fineRootDensity = 0.48f; p.knotTendency = 0.45f;
            add(p);
        }
        { // Stone pine: lateral anchoring + deeper roots with soil conditions.
            auto p = base("pinus-pinea", "Pinus pinea",
                          tree::TreeSpeciesId::StonePine,
                          BotanicalRootModel::StonePineLateralDeeper);
            p.lateralSpread = 1.10f; p.maxDepth = 0.95f;
            p.shallowFraction = 0.45f; p.structuralRadiusRatio = 0.58f;
            p.primaryCount = 6; p.secondaryCount = 3; p.tertiaryCount = 2;
            p.lateralAngleDeg = 58.0f; p.gravitropism = 0.55f;
            p.hydrotropism = 0.28f; p.anchoringStrength = 0.68f;
            p.surfaceExposure = 0.14f; p.fineRootDensity = 0.52f;
            add(p);
        }
        { // Maritime pine: adaptive soil depth/water, distinct structural +
            // absorptive roots.
            auto p = base("pinus-pinaster", "Pinus pinaster",
                          tree::TreeSpeciesId::MaritimePine,
                          BotanicalRootModel::MaritimePineSoilAdaptive);
            p.lateralSpread = 1.12f; p.maxDepth = 0.88f;
            p.shallowFraction = 0.52f; p.structuralRadiusRatio = 0.52f;
            p.primaryCount = 5; p.secondaryCount = 4; p.tertiaryCount = 2;
            p.lateralAngleDeg = 64.0f; p.gravitropism = 0.48f;
            p.soilResistanceResponse = 0.62f; p.obstacleAvoidance = 0.88f;
            p.hydrotropism = 0.48f; p.moistureSeek = 0.44f;
            p.surfaceExposure = 0.16f; p.fineRootDensity = 0.66f;
            add(p);
        }
        { // White willow: extensive moisture-seeking lateral roots.
            auto p = base("salix-alba", "Salix alba",
                          tree::TreeSpeciesId::Willow,
                          BotanicalRootModel::WhiteWillowMoistureSeeking);
            p.lateralSpread = 1.42f; p.maxDepth = 0.55f;
            p.shallowFraction = 0.80f; p.structuralRadiusRatio = 0.55f;
            p.primaryCount = 8; p.secondaryCount = 5; p.tertiaryCount = 2;
            p.lateralAngleDeg = 78.0f; p.gravitropism = 0.28f;
            p.hydrotropism = 0.85f; p.moistureSeek = 0.78f;
            p.fineRootDensity = 0.72f; p.tortuosity = 0.35f;
            p.surfaceExposure = 0.22f;
            add(p);
        }
        { // Black poplar: extensive lateral roots, moisture-responsive.
            auto p = base("populus-nigra", "Populus nigra",
                          tree::TreeSpeciesId::Poplar,
                          BotanicalRootModel::BlackPoplarLateralMoisture);
            p.lateralSpread = 1.48f; p.maxDepth = 0.62f;
            p.shallowFraction = 0.72f; p.structuralRadiusRatio = 0.58f;
            p.primaryCount = 9; p.secondaryCount = 4; p.tertiaryCount = 2;
            p.lateralAngleDeg = 76.0f; p.gravitropism = 0.34f;
            p.hydrotropism = 0.62f; p.moistureSeek = 0.60f;
            p.fineRootDensity = 0.68f; p.tortuosity = 0.30f;
            p.surfaceExposure = 0.18f;
            add(p);
        }
        return v;
    }();
    return profiles;
}

const BotanicalRootProfile& fallbackProfile() {
    static const BotanicalRootProfile fallback = [] {
        BotanicalRootProfile p;
        p.speciesId = "generic";
        p.scientificName = "Generic tree";
        p.outerMaterialProfile = "root-bark.generic";
        p.exposedMaterialProfile = "wood.generic";
        return p;
    }();
    return fallback;
}

} // namespace

std::span<const BotanicalRootProfile> BotanicalRootCatalog::profiles() {
    const auto& v = builtProfiles();
    return std::span<const BotanicalRootProfile>(v.data(), v.size());
}

const BotanicalRootProfile* BotanicalRootCatalog::find(std::string_view id) {
    for (const BotanicalRootProfile& p : builtProfiles())
        if (p.speciesId == id) return &p;
    return nullptr;
}

const BotanicalRootProfile& BotanicalRootCatalog::profileFor(
    std::string_view id) {
    if (const BotanicalRootProfile* p = find(id)) return *p;
    return fallbackProfile();
}

bool BotanicalRootCatalog::validateAll(std::string* error) {
    for (const BotanicalRootProfile& p : builtProfiles())
        if (!p.validate(error)) return false;
    return true;
}
