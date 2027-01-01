#pragma once

#include <string>

#include <glm/glm.hpp>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/core/types/AutomotivePbrParams.hpp"

class JsonWriter;

// One named appearance role of a vehicle (paint, glass, rubber, metal, ...).
// Rendering maps it to a reserved automotive material slot in the shared GPU
// Material table (albedo, metallic, roughness, clearcoat, IOR/Fresnel,
// transmission, emission). The legacy `base`/`hsv`/`procedural` fields remain
// readable/writable so older `.vkvehicle`/`.vkpart` documents round-trip and
// tools still have a stable tint; they are no longer the primary appearance
// path for vehicles. Defaults keep old documents neutral (no uninitialized
// fields) and `albedo` falls back to the HSV tint when omitted.
struct VehicleMaterial {
    std::string name;
    bool procedural = true;
    int base = 19;
    glm::vec3 hsv{0.0f, 0.5f, 0.5f};
    float painterScale = 1.0f;
    glm::vec3 albedo{0.5f, 0.5f, 0.5f};
    float roughness = 0.5f;
    float metallic = 0.0f;
    float clearcoat = 0.0f;              // 0..1 clearcoat weight
    float clearcoatRoughness = 0.08f;    // 0..1 separate coat lobe
    float ior = 1.5f;                    // 1.0..2.5 dielectric index
    float transmission = 0.0f;           // 0 opaque .. 1 glazing transmission
    float thickness = 0.0f;              // authored glazing thickness (m)
    float microVariation = 0.0f;         // 0..1 subtle flake/micro variation
    glm::vec3 emission{0.0f, 0.0f, 0.0f};
    float emissionIntensity = 0.0f;
    bool emissive = false;

    int brushIndex() const;
    glm::vec3 hsvColor() const { return hsv; }
    float dielectricF0() const;
    AutomotivePbrParams toAutomotiveParams() const;

    void writeJson(JsonWriter& writer) const;
    static bool readJson(const std::string& name, const geojson::Value& node,
                         VehicleMaterial& out, std::string* error = nullptr);
};

// HSV (h in degrees 0..360, s/v 0..1) to linear RGB, matching the generator
// and the runtime paint tint edit path.
glm::vec3 vehicleHsvToLinearRgb(const glm::vec3& hsv);
