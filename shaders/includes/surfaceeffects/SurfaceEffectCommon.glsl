#ifndef SURFACE_EFFECT_COMMON_GLSL
#define SURFACE_EFFECT_COMMON_GLSL

// Shared enum constants and lightweight SSBO accessors for the Surface Effects
// System. Requires SceneBindings.glsl (surfaceEffectStacks[] /
// surfaceEffectLayers[]) and ubo.

const int SE_TYPE_NONE = 0;
const int SE_TYPE_SCRATCHES = 1;
const int SE_TYPE_EROSION = 2;
const int SE_TYPE_POLISH = 3;
const int SE_TYPE_CRACKS = 4;
const int SE_TYPE_RUST = 5;
const int SE_TYPE_CORROSION = 6;
const int SE_TYPE_DIRT = 7;
const int SE_TYPE_PORES = 8;
const int SE_TYPE_MOSS = 9;
const int SE_TYPE_LICHEN = 10;
const int SE_TYPE_WETFILM = 11;
const int SE_TYPE_WEATHERING = 12;
const int SE_TYPE_CHIPS = 13;
const int SE_TYPE_GRAIN = 14;
const int SE_TYPE_PAINTWEAR = 15;
const int SE_TYPE_MINERAL = 16;
const int SE_TYPE_GRAPH = 17;
const int SE_TYPE_MATERIAL_LAYER = 18;
const int SE_TYPE_SMOOTH_SDF = 19;

const int SE_MODE_VISUAL = 0;
const int SE_MODE_GEOMETRIC = 1;

const int SE_MASK_NONE = 0;
const int SE_MASK_SPHERE = 1;
const int SE_MASK_CAPSULE = 2;
const int SE_MASK_ROUNDED_BOX = 3;
const int SE_MASK_BOX = 4;
const int SE_MASK_CYLINDER = 5;
const int SE_MASK_CONE = 6;
const int SE_MASK_TORUS = 7;
const int SE_MASK_SEGMENT = 8;
const int SE_MASK_REPEATED_PRIMITIVE = 9;
const int SE_MASK_VORONOI = 10;
const int SE_MASK_WORLEY = 11;
const int SE_MASK_PERLIN = 12;
const int SE_MASK_FBM = 13;
const int SE_MASK_RIDGED = 14;
const int SE_MASK_DIRECTIONAL = 15;
const int SE_MASK_ANISOTROPIC = 16;
const int SE_MASK_FRACTURE = 17;
const int SE_MASK_GRAPH = 18;

const int SE_BLEND_NORMAL = 0;
const int SE_BLEND_MULTIPLY = 1;
const int SE_BLEND_ADD = 2;
const int SE_BLEND_OVERLAY = 3;
const int SE_BLEND_SCREEN = 4;
const int SE_BLEND_REPLACE = 5;
const int SE_BLEND_MASKED_MATERIAL = 6;

const int SE_GEO_DISPLACE = 0;
const int SE_GEO_SMOOTH_CARVE = 1;
const int SE_GEO_SMOOTH_PROTRUDE = 2;
const int SE_GEO_SMOOTH_UNION = 3;
const int SE_GEO_SMOOTH_INTERSECTION = 4;
const int SE_GEO_SMOOTH_SUBTRACTION = 5;

const int SE_SPACE_WORLD = 0;
const int SE_SPACE_SURFACE = 1;
const int SE_SPACE_OBJECT = 2;
const int SE_SPACE_TRIPLANAR = 3;

const uint SE_STACK_ACTIVE_BIT = 1u;
const uint SE_STACK_MASK_ONLY_BIT = 2u;
const uint SE_STACK_PREVIEW_BYPASS_BIT = 4u;

bool seStackIndexValid(int material) {
    if (material == -1) return false;
    const int base = brushBaseIndex(material);
    return base >= 0 && base < int(surfaceEffectStacks.length());
}

uvec4 seStackHeader(int material) {
    if (!seStackIndexValid(material)) return uvec4(0u);
    return surfaceEffectStacks[brushBaseIndex(material)].header;
}

vec4 seStackGeometryBounds(int material) {
    if (!seStackIndexValid(material)) return vec4(0.0);
    return surfaceEffectStacks[brushBaseIndex(material)].geometryBounds;
}

bool seMaterialStackActive(int material) {
    if (!seStackIndexValid(material)) return false;
    uvec4 h = surfaceEffectStacks[brushBaseIndex(material)].header;
    return (h.w & SE_STACK_ACTIVE_BIT) != 0u && h.y > 0u;
}

bool seMaterialGeometryActive(int material) {
    if (!seStackIndexValid(material)) return false;
    // Geometric surface effects are first-class procedural surface geometry:
    // they do not depend on the legacy texture-displacement master. The
    // dedicated UBO bit lets presets/scenes enable or disable them explicitly
    // without affecting legacy/procedural displacement gates.
    if (ubo.surfaceRuntime.x == 0u) return false;
    SurfaceEffectStackGpu s = surfaceEffectStacks[brushBaseIndex(material)];
    return (s.header.w & SE_STACK_ACTIVE_BIT) != 0u &&
           s.header.z > 0u && s.geometryBounds.w > 0.5;
}

float seMaterialGeometryBound(int material) {
    if (!seMaterialGeometryActive(material)) return 0.0;
    return max(seStackGeometryBounds(material).x, 0.0);
}

float seMaterialGeometryLipschitz(int material) {
    if (!seMaterialGeometryActive(material)) return 0.0;
    return max(seStackGeometryBounds(material).y, 0.0);
}

float seMaterialGeometryWavelength(int material) {
    if (!seMaterialGeometryActive(material)) return 1.0e30;
    float w = seStackGeometryBounds(material).z;
    return w > 1.0e-6 ? w : 1.0e30;
}

uint seLayerFlags(int li) { return surfaceEffectLayers[li].info.w; }
uint seLayerType(int li) { return surfaceEffectLayers[li].info.x; }
uint seLayerMode(int li) { return surfaceEffectLayers[li].info.y; }
int seLayerModeInt(int li) { return int(surfaceEffectLayers[li].info.y); }
int seLayerMaskType(int li) { return int(seLayerFlags(li) & 0xFFu); }
int seLayerBlendMode(int li) { return int((seLayerFlags(li) >> 8u) & 0xFu); }
int seLayerGeoOperation(int li) { return int((seLayerFlags(li) >> 12u) & 0xFu); }
int seLayerSpace(int li) { return int((seLayerFlags(li) >> 16u) & 0x3u); }
bool seLayerGraphEntry(int li) { return ((seLayerFlags(li) >> 18u) & 0x1u) != 0u; }
int seLayerMaterial(int li) { return int(surfaceEffectLayers[li].sources.x); }
int seLayerGraph(int li) { return int(surfaceEffectLayers[li].sources.y); }
int seLayerMaskGraph(int li) { return int(surfaceEffectLayers[li].sources.z); }

// Per-channel unpacked controls: channel 0..7.
bool seChannelEnabled(int li, int ch) {
    return ((surfaceEffectLayers[li].channelBlend.x >> uint(ch)) & 1u) != 0u;
}
int seChannelBlend(int li, int ch) {
    return int((surfaceEffectLayers[li].channelBlend.y >> uint(ch * 4)) & 0xFu);
}
float seChannelIntensity(int li, int ch) {
    if (ch < 4) return surfaceEffectLayers[li].channelsA[ch];
    return surfaceEffectLayers[li].channelsB[ch - 4];
}
float seChannelCoverage(int li, int ch) {
    if (ch < 4) return surfaceEffectLayers[li].coverageA[ch];
    return surfaceEffectLayers[li].coverageB[ch - 4];
}
float seChannelScale(int li, int ch) {
    if (ch < 4) return surfaceEffectLayers[li].scaleA[ch];
    return surfaceEffectLayers[li].scaleB[ch - 4];
}
int seChannelMaterial(int li, int ch) {
    uint m = ch < 4 ? surfaceEffectLayers[li].channelMatA[ch]
                    : surfaceEffectLayers[li].channelMatB[ch - 4];
    return m == 0xFFFFFFFFu ? -9999 : int(m);
}

#endif // SURFACE_EFFECT_COMMON_GLSL
