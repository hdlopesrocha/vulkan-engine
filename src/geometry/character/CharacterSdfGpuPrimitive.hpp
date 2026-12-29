#pragma once

#include <cstdint>

#include <glm/glm.hpp>

// GPU mirror of one primitive inside a character combined-field record
// (set=2 binding=7 word buffer). 7 vec4 = 112 B, std430-friendly.
//   centerKind: xyz = world center, w = CharacterPrimitiveKind numeric value
//   rotation:   xyzw = world rotation quaternion (world <- local)
//   radiiBlend: xyz = primitive radii, w = smooth blend radius (metres)
//   bevelMeta:  x = rounded-box bevel, y = sweep station start index,
//               z = sweep station count, w = packed style + 64 * layer
//   boundsMinGroup: x = SweptTube cap scale, y = profilePower,
//                   z = surfaceGroup id, w = surfaceSubId
//                   (0..19 posed nail digit frame for nail plates/cuticles; 0 otherwise)
//   boundsMaxRegion: xyz = tight AABB max, w = anatomical region index
//   meta:       x = primitive index, y = conservative cull slope, z = bounding-sphere radius, w = min field value
struct CharacterSdfGpuPrimitive {
    glm::vec4 centerKind{0.0f};
    glm::vec4 rotation{0.0f, 0.0f, 0.0f, 1.0f};
    glm::vec4 radiiBlend{0.1f, 0.1f, 0.1f, 0.0f};
    glm::vec4 bevelMeta{0.0f};
    glm::vec4 boundsMinGroup{0.0f};
    glm::vec4 boundsMaxRegion{0.0f};
    glm::vec4 meta{0.0f};
};
static_assert(sizeof(CharacterSdfGpuPrimitive) == 112,
              "CharacterSdfGpuPrimitive must match the GLSL word layout");
static_assert(sizeof(CharacterSdfGpuPrimitive) % 16 == 0,
              "CharacterSdfGpuPrimitive must remain vec4 aligned");
