#pragma once

#include <cstdint>

#include <glm/glm.hpp>

#include "src/geometry/procedural/lab/LabDistributionStyle.hpp"
#include "src/geometry/procedural/lab/LabNoiseAlgorithm.hpp"

// Spatially varying distribution of the composition entries. All fields are
// global to one composition; per-entry relative amount/blend/scale/seed live
// on LabCompositionEntry.
struct LabDistributionSettings {
    LabNoiseAlgorithm noiseAlgorithm = LabNoiseAlgorithm::PerlinFbm;
    LabDistributionStyle style = LabDistributionStyle::Organic;

    float noiseScale = 0.018f;          // spatial frequency (1 / world metre)
    float frequency = 3.0f;             // base lattice frequency
    int octaves = 4;                    // Perlin fBm octaves (1..6)
    float persistence = 0.5f;           // fBm octave falloff
    float domainWarp = 0.80f;           // organic coordinate warp
    float cellJitter = 0.75f;           // Voronoi cell jitter
    float contrast = 1.30f;             // noise contrast around 0.5
    float transitionSoftness = 0.55f;   // blend transition width [0..1]
    uint32_t seed = 1337u;              // distribution noise seed
    // Deterministic flow phase (seconds) packed into biome.z: shifts the
    // distribution/texture coordinate through the authored material space so
    // biome bands and surface detail animate without changing the surface
    // geometry. 0 keeps every existing lab composition bit-identical.
    float flowTimeSeconds = 0.0f;

    // Explicit unassigned/background coverage [0..1]. The remaining share is
    // divided among the active entries by their relative amount.
    float backgroundCoverage = 0.0f;
    glm::vec3 backgroundColor{0.18f, 0.19f, 0.21f};
    float backgroundRoughness = 0.78f;
    float backgroundMetallic = 0.0f;

    // Configurable bound on the number of evaluated entries (1..kMaxEntries).
    uint32_t maxActiveMaterials = 4u;
};

inline constexpr uint32_t kLabMaxCompositionEntries = 8u;
