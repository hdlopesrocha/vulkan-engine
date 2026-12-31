#ifndef SURFACE_EFFECT_SHADING_GLSL
#define SURFACE_EFFECT_SHADING_GLSL
#ifdef OCTREE_STADIUM_COMPACT_SHADE
// Compact RADV live-stadium shading variant: Surface Effects are absent in
// the Football Stadium scene, so the PBR stack composition is a no-op. The
// debug counters and context struct remain for the shared SolidSurface code.
float gSeLastCoverage = 0.0;
float gSeLastMaskDistance = 0.0;
float gSeScratchField = 0.0;
float gSeErosionField = 0.0;
float gSeCrackField = 0.0;
float gSePolishMask = 0.0;
float gSeActiveLayerCount = 0.0;
float gSeEvaluatedLayerCount = 0.0;
float gSeGraphEvaluations = 0.0;
float gSeMaskEvaluations = 0.0;
float gSeTextureSamples = 0.0;
float gSeGeometricFieldEvaluations = 0.0;
vec3 gSeAdditionalAlbedo = vec3(0.0);
float gSeAdditionalWeight = 0.0;
float gSeComposedHeight = 0.0;
struct SurfaceEffectContext {
    vec3 basePos; vec3 hitPos; vec3 geomN; vec3 surfaceN; vec3 triW;
    vec2 uvX; vec2 uvY; vec2 uvZ; vec2 uvScale;
    float contributionScale; float pixelWorld;
    bool triplanar; bool surfaceMapped;
    vec2 mappedTextureUV; vec2 mappedCoord; vec3 T; vec3 B;
};
void seApplySurfaceEffects(int material, SurfaceEffectContext ctx,
                           bool allowNormal, bool applyDominant,
                           inout vec3 albedo, inout vec3 normal,
                           inout float roughness, inout float metallic,
                           inout float ao, inout float wetness,
                           inout float water, inout float reflectionStrength,
                           inout vec3 emissive, inout float height) {}
#else

// Shared post-hit PBR composition of SurfaceEffectStack layers. Included by
// MaterialMixSample.glsl so both the full solid shading path and the compact
// water secondary shading path execute the exact same material composition.

#include "SurfaceEffectCommon.glsl"
#include "SurfaceEffectMask.glsl"
#include "../surface/SurfaceRuntime.glsl"

// Invocation-local debug/diagnostic state (read by the DebugMode dispatch in
// SolidSurface.glsl, updated only when a stack is active or debug is enabled).
float gSeLastCoverage = 0.0;
float gSeLastMaskDistance = 0.0;
float gSeScratchField = 0.0;
float gSeErosionField = 0.0;
float gSeCrackField = 0.0;
float gSePolishMask = 0.0;
float gSeActiveLayerCount = 0.0;
float gSeEvaluatedLayerCount = 0.0;
float gSeGraphEvaluations = 0.0;
float gSeMaskEvaluations = 0.0;
float gSeTextureSamples = 0.0;
float gSeGeometricFieldEvaluations = 0.0;
vec3 gSeAdditionalAlbedo = vec3(0.0);
float gSeAdditionalWeight = 0.0;
float gSeComposedHeight = 0.0;

struct SurfaceEffectContext {
    vec3 basePos;
    vec3 hitPos;
    vec3 geomN;
    vec3 surfaceN;
    vec3 triW;
    vec2 uvX;
    vec2 uvY;
    vec2 uvZ;
    vec2 uvScale;
    float contributionScale;
    float pixelWorld;
    bool triplanar;
    bool surfaceMapped;
    vec2 mappedTextureUV;
    vec2 mappedCoord;
    vec3 T;
    vec3 B;
};

struct SurfaceEffectMaterialSample {
    vec3 albedo;
    vec3 normal;
    float roughness;
    float metallic;
    float ao;
    float height;
    float wetness;
    float water;
    float opacity;
    vec3 emissive;
    bool valid;
};

bool seDebugActive() { return ubo.debugMode >= 148 && ubo.debugMode <= 167; }
void seDbgCount(inout float counter) { if (seDebugActive()) counter += 1.0; }

void seBuildFrame(vec3 n, out vec3 T, out vec3 B) {
    vec3 nn = seSafeNormalize(n, vec3(0.0, 1.0, 0.0));
    vec3 up = abs(nn.y) < 0.9 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
    T = normalize(cross(up, nn));
    B = normalize(cross(nn, T));
}

vec3 seBlendAlbedoValue(vec3 base, vec3 detail, int mode, float amount) {
    amount = clamp(amount, 0.0, 1.0);
    vec3 blended = detail;
    if (mode == SE_BLEND_MULTIPLY) blended = base * detail;
    else if (mode == SE_BLEND_ADD) blended = base + detail;
    else if (mode == SE_BLEND_OVERLAY) {
        vec3 lo = 2.0 * base * detail;
        vec3 hi = 1.0 - 2.0 * (1.0 - base) * (1.0 - detail);
        blended = mix(lo, hi, step(vec3(0.5), base));
    } else if (mode == SE_BLEND_SCREEN) blended = 1.0 - (1.0 - base) * (1.0 - detail);
    return clamp(mix(base, blended, amount), 0.0, 4.0);
}

float seBlendScalarValue(float base, float detail, int mode, float amount) {
    amount = clamp(amount, 0.0, 1.0);
    float blended = detail;
    if (mode == SE_BLEND_MULTIPLY) blended = base * detail;
    else if (mode == SE_BLEND_ADD) blended = base + detail;
    else if (mode == SE_BLEND_SCREEN) blended = 1.0 - (1.0 - base) * (1.0 - detail);
    return mix(base, blended, amount);
}

// Reoriented normal mapping in a tangent frame derived from geomN.
vec3 seBlendNormalsRNM(vec3 baseN, vec3 detailN, vec3 geomN, float amount) {
    vec3 N = seSafeNormalize(geomN, vec3(0.0, 1.0, 0.0));
    vec3 T, B;
    seBuildFrame(N, T, B);
    vec3 b = seSafeNormalize(baseN, N);
    vec3 d = seSafeNormalize(detailN, N);
    vec2 sb = vec2(dot(b, T), dot(b, B)) / max(dot(b, N), 0.05);
    vec2 sd = vec2(dot(d, T), dot(d, B)) / max(dot(d, N), 0.05);
    vec3 t = normalize(vec3(sb, 1.0));
    vec3 u = normalize(vec3(-sd, 1.0));
    vec3 r = normalize(t * (dot(t, u) / max(t.z, 0.05)) - u);
    vec3 world = normalize(T * r.x + B * r.y + N * r.z);
    return normalize(mix(b, world, clamp(amount, 0.0, 1.0)));
}

struct SurfaceEffectLayerCoord {
    vec3 q;
    float pixelQ;
    float scaleMin;
    float freq;
    vec3 T;
    vec3 B;
};

SurfaceEffectLayerCoord seLayerCoord(int li, SurfaceEffectContext ctx, float channelScale) {
    SurfaceEffectLayerCoord outCoord;
    const int space = seLayerSpace(li);
    SurfaceMappingContext mc = surfBuildMappingContext(
        ctx.hitPos, ctx.geomN, space, ctx.pixelWorld);
    // Cached chart coordinates remain available to appearance layers when the
    // hit prepared them. Geometric layers use the field-safe mapping context so
    // primary, secondary and geometry-only traces evaluate the same pattern.
    const bool useCached = space == SE_SPACE_SURFACE &&
        ctx.surfaceMapped && seLayerModeInt(li) == SE_MODE_VISUAL;
    if (useCached) {
        mc.coord = vec3(ctx.mappedCoord, 0.0);
        mc.mapped = true;
        mc.tangent = ctx.T;
        mc.bitangent = ctx.B;
        mc.normal = ctx.surfaceN;
    }
    outCoord.q = surfLayerPatternCoord(li, mc, channelScale, outCoord.pixelQ);
    outCoord.scaleMin = max(min(surfaceEffectLayers[li].spatial.x,
                                min(surfaceEffectLayers[li].spatial.y,
                                    surfaceEffectLayers[li].spatial.z)), 0.001);
    outCoord.freq = max(surfaceEffectLayers[li].spatial.w, 0.01) *
                    max(channelScale, 0.01);
    vec3 T = useCached ? ctx.T : mc.tangent;
    vec3 B = useCached ? ctx.B : mc.bitangent;
    if (dot(T, T) < 1.0e-8) seBuildFrame(ctx.surfaceN, T, B);
    outCoord.T = seSafeNormalize(T - ctx.surfaceN * dot(T, ctx.surfaceN),
                                 vec3(1.0, 0.0, 0.0));
    outCoord.B = seSafeNormalize(B - ctx.surfaceN * dot(B, ctx.surfaceN),
                                 cross(ctx.surfaceN, outCoord.T));
    return outCoord;
}

// Compact Graph material sample stored by the unified request queue. One
// procGraphEvaluateStudioLod() call site serves Graph effects, Graph masks and
// Graph-backed source materials for a layer; keeping the interpreter single
// prevents RADV inlining from duplicating the large bounded Graph evaluator.
struct SeGraphSample {
    vec3 albedo;
    float roughness;
    float metallic;
    float ao;
    float height;
    float water;
    float wet;
    float sd;
    float validity;
};

SeGraphSample seEmptyGraphSample() {
    SeGraphSample g;
    g.albedo = vec3(0.5);
    g.roughness = 0.7;
    g.metallic = 0.0;
    g.ao = 1.0;
    g.height = 0.5;
    g.water = 0.0;
    g.wet = 0.0;
    g.sd = 1.0;
    g.validity = 0.0;
    return g;
}

SeGraphSample seEvaluateGraphRequest(int graphIndex, bool useEntry, uint seed,
                                     vec3 q, float qPixel) {
    SeGraphSample g = seEmptyGraphSample();
    if (!surfGraphPresent(useEntry, graphIndex)) return g;
    const ProcGraphSample s = procGraphEvaluateStudioLod(
        useEntry, graphIndex, seed, q, qPixel);
    g.validity = clamp(s.validity, 0.0, 1.0);
    g.sd = s.sd;
    g.albedo = clamp(s.albedo, 0.0, 1.0);
    g.roughness = clamp(s.roughness, 0.02, 1.0);
    g.metallic = clamp(s.metallic, 0.0, 1.0);
    g.ao = clamp(s.ao, 0.0, 1.0);
    g.water = clamp(s.water, 0.0, 1.0);
    g.wet = clamp(s.wet, 0.0, 1.0);
    g.height = clamp(s.height, 0.0, 1.0);
    return g;
}

bool seGraphSampleValid(SeGraphSample g) {
    return g.validity > 0.5 && !(isnan(g.sd) || isinf(g.sd));
}

bool seSourceGraphRequest(int src, float scale, SurfaceEffectContext ctx,
                          out int graphIndex, out uint seed,
                          out vec3 q, out float qPixel) {
    graphIndex = -1;
    seed = 0u;
    q = vec3(0.0);
    qPixel = 0.0;
    if (src < 0 || !brushIsValid(src)) return false;
    if (!(brushIsProcedural(src) && !brushIsLab(src))) return false;
    const int base = brushBaseIndex(src);
    if (base < 0 || base >= 113) return false;
    const ProceduralTextureParamsGpu p = proceduralMaterialParams[base];
    if (!(p.componentB.w > 0.5f) || !surfGraphPresent(false, base)) return false;
    const float ws = max(0.5 * (abs(ctx.uvScale.x) + abs(ctx.uvScale.y)) *
                         max(ctx.contributionScale * scale, 1.0e-4), 1.0e-6);
    graphIndex = base;
    seed = p.header.w;
    q = ctx.hitPos * ws;
    qPixel = ctx.pixelWorld * ws;
    return true;
}

SurfaceEffectMaterialSample seGraphSampleToSourceMaterial(
        SeGraphSample g, SurfaceEffectContext ctx, uint props) {
    SurfaceEffectMaterialSample m;
    m.albedo = vec3(0.5);
    m.normal = ctx.surfaceN;
    m.roughness = 0.7;
    m.metallic = 0.0;
    m.ao = 1.0;
    m.height = 0.5;
    m.wetness = 0.0;
    m.water = 0.0;
    m.opacity = 1.0;
    m.emissive = vec3(0.0);
    m.valid = true;
    if ((props & SURF_PROP_ALBEDO) != 0u) m.albedo = g.albedo;
    if ((props & SURF_PROP_NORMAL) != 0u) m.normal = ctx.surfaceN;
    if ((props & SURF_PROP_ROUGHNESS) != 0u) m.roughness = g.roughness;
    if ((props & SURF_PROP_METALLIC) != 0u) m.metallic = g.metallic;
    if ((props & SURF_PROP_AO) != 0u) m.ao = g.ao;
    if ((props & SURF_PROP_HEIGHT) != 0u) m.height = g.height;
    if ((props & SURF_PROP_WETNESS) != 0u) {
        m.wetness = clamp(max(g.wet, g.water * 0.6), 0.0, 1.0);
        m.water = g.water;
    }
    return m;
}

// Sample one existing material's base PBR record at the recipient's effective
// mapping without its SurfaceEffectStack. Graph-backed procedural sources are
// evaluated through the layer request queue; this helper handles the texture
// arrays / generated cache path.
SurfaceEffectMaterialSample seSampleSourceMaterial(
        int src, float scale, SurfaceEffectContext ctx, uint props) {
    SurfaceEffectMaterialSample m;
    m.albedo = vec3(0.5);
    m.normal = ctx.surfaceN;
    m.roughness = 0.7;
    m.metallic = 0.0;
    m.ao = 1.0;
    m.height = 0.5;
    m.wetness = 0.0;
    m.water = 0.0;
    m.opacity = 1.0;
    m.emissive = vec3(0.0);
    m.valid = false;
    if (src < 0 || !brushIsValid(src)) return m;
    const int base = brushBaseIndex(src);
    if (base < 0 || base >= int(materials.length())) return m;
    m.valid = true;
    // Texture-array / generated-cache sampling: select only requested
    // channels to avoid unnecessary fetches for single-property layers.
    if (ctx.surfaceMapped) {
        const vec2 uv = ctx.mappedTextureUV * scale;
        if ((props & SURF_PROP_ALBEDO) != 0u || (props & SURF_PROP_NORMAL) != 0u ||
            (props & SURF_PROP_ROUGHNESS) != 0u || (props & SURF_PROP_AO) != 0u) {
            const vec4 alb = computeSurfaceMappedAlbedoAlpha(src, uv);
            if ((props & SURF_PROP_ALBEDO) != 0u) m.albedo = alb.rgb;
            m.opacity = alb.a;
        }
        if ((props & SURF_PROP_NORMAL) != 0u)
            m.normal = computeSurfaceMappedNormal(src, uv, ctx.surfaceN);
        if ((props & SURF_PROP_ROUGHNESS) != 0u)
            m.roughness = clamp(computeSurfaceMappedRoughness(src, uv), 0.02, 1.0);
        if ((props & SURF_PROP_AO) != 0u)
            m.ao = clamp(computeSurfaceMappedAO(src, uv), 0.0, 1.0);
        if ((props & SURF_PROP_HEIGHT) != 0u)
            m.height = clamp(texture(heightArray,
                                     vec3(uv, float(brushLayer(src)))).r, 0.0, 1.0);
    } else {
        const vec2 sx = ctx.uvX * ctx.contributionScale * scale;
        const vec2 sy = ctx.uvY * ctx.contributionScale * scale;
        const vec2 sz = ctx.uvZ * ctx.contributionScale * scale;
        if ((props & SURF_PROP_ALBEDO) != 0u)
            m.albedo = computeTriplanarAlbedoAlphaUVs(ctx.triW, src, sx, sy, sz).rgb;
        if ((props & SURF_PROP_NORMAL) != 0u)
            m.normal = computeTriplanarNormalBlended(ctx.triW, src, ctx.surfaceN, sx, sy, sz);
        if ((props & SURF_PROP_ROUGHNESS) != 0u)
            m.roughness = clamp(computeTriplanarRoughnessDominant(ctx.triW, src, sx, sy, sz), 0.02, 1.0);
        if ((props & SURF_PROP_AO) != 0u)
            m.ao = clamp(computeTriplanarAODominant(ctx.triW, src, sx, sy, sz), 0.0, 1.0);
        if ((props & SURF_PROP_HEIGHT) != 0u) {
            const vec3 w = ctx.triW;
            const bool useX = w.x >= w.y && w.x >= w.z;
            const bool useY = !useX && w.y >= w.z;
            const vec2 uvH = useX ? sx : (useY ? sy : sz);
            m.height = clamp(texture(heightArray,
                                     vec3(uvH, float(brushLayer(src)))).r, 0.0, 1.0);
        }
    }
    seDbgCount(gSeTextureSamples);
    return m;
}

// Build one layer Graph request descriptor for slot r (0 effect, 1 mask,
// 2 source scale 1, 3..10 per-channel source resample). Returns true when a
// live Graph evaluation is required.
bool seBuildLayerGraphRequest(
        int li, int type, int maskType, int effectGraph, int maskGraph,
        int layerMat, SurfaceEffectContext ctx, vec3 coordQ, float coordPixelQ,
        uint layerSeed, int r, out int outGraph, out uint outSeed,
        out bool outUseEntry, out vec3 outQ, out float outPixelQ) {
    outGraph = -1;
    outSeed = layerSeed;
    outUseEntry = seLayerGraphEntry(li);
    outQ = coordQ;
    outPixelQ = coordPixelQ;
    if (r == 0) {
        if (type != SE_TYPE_GRAPH || effectGraph < 0) return false;
        outGraph = effectGraph;
        return true;
    }
    if (r == 1) {
        if (maskType != SE_MASK_GRAPH || maskGraph < 0) return false;
        outGraph = maskGraph;
        return true;
    }
    if (r == 2) {
        if (type == SE_TYPE_GRAPH || layerMat < 0) return false;
        int gi; uint seed; vec3 q; float qp;
        if (!seSourceGraphRequest(layerMat, 1.0, ctx, gi, seed, q, qp))
            return false;
        outGraph = gi; outSeed = seed; outUseEntry = false;
        outQ = q; outPixelQ = qp;
        return true;
    }
    if (r < 11 && type != SE_TYPE_GRAPH) {
        const int ch = r - 3;
        if (!seChannelEnabled(li, ch)) return false;
        if (max(seChannelIntensity(li, ch), 0.0) <= 0.0) return false;
        const int overrideMat = seChannelMaterial(li, ch);
        const float chScale = seChannelScale(li, ch);
        if (overrideMat < 0 && abs(chScale - 1.0) <= 1.0e-3) return false;
        const int sampleMat = overrideMat >= 0 ? overrideMat : layerMat;
        if (sampleMat < 0) return false;
        int gi; uint seed; vec3 q; float qp;
        if (!seSourceGraphRequest(sampleMat, chScale, ctx, gi, seed, q, qp))
            return false;
        outGraph = gi; outSeed = seed; outUseEntry = false;
        outQ = q; outPixelQ = qp;
        return true;
    }
    return false;
}

float seLayerHeightSign(int type) {
    if (type == SE_TYPE_SCRATCHES || type == SE_TYPE_EROSION ||
        type == SE_TYPE_CRACKS || type == SE_TYPE_PORES ||
        type == SE_TYPE_CHIPS || type == SE_TYPE_DIRT ||
        type == SE_TYPE_RUST || type == SE_TYPE_CORROSION)
        return -1.0;
    return 1.0;
}

const float seBuiltinRoughness[20] = float[20](
    0.8, 0.28, 0.86, 0.12, 0.88, 0.88, 0.92, 0.94, 0.92, 0.95,
    0.95, 0.045, 0.82, 0.84, 0.60, 0.50, 0.22, 0.8, 0.8, 0.8);
const float seBuiltinMetallic[20] = float[20](
    0.0, 0.95, 0.0, 0.35, 0.0, 0.06, 0.04, 0.0, 0.0, 0.0,
    0.0, 0.0, 0.0, 0.25, 0.0, 0.65, 0.80, 0.0, 0.0, 0.0);
const float seBuiltinAO[20] = float[20](
    1.0, 0.90, 0.72, 1.0, 0.42, 0.82, 0.76, 0.64, 0.48, 0.80,
    0.85, 0.90, 0.82, 0.78, 0.96, 0.88, 1.0, 1.0, 1.0, 1.0);
const float seBuiltinWetness[20] = float[20](
    0.0, 0.0, 0.0, 0.12, 0.0, 0.0, 0.0, 0.0, 0.0, 0.15,
    0.05, 1.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0);

SurfaceEffectMaterialSample seBuiltinSample(int li, int type, SurfaceEffectContext ctx,
                                             vec3 baseAlbedo) {
    const int t = clamp(type, 0, 19);
    const vec3 tint = surfaceEffectLayers[li].tint.rgb;
    vec3 alb = tint;
    if (t == SE_TYPE_EROSION || t == SE_TYPE_WEATHERING ||
        t == SE_TYPE_GRAIN || t == SE_TYPE_POLISH)
        alb = mix(baseAlbedo, tint, t == SE_TYPE_POLISH ? 0.45 : 0.5);
    return SurfaceEffectMaterialSample(
        alb, ctx.surfaceN, seBuiltinRoughness[t], seBuiltinMetallic[t],
        seBuiltinAO[t], surfaceEffectLayers[li].geometry2.y,
        seBuiltinWetness[t], (t == SE_TYPE_WETFILM) ? 0.65 : 0.0, 1.0,
        (t == SE_TYPE_MINERAL) ? surfaceEffectLayers[li].emissiveColor.rgb : vec3(0.0),
        true);
}

// Apply all visual+channel effects of one material contribution (after the
// base PBR sample was taken, before the hierarchical CornerMix accumulation).
void seApplySurfaceEffects(
        int material, SurfaceEffectContext ctx,
        bool allowNormal, bool applyDominant,
        inout vec3 albedo, inout vec3 normal, inout float roughness,
        inout float metallic, inout float ao, inout float wetness,
        inout float water, inout float reflectionStrength,
        inout vec3 emissive, inout float height) {
    if (!seMaterialStackActive(material)) return;
    const uvec4 stackHeader = seStackHeader(material);
    const uint layerOffset = stackHeader.x;
    const uint layerCount = min(stackHeader.y,
                                uint(surfaceEffectLayers.length()));
    const bool maskOnly = (stackHeader.w & SE_STACK_MASK_ONLY_BIT) != 0u;
    gSeActiveLayerCount = float(layerCount);
    gSeEvaluatedLayerCount = 0.0;
    gSeGraphEvaluations = 0.0;
    gSeMaskEvaluations = 0.0;
    gSeTextureSamples = 0.0;
    gSeComposedHeight = height;
    float bumpHeight = 0.0;

    for (uint lk = 0u; lk < layerCount; ++lk) {
        const int li = int(layerOffset + lk);
        if (li < 0 || li >= int(surfaceEffectLayers.length())) break;
        const int type = int(seLayerType(li));
        const vec4 params = surfaceEffectLayers[li].params;
        const float layerIntensity = max(params.x, 0.0);
        const float blendAmount = clamp(params.w, 0.0, 1.0);
        const SurfaceEffectLayerCoord coord = seLayerCoord(li, ctx, 1.0);
        float featureScale = 0.5;
        float coverage = 1.0;
        if (type != SE_TYPE_GRAPH && type != SE_TYPE_MATERIAL_LAYER &&
            type != SE_TYPE_POLISH && type != SE_TYPE_SMOOTH_SDF) {
            coverage = seLayerPatternCoverage(li, coord.q, ctx.hitPos,
                                              ctx.geomN, coord.pixelQ,
                                              featureScale);
        }
        const int maskType = seLayerMaskType(li);
        const int layerMat = seLayerMaterial(li);
        const int effectGraph = (type == SE_TYPE_GRAPH) ? seLayerGraph(li) : -1;
        const int maskGraph = (maskType == SE_MASK_GRAPH)
            ? seLayerMaskGraph(li) : -1;
        uint layerProps = 0u;
        for (int pc = 0; pc < 8; ++pc) {
            if (seChannelEnabled(li, pc)) {
                if (pc == 0) layerProps |= SURF_PROP_ALBEDO;
                else if (pc == 1) layerProps |= SURF_PROP_NORMAL;
                else if (pc == 2) layerProps |= SURF_PROP_ROUGHNESS;
                else if (pc == 3) layerProps |= SURF_PROP_METALLIC;
                else if (pc == 4) layerProps |= SURF_PROP_AO;
                else if (pc == 5) layerProps |= SURF_PROP_HEIGHT;
                else if (pc == 6) layerProps |= SURF_PROP_EMISSIVE;
                else if (pc == 7) layerProps |= SURF_PROP_WETNESS;
            }
        }
        // Single Graph evaluation point for every request of this layer.
        SeGraphSample gslots[11];
        for (int r = 0; r < 11; ++r) gslots[r] = seEmptyGraphSample();
#ifndef OCTREE_WATER_ONLY_SHADE
        // The water-only module already compiles the compact Graph geometry
        // interpreter for its secondary field march. Keeping the full Graph
        // value interpreter call site here as well makes RADV/Rembrandt ACO
        // segfault on the cold water pipeline compile, so the secondary water
        // shading skips Graph-backed appearance layers/masks/modifiers (they
        // fail safe below) while non-Graph Surface Effects still apply.
        for (int r = 0; r < 11; ++r) {
            int rg; uint rs; bool rue; vec3 rq; float rqp;
            if (!seBuildLayerGraphRequest(
                    li, type, maskType, effectGraph, maskGraph, layerMat,
                    ctx, coord.q, coord.pixelQ,
                    surfaceEffectLayers[li].info.z, r,
                    rg, rs, rue, rq, rqp))
                continue;
            gslots[r] = seEvaluateGraphRequest(rg, rue, rs, rq, rqp);
            seDbgCount(gSeGraphEvaluations);
        }
#endif
        const bool graphEffectValid = (type == SE_TYPE_GRAPH) &&
            seGraphSampleValid(gslots[0]);
        float maskDistance = -1.0;
        if (maskType != SE_MASK_NONE) {
            float maskCoverage = 0.0;
            if (maskType == SE_MASK_GRAPH) {
                const bool maskValid = seGraphSampleValid(gslots[1]);
                maskDistance = gslots[1].sd +
                    (surfaceEffectLayers[li].maskParams.z - 0.5);
                maskCoverage = maskValid ? seCoverageFromDistance(
                    maskDistance, surfaceEffectLayers[li].maskParams.w,
                    coord.pixelQ) : 0.0;
            } else {
                SurfaceEffectMaskSample ms = seMaskEvaluate(
                    maskType, coord.q, ctx.hitPos, ctx.geomN,
                    surfaceEffectLayers[li].maskShape, surfaceEffectLayers[li].maskParams,
                    surfaceEffectLayers[li].direction, surfaceEffectLayers[li].orientation,
                    surfaceEffectLayers[li].maskExtra, surfaceEffectLayers[li].info.z,
                    coord.pixelQ);
                maskDistance = ms.distance;
                maskCoverage = ms.coverage;
                seDbgCount(gSeMaskEvaluations);
            }
            coverage *= maskCoverage;
        }
        coverage = clamp(coverage, 0.0, 1.0);
        if (type == SE_TYPE_MOSS || type == SE_TYPE_LICHEN || type == SE_TYPE_DIRT)
            coverage *= clamp(0.55 + 0.45 * ctx.geomN.y, 0.15, 1.0);
        if (coverage <= 1.0e-5) continue;
        if (seDebugActive()) {
            gSeLastCoverage = coverage;
            gSeLastMaskDistance = maskDistance;
            if (type == SE_TYPE_SCRATCHES) gSeScratchField = coverage;
            if (type == SE_TYPE_EROSION) gSeErosionField = coverage;
            if (type == SE_TYPE_CRACKS) gSeCrackField = coverage;
            if (type == SE_TYPE_POLISH) gSePolishMask = coverage;
        }

        SurfaceEffectMaterialSample source = SurfaceEffectMaterialSample(
            vec3(0.5), ctx.surfaceN, 0.7, 0.0, 1.0, 0.5, 0.0, 0.0, 1.0,
            vec3(0.0), false);
        bool graphSource = false;
        if (type == SE_TYPE_GRAPH) {
            if (!graphEffectValid) continue;
            coverage *= clamp(gslots[0].validity, 0.0, 1.0);
            source = seGraphSampleToSourceMaterial(gslots[0], ctx, SURF_PROP_ALL);
            source.normal = ctx.surfaceN;
            graphSource = true;
        } else if (layerMat >= 0) {
            int gi; uint gs; vec3 gq; float gqp;
            if (gslots[2].validity > 0.5 &&
                seSourceGraphRequest(layerMat, 1.0, ctx, gi, gs, gq, gqp) &&
                seGraphSampleValid(gslots[2])) {
                source = seGraphSampleToSourceMaterial(gslots[2], ctx, layerProps);
                graphSource = true;
            } else {
                source = seSampleSourceMaterial(layerMat, 1.0, ctx, layerProps);
            }
            if (type == SE_TYPE_MATERIAL_LAYER && !source.valid) continue;
        } else if (type == SE_TYPE_MATERIAL_LAYER) {
            continue;
        }
        const bool materialSource = source.valid &&
            (type == SE_TYPE_MATERIAL_LAYER || layerMat >= 0);
        const SurfaceEffectMaterialSample builtin =
            seBuiltinSample(li, type, ctx, albedo);
        if (maskOnly && lk == 0u) {
            albedo = mix(vec3(0.04), vec3(0.95), clamp(coverage, 0.0, 1.0));
            normal = ctx.surfaceN;
            roughness = 1.0; metallic = 0.0; ao = 1.0;
            wetness = 0.0; water = 0.0;
            emissive = vec3(0.0); height = 0.0; reflectionStrength = 0.0;
            gSeEvaluatedLayerCount += 1.0;
            break;
        }

        for (int ch = 0; ch < 8; ++ch) {
            if (!seChannelEnabled(li, ch)) continue;
            const float chIntensity = max(seChannelIntensity(li, ch), 0.0);
            if (chIntensity <= 0.0) continue;
            if (!applyDominant && (ch == 2 || ch == 4)) continue;
            const float amount = clamp(coverage * blendAmount * layerIntensity * chIntensity *
                                       clamp(seChannelCoverage(li, ch), 0.0, 1.0), 0.0, 1.0);
            if (amount <= 1.0e-6) continue;
            const int mode = seChannelBlend(li, ch) == SE_BLEND_NORMAL
                ? seLayerBlendMode(li) : seChannelBlend(li, ch);
            const int overrideMat = seChannelMaterial(li, ch);
            const float chScale = seChannelScale(li, ch);
            SurfaceEffectMaterialSample ref = source;
            bool hasRef = source.valid && (materialSource || graphSource);
            const bool needResample = overrideMat >= 0 ||
                (hasRef && materialSource && abs(chScale - 1.0) > 1e-3 &&
                 type != SE_TYPE_GRAPH);
            if (needResample) {
                const int sampleMat = overrideMat >= 0 ? overrideMat : layerMat;
                if (sampleMat >= 0) {
                    const uint chProp = uint(1u) << uint(ch == 0 ? 0 : ch == 1 ? 1 :
                                         ch == 2 ? 2 : ch == 3 ? 3 :
                                         ch == 4 ? 4 : ch == 5 ? 5 :
                                         ch == 6 ? 6 : 7);
                    int gi; uint gs; vec3 gq; float gqp;
                    if (ch >= 0 && ch < 8 && gslots[3 + ch].validity > 0.5 &&
                        seSourceGraphRequest(sampleMat, chScale, ctx, gi, gs, gq, gqp) &&
                        seGraphSampleValid(gslots[3 + ch])) {
                        ref = seGraphSampleToSourceMaterial(
                            gslots[3 + ch], ctx, chProp);
                        hasRef = ref.valid;
                    } else {
                        ref = seSampleSourceMaterial(sampleMat, chScale, ctx, chProp);
                        hasRef = ref.valid;
                    }
                }
            }
            const float hs = max(surfaceEffectLayers[li].geometry2.y, 0.0);
            if (ch == 0) {
                vec3 detail = hasRef ? ref.albedo : builtin.albedo;
                if (!hasRef && (type == SE_TYPE_RUST || type == SE_TYPE_CORROSION ||
                                type == SE_TYPE_MOSS || type == SE_TYPE_LICHEN))
                    detail *= 0.82 + 0.36 * coverage;
                albedo = seBlendAlbedoValue(albedo, detail, mode, amount);
                if (hasRef) {
                    gSeAdditionalAlbedo = detail;
                    gSeAdditionalWeight = max(gSeAdditionalWeight, amount);
                }
            } else if (ch == 1) {
                if (!allowNormal) continue;
                if (type == SE_TYPE_POLISH) {
                    normal = normalize(mix(normal, ctx.geomN, amount * 0.82));
                } else if (hasRef && !graphSource) {
                    vec3 detailN = ref.normal;
                    if (dot(detailN, detailN) < 1e-8) detailN = ctx.surfaceN;
                    normal = seBlendNormalsRNM(normal, detailN, ctx.geomN, amount);
                } else {
                    bumpHeight += (graphSource ? (ref.height - 0.5) * 2.0 * hs
                                               : seLayerHeightSign(type) * hs) * amount;
                }
            } else if (ch == 2) {
                float detail = hasRef ? ref.roughness : builtin.roughness;
                if (type == SE_TYPE_WETFILM && !hasRef) detail = 0.04;
                roughness = clamp(seBlendScalarValue(roughness, detail, mode, amount), 0.02, 1.0);
            } else if (ch == 3) {
                metallic = clamp(seBlendScalarValue(metallic, hasRef ? ref.metallic : builtin.metallic,
                                                    mode, amount), 0.0, 1.0);
            } else if (ch == 4) {
                ao = clamp(seBlendScalarValue(ao, hasRef ? ref.ao : builtin.ao, mode, amount),
                           0.0, 1.0);
            } else if (ch == 5) {
                float detail = hasRef ? (ref.height - 0.5) * hs : seLayerHeightSign(type) * hs;
                height = clamp(height + detail * amount, -0.5, 0.5);
                if (allowNormal && !seChannelEnabled(li, 1)) bumpHeight += detail * amount;
            } else if (ch == 6) {
                vec3 detailE = hasRef ? surfaceEffectLayers[li].emissiveColor.rgb : builtin.emissive;
                if (mode == SE_BLEND_ADD || mode == SE_BLEND_SCREEN) emissive += detailE * amount;
                else emissive = mix(emissive, detailE, amount);
            } else if (ch == 7) {
                wetness = clamp(seBlendScalarValue(wetness, hasRef ? ref.wetness : builtin.wetness,
                                                   mode, amount), 0.0, 1.0);
                if (hasRef) water = max(water, clamp(ref.water * amount, 0.0, 1.0));
            }
        }
        seDbgCount(gSeEvaluatedLayerCount);
        gSeComposedHeight = height;
    }
    if (allowNormal && abs(bumpHeight) > 1.0e-8) {
        const vec3 dpdx = dFdx(ctx.hitPos);
        const vec3 dpdy = dFdy(ctx.hitPos);
        const float dhdx = dFdx(bumpHeight);
        const float dhdy = dFdy(bumpHeight);
        const vec3 N = normalize(normal);
        const vec3 R1 = cross(dpdy, N);
        const vec3 R2 = cross(N, dpdx);
        const float det = dot(dpdx, R1);
        if (abs(det) > 1.0e-12) {
            const vec3 bumped = abs(det) * N - sign(det) * (dhdx * R1 + dhdy * R2);
            if (dot(bumped, bumped) > 1.0e-12) normal = normalize(bumped);
        }
    }
    if (wetness > 0.0 || water > 0.0) {
        reflectionStrength = max(reflectionStrength, clamp(wetness * 0.72 + water * 0.88, 0.0, 1.0));
        if (wetness > 0.0)
            roughness = mix(roughness, min(roughness, 0.06), clamp(wetness * 0.65, 0.0, 1.0));
    }
}

#endif // OCTREE_STADIUM_COMPACT_SHADE
#endif // SURFACE_EFFECT_SHADING_GLSL
