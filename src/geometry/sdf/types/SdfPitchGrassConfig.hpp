#pragma once

// Authoring configuration for the dedicated football-pitch SDF grass
// primitive (`SdfPrimitiveType::PitchGrass`, shader `sdPitchGrassPatch` in
// `shaders/includes/sdf/SdfPitchGrass.glsl`). Authored per scene in
// `sceneConfiguration.pitchGrass`; defaults describe a real 105 x 68 m mown
// football pitch in metres with dense 25-45 mm blades and painted markings.
//
// Plain POD; `SdfPitchGrass` sanitizes, packs, builds scenes and mirrors the
// analytic marking math for CPU tests.
#include <glm/glm.hpp>

struct SdfPitchGrassConfig {
    // Master gate. A missing sceneConfiguration.pitchGrass block leaves this
    // false; a present block defaults to true unless it sets "enabled": false.
    bool enabled = false;

    // Pitch rectangle in local XZ (metres): local X = length (goal to goal),
    // local Z = width (touchline to touchline). Matches the stadium model's
    // pitchHalfX/pitchHalfZ constants (105 x 68 m).
    float length = 105.0f;
    float width = 68.0f;
    float runOff = 9.0f;

    // World Y of the stadium's top-level pitch surface (the model's
    // pitchTopY) and the small upward lift of the SDF turf base so the
    // painted base stays in front of the rasterized/octree pitch box without
    // z-fighting. Blades root at the lifted turf surface.
    float surfaceY = 0.1f;
    float baseLift = 0.006f;

    // Real mown-turf dimensions (metres). Blade length is the approximate
    // vertical height; blade width is the full lateral diameter of the round
    // tapered SDF blade (thickness equals width for a round cross-section).
    float bladeLengthMin = 0.025f;
    float bladeLengthMax = 0.045f;
    float bladeWidthMin = 0.003f;
    float bladeWidthMax = 0.005f;

    // GPU cell repetition: each cell of requested `cellSize` metres repeats
    // `bladesPerCell` deterministic curved SDF blades (density =
    // bladesPerCell * coverage / actualCellArea).
    int bladesPerCell = 48;
    float cellSize = 0.125f;
    float coverage = 1.0f;

    // Mowing stripes alternate along local X (bands across the pitch width).
    float mowingStripeWidth = 5.25f;
    glm::vec3 stripeColorLight{0.15f, 0.32f, 0.085f};
    glm::vec3 stripeColorDark{0.105f, 0.24f, 0.06f};
    float greenVariation = 0.12f;

    // Painted football markings (analytic, flush in the SDF turf/blades).
    float lineWidth = 0.12f;
    glm::vec3 lineColor{0.88f, 0.87f, 0.82f};
    float lineWear = 0.22f;

    // Subtle wind: per-instance lean is clamped to windMaxLean radians with
    // windGain radians per m/s of the shared wind field.
    float windMaxLean = 0.10f;
    float windGain = 0.025f;

    // Distance LOD in metres along the ray: full blades below lodNear, blades
    // fade/shrink until lodFar, then only the painted turf base is evaluated.
    float lodNear = 25.0f;
    float lodFar = 90.0f;

    // Extra padding added around the pitch AABB for the SDF container.
    float boundsPadding = 0.05f;
    // Deterministic blade/marking seed stored in SdfInstance::seed.
    float seed = 20261221.0f;
    // Material roughness for turf shading (line paint mixes toward a slightly
    // smoother painted lobe in the shader).
    float turfRoughness = 0.84f;
};
