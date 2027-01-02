#pragma once

#include <cstdint>

#include <glm/glm.hpp>

// GPU mirror of one simulation SDF body (set=2 binding=3). The record is a
// pure std430-friendly vec4/uvec4 stream (12 * 16 B = 192 B) so the GLSL
// mirror in shaders/includes/octree/RaymarchDynamicSdf.glsl has no padding
// ambiguity. It references the analytic local SDF (sphere, box, intact/cut
// brick wall or Voronoi brick-wall fragment) by transform and parameters; no
// triangle mesh or convex hull is ever uploaded.
struct DynamicSdfBodyGpu {
    static constexpr uint32_t kSphere = 0u;
    static constexpr uint32_t kBox = 1u;
    static constexpr uint32_t kBrickWall = 2u;
    static constexpr uint32_t kBrickWallFragment = 3u;
    static constexpr uint32_t kChip = 4u;
    static constexpr uint32_t kDust = 5u;
    // Cinematic procedural brick text blocks: rounded brick and mortar boxes
    // (shape.x = bevel radius, shape.yzw = half extents). They are opaque
    // primary/secondary geometry, never debris, and cast/receive shadows.
    static constexpr uint32_t kBrickBlock = 6u;
    static constexpr uint32_t kMortarBlock = 7u;
    // Character organic SDF primitives. kCapsule: shape.x = radius at local
    // -Y end, shape.y = radius at +Y end, shape.z = half length along local Y.
    // kEllipsoid: shape.xyz = semi-axis radii. All character primitives use
    // meta.y = anatomical region index and meta.z = CharacterMaterialStyle
    // (0..34, preserved legacy 0..5 plus tissue/dental/brain styles); meta.x carries a
    // stable seed.
    static constexpr uint32_t kCapsule = 8u;
    static constexpr uint32_t kEllipsoid = 9u;
    // Wildlife palette encoding (backwards-compatible, no record growth):
    // wildlife capsule/ellipsoid records store resolved linear albedo RGB in
    // home.xyz and mark the record with home.w = kWildlifePaletteMarker; meta.y
    // carries the WildlifePaletteSlot (0 body, 1 secondary, 2 accent) and
    // meta.z = kWildlifePaletteStyle (63, outside every human shading style
    // branch) so the existing human style tree keeps the palette albedo with
    // neutral matte defaults. Legacy human character and insect
    // capsule/ellipsoid records keep home.w = 0 and continue to use meta.y =
    // anatomical region and meta.z = CharacterMaterialStyle. The marker is
    // only meaningful for kCapsule/kEllipsoid; wall/fragment records retain
    // their documented home fields.
    static constexpr float kWildlifePaletteMarker = 1.0f;
    static constexpr uint32_t kWildlifePaletteStyle = 63u;
    // Individual-brick masonry mortar backing slab: rounded recessed box
    // (shape.x bevel radius, shape.yzw half extents) carved by per-detached-
    // brick spheres stored in the shared plane buffer (meta.y start,
    // meta.z count). Used only by the Real Brick Wall Destruction film; no
    // Voronoi or arbitrary fragment data is involved.
    static constexpr uint32_t kMortarLattice = 10u;
    // Character rounded-box primitive: shape.x = bevel radius, shape.yzw =
    // half extents. Same meta.y region and meta.z CharacterMaterialStyle
    // convention as kCapsule/kEllipsoid.
    static constexpr uint32_t kRoundedBox = 11u;
    // Combined character SDF field. One record describes the whole visible
    // character (grouped smooth union inside explicit surface/material
    // domains + hard minimum across domains): its conservative world AABB is
    // boundsMin/boundsMax; shape = (primitiveCount, sweptSegmentCount,
    // primitiveNodeCount, groupCount); cutMin = (primitiveWordOffset,
    // segmentWordOffset, primitiveNodeWordOffset, groupWordOffset); cutMax =
    // (groupNodeWordOffset, groupBvhRootNode, skinSidecarWordOffset,
    // groupNodeCount) in set=2 binding=7 vec4 words (see
    // CharacterSdfPackedField/CharacterSkinGpuSidecar; cutMax.z replaces the
    // unused max-blend metadata with the compact skin/material sidecar word
    // offset, 0 when absent). meta.x seed,
    // meta.y/z reserved (0), meta.w = 12. wall0/wall1/home/carveCenter carry
    // benign far-away brick-wall parameters so the water-only legacy dynamic
    // SDF module (frozen for RADV pipeline-cache stability) misses character
    // bodies safely instead of misreading the combined-field header.
    static constexpr uint32_t kCharacterField = 12u;

    glm::vec4 posType{0.0f};      // xyz body position, w unused
    glm::vec4 rot{0.0f, 0.0f, 0.0f, 1.0f}; // xyzw world <- local quaternion
    glm::vec4 boundsMin{0.0f};    // xyz conservative world AABB min
    glm::vec4 boundsMax{0.0f};    // xyz conservative world AABB max
    glm::vec4 shape{0.0f};        // x radius; yzw box half extents
    glm::vec4 wall0{0.0f};        // width, height, thickness, brickWidth
    glm::vec4 wall1{0.0f};        // brickHeight, mortar, mortarRecess, irregularity
    glm::vec4 home{0.0f};         // xyz fragment wall-local COM, w carve radius
    glm::vec4 carveCenter{0.0f};  // xyz wall-local carve centre, w enabled
    glm::vec4 cutMin{0.0f};       // xyz cut min wall-local, w enabled
    glm::vec4 cutMax{0.0f};       // xyz cut max wall-local
    glm::uvec4 meta{0u};          // x seed, y plane start/region/slot, z plane count/style, w type
    bool hasWildlifePalette() const {
        return (meta.w == kCapsule || meta.w == kEllipsoid) &&
               home.w >= 0.5f * kWildlifePaletteMarker;
    }
};
static_assert(sizeof(DynamicSdfBodyGpu) == 192,
              "DynamicSdfBodyGpu must match the GLSL std430 layout");

struct DynamicSdfParamsGpu {
    glm::uvec4 counts{0u}; // x body count, y plane count, zw reserved
};
static_assert(sizeof(DynamicSdfParamsGpu) == 16,
              "DynamicSdfParamsGpu must match the GLSL std430 layout");

inline constexpr uint32_t kDynamicSdfMaxBodies = 2048u;
inline constexpr uint32_t kDynamicSdfMaxPlanes = 8192u;
inline constexpr uint32_t kCharacterSdfMaxWords = 262144u;
