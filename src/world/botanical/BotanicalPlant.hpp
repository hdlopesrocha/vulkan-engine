#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/botanical/BotanicalLayerConfig.hpp"
#include "src/world/botanical/BotanicalSpeciesDefinition.hpp"
#include "src/world/trees/species/TreeAgeStage.hpp"
#include "src/world/trees/species/VariationProfile.hpp"

// Persistent configuration of one individual plant. Generated runtime data is
// kept separately in BotanicalPlantRuntime. The stable instance id + species
// id + seed define deterministic, hierarchical identity; layer configurations
// can be edited independently without touching other individuals.
struct BotanicalPlant {
    static constexpr int kFormatVersion = 1;
    static constexpr const char* kFormatIdentifier = "vulkan-botanical-plant";

    std::string id;         // stable instance identifier
    std::string speciesId;  // stable BotanicalSpeciesCatalog id
    std::uint64_t seed = 0u;
    tree::TreeAgeStage growthStage = tree::TreeAgeStage::Mature;
    tree::VariationProfile variation;
    float variationIntensity = 1.0f;
    std::vector<BotanicalLayerConfig> layers;
    std::uint32_t version = 1u;

    static BotanicalPlant create(const BotanicalSpeciesDefinition& species,
                                 std::string instanceId,
                                 std::uint64_t seed = 0u);

    bool supportsLayer(BotanicalLayerType type) const;
    const BotanicalLayerConfig* layer(BotanicalLayerType type) const;
    BotanicalLayerConfig* layer(BotanicalLayerType type);
    std::uint64_t layerSeed(BotanicalLayerType type) const;
    void setSeed(std::uint64_t newSeed);

    bool validate(const BotanicalSpeciesDefinition& species,
                  std::string* error = nullptr) const;

    geojson::Value toJson() const;
    bool fromJson(const geojson::Value& node,
                  const BotanicalSpeciesDefinition* species = nullptr,
                  std::string* error = nullptr);
    std::string serialize() const;
    bool deserialize(const std::string& json,
                     const BotanicalSpeciesDefinition* species = nullptr,
                     std::string* error = nullptr);
};
