#ifndef PROCEDURAL_SDF_GRAPH_GLSL
#define PROCEDURAL_SDF_GRAPH_GLSL

// ─────────────────────────────────────────────────────────────────────────────
// Reusable GPU Procedural SDF Graph interpreter.
//
// Evaluates the bounded ordered node graph packed in ProceduralSdfGraphGpu
// (set 0 binding 46, inside ProceduralLabGpuTable.definitionGraphs/entryGraphs).
// All operations are pure, integer-periodic and seamless in tile coordinate q:
//   * domain nodes (Transform / Repeat / Instance / ResetDomain) configure a
//     local cell lattice used by subsequent geometry primitives;
//   * primitive nodes emit signed-distance solids with a material slot;
//   * CSG nodes combine earlier nodes with union/intersection/subtraction and
//     material-aware blending;
//   * noise and displacement nodes add multi-scale periodic detail;
//   * realism nodes (weathering, moss, cracks, puddles, wet film, rust,
//     corrosion, inclusions, sediment, directional wear, edge wear,
//     manufacturing defects, cavity dirt, lava, mineral) modify shading masks
//     and per-node material response;
//   * MaterialTint blends a material slot over the result.
//
// The geometry-only build (OCTREE_PROCEDURAL_GEOMETRY_ONLY) compiles out the
// material/realism branches and returns only the structural signed distance,
// preserving the trace SPIR-V budget while keeping marsh geometry consistent.
// ─────────────────────────────────────────────────────────────────────────────

#include "../../types/ProceduralSdfGraphGpu.glsl"
#include "../../types/ProceduralTextureParamsGpu.glsl"
#include "ProceduralSdf.glsl"

const int PROC_GRAPH_MAX_NODES = 24;
const uint PROC_GRAPH_NO_INPUT = 0xFFFFFFFFu;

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
    const uvec3 seedVec0 = procSdfSeedVector(d.seed);
    const uvec3 seedVec1 = procSdfSeedVector(d.seed + 19.0);
    const float h1 = procSdfHash3Seeded(
        wrapped + vec3(3.1, 7.7, 11.3), seedVec0);
    const float h2 = procSdfHash3Seeded(
        wrapped + vec3(17.3, 5.1, 23.9), seedVec1);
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

float procGraphPrimitive(uint op, vec3 p, vec4 a, vec4 b, float seed) {
    if (op == PROC_GRAPH_OP_SPHERE) {
        return procSdSphere(p, max(a.x, 0.005));
    }
    if (op == PROC_GRAPH_OP_ROUND_BOX || op == PROC_GRAPH_OP_BRICK ||
        op == PROC_GRAPH_OP_PLANK) {
        return procSdRoundBox(p, max(a.xyz, vec3(0.004)), max(a.w, 0.0));
    }
    if (op == PROC_GRAPH_OP_BOX) {
        return procSdBox(p, max(a.xyz, vec3(0.004)));
    }
    if (op == PROC_GRAPH_OP_ELLIPSOID || op == PROC_GRAPH_OP_LEAF) {
        return procSdEllipsoid(p, max(a.xyz, vec3(0.004)));
    }
    if (op == PROC_GRAPH_OP_CAPSULE) {
        const float h = max(a.y, 0.004);
        return procSdCapsule(p, vec3(0.0, -h, 0.0), vec3(0.0, h, 0.0),
                             max(a.x, 0.004));
    }
    if (op == PROC_GRAPH_OP_CYLINDER) {
        return procSdCylinder(p, max(a.y, 0.004), max(a.x, 0.004));
    }
    if (op == PROC_GRAPH_OP_CONE) {
        return procSdTruncatedCone(p, max(a.y, 0.004), max(a.x, 0.004),
                                   max(a.z, 0.001));
    }
    if (op == PROC_GRAPH_OP_TORUS) {
        return procSdTorus(p, vec2(max(a.x, 0.004), max(a.y, 0.003)));
    }
    if (op == PROC_GRAPH_OP_HEX_PRISM) {
        return procSdHexPrism(p, vec2(max(a.x, 0.004), max(a.y, 0.004)));
    }
    if (op == PROC_GRAPH_OP_PEBBLE) {
        return procSdRoundedPebble(p, max(a.xyz, vec3(0.004)),
                                   clamp(a.w, 0.0, 1.0), max(b.x, 0.0), seed);
    }
    if (op == PROC_GRAPH_OP_CRYSTAL) {
        const int sides = clamp(int(a.z + 0.5), 3, 12);
        return procSdCrystal(p, max(a.x, 0.004), max(a.y, 0.004), sides,
                             a.w, seed);
    }
    if (op == PROC_GRAPH_OP_BLADE) {
        return procSdCurvedBlade(p, vec3(0.0, -0.42, 0.0),
                                 vec3(b.x, 0.0, b.y), max(a.y, 0.05),
                                 max(a.x, 0.004), 0.35);
    }
    if (op == PROC_GRAPH_OP_FRACTURED) {
        return procSdFracturedSolid(p, max(a.xyz, vec3(0.004)),
                                    clamp(a.w, 0.0, 1.0), seed + b.x * 10.0);
    }
    return procSdRoundBox(p, vec3(0.35), 0.03);
}

float procGraphTileNoise(uint op, vec3 q, vec3 freq, float octaves,
                         float jitter, float seed) {
    const vec3 period = max(floor(freq + 0.5), vec3(1.0));
    const int oct = clamp(int(octaves + 0.5), 1, 4);
    if (op == PROC_GRAPH_OP_NOISE_WORLEY ||
        op == PROC_GRAPH_OP_NOISE_VORONOI) {
        const ProcVoronoi3 v = procTileVoronoi3(
            q * period, period, clamp(jitter, 0.0, 1.0), seed);
        const float base = (op == PROC_GRAPH_OP_NOISE_WORLEY)
            ? clamp(v.f1, 0.0, 1.0)
            : mix(v.hash, clamp(v.edge * 2.0, 0.0, 1.0), 0.35);
        return clamp(base * 2.0 - 1.0, -1.0, 1.0);
    }
    if (op == PROC_GRAPH_OP_NOISE_DIRECTIONAL) {
        return procTileDirectional3(q, period, vec3(0.55, 0.28, 0.17), seed);
    }
    if (op == PROC_GRAPH_OP_NOISE_WAVE) {
        return proc3WaveStatic(q, period, seed);
    }
    // Perlin / fBm / anisotropic / ridged / turbulence (and the unknown-op
    // fallback, which matches Perlin) share one bounded octave loop with a
    // single Perlin call site. Previously each operator had its own static
    // call into the noise family, duplicating the gradient-noise body per
    // graph evaluator copy and inflating register pressure/spills.
    const bool isFbm = (op == PROC_GRAPH_OP_NOISE_FBM ||
                        op == PROC_GRAPH_OP_NOISE_ANISOTROPIC);
    const bool isRidged = (op == PROC_GRAPH_OP_NOISE_RIDGED);
    const bool isTurbulence = (op == PROC_GRAPH_OP_NOISE_TURBULENCE);
    const bool isPerlin = !(isFbm || isRidged || isTurbulence);
    const int octaveCount = isPerlin ? 1 : oct;
    const float persistence = isFbm ? 0.55 : 0.5;
    const float seedStep = isFbm ? 17.0 : (isRidged ? 19.0 : 23.0);
    const int powerMode = isRidged ? 1 : (isTurbulence ? 2 : 0);
    vec3 coord = q * period;
    vec3 curFreq = period;
    float total = 0.0;
    float norm = 0.0;
    float amp = 1.0;
    for (int oi = 0; oi < 4; ++oi) {
        if (oi >= octaveCount) break;
        const vec3 f = max(floor(curFreq + 0.5), vec3(1.0));
        const float octaveSeed = seed + float(oi) * seedStep;
        const vec3 offset = isFbm
            ? vec3(seed * 3.17 + float(oi) * 11.3,
                   seed * 5.21 - float(oi) * 7.7,
                   seed * 1.93 + float(oi) * 5.1)
            : vec3(0.0);
        const float n = procTilePerlin3(coord + offset, f, octaveSeed);
        float term = n;
        if (powerMode == 1) {
            const float ridge = 1.0 - abs(n);
            term = ridge * ridge;
        } else if (powerMode == 2) {
            term = abs(n);
        }
        total += amp * term;
        norm += amp;
        amp *= persistence;
        curFreq *= 2.0;
        coord *= 2.0;
    }
    float value = clamp(total / max(norm, 1.0e-5), -1.0, 1.0);
    if (powerMode != 0) value = value * 2.0 - 1.0;
    return value;
}

// Distance-filtered graph noise used by the full shading variant. qPixel is
// the pixel footprint in graph q units; qPixel <= 0 keeps the historical full
// detail. Octave-bearing fBm/ridged/turbulence fade per octave, while single
// octave operators fade their amplitude continuously toward the Nyquist band.
float procGraphTileNoiseLod(uint op, vec3 q, vec3 freq, float octaves,
                            float jitter, float seed, float qPixel) {
#ifdef OCTREE_PROCEDURAL_GEOMETRY_ONLY
    return procGraphTileNoise(op, q, freq, octaves, jitter, seed);
#else
    float fallbackWeight = 1.0;
    if (qPixel > 1.0e-7) {
        const vec3 period = max(floor(freq + 0.5), vec3(1.0));
        const int oct = clamp(int(octaves + 0.5), 1, 4);
        const float baseFreq = max(period.x, max(period.y, period.z));
        const float budget = procNoiseOctaveBudget(baseFreq, qPixel);
        const float singleWeight = clamp(budget, 0.0, 1.0);
        if (op == PROC_GRAPH_OP_NOISE_FBM ||
            op == PROC_GRAPH_OP_NOISE_ANISOTROPIC) {
            return procTileFbm3Lod(q * period, period, oct, 0.55, 2.0, seed,
                                   budget);
        }
        if (op == PROC_GRAPH_OP_NOISE_RIDGED) {
            return procTileRidged3Lod(q * period, period, oct, seed, budget) *
                       2.0 - 1.0;
        }
        if (op == PROC_GRAPH_OP_NOISE_TURBULENCE) {
            return procTileTurbulence3Lod(q * period, period, oct, seed,
                                          budget) * 2.0 - 1.0;
        }
        fallbackWeight = singleWeight;
    }
    return procGraphTileNoise(op, q, freq, octaves, jitter, seed) *
           fallbackWeight;
#endif
}

#ifdef OCTREE_PROCEDURAL_GEOMETRY_ONLY
// Trace/march variants only need the structural signed distance.
struct ProcGraphValue {
    float sd;
    float mask;
};
#else
struct ProcGraphValue {
    float sd;
    float mask;
    float height;
    vec3 albedo;
    float roughness;
    float metallic;
    float wetness;
    float ao;
    float water;
    float wet;
    vec4 weights;
};

struct ProcGraphSample {
    float sd;
    float validity;
    vec3 albedo;
    float roughness;
    float metallic;
    float ao;
    float water;
    float wet;
    float height;
    float primaryWeight;
    float secondaryWeight;
    float jointWeight;
    float accentWeight;
};

vec4 procGraphMaterialWeights(uint mat) {
    if (mat == 0u) return vec4(1.0, 0.0, 0.0, 0.0);
    if (mat == 1u) return vec4(0.0, 1.0, 0.0, 0.0);
    if (mat == 2u) return vec4(0.0, 0.0, 1.0, 0.0);
    if (mat == 3u || mat == 5u) return vec4(0.0, 0.0, 0.0, 1.0);
    return vec4(0.0, 0.0, 0.0, 0.0);
}

ProcGraphValue procGraphMaterialValue(bool useEntryGraphs, int graphIndex,
                                      uint mat, float sd) {
    const uint slot = min(mat, 5u);
    vec4 albedo;
    vec4 response;
    if (useEntryGraphs) {
        albedo = proceduralLab.entryGraphs[graphIndex].materials[slot].albedo;
        response = proceduralLab.entryGraphs[graphIndex].materials[slot].response;
    } else {
        albedo = proceduralLab.definitionGraphs[graphIndex].materials[slot].albedo;
        response = proceduralLab.definitionGraphs[graphIndex].materials[slot].response;
    }
    ProcGraphValue v;
    v.sd = sd;
    v.mask = 1.0;
    v.height = 0.5;
    v.albedo = albedo.rgb;
    v.roughness = clamp(albedo.w, 0.02, 1.0);
    v.metallic = clamp(response.x, 0.0, 1.0);
    v.wetness = clamp(response.y, 0.0, 1.0);
    v.ao = clamp(response.w, 0.0, 1.0);
    v.water = 0.0;
    v.wet = v.wetness * 0.55;
    v.weights = procGraphMaterialWeights(slot);
    return v;
}

void procGraphBlendMaterial(inout ProcGraphValue v, bool useEntryGraphs,
                            int graphIndex, uint mat, float t) {
    const float f = clamp(t, 0.0, 1.0);
    if (f <= 1.0e-5) return;
    const uint slot = min(mat, 5u);
    vec4 albedo;
    vec4 response;
    if (useEntryGraphs) {
        albedo = proceduralLab.entryGraphs[graphIndex].materials[slot].albedo;
        response = proceduralLab.entryGraphs[graphIndex].materials[slot].response;
    } else {
        albedo = proceduralLab.definitionGraphs[graphIndex].materials[slot].albedo;
        response = proceduralLab.definitionGraphs[graphIndex].materials[slot].response;
    }
    v.albedo = mix(v.albedo, albedo.rgb, f);
    v.roughness = mix(v.roughness, clamp(albedo.w, 0.02, 1.0), f);
    v.metallic = mix(v.metallic, clamp(response.x, 0.0, 1.0), f);
    v.wetness = mix(v.wetness, clamp(response.y, 0.0, 1.0), f);
    v.ao = mix(v.ao, clamp(response.w, 0.0, 1.0), f);
    v.weights = mix(v.weights, procGraphMaterialWeights(slot), f);
}

ProcGraphValue procGraphBlendValue(ProcGraphValue a, ProcGraphValue b,
                                   float t) {
    const float f = clamp(t, 0.0, 1.0);
    ProcGraphValue r;
    r.sd = mix(a.sd, b.sd, f);
    r.mask = mix(a.mask, b.mask, f);
    r.height = mix(a.height, b.height, f);
    r.albedo = mix(a.albedo, b.albedo, f);
    r.roughness = mix(a.roughness, b.roughness, f);
    r.metallic = mix(a.metallic, b.metallic, f);
    r.wetness = mix(a.wetness, b.wetness, f);
    r.ao = mix(a.ao, b.ao, f);
    r.water = mix(a.water, b.water, f);
    r.wet = mix(a.wet, b.wet, f);
    r.weights = mix(a.weights, b.weights, f);
    return r;
}
#endif

#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
ProcGraphValue procGraphEvaluateValueLod(bool useEntryGraphs, int graphIndex,
                                         uint paramsSeed, vec3 q,
                                         float qPixel) {
    ProcGraphValue zero;
    zero.sd = 1.0;
    zero.mask = 0.0;
    zero.height = 0.5;
    vec4 zeroAlbedo;
    vec4 zeroResponse;
    if (useEntryGraphs) {
        zeroAlbedo = proceduralLab.entryGraphs[graphIndex].materials[0].albedo;
        zeroResponse = proceduralLab.entryGraphs[graphIndex].materials[0].response;
    } else {
        zeroAlbedo = proceduralLab.definitionGraphs[graphIndex].materials[0].albedo;
        zeroResponse = proceduralLab.definitionGraphs[graphIndex].materials[0].response;
    }
    zero.albedo = zeroAlbedo.rgb;
    zero.roughness = zeroAlbedo.w;
    zero.metallic = zeroResponse.x;
    zero.wetness = zeroResponse.y;
    zero.ao = zeroResponse.w;
    zero.water = 0.0;
    zero.wet = 0.0;
    zero.weights = vec4(1.0, 0.0, 0.0, 0.0);

    ProcGraphValue vals[PROC_GRAPH_MAX_NODES];
    for (int i = 0; i < PROC_GRAPH_MAX_NODES; ++i) vals[i] = zero;
    ProcGraphDomain dom = procGraphResetDomain();

    uint graphCount;
    uint graphOut;
    if (useEntryGraphs) {
        graphCount = proceduralLab.entryGraphs[graphIndex].header.x;
        graphOut = proceduralLab.entryGraphs[graphIndex].header.w;
    } else {
        graphCount = proceduralLab.definitionGraphs[graphIndex].header.x;
        graphOut = proceduralLab.definitionGraphs[graphIndex].header.w;
    }
    const uint count = min(graphCount, uint(PROC_GRAPH_MAX_NODES));
    for (int i = 0; i < PROC_GRAPH_MAX_NODES; ++i) {
        if (uint(i) >= count) break;
        ProceduralSdfGraphNodeGpu node;
        if (useEntryGraphs)
            node = proceduralLab.entryGraphs[graphIndex].nodes[i];
        else
            node = proceduralLab.definitionGraphs[graphIndex].nodes[i];
        if ((node.code.y & 1u) == 0u) continue;
        const uint op = node.code.x;
        const uint inA = min(node.code.z, uint(PROC_GRAPH_MAX_NODES - 1));
        const uint inB = min(node.code.w, uint(PROC_GRAPH_MAX_NODES - 1));
        const uint mat = min(node.meta.x, 5u);
        const float nodeSeed = float(node.meta.z % 9973u) * 0.137 +
                               float(node.paramsB.w) * 13.0 +
                               float(paramsSeed % 9973u) * 0.731;

        if (op == PROC_GRAPH_OP_RESET_DOMAIN) {
            dom = procGraphResetDomain();
            vals[i] = zero;
            continue;
        }
        if (op == PROC_GRAPH_OP_TRANSFORM) {
            dom.offset += node.paramsA.xyz;
            dom.rotation += node.paramsB.xyz;
            dom.scale = clamp(node.paramsA.w, 0.05, 8.0);
            dom.warp = clamp(node.paramsB.w, 0.0, 4.0);
            dom.seed = nodeSeed;
            vals[i] = zero;
            continue;
        }
        if (op == PROC_GRAPH_OP_REPEAT || op == PROC_GRAPH_OP_INSTANCE) {
            dom.repeat = clamp(floor(node.paramsA.xyz + 0.5), vec3(1.0), vec3(32.0));
            dom.jitter = clamp(node.paramsA.w, 0.0, 1.0);
            dom.mode = clamp(node.paramsB.y, 0.0, 3.0);
            dom.phase = node.paramsB.z;
            dom.seed = nodeSeed + node.paramsB.x * 7.0;
            vals[i] = zero;
            continue;
        }

        // Primitive geometry nodes.
        if (op >= PROC_GRAPH_OP_SPHERE && op <= PROC_GRAPH_OP_FRACTURED) {
            float cellHash = 0.0;
            const vec3 local = procGraphLocalPoint(dom, q, cellHash);
            const float maxRepeat = max(dom.repeat.x,
                                        max(dom.repeat.y, dom.repeat.z));
            const float s = max(abs(dom.scale), 0.05) / max(maxRepeat, 1.0);
            const float sd = procGraphPrimitive(op, local, node.paramsA,
                                                node.paramsB, cellHash + nodeSeed) * s;
#ifdef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            vals[i].sd = sd;
            vals[i].mask = 1.0;
#else
            vals[i] = procGraphMaterialValue(useEntryGraphs, graphIndex, mat, sd);
#endif
            continue;
        }

        // Periodic noise samples requested by the remaining node kinds are
        // scheduled into one bounded loop so the inliner sees a single static
        // call site instead of one copy per operator branch. Arguments and
        // arithmetic match the original per-branch calls exactly.
        float graphNoise[3];
        int graphNoiseCount = 0;
        uint graphNoiseOp[3];
        vec3 graphNoiseFreq[3];
        float graphNoiseOct[3];
        float graphNoiseJitter[3];
        float graphNoiseSeed[3];
        if (op >= PROC_GRAPH_OP_NOISE_PERLIN && op <= PROC_GRAPH_OP_NOISE_WAVE) {
            graphNoiseCount = 1;
            graphNoiseOp[0] = op;
            graphNoiseFreq[0] = node.paramsA.xyz;
            graphNoiseOct[0] = node.paramsB.x;
            graphNoiseJitter[0] = node.paramsB.y;
            graphNoiseSeed[0] = nodeSeed;
        } else if (op == PROC_GRAPH_OP_DISPLACE ||
                   op == PROC_GRAPH_OP_TERRACE ||
                   op == PROC_GRAPH_OP_EROSION) {
            const float freq = max(node.paramsA.y, 1.0);
            graphNoiseCount = 1;
            graphNoiseOp[0] = PROC_GRAPH_OP_NOISE_FBM;
            graphNoiseFreq[0] = vec3(max(1.0, floor(freq + 0.5)),
                                     max(1.0, floor(freq * 1.6 + 0.5)),
                                     max(1.0, floor(freq * 0.7 + 0.5)));
            graphNoiseOct[0] = 2.0;
            graphNoiseJitter[0] = 0.55;
            graphNoiseSeed[0] = nodeSeed +
                (op == PROC_GRAPH_OP_EROSION ? 11.0 : 0.0);
        }
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        else if (op >= PROC_GRAPH_OP_REALISM_WEATHERING &&
                 op <= PROC_GRAPH_OP_REALISM_MINERAL) {
            const float freq = max(node.paramsA.y, 1.0);
            const vec3 f3 = vec3(max(1.0, floor(freq + 0.5)),
                                 max(1.0, floor(freq * 1.35 + 0.5)),
                                 max(1.0, floor(freq * 0.75 + 0.5)));
            graphNoiseCount = (op == PROC_GRAPH_OP_REALISM_DIRECTIONAL_WEAR) ? 3 : 2;
            graphNoiseOp[0] = PROC_GRAPH_OP_NOISE_FBM;
            graphNoiseFreq[0] = f3;
            graphNoiseOct[0] = 2.0;
            graphNoiseJitter[0] = 0.55;
            graphNoiseSeed[0] = nodeSeed;
            graphNoiseOp[1] = PROC_GRAPH_OP_NOISE_PERLIN;
            graphNoiseFreq[1] = f3 * 2.0;
            graphNoiseOct[1] = 1.0;
            graphNoiseJitter[1] = 0.55;
            graphNoiseSeed[1] = nodeSeed + 7.0;
            if (graphNoiseCount == 3) {
                graphNoiseOp[2] = PROC_GRAPH_OP_NOISE_DIRECTIONAL;
                graphNoiseFreq[2] = f3;
                graphNoiseOct[2] = 1.0;
                graphNoiseJitter[2] = 0.55;
                graphNoiseSeed[2] = nodeSeed;
            }
        } else if (op == PROC_GRAPH_OP_MATERIAL_TINT) {
            graphNoiseCount = 1;
            graphNoiseOp[0] = PROC_GRAPH_OP_NOISE_FBM;
            graphNoiseFreq[0] = vec3(max(1.0, floor(node.paramsA.y + 0.5)));
            graphNoiseOct[0] = 2.0;
            graphNoiseJitter[0] = 0.55;
            graphNoiseSeed[0] = nodeSeed;
        }
#endif
        for (int ni = 0; ni < 3; ++ni) {
            if (ni >= graphNoiseCount) break;
            graphNoise[ni] = procGraphTileNoiseLod(
                graphNoiseOp[ni], q, graphNoiseFreq[ni], graphNoiseOct[ni],
                graphNoiseJitter[ni], graphNoiseSeed[ni], qPixel);
        }

        // Periodic 3D noise nodes (optional input displacement/field).
        if (op >= PROC_GRAPH_OP_NOISE_PERLIN && op <= PROC_GRAPH_OP_NOISE_WAVE) {
            const float n = graphNoise[0];
            ProcGraphValue base = (node.code.z != PROC_GRAPH_NO_INPUT && inA < uint(i))
                                      ? vals[inA]
                                      : zero;
#ifdef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            base.sd += node.paramsA.w * n;
            vals[i] = base;
#else
            if (node.code.z == PROC_GRAPH_NO_INPUT || inA >= uint(i))
                base = procGraphMaterialValue(useEntryGraphs, graphIndex, mat, node.paramsA.w * n);
            else
                base.sd += node.paramsA.w * n;
            base.height = clamp(base.height + n * min(node.paramsA.w * 4.0, 0.35),
                                0.0, 1.0);
            vals[i] = base;
#endif
            continue;
        }

        // Material-aware CSG operators.
        if (op >= PROC_GRAPH_OP_CSG_UNION &&
            op <= PROC_GRAPH_OP_CSG_MATERIAL_UNION) {
            ProcGraphValue a = (inA < uint(i)) ? vals[inA] : zero;
            ProcGraphValue b = (inB < uint(i)) ? vals[inB] : zero;
            const float k = max(node.paramsA.x, 1.0e-4);
#ifdef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            if (op == PROC_GRAPH_OP_CSG_UNION)
                a.sd = min(a.sd, b.sd);
            else if (op == PROC_GRAPH_OP_CSG_SMOOTH_UNION ||
                     op == PROC_GRAPH_OP_CSG_MATERIAL_UNION)
                a.sd = procOpSmoothUnion(a.sd, b.sd, k);
            else if (op == PROC_GRAPH_OP_CSG_INTERSECTION)
                a.sd = max(a.sd, b.sd);
            else if (op == PROC_GRAPH_OP_CSG_SMOOTH_INTERSECTION)
                a.sd = procOpSmoothIntersection(a.sd, b.sd, k);
            else if (op == PROC_GRAPH_OP_CSG_SUBTRACTION)
                a.sd = max(a.sd, -b.sd);
            else
                a.sd = procOpSmoothSubtraction(a.sd, b.sd, k);
            a.mask = max(a.mask, b.mask);
            vals[i] = a;
#else
            if (op == PROC_GRAPH_OP_CSG_UNION) {
                const float t = (b.sd < a.sd) ? 1.0 : 0.0;
                ProcGraphValue r = procGraphBlendValue(a, b, t);
                r.sd = min(a.sd, b.sd);
                r.mask = max(a.mask, b.mask);
                vals[i] = r;
            } else if (op == PROC_GRAPH_OP_CSG_SMOOTH_UNION ||
                       op == PROC_GRAPH_OP_CSG_MATERIAL_UNION) {
                const float t = smoothstep(-k, k, a.sd - b.sd);
                ProcGraphValue r = procGraphBlendValue(a, b, t);
                r.sd = procOpSmoothUnion(a.sd, b.sd, k);
                r.mask = max(a.mask, b.mask);
                vals[i] = r;
            } else if (op == PROC_GRAPH_OP_CSG_INTERSECTION ||
                       op == PROC_GRAPH_OP_CSG_SMOOTH_INTERSECTION) {
                const float t = smoothstep(-k, k, b.sd - a.sd);
                ProcGraphValue r = procGraphBlendValue(a, b, t);
                r.sd = (op == PROC_GRAPH_OP_CSG_INTERSECTION)
                           ? max(a.sd, b.sd)
                           : procOpSmoothIntersection(a.sd, b.sd, k);
                r.mask = min(a.mask, b.mask);
                vals[i] = r;
            } else {
                const float t = smoothstep(-k, k, -b.sd - a.sd);
                ProcGraphValue r = procGraphBlendValue(a, b, t);
                r.sd = (op == PROC_GRAPH_OP_CSG_SUBTRACTION)
                           ? max(a.sd, -b.sd)
                           : procOpSmoothSubtraction(a.sd, b.sd, k);
                r.mask = a.mask;
                vals[i] = r;
            }
#endif
            continue;
        }

        // Structural displacement operators.
        if (op >= PROC_GRAPH_OP_DISPLACE && op <= PROC_GRAPH_OP_EROSION) {
            ProcGraphValue v = (inA < uint(i)) ? vals[inA] : zero;
            const float strength = node.paramsA.x;
            const float freq = max(node.paramsA.y, 1.0);
            const float width = max(node.paramsA.z, 0.001);
            const vec3 f3 = vec3(max(1.0, floor(freq + 0.5)),
                                 max(1.0, floor(freq * 1.6 + 0.5)),
                                 max(1.0, floor(freq * 0.7 + 0.5)));
            float delta = 0.0;
            if (op == PROC_GRAPH_OP_DISPLACE) {
                delta = graphNoise[0] * strength * 0.05;
            } else if (op == PROC_GRAPH_OP_STRATA) {
                const float band = proc3WaveStatic(
                    q, vec3(1.0, max(1.0, floor(freq + 0.5)), 1.0), nodeSeed);
                delta = band * strength * 0.065;
            } else if (op == PROC_GRAPH_OP_TERRACE) {
                const float n = 0.5 + 0.5 * graphNoise[0];
                const float terr = floor(n * 4.0) / 4.0 + 0.125;
                delta = (terr - n) * strength * 0.10;
            } else {
                const ProcVoronoi3 vo = procTileVoronoi3(
                    q * f3, f3, 0.55, nodeSeed);
                const float crack = 1.0 - smoothstep(0.0, max(width, 0.02),
                                                     vo.edge);
                if (op == PROC_GRAPH_OP_FRACTURE) {
                    delta = crack * strength * 0.075;
                } else {
                    delta = (0.5 - 0.5 * graphNoise[0]) * strength * 0.05;
                }
            }
            v.sd += delta;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            v.height = clamp(v.height + delta * 4.0, 0.0, 1.0);
#endif
            vals[i] = v;
            continue;
        }

#ifdef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        if (op == PROC_GRAPH_OP_MATERIAL_TINT) {
            vals[i] = (inA < uint(i)) ? vals[inA] : zero;
            continue;
        }
        // Realism operators do not affect the structural trace field.
        if (op >= PROC_GRAPH_OP_REALISM_WEATHERING) {
            vals[i] = (inA < uint(i)) ? vals[inA] : zero;
            continue;
        }
#else
        // Realism / material tint operators (shading-only).
        if (op >= PROC_GRAPH_OP_REALISM_WEATHERING &&
            op <= PROC_GRAPH_OP_REALISM_MINERAL) {
            ProcGraphValue v = (inA < uint(i)) ? vals[inA] : zero;
            const float strength = clamp(node.paramsA.x, 0.0, 2.0);
            const float freq = max(node.paramsA.y, 1.0);
            const float width = max(node.paramsA.z, 0.001);
            const vec3 f3 = vec3(max(1.0, floor(freq + 0.5)),
                                 max(1.0, floor(freq * 1.35 + 0.5)),
                                 max(1.0, floor(freq * 0.75 + 0.5)));
            const float fbm = 0.5 + 0.5 * graphNoise[0];
            const float grain = 0.5 + 0.5 * graphNoise[1];
            if (op == PROC_GRAPH_OP_REALISM_WEATHERING) {
                const float m = strength * fbm;
                procGraphBlendMaterial(v, useEntryGraphs, graphIndex, mat, m * 0.55);
                v.albedo *= 1.0 - 0.16 * m;
                v.roughness = clamp(v.roughness + 0.12 * m, 0.02, 1.0);
                v.height = clamp(v.height + fbm * 0.08, 0.0, 1.0);
            } else if (op == PROC_GRAPH_OP_REALISM_MOSS) {
                const float recess = clamp(1.0 - max(v.sd, 0.0) * 5.0, 0.0, 1.0);
                const float m = smoothstep(0.38, 0.78, fbm + recess * 0.18 +
                                                       node.paramsB.z * 0.12) * strength;
                procGraphBlendMaterial(v, useEntryGraphs, graphIndex, mat, m * 0.85);
                v.roughness = clamp(v.roughness + 0.16 * m, 0.02, 1.0);
            } else if (op == PROC_GRAPH_OP_REALISM_CRACKS) {
                const ProcVoronoi3 vo = procTileVoronoi3(
                    q * f3, f3, 0.55, nodeSeed);
                const float line = 1.0 - smoothstep(0.0, max(width, 0.02),
                                                    vo.edge);
                const float m = line * strength;
                procGraphBlendMaterial(v, useEntryGraphs, graphIndex, mat, m);
                v.albedo *= 1.0 - 0.34 * m;
                v.roughness = clamp(v.roughness + 0.10 * m, 0.02, 1.0);
                v.height = clamp(v.height - 0.10 * m, 0.0, 1.0);
            } else if (op == PROC_GRAPH_OP_REALISM_PUDDLES) {
                const float basin = smoothstep(0.0, max(width, 0.05), v.sd);
                const float m = smoothstep(0.20, 0.62,
                                           fbm * 0.72 + basin * 0.48) * strength;
                procGraphBlendMaterial(v, useEntryGraphs, graphIndex, mat, m);
                v.albedo = mix(v.albedo, vec3(0.020, 0.032, 0.038), m * 0.55);
                v.roughness = mix(v.roughness, 0.035, clamp(m * 0.95, 0.0, 1.0));
                v.metallic *= 1.0 - 0.8 * m;
                v.ao = mix(v.ao, 1.0, m);
                v.water = max(v.water, clamp(m, 0.0, 1.0));
                v.wet = max(v.wet, clamp(m * 0.6, 0.0, 1.0));
            } else if (op == PROC_GRAPH_OP_REALISM_WET_FILM) {
                const float m = smoothstep(0.20, 0.78, fbm) * strength;
                procGraphBlendMaterial(v, useEntryGraphs, graphIndex, mat, m * 0.55);
                v.albedo *= 1.0 - 0.18 * m;
                v.roughness = mix(v.roughness, 0.09, clamp(m * 0.9, 0.0, 1.0));
                v.ao = mix(v.ao, 1.0, m * 0.35);
                v.wet = max(v.wet, clamp(m, 0.0, 1.0));
                v.water = max(v.water, clamp(m * 0.55, 0.0, 1.0));
            } else if (op == PROC_GRAPH_OP_REALISM_RUST ||
                       op == PROC_GRAPH_OP_REALISM_CORROSION) {
                const float mask = smoothstep(0.30, 0.75, fbm) * strength;
                procGraphBlendMaterial(v, useEntryGraphs, graphIndex, mat, mask * 0.92);
                v.albedo = mix(v.albedo, v.albedo * vec3(1.10, 0.72, 0.42),
                               mask * 0.45);
                v.roughness = clamp(v.roughness + 0.20 * mask, 0.02, 1.0);
                v.metallic *= 1.0 - 0.65 * mask;
                v.height = clamp(v.height - grain * 0.08 * mask, 0.0, 1.0);
            } else if (op == PROC_GRAPH_OP_REALISM_INCLUSIONS) {
                const ProcVoronoi3 vo = procTileVoronoi3(
                    q * f3, f3, min(0.85, node.paramsB.x + 0.25), nodeSeed);
                const float m = smoothstep(0.72, 0.92, vo.hash) * strength;
                procGraphBlendMaterial(v, useEntryGraphs, graphIndex, mat, m * 0.9);
                v.roughness = mix(v.roughness, 0.52, m * 0.5);
                v.height = clamp(v.height + m * 0.06, 0.0, 1.0);
            } else if (op == PROC_GRAPH_OP_REALISM_SEDIMENT) {
                const float low = clamp(0.5 + 0.5 * v.sd * 2.5, 0.0, 1.0);
                const float m = smoothstep(0.45, 0.84, fbm * 0.7 + low * 0.4) *
                                strength;
                procGraphBlendMaterial(v, useEntryGraphs, graphIndex, mat, m * 0.75);
                v.roughness = clamp(v.roughness + 0.10 * m, 0.02, 1.0);
            } else if (op == PROC_GRAPH_OP_REALISM_DIRECTIONAL_WEAR) {
                const float dirN = graphNoise[2];
                const float m = (0.5 + 0.5 * dirN) * strength;
                procGraphBlendMaterial(v, useEntryGraphs, graphIndex, mat, m * 0.55);
                v.albedo *= 0.90 + 0.18 * m;
                v.roughness = clamp(v.roughness - 0.10 * m, 0.02, 1.0);
            } else if (op == PROC_GRAPH_OP_REALISM_EDGE_WEAR) {
                const float m = smoothstep(0.48, 0.82, grain) * strength;
                procGraphBlendMaterial(v, useEntryGraphs, graphIndex, mat, m * 0.75);
                v.albedo = mix(v.albedo, clamp(v.albedo * 1.28 + 0.04, 0.0, 1.0),
                               m * 0.55);
                v.roughness = clamp(v.roughness - 0.08 * m, 0.02, 1.0);
            } else if (op == PROC_GRAPH_OP_REALISM_MANUFACTURING) {
                const ProcVoronoi3 vo = procTileVoronoi3(
                    q * f3, f3, 0.3, nodeSeed);
                const float pit = 1.0 - smoothstep(0.0, max(width, 0.01),
                                                   vo.edge);
                const float m = (pit * 0.55 + grain * 0.45) * strength;
                procGraphBlendMaterial(v, useEntryGraphs, graphIndex, mat, m * 0.65);
                v.roughness = clamp(v.roughness + 0.12 * m, 0.02, 1.0);
                v.height = clamp(v.height - 0.06 * m, 0.0, 1.0);
            } else if (op == PROC_GRAPH_OP_REALISM_CAVITY_DIRT) {
                const float cavity = clamp(0.55 - v.sd * 1.6, 0.0, 1.0);
                const float m = smoothstep(0.30, 0.82, fbm * 0.65 +
                                                       cavity * 0.55) * strength;
                procGraphBlendMaterial(v, useEntryGraphs, graphIndex, mat, m * 0.8);
                v.albedo *= 1.0 - 0.20 * m;
                v.roughness = clamp(v.roughness + 0.08 * m, 0.02, 1.0);
            } else if (op == PROC_GRAPH_OP_REALISM_LAVA) {
                const ProcVoronoi3 vo = procTileVoronoi3(
                    q * f3, f3, 0.55, nodeSeed);
                const float line = 1.0 - smoothstep(0.0, max(width, 0.03),
                                                    vo.edge);
                const float m = line * strength;
                procGraphBlendMaterial(v, useEntryGraphs, graphIndex, mat, m);
                v.albedo = mix(v.albedo, vec3(1.0, 0.28, 0.025), m * 0.85);
                v.roughness = mix(v.roughness, 0.28, m * 0.7);
                v.metallic = mix(v.metallic, 0.0, m);
                v.height = clamp(v.height - 0.05 * m, 0.0, 1.0);
            } else if (op == PROC_GRAPH_OP_REALISM_MINERAL) {
                const ProcVoronoi3 vo = procTileVoronoi3(
                    q * f3, f3, 0.5, nodeSeed);
                const float spark = smoothstep(0.68, 0.92, vo.hash) * strength;
                procGraphBlendMaterial(v, useEntryGraphs, graphIndex, mat, spark * 0.78);
                v.roughness = mix(v.roughness, 0.16, spark * 0.5);
                v.metallic = mix(v.metallic, 0.25, spark * 0.3);
                v.height = clamp(v.height + spark * 0.03, 0.0, 1.0);
            }
            vals[i] = v;
            continue;
        }
        if (op == PROC_GRAPH_OP_MATERIAL_TINT) {
            ProcGraphValue v = (inA < uint(i)) ? vals[inA] : zero;
            const vec3 tf = vec3(max(1.0, floor(node.paramsA.y + 0.5)));
            const float tn = 0.5 + 0.5 * graphNoise[0];
            const float m = clamp(node.paramsA.x, 0.0, 1.0) *
                            (0.65 + 0.35 * tn);
            procGraphBlendMaterial(v, useEntryGraphs, graphIndex, mat, m);
            vals[i] = v;
            continue;
        }
#endif
        vals[i] = (inA < uint(i)) ? vals[inA] : zero;
    }

    uint outIndex = graphOut;
    if (outIndex >= count) outIndex = count > 0u ? count - 1u : 0u;
    return vals[outIndex];
}

ProcGraphValue procGraphEvaluateValue(bool useEntryGraphs, int graphIndex,
                                      uint paramsSeed, vec3 q) {
    return procGraphEvaluateValueLod(useEntryGraphs, graphIndex, paramsSeed,
                                     q, 0.0);
}
#endif

uvec4 procGraphNodeCode(bool eg, int gi, uint i) {
    if (eg) return proceduralLab.entryGraphs[gi].nodes[i].code;
    return proceduralLab.definitionGraphs[gi].nodes[i].code;
}
vec4 procGraphNodeParamsA(bool eg, int gi, uint i) {
    if (eg) return proceduralLab.entryGraphs[gi].nodes[i].paramsA;
    return proceduralLab.definitionGraphs[gi].nodes[i].paramsA;
}
vec4 procGraphNodeParamsB(bool eg, int gi, uint i) {
    if (eg) return proceduralLab.entryGraphs[gi].nodes[i].paramsB;
    return proceduralLab.definitionGraphs[gi].nodes[i].paramsB;
}
uint procGraphNodeMetaZ(bool eg, int gi, uint i) {
    if (eg) return proceduralLab.entryGraphs[gi].nodes[i].meta.z;
    return proceduralLab.definitionGraphs[gi].nodes[i].meta.z;
}

// Geometry-only graph field shared by trace/march variants and shading
// geometry queries: same structural SD result as the full interpreter's .sd,
// without material/realism payloads. Node records are read field-by-field so
// pass-through realism nodes never copy the 64-byte node struct.
float procGraphEvaluateGeometrySdf(bool useEntryGraphs, int graphIndex,
                                   uint paramsSeed, vec3 q) {
    float vals[PROC_GRAPH_MAX_NODES];
    ProcGraphDomain dom = procGraphResetDomain();

    uint graphCount;
    uint graphOut;
    if (useEntryGraphs) {
        graphCount = proceduralLab.entryGraphs[graphIndex].header.x;
        graphOut = proceduralLab.entryGraphs[graphIndex].header.w;
    } else {
        graphCount = proceduralLab.definitionGraphs[graphIndex].header.x;
        graphOut = proceduralLab.definitionGraphs[graphIndex].header.w;
    }
    const uint count = min(graphCount, uint(PROC_GRAPH_MAX_NODES));
    if (count == 0u) return 1.0;
    const float seedBase = float(paramsSeed % 9973u) * 0.731;
    // Consecutive primitive nodes share the same domain, so their identical
    // local-point/hash evaluation (which includes the warp sines) is cached
    // until a domain node updates it.
    bool haveLocal = false;
    vec3 cachedLocal = vec3(0.0);
    float cachedCellHash = 0.0;
    for (int i = 0; i < PROC_GRAPH_MAX_NODES; ++i) {
        if (uint(i) >= count) break;
        const uvec4 code = procGraphNodeCode(useEntryGraphs, graphIndex, uint(i));
        if ((code.y & 1u) == 0u) {
            vals[i] = 1.0;
            continue;
        }
        const uint op = code.x;
        const uint inA = min(code.z, uint(PROC_GRAPH_MAX_NODES - 1));
        const uint inB = min(code.w, uint(PROC_GRAPH_MAX_NODES - 1));

        if (op == PROC_GRAPH_OP_RESET_DOMAIN) {
            dom = procGraphResetDomain();
            haveLocal = false;
            vals[i] = 1.0;
            continue;
        }
        if (op == PROC_GRAPH_OP_TRANSFORM) {
            const vec4 pa = procGraphNodeParamsA(useEntryGraphs, graphIndex, uint(i));
            const vec4 pb = procGraphNodeParamsB(useEntryGraphs, graphIndex, uint(i));
            const float nodeSeed = float(procGraphNodeMetaZ(useEntryGraphs, graphIndex, uint(i)) % 9973u) * 0.137 +
                                   float(pb.w) * 13.0 + seedBase;
            dom.offset += pa.xyz;
            dom.rotation += pb.xyz;
            dom.scale = clamp(pa.w, 0.05, 8.0);
            dom.warp = clamp(pb.w, 0.0, 4.0);
            dom.seed = nodeSeed;
            haveLocal = false;
            vals[i] = 1.0;
            continue;
        }
        if (op == PROC_GRAPH_OP_REPEAT || op == PROC_GRAPH_OP_INSTANCE) {
            const vec4 pa = procGraphNodeParamsA(useEntryGraphs, graphIndex, uint(i));
            const vec4 pb = procGraphNodeParamsB(useEntryGraphs, graphIndex, uint(i));
            const float nodeSeed = float(procGraphNodeMetaZ(useEntryGraphs, graphIndex, uint(i)) % 9973u) * 0.137 +
                                   float(pb.w) * 13.0 + seedBase;
            dom.repeat = clamp(floor(pa.xyz + 0.5), vec3(1.0), vec3(32.0));
            dom.jitter = clamp(pa.w, 0.0, 1.0);
            dom.mode = clamp(pb.y, 0.0, 3.0);
            dom.phase = pb.z;
            dom.seed = nodeSeed + pb.x * 7.0;
            haveLocal = false;
            vals[i] = 1.0;
            continue;
        }
        if (op >= PROC_GRAPH_OP_SPHERE && op <= PROC_GRAPH_OP_FRACTURED) {
            if (!haveLocal) {
                cachedLocal = procGraphLocalPoint(dom, q, cachedCellHash);
                haveLocal = true;
            }
            const vec4 pa = procGraphNodeParamsA(useEntryGraphs, graphIndex, uint(i));
            const vec4 pb = procGraphNodeParamsB(useEntryGraphs, graphIndex, uint(i));
            const float nodeSeed = float(procGraphNodeMetaZ(useEntryGraphs, graphIndex, uint(i)) % 9973u) * 0.137 +
                                   float(pb.w) * 13.0 + seedBase;
            const float maxRepeat = max(dom.repeat.x,
                                        max(dom.repeat.y, dom.repeat.z));
            const float s = max(abs(dom.scale), 0.05) / max(maxRepeat, 1.0);
            vals[i] = procGraphPrimitive(op, cachedLocal, pa, pb,
                                         cachedCellHash + nodeSeed) * s;
            continue;
        }
        // Noise/displacement nodes share one noise call site. RADV's NIR
        // inliner duplicates the callee per call site, so keeping a single
        // procGraphTileNoise() call in this evaluator avoids multiplying the
        // complete noise body per node branch.
        bool needsNoise = false;
        uint noiseOp = 0u;
        vec3 noiseFreq = vec3(0.0);
        float noiseOct = 0.0;
        float noiseJitter = 0.0;
        float noiseSeed = 0.0;
        float nodeAmplitude = 0.0;
        float nodeStrength = 0.0;
        float nodeFreq = 1.0;
        float nodeWidth = 0.0;
        float nodeSeedValue = 0.0;
        if (op >= PROC_GRAPH_OP_NOISE_PERLIN && op <= PROC_GRAPH_OP_NOISE_WAVE) {
            const vec4 pa = procGraphNodeParamsA(useEntryGraphs, graphIndex, uint(i));
            const vec4 pb = procGraphNodeParamsB(useEntryGraphs, graphIndex, uint(i));
            const float nodeSeed = float(procGraphNodeMetaZ(useEntryGraphs, graphIndex, uint(i)) % 9973u) * 0.137 +
                                   float(pb.w) * 13.0 + seedBase;
            needsNoise = true;
            noiseOp = op;
            noiseFreq = pa.xyz;
            noiseOct = pb.x;
            noiseJitter = pb.y;
            noiseSeed = nodeSeed;
            nodeAmplitude = pa.w;
        } else if (op >= PROC_GRAPH_OP_DISPLACE && op <= PROC_GRAPH_OP_EROSION) {
            const vec4 pa = procGraphNodeParamsA(useEntryGraphs, graphIndex, uint(i));
            const vec4 pb = procGraphNodeParamsB(useEntryGraphs, graphIndex, uint(i));
            const float nodeSeed = float(procGraphNodeMetaZ(useEntryGraphs, graphIndex, uint(i)) % 9973u) * 0.137 +
                                   float(pb.w) * 13.0 + seedBase;
            nodeStrength = pa.x;
            nodeFreq = max(pa.y, 1.0);
            nodeWidth = pa.z;
            nodeSeedValue = nodeSeed;
            if (op == PROC_GRAPH_OP_DISPLACE ||
                op == PROC_GRAPH_OP_TERRACE ||
                op == PROC_GRAPH_OP_EROSION) {
                needsNoise = true;
                noiseOp = PROC_GRAPH_OP_NOISE_FBM;
                noiseFreq = vec3(max(1.0, floor(nodeFreq + 0.5)),
                                 max(1.0, floor(nodeFreq * 1.6 + 0.5)),
                                 max(1.0, floor(nodeFreq * 0.7 + 0.5)));
                noiseOct = 2.0;
                noiseJitter = 0.55;
                noiseSeed = nodeSeed + (op == PROC_GRAPH_OP_EROSION ? 11.0 : 0.0);
            }
        }
        float graphNoise = 0.0;
        if (needsNoise) {
            graphNoise = procGraphTileNoise(noiseOp, q, noiseFreq, noiseOct,
                                            noiseJitter, noiseSeed);
        }
        if (op >= PROC_GRAPH_OP_NOISE_PERLIN && op <= PROC_GRAPH_OP_NOISE_WAVE) {
            const float base = (code.z != PROC_GRAPH_NO_INPUT && inA < uint(i))
                                   ? vals[inA] : 1.0;
            vals[i] = base + nodeAmplitude * graphNoise;
            continue;
        }
        if (op >= PROC_GRAPH_OP_CSG_UNION &&
            op <= PROC_GRAPH_OP_CSG_MATERIAL_UNION) {
            float a = (inA < uint(i)) ? vals[inA] : 1.0;
            const float b = (inB < uint(i)) ? vals[inB] : 1.0;
            const float k = max(procGraphNodeParamsA(useEntryGraphs, graphIndex, uint(i)).x, 1.0e-4);
            if (op == PROC_GRAPH_OP_CSG_UNION)
                a = min(a, b);
            else if (op == PROC_GRAPH_OP_CSG_SMOOTH_UNION ||
                     op == PROC_GRAPH_OP_CSG_MATERIAL_UNION)
                a = procOpSmoothUnion(a, b, k);
            else if (op == PROC_GRAPH_OP_CSG_INTERSECTION)
                a = max(a, b);
            else if (op == PROC_GRAPH_OP_CSG_SMOOTH_INTERSECTION)
                a = procOpSmoothIntersection(a, b, k);
            else if (op == PROC_GRAPH_OP_CSG_SUBTRACTION)
                a = max(a, -b);
            else
                a = procOpSmoothSubtraction(a, b, k);
            vals[i] = a;
            continue;
        }
        if (op >= PROC_GRAPH_OP_DISPLACE && op <= PROC_GRAPH_OP_EROSION) {
            float delta = 0.0;
            if (op == PROC_GRAPH_OP_DISPLACE) {
                delta = graphNoise * nodeStrength * 0.05;
            } else if (op == PROC_GRAPH_OP_STRATA) {
                const float band = proc3WaveStatic(
                    q, vec3(1.0, max(1.0, floor(nodeFreq + 0.5)), 1.0),
                    nodeSeedValue);
                delta = band * nodeStrength * 0.065;
            } else if (op == PROC_GRAPH_OP_TERRACE) {
                const float n = 0.5 + 0.5 * graphNoise;
                const float terr = floor(n * 4.0) / 4.0 + 0.125;
                delta = (terr - n) * nodeStrength * 0.10;
            } else if (op == PROC_GRAPH_OP_FRACTURE) {
                const vec3 f3 = vec3(max(1.0, floor(nodeFreq + 0.5)),
                                     max(1.0, floor(nodeFreq * 1.6 + 0.5)),
                                     max(1.0, floor(nodeFreq * 0.7 + 0.5)));
                const ProcVoronoi3 vo = procTileVoronoi3(
                    q * f3, f3, 0.55, nodeSeedValue);
                const float crack = 1.0 - smoothstep(
                    0.0, max(max(nodeWidth, 0.001), 0.02), vo.edge);
                delta = crack * nodeStrength * 0.075;
            } else {
                delta = (0.5 - 0.5 * graphNoise) * nodeStrength * 0.05;
            }
            vals[i] = ((inA < uint(i)) ? vals[inA] : 1.0) + delta;
            continue;
        }
        // Realism operators and MaterialTint do not change the structural SD;
        // invalid or unsupported ops pass their input through unchanged.
        vals[i] = (inA < uint(i)) ? vals[inA] : 1.0;
    }
    uint outIndex = graphOut;
    if (outIndex >= count) outIndex = count > 0u ? count - 1u : 0u;
    return vals[outIndex];
}

float procGraphEvaluateSdf(bool useEntryGraphs, int graphIndex,
                           uint paramsSeed, vec3 q) {
    if (useEntryGraphs) {
        if (proceduralLab.entryGraphs[graphIndex].header.x == 0u) return 1.0;
    } else {
        if (proceduralLab.definitionGraphs[graphIndex].header.x == 0u) return 1.0;
    }
    return procGraphEvaluateGeometrySdf(useEntryGraphs, graphIndex, paramsSeed,
                                        q);
}

#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
ProcGraphSample procGraphEvaluateStudioLod(bool useEntryGraphs, int graphIndex,
                                           uint paramsSeed, vec3 q,
                                           float qPixel) {
    ProcGraphSample s;
    uint graphCount;
    uint graphOut;
    if (useEntryGraphs) {
        graphCount = proceduralLab.entryGraphs[graphIndex].header.x;
        graphOut = proceduralLab.entryGraphs[graphIndex].header.w;
    } else {
        graphCount = proceduralLab.definitionGraphs[graphIndex].header.x;
        graphOut = proceduralLab.definitionGraphs[graphIndex].header.w;
    }
    if (graphCount == 0u || graphOut == PROC_GRAPH_NO_INPUT) {
        s.sd = 1.0;
        s.validity = 0.0;
        s.albedo = vec3(0.5);
        s.roughness = 0.75;
        s.metallic = 0.0;
        s.ao = 1.0;
        s.water = 0.0;
        s.wet = 0.0;
        s.height = 0.5;
        s.primaryWeight = 1.0;
        s.secondaryWeight = 0.0;
        s.jointWeight = 0.0;
        s.accentWeight = 0.0;
        return s;
    }
    const ProcGraphValue v = procGraphEvaluateValueLod(
        useEntryGraphs, graphIndex, paramsSeed, q, qPixel);
    s.sd = v.sd;
    s.validity = 1.0;
    s.albedo = clamp(v.albedo, 0.0, 1.0);
    s.roughness = clamp(v.roughness, 0.02, 1.0);
    s.metallic = clamp(v.metallic, 0.0, 1.0);
    s.ao = clamp(v.ao, 0.0, 1.0);
    s.water = clamp(v.water, 0.0, 1.0);
    s.wet = clamp(v.wet, 0.0, 1.0);
    s.height = clamp(v.height, 0.0, 1.0);
    s.primaryWeight = v.weights.x;
    s.secondaryWeight = v.weights.y;
    s.jointWeight = v.weights.z;
    s.accentWeight = v.weights.w;
    return s;
}

ProcGraphSample procGraphEvaluateStudio(bool useEntryGraphs, int graphIndex,
                                        uint paramsSeed, vec3 q) {
    return procGraphEvaluateStudioLod(useEntryGraphs, graphIndex, paramsSeed,
                                      q, 0.0);
}
#endif

#endif // PROCEDURAL_SDF_GRAPH_GLSL
