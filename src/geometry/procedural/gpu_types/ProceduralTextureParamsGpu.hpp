#pragma once

#include <cstddef>

#include <glm/glm.hpp>

// GPU mirror of one procedural material profile (std430, 288 bytes). Mirrors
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
    // x organic mixing [0..1], y 3D SDF relief depth (m),
    // z composition technique (0 union, 1 intersection, 2 surface shift),
    // w 3D SDF enabled (0/1).
    glm::vec4 componentB;
    // Quality preset payload: x detail scale multiplier, y shading detail
    // multiplier, z fBm octaves, w pebble candidate radius (0/1).
    glm::vec4 qualityParams;
    // Conservative Lipschitz data (src/geometry/procedural/ProceduralSdfBounds):
    // x = L_q bound on ||grad_q sd||, y = 1/L_q, z/w reserved (0).
    glm::vec4 lipParams;
    // Geometry cell lattice (precomputed from family/subtype):
    // xyz = integer cell counts; w = flags (bit0-1 bond, bit2 useWarp,
    // bit3 valid/has discontinuous cell lattice).
    glm::vec4 cellParams;
    // xyz = constant pre-scale cell offset (gravel secondary lattice), w = 0.
    glm::vec4 cellOffset;
};

static_assert(sizeof(ProceduralTextureParamsGpu) == 288,
              "ProceduralTextureParamsGpu must be 288 bytes");
static_assert(offsetof(ProceduralTextureParamsGpu, header) == 0, "header offset");
static_assert(offsetof(ProceduralTextureParamsGpu, colorA) == 16, "colorA offset");
static_assert(offsetof(ProceduralTextureParamsGpu, extraA) == 176, "extraA offset");
static_assert(offsetof(ProceduralTextureParamsGpu, componentA) == 192, "componentA offset");
static_assert(offsetof(ProceduralTextureParamsGpu, componentB) == 208, "componentB offset");
static_assert(offsetof(ProceduralTextureParamsGpu, qualityParams) == 224, "qualityParams offset");
static_assert(offsetof(ProceduralTextureParamsGpu, lipParams) == 240, "lipParams offset");
static_assert(offsetof(ProceduralTextureParamsGpu, cellParams) == 256, "cellParams offset");
static_assert(offsetof(ProceduralTextureParamsGpu, cellOffset) == 272, "cellOffset offset");
