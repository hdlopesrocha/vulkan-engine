#pragma once

#include <cstddef>

#include <glm/glm.hpp>

// GPU mirror of one procedural texture profile (std430, 192 bytes). Mirrors
// ProceduralTextureParamsGpu in shaders/ssbo/ProceduralTextureParams.glsl and
// is bound at binding 0 of the procedural texture compute descriptor set.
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
};

static_assert(sizeof(ProceduralTextureParamsGpu) == 192,
              "ProceduralTextureParamsGpu must be 192 bytes");
static_assert(offsetof(ProceduralTextureParamsGpu, header) == 0, "header offset");
static_assert(offsetof(ProceduralTextureParamsGpu, colorA) == 16, "colorA offset");
static_assert(offsetof(ProceduralTextureParamsGpu, extraA) == 176, "extraA offset");
