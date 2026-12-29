#pragma once

#include <string>

#include <glm/glm.hpp>

#include "src/core/io/GeoJsonValue.hpp"

class JsonWriter;

// One named appearance role of a vehicle (paint, glass, rubber, metal, ...).
// Rendering maps it to an existing engine material brush: a procedural
// catalogue base (0..112, MSB set) or a loaded source material index, plus the
// octree HSV tint. The PBR metadata is authoring/UI information and keeps a
// stable appearance description independent from the concrete brush index.
struct VehicleMaterial {
    std::string name;
    bool procedural = true;
    int base = 19;
    glm::vec3 hsv{0.0f, 0.5f, 0.5f};
    float painterScale = 1.0f;
    glm::vec3 albedo{0.5f, 0.5f, 0.5f};
    float roughness = 0.5f;
    float metallic = 0.0f;
    glm::vec3 emission{0.0f, 0.0f, 0.0f};
    float emissionIntensity = 0.0f;
    bool emissive = false;

    int brushIndex() const;
    glm::vec3 hsvColor() const { return hsv; }

    // Emissive roles use a high-V tint plus emissive metadata; the octree
    // brush path shades them as bright painted surfaces.
    void writeJson(JsonWriter& writer) const;
    static bool readJson(const std::string& name, const geojson::Value& node,
                         VehicleMaterial& out, std::string* error = nullptr);
};
