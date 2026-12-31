#pragma once

#include <glm/glm.hpp>

// One (tissue layer, material style, surface group) composition domain
// (4 vec4 = 64 B). minRoot.w is the additive primitive-BVH root node index.
// stats is (maxBlend, minCull, additivePrimitiveStart, additivePrimitiveCount).
// meta is (style, layer, surfaceGroup, packedSubtractiveRange) where the last
// component encodes (cutStart << 8) | cutCount for CSG subtraction primitives
// stored after the additive leaves; zero means no cuts. cutCount is an 8-bit
// field; the authoritative per-domain capacity is 32 cuts in
// CharacterSdfModel.cpp and RaymarchDynamicSdf.glsl.
struct CharacterSdfGpuGroup {
    glm::vec4 minRoot{0.0f};
    glm::vec4 maxRegion{0.0f};
    glm::vec4 stats{0.0f};
    glm::vec4 meta{0.0f};
};
static_assert(sizeof(CharacterSdfGpuGroup) == 64,
              "CharacterSdfGpuGroup must match the GLSL word layout");
