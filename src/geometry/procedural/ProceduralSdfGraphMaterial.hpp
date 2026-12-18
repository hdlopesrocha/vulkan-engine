#pragma once

#include <cstdint>

#include <glm/glm.hpp>

// Independent material slot referenced by every graph node. A graph can bind
// geometry, CSG and realism nodes to any of its material slots, so material
// identity follows CSG operations and realism overlays.
struct ProceduralSdfGraphMaterial {
    glm::vec3 albedo{0.45f, 0.43f, 0.40f};
    float roughness = 0.78f;
    float metallic = 0.0f;
    float wetness = 0.0f;
    float reliefScale = 1.0f;
    float aoStrength = 0.75f;
    uint32_t role = 0u;  // 0 primary, 1 secondary, 2 joint, 3 accent, 4 wet, 5 special

    bool operator==(const ProceduralSdfGraphMaterial& o) const {
        return albedo == o.albedo && roughness == o.roughness &&
               metallic == o.metallic && wetness == o.wetness &&
               reliefScale == o.reliefScale && aoStrength == o.aoStrength &&
               role == o.role;
    }
    bool operator!=(const ProceduralSdfGraphMaterial& o) const {
        return !(*this == o);
    }
};
