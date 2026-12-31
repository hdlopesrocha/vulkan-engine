#pragma once

#include <string>

#include <glm/glm.hpp>

#include "src/core/io/GeoJsonValue.hpp"

class JsonWriter;

// One light entry in a `.vkscene` document. The values map directly to the
// engine's `lighting::DirectionalLight` and `lighting::PointLight` state:
// directional `direction` follows the light-to-scene convention, point fields
// carry position, color, intensity, attenuation (constant/linear/quadratic)
// and optional range (0 = unlimited).
class SceneDocumentLight {
public:
    enum class Type { Directional, Point };

    Type type = Type::Directional;
    std::string name;
    bool enabled = true;
    bool castShadows = true;
    glm::vec3 color{1.0f};
    float intensity = 1.0f;
    glm::vec3 direction{0.0f, -1.0f, 0.0f};
    glm::vec3 position{0.0f};
    glm::vec3 attenuation{1.0f, 0.09f, 0.032f};
    float range = 0.0f;
    // Optional directional floodlight beam (stadium spot approximation):
    // finite fixture position and angular cone. Encoded into the existing
    // reserved DirectionalLightUniform fields; GPU record layout unchanged.
    bool spot = false;
    glm::vec3 spotPosition{0.0f};
    float spotBeamAngleDeg = 20.0f;
    float spotSoftness = 0.35f;

    bool validate(std::string* error = nullptr) const;
    void writeJson(JsonWriter& writer) const;
    static bool readJson(const geojson::Value& node, SceneDocumentLight& out,
                         std::string* error = nullptr);
};
