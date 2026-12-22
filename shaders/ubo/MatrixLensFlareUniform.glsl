#ifndef MATRIX_LENS_FLARE_UNIFORM_GLSL
#define MATRIX_LENS_FLARE_UNIFORM_GLSL

// Post-process Matrix lens-flare block (std140, 80 B), CPU twin
// src/render/gpu/ubo/MatrixLensFlareUniform.hpp.
struct MatrixLensFlareUniform {
    vec4 sphereCenterRadius;      // offset  0  xyz centre, w radius
    vec4 emissionColorIntensity;  // offset 16  rgb tint, w intensity
    vec4 flareShape0;             // offset 32  x threshold, y haloRadius, z streakIntensity, w streakLength
    vec4 flareShape1;             // offset 48  x ghostIntensity, y ghostCount, z chromatic, w starburst
    vec4 flareFlags;              // offset 64  x enabled, y occlusionStrength, z matrixActive, w reserved
};

#endif // MATRIX_LENS_FLARE_UNIFORM_GLSL
