#include "src/world/ecosystem/EcosystemPreset.hpp"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <string>

#include "src/world/ecosystem/EcosystemConfig.hpp"
#include "src/world/ecosystem/EcosystemDisturbanceType.hpp"
#include "src/world/trees/species/TreeSpeciesId.hpp"

namespace {

std::string lowerName(const char* name) {
    if (name == nullptr) return {};
    std::string out(name);
    for (char& c : out)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

} // namespace

EcosystemPreset ecosystemPresetFromName(const char* name) {
    const std::string key = lowerName(name);
    if (key.empty()) return EcosystemPreset::TemperateMixedForest;
    if (key == "mediterranean" || key == "mediterranean woodland" ||
        key == "mediterranean_woodland" || key == "med")
        return EcosystemPreset::MediterraneanWoodland;
    if (key == "temperate" || key == "temperate mixed forest" ||
        key == "temperate_mixed_forest" || key == "mixed")
        return EcosystemPreset::TemperateMixedForest;
    if (key == "coniferous" || key == "coniferous forest" ||
        key == "coniferous_forest" || key == "conifer")
        return EcosystemPreset::ConiferousForest;
    if (key == "alpine") return EcosystemPreset::Alpine;
    if (key == "grassland" || key == "meadow") return EcosystemPreset::Grassland;
    if (key == "shrubland" || key == "scrub" || key == "maquis")
        return EcosystemPreset::Shrubland;
    if (key == "riparian" || key == "riparian woodland" ||
        key == "riparian_woodland" || key == "riverbank")
        return EcosystemPreset::RiparianWoodland;
    if (key == "wetland" || key == "marsh" || key == "swamp")
        return EcosystemPreset::Wetland;
    if (key == "semi-arid" || key == "semi-arid vegetation" ||
        key == "semiarid" || key == "semi_arid" || key == "arid")
        return EcosystemPreset::SemiArid;
    for (int i = 0; i < kEcosystemPresetCount; ++i) {
        if (lowerName(kEcosystemPresetNames[i]) == key)
            return static_cast<EcosystemPreset>(i);
    }
    return EcosystemPreset::TemperateMixedForest;
}

const char* ecosystemPresetName(EcosystemPreset preset) {
    const int index = static_cast<int>(preset);
    if (index < 0 || index >= kEcosystemPresetCount) return "?";
    return kEcosystemPresetNames[index];
}

void applyEcosystemPreset(EcosystemPreset preset, EcosystemConfig& config) {
    const int index = static_cast<int>(preset);
    if (index < 0 || index >= kEcosystemPresetCount)
        preset = EcosystemPreset::TemperateMixedForest;
    config.preset = preset;
    config.disturbanceType = EcosystemDisturbanceType::Windthrow;
    config.fireEnabled = false;
    config.initialSuccessionStage = -1;
    config.seasonalResponse = 1.0f;
    config.rootSoilFeedback = true;
    config.rootSoilInfluence = 0.50f;
    config.competitionRadiusMeters = 128.0f;
    switch (preset) {
        case EcosystemPreset::MediterraneanWoodland:
            config.simulationYears = 85.0f;
            config.regenerationSpeed = 1.0f;
            config.speciesDiversity = 0.58f;
            config.competitionIntensity = 0.62f;
            config.forestDensity = 0.88f;
            config.canopyCoverage = 0.70f;
            config.disturbanceIntensity = 0.16f;
            break;
        case EcosystemPreset::TemperateMixedForest:
            config.simulationYears = 120.0f;
            config.regenerationSpeed = 1.0f;
            config.speciesDiversity = 0.82f;
            config.competitionIntensity = 0.65f;
            config.forestDensity = 1.0f;
            config.canopyCoverage = 0.84f;
            config.disturbanceIntensity = 0.12f;
            break;
        case EcosystemPreset::ConiferousForest:
            config.simulationYears = 135.0f;
            config.regenerationSpeed = 0.85f;
            config.speciesDiversity = 0.48f;
            config.competitionIntensity = 0.70f;
            config.forestDensity = 0.96f;
            config.canopyCoverage = 0.86f;
            config.disturbanceIntensity = 0.10f;
            break;
        case EcosystemPreset::Alpine:
            config.simulationYears = 55.0f;
            config.regenerationSpeed = 0.55f;
            config.speciesDiversity = 0.58f;
            config.competitionIntensity = 0.42f;
            config.forestDensity = 0.24f;
            config.canopyCoverage = 0.30f;
            config.disturbanceIntensity = 0.20f;
            config.rootSoilInfluence = 0.40f;
            break;
        case EcosystemPreset::Grassland:
            config.simulationYears = 28.0f;
            config.regenerationSpeed = 1.15f;
            config.speciesDiversity = 0.64f;
            config.competitionIntensity = 0.34f;
            config.forestDensity = 0.06f;
            config.canopyCoverage = 0.16f;
            config.disturbanceIntensity = 0.24f;
            config.rootSoilInfluence = 0.45f;
            break;
        case EcosystemPreset::Shrubland:
            config.simulationYears = 42.0f;
            config.regenerationSpeed = 1.0f;
            config.speciesDiversity = 0.68f;
            config.competitionIntensity = 0.46f;
            config.forestDensity = 0.18f;
            config.canopyCoverage = 0.28f;
            config.disturbanceIntensity = 0.28f;
            config.rootSoilInfluence = 0.55f;
            break;
        case EcosystemPreset::RiparianWoodland:
            config.simulationYears = 95.0f;
            config.regenerationSpeed = 1.15f;
            config.speciesDiversity = 0.86f;
            config.competitionIntensity = 0.56f;
            config.forestDensity = 0.98f;
            config.canopyCoverage = 0.80f;
            config.disturbanceIntensity = 0.14f;
            break;
        case EcosystemPreset::Wetland:
            config.simulationYears = 70.0f;
            config.regenerationSpeed = 1.10f;
            config.speciesDiversity = 0.76f;
            config.competitionIntensity = 0.44f;
            config.forestDensity = 0.52f;
            config.canopyCoverage = 0.48f;
            config.disturbanceIntensity = 0.10f;
            config.rootSoilInfluence = 0.65f;
            break;
        case EcosystemPreset::SemiArid:
            config.simulationYears = 45.0f;
            config.regenerationSpeed = 0.70f;
            config.speciesDiversity = 0.52f;
            config.competitionIntensity = 0.50f;
            config.forestDensity = 0.20f;
            config.canopyCoverage = 0.20f;
            config.disturbanceIntensity = 0.24f;
            config.rootSoilInfluence = 0.55f;
            break;
        default:
            break;
    }
    config.sanitize();
}

int ecosystemPresetTreeSpeciesId(EcosystemPreset preset, int family) {
    if (family < 0 || family >= 3) return -1;
    using tree::TreeSpeciesId;
    switch (preset) {
        case EcosystemPreset::MediterraneanWoodland: {
            static constexpr int ids[3] = {
                static_cast<int>(TreeSpeciesId::CorkOak),
                static_cast<int>(TreeSpeciesId::HolmOak),
                static_cast<int>(TreeSpeciesId::StonePine)};
            return ids[family];
        }
        case EcosystemPreset::TemperateMixedForest: {
            static constexpr int ids[3] = {
                static_cast<int>(TreeSpeciesId::PedunculateOak),
                static_cast<int>(TreeSpeciesId::Birch),
                static_cast<int>(TreeSpeciesId::GenericConifer)};
            return ids[family];
        }
        case EcosystemPreset::ConiferousForest: {
            static constexpr int ids[3] = {
                static_cast<int>(TreeSpeciesId::HolmOak),
                static_cast<int>(TreeSpeciesId::GenericConifer),
                static_cast<int>(TreeSpeciesId::MaritimePine)};
            return ids[family];
        }
        case EcosystemPreset::Alpine: {
            static constexpr int ids[3] = {
                static_cast<int>(TreeSpeciesId::MadeiraHeather),
                static_cast<int>(TreeSpeciesId::MadeiraJuniper),
                static_cast<int>(TreeSpeciesId::GenericShrub)};
            return ids[family];
        }
        case EcosystemPreset::Grassland: {
            static constexpr int ids[3] = {
                static_cast<int>(TreeSpeciesId::Olive),
                static_cast<int>(TreeSpeciesId::Almond),
                static_cast<int>(TreeSpeciesId::GenericShrub)};
            return ids[family];
        }
        case EcosystemPreset::Shrubland: {
            static constexpr int ids[3] = {
                static_cast<int>(TreeSpeciesId::GenericShrub),
                static_cast<int>(TreeSpeciesId::Olive),
                static_cast<int>(TreeSpeciesId::Carob)};
            return ids[family];
        }
        case EcosystemPreset::RiparianWoodland: {
            static constexpr int ids[3] = {
                static_cast<int>(TreeSpeciesId::Willow),
                static_cast<int>(TreeSpeciesId::Poplar),
                static_cast<int>(TreeSpeciesId::Ash)};
            return ids[family];
        }
        case EcosystemPreset::Wetland: {
            static constexpr int ids[3] = {
                static_cast<int>(TreeSpeciesId::Willow),
                static_cast<int>(TreeSpeciesId::Poplar),
                static_cast<int>(TreeSpeciesId::Birch)};
            return ids[family];
        }
        case EcosystemPreset::SemiArid: {
            static constexpr int ids[3] = {
                static_cast<int>(TreeSpeciesId::Olive),
                static_cast<int>(TreeSpeciesId::Carob),
                static_cast<int>(TreeSpeciesId::Almond)};
            return ids[family];
        }
        default:
            return -1;
    }
}
