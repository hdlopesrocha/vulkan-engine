#pragma once

#include <cstdint>

#include <glm/vec2.hpp>

#include "src/geometry/procedural/ProceduralSdfGraph.hpp"
#include "src/geometry/procedural/ProceduralTextureSettings.hpp"

// One material instance inside a lab composition. The coverage amount is
// independent from ProceduralTextureSettings::primaryFraction /
// secondaryFraction / jointFraction / accentFraction (those describe the
// internal composition of a single material).
struct LabCompositionEntry {
    uint32_t instanceId = 0;   // unique per composition entry
    uint32_t baseMaterial = 0; // catalogue index 0..112
    bool enabled = true;
    float amount = 1.0f;       // relative coverage weight (>= 0)
    float scale = 1.0f;        // per-entry mapping scale multiplier
    float blendIntensity = 0.60f; // spatial blend strength [0..1]
    float blendSoftness = 0.35f;  // transition softness [0..1]
    float randomVariation = 0.25f; // per-entry distribution variation [0..1]
    // Longitudinal biome band on the lab test shape, normalized across the
    // plane X axis [0..1]: x = start, y = end. Overlapping bands blend
    // organically through the distribution noise. regionIntensity scales this
    // entry inside its band; regionSoftness controls the band edge feather.
    glm::vec2 region{0.0f, 1.0f};
    float regionIntensity = 1.0f;
    float regionSoftness = 0.35f;
    // Complete editable procedural material parameters; seed is the
    // independent material seed for this instance.
    ProceduralTextureSettings settings;
    // Live editable GPU SDF graph for this instance. Initialized from the
    // catalogue definition for `baseMaterial`; node/parameter edits set
    // `graphEdited` and are packed to the entry graph slot of binding 46.
    ProceduralSdfGraph graph;
    bool graphEdited = false;
    bool graphEnabled = true;
};
