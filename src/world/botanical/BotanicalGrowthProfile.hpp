#pragma once

#include <array>
#include <cstdint>
#include <string>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/botanical/BotanicalGrowthCurve.hpp"
#include "src/world/botanical/BotanicalLifeStage.hpp"
#include "src/world/trees/species/TreeSpeciesId.hpp"

// Species life-cycle growth profile. Development is normalized [0,1] across
// Seedling(0) .. Ancient(1); preview time and real chronological years are
// separate representations (referenceYearsScale is derived from the existing
// species profile lifespan, not a claimed precise growth rate).
struct BotanicalGrowthProfile {
    std::string speciesId;
    std::string scientificName;
    tree::TreeSpeciesId legacySpecies = tree::TreeSpeciesId::GenericBroadleaf;

    // Life-stage endpoint boundaries in normalized development order.
    std::array<float, static_cast<std::size_t>(BotanicalLifeStage::Count)>
        stageStart{{0.0f, 0.14f, 0.30f, 0.55f, 0.78f, 0.91f}};

    BotanicalGrowthCurve heightCurve;
    BotanicalGrowthCurve diameterCurve;
    BotanicalGrowthCurve structureCurve;
    BotanicalGrowthCurve rootCurve;
    BotanicalGrowthCurve foliageCurve;
    BotanicalGrowthCurve reproductiveCurve;
    BotanicalGrowthCurve seasonalCurve;

    float seasonalAmplitude = 0.18f;
    float environmentSensitivity = 0.55f;
    float foliagePeakAt = 0.62f;
    float reproductiveMatureAt = 0.55f;
    float rootExpansionAt = 0.45f;
    float branchEmergenceAt = 0.24f;
    float previewDurationSeconds = 60.0f;
    float referenceYearsScale = 1.0f; // multiplied by species lifespan years

    bool validate(std::string* error = nullptr) const;
    BotanicalLifeStage lifeStageAt(float development) const;
    tree::TreeAgeStage treeAgeStageAt(float development) const;
    // Approximate real chronological age reference derived from the existing
    // botanical profile lifespan; preview playback is independent of this.
    float referenceYearsAt(float development) const;
    geojson::Value toJson() const;
    bool fromJson(const geojson::Value& node, std::string* error = nullptr);
};
