#pragma once

#include <map>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/vehicles/VehicleComponent.hpp"
#include "src/world/vehicles/VehicleMaterial.hpp"

class JsonWriter;

// Reusable, data-driven component definition loaded from a `.vkpart` file
// (format "vulkan-vehicle-part", v1). A definition supplies one replaceable
// part in its own local frame: materials, component templates (with optional
// `$parameter` placeholders in numeric fields), default parameters, variants,
// compatible vehicle categories, slot patterns and compatibility constraints.
// It never contains executable code.
class VehiclePartDefinition {
public:
    static constexpr int kFormatVersion = 1;
    static constexpr const char* kFormatIdentifier = "vulkan-vehicle-part";
    static constexpr const char* kExtension = ".vkpart";

    std::string id;
    std::string name;
    std::string description;
    std::string category;
    std::string subcategory;
    std::string version = "1.0.0";
    std::string engineVersion = "0.1.0";
    std::string createdUtc;
    int formatVersion = kFormatVersion;
    bool builtIn = false;

    std::vector<std::string> slots; // wildcard patterns, e.g. "wheel.*"
    std::vector<std::string> vehicleCategories; // empty = all
    geojson::Value constraints; // object (requires/categories/excludes)
    std::map<std::string, float> parameters; // defaults
    std::map<std::string, std::map<std::string, float>> variants;
    geojson::Value materialsJson;
    geojson::Value componentsJson;
    geojson::Value extraFields;
    std::string sourcePath;

    VehiclePartDefinition();

    bool validate(std::string* error = nullptr) const;
    static bool parse(const geojson::Value& json, VehiclePartDefinition& out,
                      std::string* error = nullptr);
    static bool parseJson(const std::string& json, VehiclePartDefinition& out,
                          std::string* error = nullptr);
    bool loadFromFile(const std::string& path, std::string* error = nullptr);
    bool saveToFile(const std::string& path, std::string* error = nullptr) const;
    std::string serialize() const;

    std::map<std::string, float> effectiveParameters(
        const std::string& variant,
        const std::map<std::string, float>& overrides = {}) const;
    std::vector<std::string> variantNames() const;
    bool supportsSlot(const std::string& socket) const;

    // Instantiates the part into components/materials ready to append to a
    // VehicleAssembly. Component ids are prefixed with `prefix`; root
    // components are parented to `socketParent` and offset by socketPosition.
    bool instantiate(const std::string& prefix, const std::string& slot,
                     const std::string& socketParent,
                     const glm::vec3& socketPosition,
                     const std::string& variant,
                     const std::map<std::string, float>& overrides,
                     std::vector<VehicleMaterial>& materialsOut,
                     std::vector<VehicleComponent>& componentsOut,
                     std::string* error = nullptr) const;

    static bool slotMatches(const std::string& pattern,
                            const std::string& socket);
};
