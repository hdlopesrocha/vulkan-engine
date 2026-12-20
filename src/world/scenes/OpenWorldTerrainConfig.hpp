#pragma once

#include "src/world/terrain/FibonacciTerrainParameters.hpp"
#include "src/world/terrain/OpenWorldSurface.hpp"

// Real-world scale for the Open World map and its shared terrain/tree
// heightmap. World units are metres: the map is an 8,192 m (8.192 km) square
// tessellated at 16 m, with a 4,096 m base relief wavelength and ~450 m
// realistic coastal-mountain peaks (512 m nominal amplitude). The loader uses
// the same configuration for the terrain SDF, the water slab and the
// scene-local tree placement heightmap so trunks sit on the rendered surface.
struct OpenWorldTerrainConfig {
    static constexpr float kTileSize = 16.0f;
    static constexpr int kTiles = 512;
    static constexpr float kMapSize = kTileSize * static_cast<float>(kTiles);
    static constexpr float kHalfExtent = 0.5f * kMapSize;

    // Open World texture coordinates use real-world metre units: one texture
    // cycle/period spans one metre in X/Y/Z (including the 3D procedural tile
    // coordinate q = worldPos * uvScale).
    static constexpr float kTextureCycleMeters = 1.0f;
    static constexpr float kTextureUvScale = 1.0f / kTextureCycleMeters;

    // Real-world terrain relief in metres for the 8.192 km square.
    static constexpr float kPeakHeight = 512.0f;
    static constexpr float kTerrainAmplitude = 512.0f;
    static constexpr float kTerrainFrequency = 1.0f / 4096.0f;
    static constexpr float kTerrainOffset = -16.0f;
    static constexpr int kTerrainOctaves = 16;
    static constexpr float kTerrainGain = 0.5f;

    // Ridged erosion-mimic mountain detail (metres / spatial frequency).
    static constexpr float kRidgeAmplitude = 160.0f;
    static constexpr float kRidgeFrequency = 1.0f / 900.0f;
    static constexpr int kRidgeOctaves = 5;

    // Vertical map clip, water plane, biome-gated flat-field target and the
    // aligned 8,192 m root cube shared by terrain, water and forest layers.
    static constexpr float kMinY = -256.0f;
    static constexpr float kMaxY = 1024.0f;
    static constexpr float kWaterLevel = 0.0f;
    static constexpr float kFlattenTargetOffset = 0.25f;
    static constexpr float kFlattenBiomeScale = 1.0f / 1400.0f;
    static constexpr float kFlattenBiomeThreshold = 0.52f;
    static constexpr float kFlattenBiomeBlend = 0.12f;
    static constexpr float kMapRootSize = kMapSize;

    // Complete OpenWorldSurface parameter block for the loader and tests.
    static OpenWorldSurface::Parameters terrainParameters();
    // Independent Fibonacci Curves parameter block tuned for the same map.
    static FibonacciTerrainParameters fibonacciParameters();
};
