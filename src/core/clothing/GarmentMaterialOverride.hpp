#pragma once

#include <string>

#include <glm/glm.hpp>

// Per-instance appearance override for one garment material slot. Sentinel
// values/empty strings keep the profile/definition default.
struct GarmentMaterialOverride {
    std::string slot = "body";
    std::string profile;        // empty = keep definition default
    bool hasBaseColor = false;
    glm::vec3 baseColor{0.5f};
    float roughness = -1.0f;    // <0 = keep profile default
    float surfaceDetail = -1.0f;
    float textileScale = -1.0f;
    float bumpStrength = -1.0f;
    float normalStrength = -1.0f;
    std::string pattern;        // empty = keep profile default
    int wearEnabled = -1;       // -1 keep, 0 disabled, 1 enabled

    void sanitize();
    bool validate(std::string* error = nullptr) const;
};
