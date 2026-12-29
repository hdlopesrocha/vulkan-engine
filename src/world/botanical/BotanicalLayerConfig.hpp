#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/botanical/BotanicalLayerType.hpp"

// Configuration of one botanical layer. This is persistent authoring data:
// geometry-defining fields are separated from material-only fields so the
// invalidation layer can update shading without regenerating geometry.
struct BotanicalLayerConfig {
    BotanicalLayerType type = BotanicalLayerType::StructuralSystem;
    bool enabled = true;
    std::uint64_t seed = 0u;
    std::uint32_t version = 1u;
    std::vector<BotanicalLayerType> dependencies;

    // Geometry/configuration parameters keyed by stable names.
    std::map<std::string, double> parameters;

    // Material-only fields (procedural material profile reference, scene
    // material index and optional tint/parameter overrides).
    std::string materialProfile;
    int materialIndex = -1;
    glm::vec3 materialTint{1.0f, 1.0f, 1.0f};
    std::map<std::string, double> materialParameters;

    bool operator==(const BotanicalLayerConfig&) const = default;

    bool sameGeometry(const BotanicalLayerConfig& other) const;
    bool sameMaterial(const BotanicalLayerConfig& other) const;
    bool validate(std::string* error = nullptr) const;

    geojson::Value toJson() const;
    bool fromJson(const geojson::Value& node, std::string* error = nullptr);
};

BotanicalLayerConfig botanicalDefaultLayerConfig(BotanicalLayerType type);
