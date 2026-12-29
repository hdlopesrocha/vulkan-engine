#pragma once

#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/civilizations/ArchitecturalMaterialRole.hpp"

// One procedural SDF primitive in a building plan. The JSON form emitted by
// toModelOperation() matches the generic `.vkmodel` operations schema so a
// plan can be stamped through the existing ModelDocument interpreter.
struct ArchitecturalPrimitive {
    enum class ShapeKind { Box, RoundedBox, Cylinder, Prism, Pyramid, Torus, Capsule, Ellipsoid };
    enum class Operation { Add, Cut };

    ShapeKind shape = ShapeKind::Box;
    Operation operation = Operation::Add;
    ArchitecturalMaterialRole material = ArchitecturalMaterialRole::StoneWall;
    // Box/roundedBox/prism: full size (x=width, y=height, z=depth).
    // Cylinder: x/z full diameter, y=height. Capsule: a/b endpoints + radius.
    glm::vec3 center{0.0f};
    glm::vec3 size{1.0f, 1.0f, 1.0f};
    float cornerRadius = 0.0f;
    glm::vec3 rotationDeg{0.0f}; // yaw, pitch, roll (ModelDocument convention)
    float tileSize = 0.25f;
    float simplifier = 0.05f;
    std::string group;
    std::string label;

    glm::vec3 boundsMin() const;
    glm::vec3 boundsMax() const;
    bool valid() const;
    std::string materialName() const;

    geojson::Value toModelOperation(const std::string& materialKey) const;
    geojson::Value toJson() const;
    bool fromJson(const geojson::Value& value);
};
