#pragma once

#include <cstddef>
#include <cstdint>

#include <glm/glm.hpp>

// Compact GPU-ready garment fabric record (6 x vec4 = 96 B, std430-friendly).
// Mirrors the GarmentFabricParams struct in
// shaders/includes/clothing/GarmentFabric.glsl; one shared shader evaluates all
// fabric profiles/patterns from these parameters (no per-fabric shader).
struct GarmentFabricGpuRecord {
    // rgb base colour, w roughness
    glm::vec4 colorRoughness{0.5f, 0.5f, 0.5f, 0.8f};
    // x metallic, y specular, z normal strength, w bump strength
    glm::vec4 surfaceParams{0.0f, 0.35f, 0.35f, 0.28f};
    // x weave scale (cycles/metre), y orientation degrees, z pattern contrast,
    // w surface colour variation
    glm::vec4 patternParams{120.0f, 0.0f, 0.4f, 0.3f};
    // x AO strength, y roughness variation, z wear amount, w fade amount
    glm::vec4 detailParams{0.3f, 0.25f, 0.1f, 0.1f};
    // x detail scale, y fuzz, z pattern id, w fabric family id
    glm::vec4 lodParams{1.0f, 0.15f, 0.0f, 0.0f};
    // reserved/future flags
    glm::vec4 reserved{0.0f};
};
static_assert(sizeof(GarmentFabricGpuRecord) == 96,
              "GarmentFabricGpuRecord must be 96 bytes");
static_assert(offsetof(GarmentFabricGpuRecord, colorRoughness) == 0,
              "GarmentFabricGpuRecord colorRoughness offset");
static_assert(offsetof(GarmentFabricGpuRecord, surfaceParams) == 16,
              "GarmentFabricGpuRecord surfaceParams offset");
static_assert(offsetof(GarmentFabricGpuRecord, patternParams) == 32,
              "GarmentFabricGpuRecord patternParams offset");
static_assert(offsetof(GarmentFabricGpuRecord, detailParams) == 48,
              "GarmentFabricGpuRecord detailParams offset");
static_assert(offsetof(GarmentFabricGpuRecord, lodParams) == 64,
              "GarmentFabricGpuRecord lodParams offset");
static_assert(offsetof(GarmentFabricGpuRecord, reserved) == 80,
              "GarmentFabricGpuRecord reserved offset");
