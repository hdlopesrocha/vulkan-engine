#ifndef SURFACE_RUNTIME_GLSL
#define SURFACE_RUNTIME_GLSL
#ifdef OCTREE_STADIUM_COMPACT_SHADE
// Compact RADV live-stadium shading variant: minimal surface-runtime types
// needed by RaymarchField's canonical geometry result, without the Graph
// interpreter or Surface Effects helpers.
const uint SURF_PROP_ALBEDO = 1u << 0u;
const uint SURF_PROP_NORMAL = 1u << 1u;
const uint SURF_PROP_ROUGHNESS = 1u << 2u;
const uint SURF_PROP_METALLIC = 1u << 3u;
const uint SURF_PROP_AO = 1u << 4u;
const uint SURF_PROP_HEIGHT = 1u << 5u;
const uint SURF_PROP_EMISSIVE = 1u << 6u;
const uint SURF_PROP_WETNESS = 1u << 7u;
const uint SURF_PROP_ALL = 0xFFu;
const uint SURF_GEO_BASE = 1u << 0u;
const uint SURF_GEO_DISPLACEMENT = 1u << 1u;
const uint SURF_GEO_PATTERN_CSG = 1u << 2u;
const uint SURF_GEO_PROCEDURAL = 1u << 3u;
const uint SURF_GEO_GRAPH = 1u << 4u;
const uint SURF_GEO_EFFECTS = 1u << 5u;
const uint SURF_GEO_SNOW = 1u << 6u;
const int SURF_FIELD_EXACT_TRILINEAR = 0;
const int SURF_FIELD_DISTANCE_ESTIMATOR = 1;
const int SURF_FIELD_INVALID = 2;
const uint SURF_EVAL_GEOMETRY = 1u << 0u;
const uint SURF_EVAL_MAPPING = 1u << 1u;
const uint SURF_EVAL_MATERIAL = 1u << 2u;
const uint SURF_EVAL_SHADOW = 1u << 3u;
const uint SURF_EVAL_GEOMETRY_ONLY = 1u << 4u;
struct SurfaceGeometryResult {
    float field; float base; float maxDisp; float lip; float clearance;
    float baseError; bool csgField; bool early; int fieldClass; bool valid;
};
#else

// Unified procedural surface runtime primitives shared by geometry-only
// tracing, primary/secondary marching, compact GI/continuation and shading.
//
// The runtime deliberately keeps geometry, mapping and material evaluation
// as separate concerns:
//   * SurfaceMappingContext builds a stable coordinate/frame available to
//     geometry evaluation even when material shading is disabled.
//   * SurfaceGeometryPolicy/Result will be consumed by the canonical field
//     wrappers in RaymarchField.glsl.
//   * SurfaceMaterialRequest masks let material sources compute only the
//     properties a layer actually consumes.
// Requires SceneBindings.glsl (ubo, proceduralLab, brush helpers) before use.

#include "../surfaceeffects/SurfaceEffectCommon.glsl"
#include "../procedural/ProceduralSdfGraph.glsl"

// Material property request bits (selective material evaluation).
const uint SURF_PROP_ALBEDO    = 1u << 0u;
const uint SURF_PROP_NORMAL    = 1u << 1u;
const uint SURF_PROP_ROUGHNESS = 1u << 2u;
const uint SURF_PROP_METALLIC  = 1u << 3u;
const uint SURF_PROP_AO        = 1u << 4u;
const uint SURF_PROP_HEIGHT    = 1u << 5u;
const uint SURF_PROP_EMISSIVE  = 1u << 6u;
const uint SURF_PROP_WETNESS   = 1u << 7u;
const uint SURF_PROP_ALL       = 0xFFu;

// Geometry evaluation flags/result class.
const uint SURF_GEO_BASE        = 1u << 0u;
const uint SURF_GEO_DISPLACEMENT = 1u << 1u;
const uint SURF_GEO_PATTERN_CSG = 1u << 2u;
const uint SURF_GEO_PROCEDURAL  = 1u << 3u;
const uint SURF_GEO_GRAPH       = 1u << 4u;
const uint SURF_GEO_EFFECTS     = 1u << 5u;
const uint SURF_GEO_SNOW        = 1u << 6u;

const int SURF_FIELD_EXACT_TRILINEAR = 0;
const int SURF_FIELD_DISTANCE_ESTIMATOR = 1;
const int SURF_FIELD_INVALID = 2;

// Operation-level policy bits for the three interoperable runtimes.
const uint SURF_EVAL_GEOMETRY = 1u << 0u;
const uint SURF_EVAL_MAPPING = 1u << 1u;
const uint SURF_EVAL_MATERIAL = 1u << 2u;
const uint SURF_EVAL_SHADOW = 1u << 3u;
const uint SURF_EVAL_GEOMETRY_ONLY = 1u << 4u;

struct SurfaceGeometryResult {
    float field;
    float base;
    float maxDisp;
    float lip;
    float clearance;
    float baseError;
    bool csgField;
    bool early;
    int fieldClass;
    bool valid;
};

struct SurfaceMappingContext {
    vec3 coord;        // unscaled surface/pattern coordinate (world/local/projected units)
    vec3 worldPos;
    vec3 localPos;     // object/local position when an object frame is authored
    vec3 normal;
    vec3 tangent;
    vec3 bitangent;
    vec3 triW;         // continuous normal-projection weights (triplanar)
    float pixelWorld;
    int space;         // SE_SPACE_*
    bool mapped;       // true when a cached/chart surface coordinate was used
    bool fieldSafe;    // true when no chart/SDF solver was required
    bool valid;
};

// Deterministic tangent basis from a normal, with a pole fallback identical to
// the surface-effect shading frame builder. No vertex tangent buffer is used.
void surfBuildFrame(vec3 n, out vec3 T, out vec3 B) {
    vec3 nn = n;
    float nl = length(nn);
    if (!(nl > 1.0e-8) || isnan(nl) || isinf(nl)) nn = vec3(0.0, 1.0, 0.0);
    else nn /= nl;
    vec3 up = abs(nn.y) < 0.9 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
    T = cross(up, nn);
    float tl = length(T);
    if (!(tl > 1.0e-8)) {
        T = cross(vec3(0.0, 0.0, 1.0), nn);
        tl = length(T);
    }
    T = tl > 1.0e-8 ? T / tl : vec3(1.0, 0.0, 0.0);
    B = cross(nn, T);
    float bl = length(B);
    B = bl > 1.0e-8 ? B / bl : vec3(0.0, 0.0, 1.0);
}

// Continuous triplanar weights from the geometric normal. These are smooth in
// world space and do not depend on screen derivatives or a tangent buffer.
vec3 surfTriplanarWeights(vec3 n) {
    vec3 a = abs(n);
    vec3 w = a * a * a;
    float s = w.x + w.y + w.z;
    if (!(s > 1.0e-8) || isnan(s) || isinf(s)) return vec3(0.0, 1.0, 0.0);
    return w / s;
}

vec3 surfTriplanarCoord(vec3 p, vec3 n) {
    vec3 w = surfTriplanarWeights(n);
    // Dominant-axis projection for a smooth 2D-like surface pattern: preserve
    // the two tangential world axes and collapse the normal axis to zero.
    vec3 q = p;
    if (w.x >= w.y && w.x >= w.z) q.x = 0.0;
    else if (w.y >= w.z) q.y = 0.0;
    else q.z = 0.0;
    return q;
}

// Object/local coordinate using the authored Lab object transform header when
// object mapping is enabled; otherwise the local frame is the identity/world.
vec3 surfObjectCoord(vec3 p) {
    if (proceduralLab.mapping.x > 0.5) {
        vec4 q = proceduralLab.objectInvRotation;
        vec3 v = p + 2.0 * cross(q.xyz, cross(q.xyz, p) + q.w * p);
        return v * proceduralLab.mapping.y;
    }
    return p;
}

// Shared surface context for downstream geometry/material/mapping evaluation.
// Compact fields stay hot-loop friendly; provenance/debug fields are filled
// only when the caller requests diagnostics.
struct SurfaceEvaluationContext {
    vec3 worldPos;
    vec3 localPos;
    vec3 geomNormal;
    SurfaceMappingContext mapping;
    int material;
    int brush;
    float pixelWorld;
    uint policyFlags;
    float fieldValue;
    float lipBound;
    uint graphRevision;
    bool valid;
};

// Build a field-safe mapping context. `mode` selects the coordinate space;
// field-safe paths never depend on screen derivatives or SDF chart buffers.
SurfaceMappingContext surfBuildMappingContext(
        vec3 worldPos, vec3 geomN, int space, float pixelWorld) {
    SurfaceMappingContext m;
    m.worldPos = worldPos;
    m.localPos = surfObjectCoord(worldPos);
    vec3 n = geomN;
    float nl = length(n);
    if (!(nl > 1.0e-8) || isnan(nl) || isinf(nl)) n = vec3(0.0, 1.0, 0.0);
    else n /= nl;
    m.normal = n;
    m.triW = surfTriplanarWeights(n);
    surfBuildFrame(n, m.tangent, m.bitangent);
    m.pixelWorld = max(pixelWorld, 0.0);
    m.space = space;
    m.mapped = false;
    m.fieldSafe = true;
    m.valid = true;
    if (space == SE_SPACE_WORLD) {
        m.coord = worldPos;
    } else if (space == SE_SPACE_OBJECT) {
        m.coord = m.localPos;
    } else if (space == SE_SPACE_TRIPLANAR) {
        m.coord = surfTriplanarCoord(worldPos, n);
    } else if (space == SE_SPACE_SURFACE) {
        // Field-safe surface projection: the normal-projected coordinate is
        // available in every ray path (including geometry-only traces). A
        // cached chart result may override it in shading when available.
        m.coord = surfTriplanarCoord(worldPos, n);
    } else {
        m.coord = worldPos;
        m.space = SE_SPACE_WORLD;
    }
    return m;
}

SurfaceEvaluationContext surfBuildEvaluationContext(
        vec3 worldPos, vec3 geomN, int material, int brush, float pixelWorld,
        int space, uint policyFlags) {
    SurfaceEvaluationContext ctx;
    ctx.worldPos = worldPos;
    ctx.localPos = surfObjectCoord(worldPos);
    ctx.geomNormal = geomN;
    float nl = length(geomN);
    if (!(nl > 1.0e-8) || isnan(nl) || isinf(nl)) ctx.geomNormal = vec3(0.0, 1.0, 0.0);
    else ctx.geomNormal = geomN / nl;
    ctx.mapping = surfBuildMappingContext(worldPos, ctx.geomNormal, space, pixelWorld);
    ctx.material = material;
    ctx.brush = brush;
    ctx.pixelWorld = max(pixelWorld, 0.0);
    ctx.policyFlags = policyFlags;
    ctx.fieldValue = 0.0;
    ctx.lipBound = 1.0;
    ctx.graphRevision = proceduralLab.header.x;
    ctx.valid = true;
    return ctx;
}

// Convert the context coordinate into the per-layer pattern coordinate q and
// pixel footprint using the layer's spatial/frequency parameters.
vec3 surfLayerPatternCoord(int li, SurfaceMappingContext m,
                           float extraScale, out float pixelQ) {
    vec4 spatial = surfaceEffectLayers[li].spatial;
    float scaleMin = max(min(spatial.x, min(spatial.y, spatial.z)), 0.001);
    float freq = max(spatial.w, 0.01) * max(extraScale, 0.01);
    vec3 coord = m.coord;
    // Cached/chart surface coordinates are 2D (u,v) and map onto the layer's
    // x/y pattern axes, matching the existing appearance convention.
    if (m.mapped) coord = vec3(coord.xy, 0.0);
    pixelQ = m.pixelWorld * freq / scaleMin;
    return coord / max(spatial.xyz, vec3(0.001)) * freq;
}

// Query whether a graph program is present at an index. Geometry-only modules
// use this before calling procGraphEvaluateGeometrySdf so an empty graph is
// treated as an absent mask rather than a constant SDF.
bool surfGraphPresent(bool useEntryGraphs, int graphIndex) {
    if (graphIndex < 0) return false;
    if (useEntryGraphs) {
        if (graphIndex >= 8) return false;
        return proceduralLab.entryGraphs[graphIndex].header.x > 0u;
    }
    if (graphIndex >= 113) return false;
    return proceduralLab.definitionGraphs[graphIndex].header.x > 0u;
}

#endif // OCTREE_STADIUM_COMPACT_SHADE
#endif // SURFACE_RUNTIME_GLSL
