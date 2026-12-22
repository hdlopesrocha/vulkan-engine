#pragma once

#include <cstddef>

#include <glm/glm.hpp>

// Post-process Matrix lens-flare UBO (std140, 80 B). Shared with
// shaders/ubo/MatrixLensFlareUniform.glsl; streamed by PostProcessRenderer.
struct alignas(16) MatrixLensFlareUniform {
    glm::vec4 sphereCenterRadius{0.0f, 0.0f, 0.0f, 1.5f}; // offset  0 xyz centre, w radius
    glm::vec4 emissionColorIntensity{0.0f};              // offset 16 rgb tint, w intensity
    glm::vec4 flareShape0{0.35f, 0.16f, 0.55f, 0.30f};   // offset 32 x threshold, y haloRadius, z streakIntensity, w streakLength
    glm::vec4 flareShape1{0.25f, 4.0f, 0.20f, 0.12f};    // offset 48 x ghostIntensity, y ghostCount, z chromatic, w starburst
    glm::vec4 flareFlags{0.0f};                          // offset 64 x enabled, y occlusionStrength, z matrixActive, w reserved
};
static_assert(sizeof(MatrixLensFlareUniform) == 80,
              "MatrixLensFlareUniform must be 80 bytes (std140)");
static_assert(offsetof(MatrixLensFlareUniform, emissionColorIntensity) == 16,
              "emissionColorIntensity offset");
static_assert(offsetof(MatrixLensFlareUniform, flareShape0) == 32,
              "flareShape0 offset");
static_assert(offsetof(MatrixLensFlareUniform, flareShape1) == 48,
              "flareShape1 offset");
static_assert(offsetof(MatrixLensFlareUniform, flareFlags) == 64,
              "flareFlags offset");
