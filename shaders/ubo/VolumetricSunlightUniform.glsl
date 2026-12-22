#ifndef VOLUMETRIC_SUNLIGHT_UNIFORM_GLSL
#define VOLUMETRIC_SUNLIGHT_UNIFORM_GLSL

// Canonical per-frame volumetric sunlight UBO (std140, 272 B). Single
// definition shared with the CPU twin
// src/render/gpu/ubo/VolumetricSunlightUniform.hpp — same field names, offsets
// and order. Uploaded verbatim by VolumetricSunlightRenderer::prepareFrame().
struct VolumetricSunlightUniform {
    mat4 prevViewProjection;  // offset   0
    vec4 prevViewPosition;    // offset  64  xyz previous camera, w unused
    vec4 sunDirectionDay;     // offset  80  xyz toward sun, w dayFactor
    vec4 sunColor;            // offset  96  rgb sun radiance, w sunScattering
    vec4 phase;               // offset 112  x rayleigh, y mie, z mieAnisotropy, w forwardScattering
    vec4 phase2;              // offset 128  x backwardScattering, y shaftAnisotropy, z shaftIntensity, w shaftContrast
    vec4 medium0;             // offset 144  x density, y homogeneousFog, z scaleHeight, w referenceAltitude
    vec4 medium1;             // offset 160  x localDensity, y localRange, z intensity, w scattering
    vec4 rangeParams;         // offset 176  x maxDistance, y earlyOut, z samples, w crepuscular
    vec4 shadowParams;        // offset 192  x sunShadows, y shadowMaxDistance, z shadowSoftness, w shadowSteps
    vec4 shadowParams2;       // offset 208  x shadowCellSize, y cloudShadows, z cloudShadowStrength, w temporalEnabled
    vec4 temporalParams;      // offset 224  x historyWeight, y depthRejection, z historyValid, w frameIndex
    vec4 debugParams;         // offset 240  x debugView, y jitterStrength, z reserved, w reserved
    vec4 scatteringColor;     // offset 256  rgb scattering tint, w reserved
};

#endif // VOLUMETRIC_SUNLIGHT_UNIFORM_GLSL
