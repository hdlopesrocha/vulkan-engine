#pragma once

#include <cstddef>

#include <glm/glm.hpp>

// Per-frame UBO for the Matrix Digital Rain Sphere passes (std140, 672 B).
// Single definition shared with shaders/ubo/MatrixSphereUniform.glsl; offsets
// are pinned by static_assert and uploaded verbatim by
// MatrixSphereRenderer::prepareFrame().
struct alignas(16) MatrixSphereUniform {
    glm::mat4 viewProjection{1.0f};                 // offset   0
    glm::mat4 invViewProjection{1.0f};              // offset  64
    glm::vec4 cameraPosTime{0.0f};                  // offset 128  xyz camera, w animation time (s)
    glm::vec4 viewportSize{0.0f};                   // offset 144  xy pixels, zw inverse pixels
    glm::vec4 sphereCenterRadius{0.0f, 0.0f, 0.0f, 1.5f}; // offset 160 xyz centre, w radius
    glm::vec4 sphereBaseParams{0.0f};               // offset 176  rgb shell colour, w transparency
    glm::vec4 emissionParams{0.0f};                 // offset 192  rgb emission colour, w intensity
    glm::vec4 internalParams{0.0f};                 // offset 208  x internal light, y rim, z local light, w rain brightness
    glm::vec4 rainParams{0.0f};                     // offset 224  x trail, y glyph size, z chars/stream, w stream count
    glm::vec4 shadowParams0{0.0f};                  // offset 240  x enabled, y intensity, z softness, w bias
    glm::vec4 shadowParams1{0.0f};                  // offset 256  x opacity, y distance, z receiver strength, w on shell
    glm::vec4 shadowFlags{0.0f};                    // offset 272  x between symbols, y shadow far, z resolution, w reserved
    alignas(16) glm::mat4 faceViewProjection[6]{};  // offset 288  6 cube face view-projections
};
static_assert(sizeof(MatrixSphereUniform) == 672,
              "MatrixSphereUniform must be 672 bytes (std140)");
static_assert(offsetof(MatrixSphereUniform, cameraPosTime) == 128,
              "cameraPosTime offset");
static_assert(offsetof(MatrixSphereUniform, viewportSize) == 144,
              "viewportSize offset");
static_assert(offsetof(MatrixSphereUniform, sphereCenterRadius) == 160,
              "sphereCenterRadius offset");
static_assert(offsetof(MatrixSphereUniform, sphereBaseParams) == 176,
              "sphereBaseParams offset");
static_assert(offsetof(MatrixSphereUniform, emissionParams) == 192,
              "emissionParams offset");
static_assert(offsetof(MatrixSphereUniform, internalParams) == 208,
              "internalParams offset");
static_assert(offsetof(MatrixSphereUniform, rainParams) == 224,
              "rainParams offset");
static_assert(offsetof(MatrixSphereUniform, shadowParams0) == 240,
              "shadowParams0 offset");
static_assert(offsetof(MatrixSphereUniform, shadowParams1) == 256,
              "shadowParams1 offset");
static_assert(offsetof(MatrixSphereUniform, shadowFlags) == 272,
              "shadowFlags offset");
static_assert(offsetof(MatrixSphereUniform, faceViewProjection) == 288,
              "faceViewProjection offset");
