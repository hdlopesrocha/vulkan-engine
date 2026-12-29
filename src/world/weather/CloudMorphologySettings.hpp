#pragma once

#include "src/world/weather/CloudMorphologyProfile.hpp"

// Per-tier cloud morphology parameters. Plain-old-data block owned by
// CloudSettings for the low/mid/high tiers. The profile selects the structural
// archetype in Clouds.glsl (hierarchical base mass, growth lobes, protrusions,
// anvil) while the scalar controls adjust the main structural characteristics.
struct CloudMorphologySettings {
    CloudMorphologyProfile profile = CloudMorphologyProfile::Cumulus;
    // Overall formation footprint/spacing multiplier (0.35..2.0). The structural
    // domain and radii scale together, so no formation exceeds the conservative
    // 3x3 cell neighbourhood.
    float formationScale = 1.0f;
    // Vertical growth multiplier (0..1.5); profiles supply the base aspect.
    float verticalDevelopment = 0.45f;
    // Size multiplier for medium/secondary lobes (0.4..1.8).
    float lobeScale = 1.0f;
    // Structural complexity 0..1: controls lobe/protrusion richness and
    // spatially varying growth.
    float structuralComplexity = 0.60f;
    // Upper-level anvil spread 0..1; applied by the cumulonimbus profile.
    float anvilDevelopment = 0.0f;
    // Fine edge erosion strength 0..1 (inward-only carving).
    float edgeErosion = 0.45f;
    // Core/periphery density contrast and internal variation 0..1.
    float internalDensityVariation = 0.55f;

    // Sensible defaults for a morphology profile (used by the widget reset
    // button and documented in the report). Values are returned sanitised.
    static CloudMorphologySettings forProfile(CloudMorphologyProfile profile);

    // Clamp every field to its documented range and normalise an invalid
    // profile enum to Cumulus.
    void sanitize();
};
