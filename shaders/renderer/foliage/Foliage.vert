#version 450

// Instanced leaf cards. The unit quad (binding 0) is expanded from one shared
// local-space card set per tree model (set 1 binding 3) and the compact
// per-tree transforms that reuse it (binding 4). A draw's push constant gives
// the card and tree ranges; gl_InstanceIndex splits into card/tree indices.
// Wind is evaluated here from the live time/direction/strength push constants
// and the per-card stiffness/phase plus a per-tree phase offset.
#include "../../ubo/UniformObject.glsl"
#include "../../includes/foliage/LeafAtlas.glsl"
#include "../../includes/foliage/Wind.glsl"
#include "../../includes/foliage/FoliageParams.glsl"

layout(location = 0) in vec2 inPosition; // x/y in [-0.5, 0.5]
layout(location = 1) in vec2 inTexCoord;

// FoliageInstance is the 80-byte CPU card record: five vec4s. Unlike the old
// per-instance stream this is one shared set per tree model, stored in the
// tree's normalized space.
struct FoliageCard {
    vec4 centerSize;     // xyz = local center, w = size
    vec4 axisXStiffness; // xyz = local right, w = stiffness
    vec4 axisYPhase;     // xyz = local up, w = wind phase
    vec4 axisZCell;      // xyz = local normal, w = atlas cell + rank
    vec4 tintFade;       // rgb = tint, a = fade
};
layout(std430, set = 1, binding = 3) readonly buffer FoliageCards {
    FoliageCard cards[];
};

// One compact transform per tree instance: position, scale and rotation.
struct FoliageTree {
    vec4 position; // xyz = world position
    vec4 scale;    // xyz = model scale
    vec4 rotation; // quaternion xyzw
};
layout(std430, set = 1, binding = 4) readonly buffer FoliageTrees {
    FoliageTree trees[];
};

vec3 foliageRotateQuat(vec4 q, vec3 v) {
    // q.xyz = vector part, q.w = scalar part. q is normalized on the CPU.
    return v + 2.0 * cross(q.xyz, cross(q.xyz, v) + q.w * v);
}

layout(location = 0) out vec2 outUV;
layout(location = 1) out vec3 outWorldPos;
layout(location = 2) out vec3 outTangent;
layout(location = 3) out vec3 outBitangent;
layout(location = 4) out vec3 outNormal;
layout(location = 5) out vec3 outTint;
layout(location = 6) flat out uint outCell;

layout(std140, set = 0, binding = 0) uniform SolidParamsBlock {
    UniformObject ubo;
};

// FoliageInstance::atlasCell packing, mirrored from
// foliage/FoliageLeafType.hpp: low three bits = atlas array layer, bits 3..6 =
// the card's deterministic 0..15 rank inside its cluster (per-card LOD).
#define FOLIAGE_CARD_CELL_MASK 0x7
#define FOLIAGE_CARD_RANK_SHIFT 3
#define FOLIAGE_CARD_RANK_COUNT 16

int foliageCardCell(int packed) {
    return packed & FOLIAGE_CARD_CELL_MASK;
}

int foliageCardRank(int packed) {
    return (packed >> FOLIAGE_CARD_RANK_SHIFT) &
           (FOLIAGE_CARD_RANK_COUNT - 1);
}

// Per-card LOD (N3). Every card carries a deterministic 0..15 rank inside its
// cluster. The rank is the builder's scatter order, so dropping the highest
// ranks thins the cluster evenly over its ellipsoid. A card keeps all 16 ranks
// while it covers at least ~1% of the viewport height (about 11 px at 1080p),
// then drops to 8 and finally 4 ranks. |viewProjection[1][1]| is
// 1/tan(fovY/2), so the metric is resolution independent.
//
// These tiers are the DEFAULT card LOD and are intentionally not gated by a
// setting or environment variable: the build-time rank cap in FoliageSettings
// (FoliageCardLod) is the opt-in complement. The T13 review kept both defaults
// unchanged - the near crown is where the overdraw tail lives and this shader
// keeps all 16 ranks there on purpose, because the only way to cut those layers
// is to emit fewer of them (see src/world/trees/foliage/README.md).
const float kFoliageLodMidScreen = 0.010;
const float kFoliageLodFarScreen = 0.003;
const int kFoliageLodMidRank = 8;
const int kFoliageLodFarRank = 4;

// Every cull path emits a quad outside the clip volume (z = 2 > w), so the
// card is dropped between the vertex and rasterisation stages.
void foliageCulledVertex(vec3 center) {
    outUV = vec2(0.0);
    outWorldPos = center;
    outTangent = vec3(1.0, 0.0, 0.0);
    outBitangent = vec3(0.0, 1.0, 0.0);
    outNormal = vec3(0.0, 0.0, 1.0);
    outTint = vec3(0.0);
    outCell = 0u;
    gl_Position = vec4(0.0, 0.0, 2.0, 1.0);
}

void main() {
    const uint cardCount = max(pc.layer.y, 1u);
    const uint cardIndex = gl_InstanceIndex % cardCount;
    const uint treeIndex = gl_InstanceIndex / cardCount;
    const FoliageCard card = cards[pc.layer.x + cardIndex];
    const FoliageTree tree = trees[pc.layer.z + treeIndex];

    const vec3 treeScale = tree.scale.xyz;
    const float sizeScale =
        max(treeScale.x, max(treeScale.y, treeScale.z));
    const vec3 center =
        tree.position.xyz + foliageRotateQuat(tree.rotation,
                                              card.centerSize.xyz * treeScale);
    vec3 axisX = foliageRotateQuat(tree.rotation,
                                   card.axisXStiffness.xyz * treeScale);
    vec3 axisY = foliageRotateQuat(tree.rotation,
                                   card.axisYPhase.xyz * treeScale);
    vec3 axisZ = foliageRotateQuat(tree.rotation,
                                   card.axisZCell.xyz * treeScale);
    // Non-uniform tree scale can skew the local frame; re-orthonormalize
    // below before it is used for the card corner offsets.
    const float cullDistance = pc.flutter.w;
    const float cameraDistance = distance(center, ubo.viewPosition);

    // atlasCell packs the array layer in the low three bits and the
    // per-cluster card rank above it (see foliage/FoliageLeafType.hpp).
    const int packedCell = max(int(card.axisZCell.w + 0.5), 0);
    const int atlasCell = foliageClampCell(foliageCardCell(packedCell));
    const int cardRank = foliageCardRank(packedCell);

    float size = card.centerSize.w * sizeScale *
                 clamp(card.tintFade.a, 0.0, 1.0);
    if (size <= 1e-5 ||
        (cullDistance > 0.0 && cameraDistance >= cullDistance)) {
        foliageCulledVertex(center);
        return;
    }

    // Evaluate the LOD from the pre-fade card size so the rank limit stays
    // stable while the cull-range fade shrinks the card at the very edge.
    const float projectedHeight =
        0.5 * size * abs(ubo.viewProjection[1][1]) / max(cameraDistance, 1e-3);
    const int rankLimit =
        projectedHeight < kFoliageLodFarScreen ? kFoliageLodFarRank :
        projectedHeight < kFoliageLodMidScreen ? kFoliageLodMidRank :
                                                 FOLIAGE_CARD_RANK_COUNT;
    if (cardRank >= rankLimit) {
        foliageCulledVertex(center);
        return;
    }

    // Fade the final few percent of the cull range by shrinking the card, so
    // the cutout disappears without a hard alpha pop.
    if (cullDistance > 0.0) {
        const float fadeRange = max(cullDistance * 0.08, 1.0);
        size *= clamp((cullDistance - cameraDistance) / fadeRange, 0.0, 1.0);
        if (size <= 1e-5) {
            foliageCulledVertex(center);
            return;
        }
    }

    axisX = foliageSafeNormalize(axisX, vec3(1.0, 0.0, 0.0));
    axisY = foliageSafeNormalize(axisY - axisX * dot(axisY, axisX),
                                 vec3(0.0, 1.0, 0.0));
    axisZ = foliageSafeNormalize(cross(axisX, axisY),
                                 foliageSafeNormalize(axisZ,
                                                      cross(axisX, axisY)));
    axisZ = foliageSafeNormalize(cross(axisX, axisY), axisZ);
    axisY = foliageSafeNormalize(cross(axisZ, axisX), axisY);

    const float stiffness = clamp(card.axisXStiffness.w, 0.0, 1.0);
    const float treePhase =
        fract(sin(dot(tree.position.xyz,
                      vec3(12.9898, 78.233, 37.719))) * 43758.5453) *
        6.2831853;
    const float phase = card.axisYPhase.w + treePhase;
    const float time = pc.wind.x;
    const float strength = max(pc.wind.w, 0.0);
    const vec3 windDirection = foliageWindDirection(pc.wind.y, pc.wind.z);

    const vec3 sway = foliageSwayOffset(size, stiffness, phase, time,
                                        windDirection, strength, pc.flutter.z);
    const vec3 flutter = foliageFlutterOffset(
        inPosition, size, stiffness, phase, time, pc.flutter.y, pc.flutter.x,
        strength, windDirection, axisX, axisY, axisZ);

    const vec3 displacedCenter = center + sway;
    const vec3 worldPosition = displacedCenter +
                               axisX * (inPosition.x * size) +
                               axisY * (inPosition.y * size) + flutter;

    outUV = foliageCardUV(inTexCoord);
    outWorldPos = worldPosition;
    outTangent = axisX;
    outBitangent = axisY;
    outNormal = axisZ;
    outTint = max(card.tintFade.rgb, vec3(0.0));
    outCell = uint(atlasCell);
    gl_Position = ubo.viewProjection * vec4(worldPosition, 1.0);
}
