#pragma once

#include <cstddef>
#include <cstdint>

#include <glm/glm.hpp>

// CPU mirror of the std430 surface-water / GPU-rain SSBO records consumed by
// shaders/computation/weather/*.comp and shaders/includes/weather/SurfaceWater.glsl.
// Every offset is pinned with static_assert; the GLSL side (SurfaceWaterCommon.glsl)
// uses the same word layout (1 word = 4 bytes).
//
// Main buffer word layout (single persistent SSBO):
//   words   0..51   SurfaceWaterParams (13 x vec4 = 208 B)
//   words  40..      SurfaceWaterTile[poolTilesX * poolTilesZ] (4 words each:
//                     coordX bits, coordY bits, generation, flags)
//   words  cellsWordOffset..  SurfaceWaterCell[cellCount] (12 words = 48 B)
//     cell words 0..3  ground:  groundY, normal.x, normal.y, normal.z
//     cell words 4..7  dynamic: depth, wetness, rippleEnergy, ripplePhase
//     cell words 8..11 extra:   retentionProxyReserved, slopeSin,
//                               materialProxy, tileTagGeneration(float)
//
// Scratch buffer mirrors the cell array (same cell indices, 12 words/cell).
// Impact buffer is uvec2 per cell: hit count, energy quanta (1e-5 m units).
struct SurfaceWaterParams {
    glm::vec4 grid{0.0f};     // originX, originZ, cellSize, invCellSize
    glm::vec4 dims{0.0f};     // poolTilesX, poolTilesZ, tileCells, activeTileCount
    glm::vec4 weather{0.0f};  // rainIntensity, particleDensity, rainVelocity, windTurbulence
    glm::vec4 physics{0.0f};  // retention, runoff, flowResistance, drainage
    glm::vec4 wetness{0.0f};  // wetnessResponse, wetnessDrying, wetnessCapacity, puddleThreshold
    glm::vec4 visual{0.0f};   // puddleSensitivity, rippleIntensity, rippleDamping, maxDepth
    glm::vec4 simTime{0.0f};  // time, dt, terrainVersion, flags
    glm::vec4 offsets{0.0f};  // [raw uints:] cellsWordOffset, cellCount; regionMinY, regionMaxY
    glm::vec4 wind{0.0f};     // dirX, dirZ, windStrength, dropSize
    glm::vec4 rates{0.0f};    // accumulationRate, evaporationRate, windExposure, enabled
    // Phase 6 spatial precipitation snapshot (from CloudDynamicsSettings).
    glm::vec4 precipA{0.0f};  // time, humidity, cloudWater, weatherEvolutionEnabled
    glm::vec4 precipB{0.0f};  // frontDirX, frontDirZ, frontPositionKm, frontStrength
    glm::vec4 precipC{0.0f};  // stormIntensity, stormCenterXKm, stormCenterZKm, stormRadiusKm
};
static_assert(sizeof(SurfaceWaterParams) == 208, "SurfaceWaterParams must be 208 bytes");

struct SurfaceWaterTile {
    int32_t coordX = 0;
    int32_t coordY = 0;
    uint32_t generation = 0;
    uint32_t flags = 0; // bit 0 = preserve dynamic fields on resample
};
static_assert(sizeof(SurfaceWaterTile) == 16, "SurfaceWaterTile must be 16 bytes");

struct SurfaceWaterCell {
    glm::vec4 ground{0.0f};  // groundY, nx, ny, nz
    glm::vec4 dynamic{0.0f}; // depth, wetness, rippleEnergy, ripplePhase
    glm::vec4 extra{0.0f};   // reserved, slopeSin, materialProxy, tileTag
};
static_assert(sizeof(SurfaceWaterCell) == 48, "SurfaceWaterCell must be 48 bytes");

struct RainParticle {
    glm::vec4 posAge{0.0f};  // xyz position, w age seconds
    glm::vec4 velSeed{0.0f}; // xyz velocity, w seed bits (0 = uninitialised)
};
static_assert(sizeof(RainParticle) == 32, "RainParticle must be 32 bytes");

struct SurfaceWaterImpact {
    uint32_t count = 0;
    uint32_t energyQuanta = 0;
};
static_assert(sizeof(SurfaceWaterImpact) == 8, "SurfaceWaterImpact must be 8 bytes");

inline constexpr uint32_t kSurfaceWaterHeaderWords = 52u;
inline constexpr uint32_t kSurfaceWaterTileWords = 4u;
inline constexpr uint32_t kSurfaceWaterCellWords = 12u;
inline constexpr uint32_t kSurfaceWaterMaxRainParticles = 32768u;
inline constexpr float kSurfaceWaterImpactQuantum = 1.0e-5f;
