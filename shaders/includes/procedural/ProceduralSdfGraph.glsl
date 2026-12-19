#ifndef PROCEDURAL_SDF_GRAPH_GLSL
#define PROCEDURAL_SDF_GRAPH_GLSL

// ─────────────────────────────────────────────────────────────────────────────
// Reusable GPU Procedural SDF Graph interpreter.
//
// Evaluates the bounded ordered node graph packed in ProceduralSdfGraphGpu
// (set 0 binding 46, inside ProceduralLabGpuTable.definitionGraphs/entryGraphs).
// Common graph primitives, noise, values and domain helpers live in graph/;
// each realism effect and structural displacement effect lives in its own file
// under effects/. All operations are pure, integer-periodic and seamless in q.
//
// The geometry-only build (OCTREE_PROCEDURAL_GEOMETRY_ONLY) compiles out the
// material/realism branches and returns only the structural signed distance,
// preserving the trace SPIR-V budget while keeping marsh geometry consistent.
// ─────────────────────────────────────────────────────────────────────────────

#include "graph/ProcGraphCommon.glsl"
#include "graph/ProcGraphPrimitives.glsl"
#include "graph/ProcGraphNoise.glsl"
#include "graph/ProcGraphValue.glsl"
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
#include "graph/ProcGraphMaterialTint.glsl"
#endif
#include "effects/ProcGraphDisplacement.glsl"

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
        float graphNoise[3] = float[3](0.0, 0.0, 0.0);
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

        // Structural displacement operators (each effect lives in effects/).
        if (op >= PROC_GRAPH_OP_DISPLACE && op <= PROC_GRAPH_OP_EROSION) {
            ProcGraphValue v = (inA < uint(i)) ? vals[inA] : zero;
            const float strength = node.paramsA.x;
            const float freq = max(node.paramsA.y, 1.0);
            const float width = max(node.paramsA.z, 0.001);
            const float delta = procGraphDisplacementDelta(
                op, q, graphNoise[0], strength, freq, width, nodeSeed);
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
        // Realism effect operators (shading-only; each effect in its own file).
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
#include "effects/ProcGraphEffectWeathering.glsl"
            } else if (op == PROC_GRAPH_OP_REALISM_MOSS) {
#include "effects/ProcGraphEffectMoss.glsl"
            } else if (op == PROC_GRAPH_OP_REALISM_CRACKS) {
#include "effects/ProcGraphEffectCracks.glsl"
            } else if (op == PROC_GRAPH_OP_REALISM_PUDDLES) {
#include "effects/ProcGraphEffectPuddles.glsl"
            } else if (op == PROC_GRAPH_OP_REALISM_WET_FILM) {
#include "effects/ProcGraphEffectWetFilm.glsl"
            } else if (op == PROC_GRAPH_OP_REALISM_RUST) {
#include "effects/ProcGraphEffectRust.glsl"
            } else if (op == PROC_GRAPH_OP_REALISM_CORROSION) {
#include "effects/ProcGraphEffectCorrosion.glsl"
            } else if (op == PROC_GRAPH_OP_REALISM_INCLUSIONS) {
#include "effects/ProcGraphEffectInclusions.glsl"
            } else if (op == PROC_GRAPH_OP_REALISM_SEDIMENT) {
#include "effects/ProcGraphEffectSediment.glsl"
            } else if (op == PROC_GRAPH_OP_REALISM_DIRECTIONAL_WEAR) {
#include "effects/ProcGraphEffectDirectionalWear.glsl"
            } else if (op == PROC_GRAPH_OP_REALISM_EDGE_WEAR) {
#include "effects/ProcGraphEffectEdgeWear.glsl"
            } else if (op == PROC_GRAPH_OP_REALISM_MANUFACTURING) {
#include "effects/ProcGraphEffectManufacturingDefects.glsl"
            } else if (op == PROC_GRAPH_OP_REALISM_CAVITY_DIRT) {
#include "effects/ProcGraphEffectCavityDirt.glsl"
            } else if (op == PROC_GRAPH_OP_REALISM_LAVA) {
#include "effects/ProcGraphEffectLava.glsl"
            } else {
#include "effects/ProcGraphEffectMineral.glsl"
            }
            vals[i] = v;
            continue;
        }
        if (op == PROC_GRAPH_OP_MATERIAL_TINT) {
            ProcGraphValue v = (inA < uint(i)) ? vals[inA] : zero;
            procGraphApplyMaterialTint(v, useEntryGraphs, graphIndex, mat,
                                       node.paramsA.x, node.paramsA.y,
                                       graphNoise[0]);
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
            const float delta = procGraphDisplacementDelta(
                op, q, graphNoise, nodeStrength, nodeFreq, nodeWidth,
                nodeSeedValue);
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
