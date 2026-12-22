#pragma once

// Settings for the SDF-repetition vegetation path (grass/flower/small-plant
// patches and tree leaf clusters rendered by the generic SDF raymarcher).
// Stored inside Settings as `sdfVegetation`; serialized by SettingsSerializer.
struct SdfVegetationSettings {
    // Master gate for the SDF vegetation scene (grass patches + leaf
    // clusters). The Settings::GrassMode selector chooses between None, the
    // legacy bladed triangle grass, and SDF repetition (the default).
    bool enabled = true;

    // Grass patches: one patch instance covers roughly patchSize^2 metres
    // and repeats a world-space plant cell grid in the shader (cell size is
    // kept near ~0.95 m regardless of the patch footprint). Larger patches
    // cover more ground per instance; smaller patches give finer placement.
    float patchSize = 8.0f;
    // Plant height multiplier relative to the cell size (0.5..1.5).
    float heightScale = 1.0f;
    // Patch cell coverage (fraction of cells that carry a plant).
    float density = 1.0f;
    // Multiplier on the wind-field lean response (0 = static).
    float windResponse = 1.0f;
    // Probability that a populated cell becomes a flower or a small
    // broad-leaf plant instead of a grass clump.
    float flowerProbability = 0.12f;
    float smallPlantProbability = 0.10f;
    // Cap on SDF grass patch instances for very large maps (0 = unlimited).
    int maxPatches = 60000;

    // Tree leaves: replace/augment card foliage with repeated SDF leaf
    // clusters. Density controls the per-cell leaf fill; leafWindResponse
    // scales crown sway and leaf flutter.
    bool sdfLeaves = true;
    float leafDensity = 1.0f;
    float leafWindResponse = 1.0f;
};
