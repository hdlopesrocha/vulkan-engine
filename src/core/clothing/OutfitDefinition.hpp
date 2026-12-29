#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "src/core/clothing/GarmentInstanceConfig.hpp"
#include "src/core/io/GeoJsonValue.hpp"

// Versioned `.vkoutfit` outfit definition document (format "vulkan-outfit",
// v1). Stores a named reusable combination as stable garment IDs plus
// per-instance fit/material/layer configuration; never stores generated
// geometry, world transforms, GPU buffers or renderer state.
class OutfitDefinition {
public:
    static constexpr int kFormatVersion = 1;
    static constexpr const char* kFormatIdentifier = "vulkan-outfit";
    static constexpr const char* kExtension = ".vkoutfit";

    std::string id;
    std::string name;
    std::string description;
    uint32_t schemaVersion = 1;
    std::string engineVersion = "0.1.0";
    std::string createdUtc;
    std::vector<GarmentInstanceConfig> instances;
    std::vector<std::string> tags;
    geojson::Value extraFields;

    void sanitize();
    bool validate(std::string* error = nullptr) const;
    geojson::Value toJson() const;
    bool fromJson(const geojson::Value& root, std::string* error = nullptr);
    std::string serialize() const;
    bool deserialize(const std::string& json, std::string* error = nullptr);
    bool saveToFile(const std::string& path, std::string* error = nullptr) const;
    bool loadFromFile(const std::string& path, std::string* error = nullptr);
    uint64_t contentHash() const;
};
