#pragma once

#include <map>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/core/math/geometry/Transformation.hpp"
#include "src/world/vehicles/VehicleComponentCategory.hpp"
#include "src/world/vehicles/VehicleGeometry.hpp"

// One independently identifiable vehicle component or logical group. The
// component is a pure data record; hierarchy, inherited transforms, effective
// visibility and rendering placement are evaluated by VehicleAssembly.
struct VehicleComponent {
    std::string id;
    std::string name;
    VehicleComponentCategory category = VehicleComponentCategory::Other;
    std::string parent; // empty -> vehicle root

    // Local transform relative to the parent component. Rotation uses the
    // engine's yaw/pitch/roll order in degrees (Transformation::getRotation).
    glm::vec3 position{0.0f};
    glm::vec3 rotationDeg{0.0f};
    glm::vec3 scale{1.0f};

    bool visible = true;
    bool enabled = true;
    std::string material;
    float tile = 0.05f; // octree apply minSize in metres
    VehicleGeometry geometry;

    // Optional pivot (local frame) and named attachment points for future
    // opening/steering/suspension interactions.
    bool hasPivot = false;
    glm::vec3 pivot{0.0f};
    glm::vec3 pivotAxis{0.0f, 1.0f, 0.0f};
    std::map<std::string, glm::vec3> anchors;

    // Optional metadata used by the component library and creator.
    std::vector<std::string> tags;
    std::string slot; // optional replaceable-component socket id
    std::string part; // optional source part definition id

    bool isGroup() const { return geometry.isGroup(); }
    glm::quat localRotation() const {
        return Transformation::getRotation(rotationDeg.x, rotationDeg.y,
                                           rotationDeg.z);
    }
};
