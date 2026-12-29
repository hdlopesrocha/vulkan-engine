#pragma once

#include <map>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/clothing/GarmentBoneBinding.hpp"
#include "src/core/clothing/GarmentComponentType.hpp"
#include "src/core/io/GeoJsonValue.hpp"

// Data-driven reusable garment component descriptor. Parameters are named
// metric/normalized values consumed by the component builders; garment
// definitions compose components rather than hardcoding one SDF expression.
struct GarmentComponent {
    std::string id;
    GarmentComponentType type = GarmentComponentType::TorsoShell;
    std::string materialSlot = "body";
    std::string attachmentRegion = "torso";
    std::string parentComponent;
    bool mirrored = false;
    bool enabled = true;
    glm::vec3 localOffset{0.0f};
    glm::vec3 localRotationDeg{0.0f};
    std::map<std::string, float> parameters;
    std::vector<GarmentBoneBinding> boneBindings;
    geojson::Value extraFields;

    float parameter(const std::string& key, float fallback) const;
    bool hasParameter(const std::string& key) const;
    void setParameter(const std::string& key, float value);
    void sanitize();
    bool validate(std::string* error = nullptr) const;
    uint64_t contentHash() const;
};
