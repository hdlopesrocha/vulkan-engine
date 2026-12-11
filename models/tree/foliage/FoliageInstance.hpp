#pragma once

#include <cstddef>

#include <glm/glm.hpp>

// One textured leaf card in local tree space. The CPU struct is the shared
// card layout uploaded once per tree model: five 16-byte records
// (center+size, axisX+stiffness, axisY+windPhase, axisZ+atlasCell,
// tint+fade) read by Foliage.vert from the FoliageCards storage buffer. Every
// tree instance reuses this set and supplies only its own transform.
//
// The axes are unit vectors: axisX/axisY span the card, axisZ is its front
// normal. stiffness is 1 at the trunk and approaches 0.1 near the crown tips;
// the vertex shader moves low-stiffness cards more. fade is a per-instance
// opacity/size scale (1 = fully visible).
//
// atlasCell is not a bare cell index: the low three bits are the atlas array
// layer (0..5) and the bits above them carry the card's deterministic 0..15
// rank inside its cluster, used by the vertex-shader card LOD. Use the helpers
// in FoliageLeafType.hpp (packCardCellAndRank / cardCellFromPacked /
// cardRankFromPacked) instead of reading the field directly. It is stored as a
// float because the shader card record is a float vec4; the packed range
// 0..127 converts exactly.
namespace foliage {

struct FoliageInstance {
    glm::vec3 center{0.0f};
    float size = 1.0f;

    glm::vec3 axisX{1.0f, 0.0f, 0.0f};
    float stiffness = 1.0f;

    glm::vec3 axisY{0.0f, 1.0f, 0.0f};
    float windPhase = 0.0f;

    glm::vec3 axisZ{0.0f, 0.0f, 1.0f};
    float atlasCell = 0.0f;

    glm::vec3 tint{1.0f};
    float fade = 1.0f;
};

static_assert(sizeof(FoliageInstance) == 80, "FoliageInstance must stay 80 bytes");
static_assert(offsetof(FoliageInstance, center) == 0, "FoliageInstance center offset");
static_assert(offsetof(FoliageInstance, axisX) == 16, "FoliageInstance axisX offset");
static_assert(offsetof(FoliageInstance, axisY) == 32, "FoliageInstance axisY offset");
static_assert(offsetof(FoliageInstance, axisZ) == 48, "FoliageInstance axisZ offset");
static_assert(offsetof(FoliageInstance, atlasCell) == 60, "FoliageInstance atlasCell offset");
static_assert(offsetof(FoliageInstance, tint) == 64, "FoliageInstance tint offset");
static_assert(offsetof(FoliageInstance, fade) == 76, "FoliageInstance fade offset");

} // namespace foliage
