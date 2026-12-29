#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/civilizations/ArchitecturalPrimitive.hpp"
#include "src/world/civilizations/ResidentialOpening.hpp"
#include "src/world/civilizations/ResidentialRoom.hpp"

// Complete procedural representation of a building: ordered SDF primitives,
// rooms, openings and provenance metadata. Serializable to JSON and to the
// `.vkmodel` operations schema consumed by the existing ModelDocument.
struct ArchitecturalPlan {
    std::string typologyId;
    std::string styleId;
    std::string regionId;
    std::string periodId;
    std::string title;
    uint64_t seed = 0;

    std::vector<ArchitecturalPrimitive> primitives;
    std::vector<ResidentialRoom> rooms;
    std::vector<ResidentialOpening> openings;
    std::vector<std::string> materialIds;
    std::vector<std::string> provenance;
    std::vector<std::string> warnings;

    glm::vec3 boundsMin() const;
    glm::vec3 boundsMax() const;
    float floorArea() const;
    int primitiveCount() const { return static_cast<int>(primitives.size()); }
    uint64_t contentHash() const;

    geojson::Value toJson() const;
    bool fromJson(const geojson::Value& value);
    std::string serialize() const;
    // ModelDocument-compatible JSON (format vulkan-model, v1) for the existing
    // generic interpreter/stamper (ModelDocument::stamp). Procedural-only
    // material definitions map ArchitecturalMaterialRole names to base+hsv.
    geojson::Value toModelDocumentJson() const;
    std::string serializeModelDocument() const;
};
