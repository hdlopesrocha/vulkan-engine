#pragma once

#include <cstddef>

#include <glm/glm.hpp>

// GPU mirror of one procedural material profile (std430, 224 bytes). Mirrors
// ProceduralTextureParamsGpu in shaders/types/ProceduralTextureParamsGpu.glsl.
// The generator pipeline binds one record at compute set 0 binding 0; the
// scene-wide array is bound at scene set 0 binding 45 for live 3D SDF
// evaluation during ray marching and shading.
struct ProceduralTextureParamsGpu {
    // x baseMaterialIndex, y family, z subtype, w seed
    glm::uvec4 header;
    // rgb primaryColor, w colorVariation
    glm::vec4 colorA;
    // rgb secondaryColor, w secondaryMix
    glm::vec4 colorB;
    // rgb jointColor, w jointTint
    glm::vec4 colorC;
    // rgb accentColor, w accentAmount
    glm::vec4 colorD;
    // x patternScale, y patternAspect, z jointWidth, w jointDepth
    glm::vec4 shapeA;
    // x detailScale, y warp, z erosion, w bumpAmplitude
    glm::vec4 shapeB;
    // x grainScale, y porosity, z crackAmount, w mossAmount
    glm::vec4 shapeC;
    // x strataScale, y bevel, z edgeWear, w relief
    glm::vec4 shapeD;
    // x roughness, y shininess, z metallic, w wetness
    glm::vec4 surfaceA;
    // x aoStrength, y microDetail, z roughnessVariation, w glaze
    glm::vec4 surfaceB;
    // x macroScale, y fiberScale, z cellJitter, w hueJitter
    glm::vec4 extraA;
    // x primary %, y secondary %, z joint %, w accent % (0..100).
    glm::vec4 componentA;
    // x organic mixing [0..1], y 3D SDF relief depth (m), z reserved,
    // w 3D SDF enabled (0/1).
    glm::vec4 componentB;
};

static_assert(sizeof(ProceduralTextureParamsGpu) == 224,
              "ProceduralTextureParamsGpu must be 224 bytes");
static_assert(offsetof(ProceduralTextureParamsGpu, header) == 0, "header offset");
static_assert(offsetof(ProceduralTextureParamsGpu, colorA) == 16, "colorA offset");
static_assert(offsetof(ProceduralTextureParamsGpu, extraA) == 176, "extraA offset");
static_assert(offsetof(ProceduralTextureParamsGpu, componentA) == 192, "componentA offset");
static_assert(offsetof(ProceduralTextureParamsGpu, componentB) == 208, "componentB offset");
