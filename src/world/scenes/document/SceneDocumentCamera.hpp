#pragma once

#include <string>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/core/io/GeoJsonValue.hpp"

class JsonWriter;

// Preferred framing pose stored in a `.vkscene` document. Euler angles follow
// the engine's makeSceneCameraPose convention (yaw around Y, pitch around X,
// roll around Z, degrees). `farPlane <= 0` keeps the user's current far plane.
class SceneDocumentCamera {
public:
    bool valid = false;
    glm::vec3 position{0.0f};
    float yawDeg = 0.0f;
    float pitchDeg = 0.0f;
    float rollDeg = 0.0f;
    float farPlane = 0.0f;

    glm::quat orientation() const;

    bool validate(std::string* error = nullptr) const;
    void writeJson(JsonWriter& writer) const;
    static bool readJson(const geojson::Value& node, SceneDocumentCamera& out,
                         std::string* error = nullptr);
};
