#pragma once

#include <string>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/trees/FoliageParameters.hpp"

// Versioned `.vkfoliage` leaf-card/foliage parameter document (format
// "vulkan-foliage", v2; v1 documents load with neutral botanical defaults).
// A `.vktree` references one `.vkfoliage` instead of duplicating foliage fields
// inline.
class FoliageDocument {
public:
    static constexpr int kFormatVersion = 2;
    static constexpr const char* kFormatIdentifier = "vulkan-foliage";
    static constexpr const char* kExtension = ".vkfoliage";

    std::string name = "Untitled Foliage";
    std::string description;
    std::string engineVersion = "0.1.0";
    int formatVersion = kFormatVersion;
    tree::FoliageParameters parameters;
    std::string sourcePath;

    geojson::Value toJson() const;
    bool fromJson(const geojson::Value& node, std::string* error = nullptr);
    bool validate(std::string* error = nullptr) const;
    std::string serialize() const;
    bool deserialize(const std::string& json, std::string* error = nullptr);
    bool saveToFile(const std::string& path, std::string* error = nullptr) const;
    bool loadFromFile(const std::string& path, std::string* error = nullptr);
};
