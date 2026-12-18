#pragma once

#include <cstdint>

#include <glm/glm.hpp>

#include "src/geometry/materials/MixerBlendMode.hpp"
#include "src/geometry/materials/MixingNoiseType.hpp"

// Shared configuration for one noise-driven mixing level. Both levels use the
// same knobs: the group mixer consumes it to blend texture variations inside a
// Material Group, and the Terrain Group Mixer consumes it to blend the final
// group contributions. The main shaders never evaluate Perlin noise; they only
// sample the precomputed tileable noise slice selected here.
struct GroupMixerSettings {
    // Slice of the precomputed noise texture array (see
    // src/geometry/procedural/NoiseTextureLibrary). Different groups reuse slices freely.
    uint32_t noiseLayer = 0;
    // World-space noise frequency: 1 / feature wavelength in metres.
    float noiseScale = 0.01f;
    // World-space offset added before sampling, so two mixers that share a
    // noise slice never produce identical patterns.
    glm::vec2 noiseOffset = glm::vec2(0.0f);
    // Overall strength of the blend [0..1]. 0 keeps the assigned material only.
    float blendIntensity = 1.0f;
    // Contrast applied around the 0.5 midpoint [0..4].
    float blendContrast = 1.0f;
    // Width of the smooth transition band [0.01..1]. Smaller = sharper seams.
    float blendWidth = 0.35f;
    // fBm octaves sampled from the same slice at increasing frequencies.
    uint32_t octaves = 2;
    // Amplitude falloff between octaves (0.5 = classic fBm).
    float persistence = 0.5f;
    // Optional world-height gate: weights fade from heightMin to heightMax.
    float heightInfluence = 0.0f;
    float heightMin = -1.0e9f;
    float heightMax = 1.0e9f;

    // ── Noise selection ──────────────────────────────────────────────────────
    MixingNoiseType noiseType = MixingNoiseType::Perlin;
    // Analytic Voronoi mask (used only when noiseType == Voronoi).
    float voronoiCellScale = 1.0f;   // cells per noise-space unit (noiseScale still applies)
    float voronoiJitter = 0.85f;     // how far cell seeds move from the centre
    float voronoiBorder = 0.35f;     // transition band around the cell boundary
    uint32_t voronoiMetric = 0;      // 0 = Euclidean, 1 = Manhattan

    // ── Bump-height dominance ────────────────────────────────────────────────
    MixerBlendMode blendMode = MixerBlendMode::Noise;
    // Smoothstep region applied to the height difference. Moving the centre
    // below 0.5 favours the incoming texture; above 0.5 favours the existing one.
    float regionCenter = 0.5f;
    float regionWidth = 0.35f;
    float bumpInfluence = 1.0f;      // 0 disables the bump override

    // True when the settings would produce any spatial variation. A disabled
    // mixer is resolved to a single material on the CPU and costs no fetches.
    bool active() const {
        return blendIntensity > 0.0f && blendWidth > 0.0f && octaves > 0u;
    }
};
