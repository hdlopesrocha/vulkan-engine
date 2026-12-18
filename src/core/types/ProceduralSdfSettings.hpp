#pragma once

#include <cstdint>

#include "src/core/types/ProceduralSdfQuality.hpp"

// App-wide quality configuration for the universal procedural SDF material
// evaluator. Independent from the global displacement master: switching a
// preset never disables or replaces SDF geometry with baked maps.
//
// The values are packed into the trailing `qualityParams` vec4 of the
// ProceduralTextureParamsGpu profile:
//   x = detail scale multiplier (micro frequencies / bump)
//   y = shading detail multiplier (micro/roughness variation)
//   z = fBm octave count (1..5)
//   w = pebble candidate radius (0 = 1x1x1 fast, 1 = 3x3x3 bounded search)
struct ProceduralSdfSettings {
    ProceduralSdfQuality quality = ProceduralSdfQuality::Balanced;
    // Multiplier on fine micro-detail frequencies (grain/detail/fibre) and
    // bump amplitude. Repetition lattice counts and seed positions are never
    // moved by quality changes.
    float geometryDetail = 0.85f;
    // Multiplier on shading micro-detail, roughness variation and surface
    // breakup; also scales fBm octave count via the preset.
    float shadingDetail = 0.70f;
    // Maximum fBm octaves used by procedural shading (1..5).
    int noiseOctaves = 2;
    // Pebble/gravel neighbourhood candidate radius: 0 = current cell only
    // (fast path for Performance), 1 = bounded 3x3x3 neighbours. Geometry
    // remains conservative; radius 0 is only used when jitter stays inside the
    // cell budget, otherwise the evaluator keeps the 3x3x3 search active.
    int pebbleCandidateRadius = 1;
    // Screen-space detail filtering: 0 = full detail, 1 = aggressively filter
    // sub-pixel micro detail at distance (implemented through the existing LOD
    // and shading-detail multipliers rather than moving pattern positions).
    float lodFilter = 0.35f;
    // Material evaluation budget multiplier (1 or 2 shading detail bands).
    int evaluationBudget = 1;

    static constexpr ProceduralSdfSettings preset(ProceduralSdfQuality q) {
        ProceduralSdfSettings s;
        s.quality = q;
        switch (q) {
            case ProceduralSdfQuality::Performance:
                s.geometryDetail = 0.55f;
                s.shadingDetail = 0.30f;
                s.noiseOctaves = 1;
                s.pebbleCandidateRadius = 0;
                s.lodFilter = 1.0f;
                s.evaluationBudget = 1;
                break;
            case ProceduralSdfQuality::Balanced:
                s.geometryDetail = 0.85f;
                s.shadingDetail = 0.70f;
                s.noiseOctaves = 2;
                s.pebbleCandidateRadius = 1;
                s.lodFilter = 0.35f;
                s.evaluationBudget = 1;
                break;
            case ProceduralSdfQuality::HighQuality:
                s.geometryDetail = 1.0f;
                s.shadingDetail = 0.90f;
                s.noiseOctaves = 3;
                s.pebbleCandidateRadius = 1;
                s.lodFilter = 0.15f;
                s.evaluationBudget = 1;
                break;
            case ProceduralSdfQuality::UltraQuality:
                s.geometryDetail = 1.25f;
                s.shadingDetail = 1.0f;
                s.noiseOctaves = 4;
                s.pebbleCandidateRadius = 1;
                s.lodFilter = 0.0f;
                s.evaluationBudget = 2;
                break;
            default:
                break;
        }
        return s;
    }
};
