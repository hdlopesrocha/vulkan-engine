#pragma once

#include <cstdint>
#include <string>

#include "src/core/clothing/GarmentDefinition.hpp"
#include "src/core/io/GeoJsonValue.hpp"

// Versioned .vkclothing garment asset document (format "vulkan-clothing",
// version 1). Deterministic JSON, validation, content hash and atomic save;
// rejects generated runtime state keys (octree/GPU/mesh caches).
class GarmentDocument {
public:
    static constexpr int kFormatVersion = 1;
    static constexpr const char* kFormatIdentifier = "vulkan-clothing";
    static constexpr const char* kExtension = ".vkclothing";

    std::string engineVersion = "0.1.0";
    std::string createdUtc;
    GarmentDefinition garment;
    std::string sourcePath;

    bool validate(std::string* error = nullptr,
                  std::vector<std::string>* warnings = nullptr) const;
    geojson::Value toJson() const;
    bool fromJson(const geojson::Value& root, std::string* error = nullptr);
    std::string serialize() const;
    bool deserialize(const std::string& json, std::string* error = nullptr);
    bool saveToFile(const std::string& path, std::string* error = nullptr) const;
    bool loadFromFile(const std::string& path, std::string* error = nullptr);
    uint64_t contentHash() const;
};
