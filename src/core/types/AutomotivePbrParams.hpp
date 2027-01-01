#pragma once

#include <glm/glm.hpp>

// Compact physically based appearance record for the automotive material
// slots reserved in the scene material table. Stored once per material slot
// (never per octree node); the octree keeps only the 32-bit brush index that
// selects the slot. Default active=false keeps every non-vehicle material on
// the legacy textured/catalogue shading path unchanged.
struct AutomotivePbrParams {
    bool active = false;
    glm::vec3 albedo{0.5f, 0.5f, 0.5f}; // linear base colour
    float metallic = 0.0f;              // 0 dielectric .. 1 metal
    float roughness = 0.5f;             // 0.02 .. 1.0 base lobe
    float clearcoat = 0.0f;             // 0 .. 1 clearcoat weight
    float clearcoatRoughness = 0.08f;   // 0.02 .. 1.0 clearcoat lobe
    float f0 = 0.04f;                   // dielectric F0 derived from IOR
    float transmission = 0.0f;          // 0 opaque .. 1 fully transmissive
    float opacity = 1.0f;               // per-layer alpha (transparent path)
    float thickness = 0.0f;             // authored glazing thickness (m)
    float microVariation = 0.0f;        // subtle metallic/flake variation
    glm::vec3 emission{0.0f};           // linear emitted radiance colour
    float emissionIntensity = 0.0f;
};
