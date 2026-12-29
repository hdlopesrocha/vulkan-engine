#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/botanical/BotanicalLayerConfig.hpp"
#include "src/world/trees/species/TreeAgeStage.hpp"
#include "src/world/trees/species/TreeSpeciesId.hpp"

namespace tree {
struct TreeSpeciesProfile;
}

// Reusable data-driven botanical species definition. It owns identity,
// common/scientific names, supported layer configurations and material profile
// references; morphology, seasonal behaviour and variation inherit directly
// from the existing immutable tree::TreeSpeciesProfile linked by
// `legacySpecies`, so no botanical data is duplicated.
struct BotanicalSpeciesDefinition {
    static constexpr int kFormatVersion = 1;
    static constexpr const char* kFormatIdentifier =
        "vulkan-botanical-species";

    std::string id;              // stable slug, e.g. "quercus-suber"
    std::string scientificName;  // e.g. "Quercus suber"
    std::vector<std::string> commonNames;
    tree::TreeSpeciesId legacySpecies = tree::TreeSpeciesId::GenericBroadleaf;
    std::vector<tree::TreeAgeStage> growthStages;
    std::vector<BotanicalLayerConfig> layers;
    std::uint32_t version = 1u;

    const tree::TreeSpeciesProfile& profile() const;

    bool supportsLayer(BotanicalLayerType type) const;
    const BotanicalLayerConfig* layer(BotanicalLayerType type) const;
    BotanicalLayerConfig* layer(BotanicalLayerType type);

    bool validate(std::string* error = nullptr) const;

    geojson::Value toJson() const;
    bool fromJson(const geojson::Value& node, std::string* error = nullptr);
    std::string serialize() const;
    bool deserialize(const std::string& json, std::string* error = nullptr);
};
