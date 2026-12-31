#ifndef PROC_GRAPH_COMMON_GLSL
#define PROC_GRAPH_COMMON_GLSL

// Shared graph op ids, domain transform state and periodic cell mapping.
#include "../../../types/ProceduralSdfGraphGpu.glsl"
#include "../../../types/ProceduralTextureParamsGpu.glsl"
#include "../ProceduralSdf.glsl"

const int PROC_GRAPH_MAX_NODES = 24;
const uint PROC_GRAPH_NO_INPUT = 0xFFFFFFFFu;
// Fixed table sizes in ProceduralLabGpuTable (shaders/types/ProceduralLabGpu.glsl).
// Graph-less material bases (for example the dedicated stadium slots 199..252)
// must never index definitionGraphs[]; every graph lookup goes through this
// bounds check so the live procedural shader cannot read past the 113-entry
// definition table or the 8-entry live table.
const int PROC_GRAPH_DEFINITION_COUNT = 113;
const int PROC_GRAPH_ENTRY_COUNT = 8;
bool procGraphIndexValid(bool useEntryGraphs, int graphIndex) {
    return graphIndex >= 0 &&
           graphIndex < (useEntryGraphs ? PROC_GRAPH_ENTRY_COUNT
                                        : PROC_GRAPH_DEFINITION_COUNT);
}

// Mirrors src/geometry/procedural/ProceduralSdfNodeOp.hpp.
const uint PROC_GRAPH_OP_TRANSFORM = 0u;
const uint PROC_GRAPH_OP_REPEAT = 1u;
const uint PROC_GRAPH_OP_INSTANCE = 2u;
const uint PROC_GRAPH_OP_RESET_DOMAIN = 3u;
const uint PROC_GRAPH_OP_SPHERE = 4u;
const uint PROC_GRAPH_OP_ROUND_BOX = 5u;
const uint PROC_GRAPH_OP_BOX = 6u;
const uint PROC_GRAPH_OP_ELLIPSOID = 7u;
const uint PROC_GRAPH_OP_CAPSULE = 8u;
const uint PROC_GRAPH_OP_CYLINDER = 9u;
const uint PROC_GRAPH_OP_CONE = 10u;
const uint PROC_GRAPH_OP_TORUS = 11u;
const uint PROC_GRAPH_OP_HEX_PRISM = 12u;
const uint PROC_GRAPH_OP_PEBBLE = 13u;
const uint PROC_GRAPH_OP_CRYSTAL = 14u;
const uint PROC_GRAPH_OP_BRICK = 15u;
const uint PROC_GRAPH_OP_PLANK = 16u;
const uint PROC_GRAPH_OP_BLADE = 17u;
const uint PROC_GRAPH_OP_LEAF = 18u;
const uint PROC_GRAPH_OP_FRACTURED = 19u;
const uint PROC_GRAPH_OP_NOISE_PERLIN = 20u;
const uint PROC_GRAPH_OP_NOISE_FBM = 21u;
const uint PROC_GRAPH_OP_NOISE_RIDGED = 22u;
const uint PROC_GRAPH_OP_NOISE_TURBULENCE = 23u;
const uint PROC_GRAPH_OP_NOISE_WORLEY = 24u;
const uint PROC_GRAPH_OP_NOISE_VORONOI = 25u;
const uint PROC_GRAPH_OP_NOISE_DIRECTIONAL = 26u;
const uint PROC_GRAPH_OP_NOISE_ANISOTROPIC = 27u;
const uint PROC_GRAPH_OP_NOISE_WAVE = 28u;
const uint PROC_GRAPH_OP_CSG_UNION = 29u;
const uint PROC_GRAPH_OP_CSG_SMOOTH_UNION = 30u;
const uint PROC_GRAPH_OP_CSG_INTERSECTION = 31u;
const uint PROC_GRAPH_OP_CSG_SMOOTH_INTERSECTION = 32u;
const uint PROC_GRAPH_OP_CSG_SUBTRACTION = 33u;
const uint PROC_GRAPH_OP_CSG_SMOOTH_SUBTRACTION = 34u;
const uint PROC_GRAPH_OP_CSG_MATERIAL_UNION = 35u;
const uint PROC_GRAPH_OP_DISPLACE = 36u;
const uint PROC_GRAPH_OP_STRATA = 37u;
const uint PROC_GRAPH_OP_TERRACE = 38u;
const uint PROC_GRAPH_OP_FRACTURE = 39u;
const uint PROC_GRAPH_OP_EROSION = 40u;
const uint PROC_GRAPH_OP_REALISM_WEATHERING = 41u;
const uint PROC_GRAPH_OP_REALISM_MOSS = 42u;
const uint PROC_GRAPH_OP_REALISM_CRACKS = 43u;
const uint PROC_GRAPH_OP_REALISM_PUDDLES = 44u;
const uint PROC_GRAPH_OP_REALISM_WET_FILM = 45u;
const uint PROC_GRAPH_OP_REALISM_RUST = 46u;
const uint PROC_GRAPH_OP_REALISM_CORROSION = 47u;
const uint PROC_GRAPH_OP_REALISM_INCLUSIONS = 48u;
const uint PROC_GRAPH_OP_REALISM_SEDIMENT = 49u;
const uint PROC_GRAPH_OP_REALISM_DIRECTIONAL_WEAR = 50u;
const uint PROC_GRAPH_OP_REALISM_EDGE_WEAR = 51u;
const uint PROC_GRAPH_OP_REALISM_MANUFACTURING = 52u;
const uint PROC_GRAPH_OP_REALISM_CAVITY_DIRT = 53u;
const uint PROC_GRAPH_OP_REALISM_LAVA = 54u;
const uint PROC_GRAPH_OP_REALISM_MINERAL = 55u;
const uint PROC_GRAPH_OP_MATERIAL_TINT = 56u;

struct ProcGraphDomain {
    vec3 offset;
    vec3 rotation;
    vec3 repeat;
    float scale;
    float warp;
    float jitter;
    float mode;
    float phase;
    float seed;
};

ProcGraphDomain procGraphResetDomain() {
    ProcGraphDomain d;
    d.offset = vec3(0.0);
    d.rotation = vec3(0.0);
    d.repeat = vec3(1.0);
    d.scale = 1.0;
    d.warp = 0.0;
    d.jitter = 0.0;
    d.mode = 0.0;
    d.phase = 0.0;
    d.seed = 0.0;
    return d;
}

vec3 procGraphRotateEuler(vec3 p, vec3 r) {
    if (abs(r.x) > 1.0e-5) {
        const float c = cos(r.x), s = sin(r.x);
        p.yz = vec2(c * p.y - s * p.z, s * p.y + c * p.z);
    }
    if (abs(r.y) > 1.0e-5) {
        const float c = cos(r.y), s = sin(r.y);
        p.xz = vec2(c * p.x + s * p.z, -s * p.x + c * p.z);
    }
    if (abs(r.z) > 1.0e-5) {
        const float c = cos(r.z), s = sin(r.z);
        p.xy = vec2(c * p.x - s * p.y, s * p.x + c * p.y);
    }
    return p;
}

vec3 procGraphLocalPoint(const ProcGraphDomain d, vec3 q, out float cellHash) {
    vec3 qq = q + d.offset;
    if (d.warp > 1.0e-4) {
        const float TAU = 6.28318530718;
        const float s0 = mod(d.seed * 1.31, TAU);
        const float s1 = mod(d.seed * 1.73 + 1.7, TAU);
        qq += d.warp * 0.045 *
              vec3(sin(mod((qq.y + qq.z) * TAU + s0, TAU)),
                   sin(mod((qq.z + qq.x) * TAU + s1, TAU)),
                   sin(mod((qq.x + qq.y) * TAU + s0 + 1.1, TAU)));
    }
    const vec3 repeat = max(floor(d.repeat + 0.5), vec3(1.0));
    vec3 cells = qq * repeat;
    if (d.mode > 0.5) {
        // Staggered/brick rows (mode 1) and approximate hex rows (mode 2).
        const float row = floor(cells.y + d.phase);
        const float stagger = mod(row, 2.0) * 0.5;
        cells.x += stagger;
        if (d.mode > 1.5 && d.mode < 2.5) cells.z += stagger * 0.5;
    }
    const vec3 cell = floor(cells);
    vec3 f = cells - cell;
    const vec3 wrapped = mod(cell, repeat);
    // One seed-vector + hash call site for the two cell hashes.
    float h1 = 0.0;
    float h2 = 0.0;
    for (int hi = 0; hi < 2; ++hi) {
        const uvec3 sv = procSdfSeedVector(hi == 0 ? d.seed : d.seed + 19.0);
        const vec3 off = hi == 0 ? vec3(3.1, 7.7, 11.3)
                                 : vec3(17.3, 5.1, 23.9);
        const float hv = procSdfHash3Seeded(wrapped + off, sv);
        if (hi == 0) h1 = hv;
        else h2 = hv;
    }
    cellHash = h1;
    f -= 0.5;
    const vec3 jitter = (vec3(h1, h2, fract(h1 * 13.7 + h2 * 7.1)) - 0.5) *
                        (d.jitter * 0.16);
    f -= jitter;
    if (d.mode > 2.5) {
        // Radial fold around Y inside the repeated cell; still periodic because
        // the fold acts on the cell-local coordinate.
        const float count = max(repeat.x, 1.0);
        const float ang = atan(f.z, f.x);
        const float sector = floor((ang / 6.2831853 + 0.5) * count);
        const float sa = (sector / count) * 6.2831853;
        const float cs = cos(sa), sn = sin(sa);
        const vec2 folded = vec2(f.x * cs + f.z * sn, -f.x * sn + f.z * cs);
        f = vec3(folded.x, f.y, folded.y);
    }
    f = procGraphRotateEuler(f, d.rotation);
    f /= max(abs(d.scale), 0.05);
    return f;
}


#endif // PROC_GRAPH_COMMON_GLSL
