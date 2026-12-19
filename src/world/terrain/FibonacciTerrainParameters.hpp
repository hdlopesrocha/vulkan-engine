#pragma once

#include <cstdint>

#include "src/world/terrain/FibonacciRidgeProfile.hpp"

// Independent parameter block for the Open World Fibonacci Curves terrain
// generator. Classic fBM parameters live in OpenWorldSurface::Parameters and
// are never modified by this structure.
struct FibonacciTerrainParameters {
    // ── General ──────────────────────────────────────────────────────────
    std::uint32_t seed = 0x5F1B0A21u;
    float baseElevation = -16.0f;
    float maxHeight = 640.0f;
    // Global multiplier applied to all hierarchical ridge/carve amplitudes.
    float amplitude = 1.0f;
    float mapWidth = 8192.0f;
    float mapDepth = 8192.0f;
    // Uniform spatial scale applied to curve lengths and ridge widths.
    float globalScale = 1.0f;
    // Multiplier on the overall generated curve density.
    float curveDensity = 1.0f;

    // ── Primary curves ───────────────────────────────────────────────────
    // Relative density: 1.0 targets ~24 primary curves on the 8.192 km map,
    // scaled by map area and curveDensity.
    float primaryCurveDensity = 1.0f;
    float primaryLength = 2400.0f;
    float primaryRidgeWidth = 390.0f;
    float primaryRidgeAmplitude = 380.0f;
    // Lateral curvature amplitude as a fraction of curve length.
    float curvatureStrength = 0.14f;
    // Sinusoidal curvature cycles across the curve parameter t in [0,1].
    float curvatureFrequency = 1.35f;
    float angularPhase = 0.0f;
    // Deterministic variation of direction/length/width/amplitude/curvature.
    float curveVariation = 0.35f;

    // ── Fibonacci hierarchy ──────────────────────────────────────────────
    // Total levels including the primary curves (1 = primary only).
    int hierarchyDepth = 3;
    // Number of Fibonacci sequence entries used for the normalized hierarchy
    // ratios (2..8 -> 1,2,3,5,8,13,21,34).
    int fibonacciLevels = 6;
    // Exponent applied to the normalized Fibonacci scale ratios.
    float scaleNormalization = 1.0f;
    // Per-level decay multipliers applied on top of the Fibonacci ratios.
    float lengthScale = 1.0f;
    float widthScale = 1.0f;
    float amplitudeScale = 1.0f;
    // Per-generation child density multiplier.
    float hierarchicalDensity = 1.0f;

    // ── Branching ────────────────────────────────────────────────────────
    float branchDensity = 0.75f;
    // Maximum angular deviation from the parent tangent (radians).
    float branchAngle = 0.65f;
    // Blend between seeded variation (0) and Golden Angle phase (1).
    float goldenAngleInfluence = 0.70f;
    float branchVariation = 0.35f;
    // Additional child scaling on top of the Fibonacci hierarchy ratios.
    float childLengthScale = 1.0f;
    float childWidthScale = 1.0f;
    float childAmplitudeScale = 1.0f;
    float branchCurvatureVariation = 0.30f;

    // ── Ridge and valley ─────────────────────────────────────────────────
    FibonacciRidgeProfile ridgeProfile = FibonacciRidgeProfile::Gaussian;
    float ridgeSharpness = 0.50f;
    float ridgeShoulderWidth = 0.45f;
    float valleyDepth = 110.0f;
    float valleyWidth = 650.0f;
    float compositionSmoothing = 90.0f;
    float maxHeightContribution = 520.0f;

    // ── Terrain adaptation ───────────────────────────────────────────────
    float minimumFeatureWidth = 40.0f;
    int curveDetailLevel = 24;
    // Column-grid sampling step in metres used by the Open World surface
    // bake; defaults to the 16 m tile size.
    float columnSamplingResolution = 16.0f;
    float waterLevel = 0.0f;
    float flattenTargetOffset = 0.25f;
    float flattenBiomeScale = 1.0f / 1400.0f;
    float flattenBiomeThreshold = 0.52f;
    float flattenBiomeBlend = 0.12f;
    float flattenBiomeSeed = 19.0f;
    float flattenEdgeSoftness = 12.0f;
    // 1 = full shared Open World open-field flattening, 0 = disabled.
    float biomeInfluence = 1.0f;

    // Returns a sanitized copy: every field is checked for finiteness, clamped
    // to a valid range and corrected against the map dimensions/sampling
    // resolution so curve generation cannot produce degenerate structures.
    FibonacciTerrainParameters validated() const;
};
