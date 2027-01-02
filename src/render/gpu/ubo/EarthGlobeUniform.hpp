#pragma once

#include <array>
#include <cstddef>

#include <glm/glm.hpp>

// Per-frame UBO for the persistent global Earth globe pass (std140, 432 B).
// Single definition shared with shaders/ubo/EarthGlobeUniform.glsl; offsets
// are pinned by static_assert and uploaded verbatim by
// EarthGlobeRenderer::prepareFrame().
struct alignas(16) EarthGlobeUniform {
    glm::mat4 viewProjection{1.0f};                 // offset   0
    glm::mat4 invViewProjection{1.0f};              // offset  64
    glm::vec4 cameraPosTime{0.0f};                  // offset 128 xyz camera, w time
    glm::vec4 viewportSize{0.0f};                   // offset 144 xy pixels, zw inv
    glm::vec4 planetCenterRadius{0.0f, 0.0f, 0.0f, 6371000.0f}; // 160
    glm::vec4 reliefParams{10000.0f, 0.0f, 512.0f, 256.0f};     // 176
    glm::vec4 sunDirectionIntensity{0.0f, -1.0f, 0.0f, 1.0f};   // 192
    glm::vec4 sunColor{1.0f, 1.0f, 1.0f, 0.08f};                // 208
    glm::vec4 orientation{0.0f, 0.0f, 0.0f, 1.0f};              // 224 x,y,z,w
    glm::vec4 renderParams{1.0f, 96.0f, 0.0f, 0.0f};            // 240 x enabled y steps z debug w refined count
    glm::vec4 cameraForwardTanY{0.0f, 0.0f, -1.0f, 0.577f};     // 256 xyz forward, w tanY
    glm::vec4 cameraRightTanX{1.0f, 0.0f, 0.0f, 1.026f};        // 272 xyz right, w tanX
    glm::vec4 cameraUp{0.0f, 1.0f, 0.0f, 0.0f};                 // 288 xyz up
    std::array<glm::vec4, 8> refinedTerrainRegions{};           // 304 .. 431
};
static_assert(sizeof(EarthGlobeUniform) == 432,
              "EarthGlobeUniform must be 432 bytes (std140)");
static_assert(offsetof(EarthGlobeUniform, cameraPosTime) == 128,
              "cameraPosTime offset");
static_assert(offsetof(EarthGlobeUniform, viewportSize) == 144,
              "viewportSize offset");
static_assert(offsetof(EarthGlobeUniform, planetCenterRadius) == 160,
              "planetCenterRadius offset");
static_assert(offsetof(EarthGlobeUniform, reliefParams) == 176,
              "reliefParams offset");
static_assert(offsetof(EarthGlobeUniform, sunDirectionIntensity) == 192,
              "sunDirectionIntensity offset");
static_assert(offsetof(EarthGlobeUniform, sunColor) == 208,
              "sunColor offset");
static_assert(offsetof(EarthGlobeUniform, orientation) == 224,
              "orientation offset");
static_assert(offsetof(EarthGlobeUniform, renderParams) == 240,
              "renderParams offset");
static_assert(offsetof(EarthGlobeUniform, cameraForwardTanY) == 256,
              "cameraForwardTanY offset");
static_assert(offsetof(EarthGlobeUniform, cameraRightTanX) == 272,
              "cameraRightTanX offset");
static_assert(offsetof(EarthGlobeUniform, cameraUp) == 288,
              "cameraUp offset");
static_assert(offsetof(EarthGlobeUniform, refinedTerrainRegions) == 304,
              "refinedTerrainRegions offset");
