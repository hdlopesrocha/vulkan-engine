#pragma once

#include <cstddef>
#include <cstdint>

#include <glm/glm.hpp>

// Per-frame UBO for the shadow-aware volumetric sunlight pass (std140, 272 B).
// Single definition shared with the GLSL twin
// shaders/ubo/VolumetricSunlightUniform.glsl; offsets are pinned below and
// uploaded verbatim by VolumetricSunlightRenderer::prepareFrame().
struct alignas(16) VolumetricSunlightUniform {
    glm::mat4 prevViewProjection{1.0f};          // offset   0  previous frame VP
    alignas(16) glm::vec4 prevViewPosition{0.0f}; // offset  64  xyz previous camera, w unused
    alignas(16) glm::vec4 sunDirectionDay{0.0f, 1.0f, 0.0f, 1.0f}; // offset 80 xyz toward sun, w dayFactor
    alignas(16) glm::vec4 sunColor{0.0f};        // offset  96  rgb scene sun radiance, w sunScattering
    alignas(16) glm::vec4 phase{1.0f, 1.0f, 0.76f, 1.0f}; // offset 112 x rayleigh, y mie, z mieAnisotropy, w forward
    alignas(16) glm::vec4 phase2{0.1f, 0.9f, 1.0f, 1.5f}; // offset 128 x backward, y shaftAnisotropy, z shaftIntensity, w shaftContrast
    alignas(16) glm::vec4 medium0{0.0012f, 0.00002f, 350.0f, 0.0f}; // offset 144 x density, y homogeneousFog, z scaleHeight, w referenceAltitude
    alignas(16) glm::vec4 medium1{0.00008f, 60.0f, 1.0f, 1.0f}; // offset 160 x localDensity, y localRange, z intensity, w scattering
    alignas(16) glm::vec4 rangeParams{300.0f, 0.01f, 48.0f, 1.0f}; // offset 176 x maxDistance, y earlyOut, z samples, w crepuscular
    alignas(16) glm::vec4 shadowParams{1.0f, 200.0f, 4.0f, 32.0f}; // offset 192 x sunShadows, y shadowMaxDistance, z shadowSoftness, w shadowSteps
    alignas(16) glm::vec4 shadowParams2{0.0f, 1.0f, 1.0f, 1.0f}; // offset 208 x shadowCellSize, y cloudShadows, z cloudShadowStrength, w temporalEnabled
    alignas(16) glm::vec4 temporalParams{0.88f, 0.05f, 0.0f, 0.0f}; // offset 224 x historyWeight, y depthRejection, z historyValid, w frameIndex
    alignas(16) glm::vec4 debugParams{0.0f, 1.0f, 0.0f, 0.0f}; // offset 240 x debugView, y jitterStrength, z reserved, w reserved
    alignas(16) glm::vec4 scatteringColor{1.0f}; // offset 256 rgb scattering tint, w reserved
};
static_assert(sizeof(VolumetricSunlightUniform) == 272,
              "VolumetricSunlightUniform must be 272 bytes (std140)");
static_assert(offsetof(VolumetricSunlightUniform, prevViewProjection) == 0,
              "prevViewProjection offset");
static_assert(offsetof(VolumetricSunlightUniform, prevViewPosition) == 64,
              "prevViewPosition offset");
static_assert(offsetof(VolumetricSunlightUniform, sunDirectionDay) == 80,
              "sunDirectionDay offset");
static_assert(offsetof(VolumetricSunlightUniform, sunColor) == 96,
              "sunColor offset");
static_assert(offsetof(VolumetricSunlightUniform, phase) == 112,
              "phase offset");
static_assert(offsetof(VolumetricSunlightUniform, phase2) == 128,
              "phase2 offset");
static_assert(offsetof(VolumetricSunlightUniform, medium0) == 144,
              "medium0 offset");
static_assert(offsetof(VolumetricSunlightUniform, medium1) == 160,
              "medium1 offset");
static_assert(offsetof(VolumetricSunlightUniform, rangeParams) == 176,
              "rangeParams offset");
static_assert(offsetof(VolumetricSunlightUniform, shadowParams) == 192,
              "shadowParams offset");
static_assert(offsetof(VolumetricSunlightUniform, shadowParams2) == 208,
              "shadowParams2 offset");
static_assert(offsetof(VolumetricSunlightUniform, temporalParams) == 224,
              "temporalParams offset");
static_assert(offsetof(VolumetricSunlightUniform, debugParams) == 240,
              "debugParams offset");
static_assert(offsetof(VolumetricSunlightUniform, scatteringColor) == 256,
              "scatteringColor offset");
