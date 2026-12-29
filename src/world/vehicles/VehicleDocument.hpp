#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/vehicles/VehicleComponent.hpp"
#include "src/world/vehicles/VehicleMaterial.hpp"

class VehicleAssembly;
class JsonWriter;

// Versioned `.vkvehicle` definition (format "vulkan-vehicle", v1). A vehicle
// definition is a deterministic, validated recipe for one vehicle model:
// metadata/configuration, its bounds, appearance materials and the complete
// component hierarchy with independent procedural SDF geometry. It never
// stores octree nodes, generated SDF arrays or GPU buffers.
class VehicleDocument {
public:
    static constexpr int kFormatVersion = 1;
    static constexpr const char* kFormatIdentifier = "vulkan-vehicle";
    static constexpr const char* kExtension = ".vkvehicle";

    std::string id;
    std::string name = "Untitled Vehicle";
    std::string description;
    std::string category = "Sedan";
    std::string variant = "Standard";
    std::string baseTemplate;
    std::string engineVersion = "0.1.0";
    std::string createdUtc;
    int formatVersion = kFormatVersion;

    glm::vec3 boundsMin{-3.0f, -2.0f, -3.0f};
    float boundsLength = 6.0f;
    std::string paintMaterial = "paint.body";

    // Free-form configuration record (dimensions, drivetrain layout, engine,
    // transmission, interior package, etc.) consumed by the library,
    // configurator and compatibility checks.
    geojson::Value configuration;
    std::vector<VehicleMaterial> materials;
    std::vector<VehicleComponent> components;

    std::string sourcePath;
    bool builtIn = false;

    VehicleDocument();

    const VehicleMaterial* findMaterial(const std::string& materialName) const;
    VehicleMaterial* findMaterial(const std::string& materialName);
    const VehicleComponent* findComponent(const std::string& componentId) const;
    VehicleComponent* findComponent(const std::string& componentId);

    bool validate(std::string* error = nullptr,
                  std::vector<std::string>* warnings = nullptr) const;
    std::string serialize() const;
    bool deserialize(const std::string& json, std::string* error = nullptr);
    bool loadFromFile(const std::string& path, std::string* error = nullptr);
    bool saveToFile(const std::string& path, std::string* error = nullptr) const;
    uint64_t contentHash() const;

    // Shared component JSON codec used by vehicle and part definitions.
    static bool parseComponentJson(const geojson::Value& node,
                                   VehicleComponent& out,
                                   std::string* error = nullptr);
    static void writeComponentJson(JsonWriter& writer,
                                   const VehicleComponent& component);

    // Deep copy as a user-editable vehicle definition.
    VehicleDocument cloneAsUserCopy(const std::string& newId,
                                    const std::string& newName) const;
};
