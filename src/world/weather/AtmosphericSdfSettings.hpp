#pragma once

#include <glm/glm.hpp>

#include "src/world/weather/AtmosphericSdfMaskMode.hpp"
#include "src/world/weather/AtmosphericSdfSurfaceMode.hpp"

// Plain-old-data settings for the Atmospheric SDF weather mode: repeated
// signed distance fields ray marched in the post-process pass before the
// atmosphere, using the same brush SDF definitions as the brush tool.
//
// The block is nested in AtmosphereSettings (`AtmosphereSettings::atmosphericSdf`)
// but is an independent toggle: SkySphere::fillSkyUniform packs it even when
// AtmosphereSettings::enabled is false. WeatherSystem capture/write never
// touches it, so it stays user-owned/live across weather transitions and is
// saved with the scene environment document.
//
// Units are SI: metres for distances/spacing/radii, degrees for `rotation`,
// rad/s for `rotationSpeed`. `sdfType` uses the BrushEntry ids 0..12:
//   0 sphere, 1 box, 2 capsule, 3 octahedron, 4 pyramid, 5 torus, 6 cone,
//   7 cylinder, 8 tapered cylinder, 9 tapered capsule, 10 SVG extrusion /
//   tapered-capsule fallback, 11 tetrahedron, 12 prism.
struct AtmosphericSdfSettings {
    bool enabled = false;               // master toggle; default off preserves baseline
    bool infiniteRepetition = true;     // true = all repetitions (up to maxDistance); false = density fades by distance
    int sdfType = 1;                    // same BrushEntry ids 0..12 (0 sphere, 1 box, 2 capsule, 3 octahedron, 4 pyramid, 5 torus, 6 cone, 7 cylinder, 8 tapered cylinder, 9 tapered capsule, 10 SVG extrusion/fallback, 11 tetrahedron, 12 prism)

    // Same meaning as BrushEntry::scale (sphere radii, box half extents, etc.).
    glm::vec3 shapeScale{6.0f, 6.0f, 6.0f};
    // yaw, pitch, roll degrees (matches Transformation::getRotation()).
    glm::vec3 rotation{0.0f, 0.0f, 0.0f};
    // Spin around world Y in radians per second.
    float rotationSpeed = 0.0f;

    // Primitive parameters mirroring BrushEntry (used per sdfType).
    glm::vec3 capsuleA{-1.0f, 0.0f, 0.0f};
    glm::vec3 capsuleB{1.0f, 0.0f, 0.0f};
    float capsuleRadius = 0.5f;
    glm::vec2 torusRadii{0.5f, 0.25f};
    glm::vec2 taperedCylinderRadii{0.25f, 0.5f};
    glm::vec2 taperedCapsuleRadii{0.5f, 0.25f};
    int prismSides = 6;
    float prismRadius = 1.0f;
    float prismHalfDepth = 1.0f;

    // Repetition distribution / distance.
    float spacing = 64.0f;               // cell spacing (m)
    float jitter = 0.25f;                // cell-offset magnitude in cell units, clamp 0..0.25
    int seed = 0;                        // per-mode sequence / noise offset
    // Repetition positioning mode: 0 = Fibonacci (golden-ratio sequence),
    // 1 = procedural blue-noise (interleaved gradient noise, no texture),
    // 2 = Perlin FBM (3D fBm cell offsets; fbmFrequency/fbmOctaves apply).
    int positionMode = 0;
    float fbmFrequency = 0.35f;          // Perlin FBM cell-space frequency, clamp 0.01..8
    int fbmOctaves = 4;                  // Perlin FBM octaves, clamp 1..8
    // Repetition mask: gates and scales each cell using a noise coverage value
    // evaluated at the lattice cell, producing blobs of repetitions.
    // - maskFrequency is the noise frequency in cell units (lower = larger
    //   blobs); maskOctaves is the fBm octave count.
    // - Cells whose coverage is below maskThreshold are skipped; the remaining
    //   cells scale from maskMinScale at the blob edge up to 1.0 in the core.
    // - Disabled mode skips the mask evaluation and preserves the full field.
    AtmosphericSdfMaskMode maskMode = AtmosphericSdfMaskMode::Disabled;
    float maskFrequency = 0.25f;         // mask noise frequency in cell units, clamp 0.001..4
    int maskOctaves = 4;                 // mask fBm octaves, clamp 1..8
    float maskThreshold = 0.45f;         // mask coverage gate, clamp 0..1
    float maskMinScale = 0.35f;          // shape scale multiplier at blob edge, clamp 0.05..1
    // Additional motion toggles (both disabled by default):
    // - windDrivenPositions: displace each repetition center along the local
    //   shared wind-field direction (windSVF = ambient vector fBm + tornadoes)
    //   while keeping the center inside the existing jitter cell envelope.
    // - organicRotation: replace the uniform world-Y spin with a per-cell
    //   noise-driven 3D tumbling rotation (rotationSpeed scales the rate when
    //   non-zero; an intrinsic 0.5 rad/s rate applies at 0).
    bool windDrivenPositions = false;
    bool organicRotation = false;
    float fadeStart = 120.0f;            // distance where density fade starts (m)
    float fadeEnd = 700.0f;              // distance where density reaches zero (m)
    float maxDistance = 800.0f;          // ray march reach (m)
    int steps = 64;                      // ray march steps (clamp 16..128)

    // Appearance / surface shading.
    // surfaceMode selects solid material shading (textures + scene lights) or
    // the water surface response (Fresnel sky reflection, water palette look,
    // wind/ripple normal). brushIndex is the scene brush/material index:
    //   * Solid: selects materials[brushIndex] and brushMap[brushIndex] (the
    //     same material/brush index the brush tool and octree store).
    //   * Water: selects waterParams[brushIndex] when that layer exists, else
    //     falls back to the default water layer 0.
    AtmosphericSdfSurfaceMode surfaceMode = AtmosphericSdfSurfaceMode::Solid;
    int brushIndex = 0;                  // scene brush/material index, clamp 0..255
    float opacity = 1.0f;                // 0..1 alpha
    float emission = 0.15f;              // self-illumination/glow
    float roughness = 0.65f;             // 0..1 specular roughness
    glm::vec3 color{0.78f, 0.88f, 1.0f}; // albedo/emission tint (water tint comes from the selected water palette layer)

    // Conservative world-space bounding radius of one transformed shape
    // (usable for raymarch pruning). Implemented in AtmosphericSdfSettings.cpp;
    // always >= 0.01f. Computed conservatively from shapeScale + the active
    // primitive parameters (see the .cpp) and padded by 1.25x + 0.01.
    float boundRadius() const;
};
