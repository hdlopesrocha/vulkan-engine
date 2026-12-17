#ifndef PROCEDURAL_TEXTURE_LAB_GLSL
#define PROCEDURAL_TEXTURE_LAB_GLSL

// Procedural Texture Lab composition evaluator. One reserved lab brush routes
// here instead of a single base profile. The host packs up to eight active
// independent 288-byte profiles, their normalized coverage weights and the
// global distribution/background/mapping header into the scene lab table at
// set 0 binding 46.
//
// Geometry evaluates the shared spatial thin-plate weights and sums every
// active entry's true 3D SDF relief field (procMaterial3DShiftWorld) in its own
// mapping space and scale, with a composed Lipschitz bound and cell-boundary
// clamping. Shading evaluates every active entry with the shared
// procEvaluateMaterial3D() evaluator and blends albedo, roughness, metallic,
// AO, water/wet response, relief/height and internal component weights plus
// the explicit unassigned/background record — never flat colour interpolation.
// Both paths are compiled in bounded loops over the active entry count.

const int PROC_LAB_MAX_ENTRIES = 8;
const int PROC_LAB_STYLE_SMOOTH = 0;
const int PROC_LAB_STYLE_ORGANIC = 1;
const int PROC_LAB_STYLE_SHARP = 2;
const int PROC_LAB_STYLE_NOISE = 3;
const int PROC_LAB_NOISE_PERLIN = 0;
const int PROC_LAB_NOISE_VORONOI = 1;
const int PROC_LAB_NOISE_WAVE = 2;

struct ProcLabWeights {
    float w[PROC_LAB_MAX_ENTRIES];
    float background;
    float materialCoverage;
    vec3 coord; // mapping-space coordinate before global mapping scale
};

int procLabActiveCount() {
    return clamp(int(proceduralLab.header.x), 0, PROC_LAB_MAX_ENTRIES);
}

float procLabEntryWorldScale(vec2 uvScale, float contributionScale) {
    float s = 0.5 * (abs(uvScale.x) + abs(uvScale.y));
    return max(s, 1.0e-6) * max(contributionScale, 1.0e-4);
}

vec3 procLabRotate(vec4 q, vec3 v) {
    return v + 2.0 * cross(q.xyz, cross(q.xyz, v) + q.w * v);
}

vec3 procLabBaseCoord(vec3 worldPos) {
    if (proceduralLab.mapping.x > 0.5) {
        return procLabRotate(proceduralLab.objectInvRotation, worldPos) *
               proceduralLab.mapping.y;
    }
    return worldPos;
}

vec3 procLabBaseDirection(vec3 worldDir) {
    if (proceduralLab.mapping.x > 0.5) {
        return procLabRotate(proceduralLab.objectInvRotation, worldDir) *
               proceduralLab.mapping.y;
    }
    return worldDir;
}

float procLabEntryReliefMeters(const ProceduralTextureParamsGpu p) {
    return clamp(p.componentB.y, 0.0, 8.0) *
           clamp(p.shapeD.w, 0.0, 2.0) *
           clamp(p.shapeB.w, 0.0, 2.0);
}

// Conservative total relief bound of the active composition. Sums of entry
// weights equal materialCoverage, so coverage * max entry relief bounds the
// weighted sum of all active relief fields.
float procLabGeometryReliefMeters() {
    if (procLabActiveCount() <= 0) return 0.0;
    return clamp(proceduralLab.backgroundResponse.z, 0.0, 1.0) *
           clamp(proceduralLab.mapping.w, 0.0, 64.0);
}

// Spatial distribution noise reused from the procedural SDF library:
// periodic 3D fBm, 3D Voronoi cells and periodic analytic waves. Each entry
// derives an independent seed from its instance id and material seed so its
// noise field is independent of active-entry ordering.
float procLabDistributionNoise(vec3 coord, ProceduralLabEntryGpu e) {
    const int alg = int(proceduralLab.header.z + 0.5);
    const float scale = max(proceduralLab.noiseA.x, 1.0e-5);
    const float freq = max(proceduralLab.noiseA.y, 1.0);
    const float f = max(2.0, floor(freq + 0.5));
    const float mappingScale = max(proceduralLab.backgroundResponse.w, 1.0e-4);
    const float seed = mod(proceduralLab.header.w +
                               e.identity.x * 37.13 +
                               e.params.header.w * 0.731, 100000.0);
    // Work in integer-periodic lattice units: `q` spans `f` cells per
    // distribution tile (affected by the global mapping scale). Perlin fBm
    // and Voronoi consume `q` directly; the analytic wave primitive takes the
    // normalized coordinate plus its integer frequency vector.
    vec3 q = coord * (scale * mappingScale) * f;
    float warp = clamp(proceduralLab.noiseB.x, 0.0, 4.0);
    if (warp > 1.0e-4) q = proc3Warp(q, warp * 0.08, seed + 5.0);
    float n = 0.5;
    if (alg == PROC_LAB_NOISE_VORONOI) {
        ProcVoronoi3 v = procTileVoronoi3(
            q, vec3(f),
            clamp(proceduralLab.noiseB.y, 0.0, 1.0), seed);
        float edge = clamp(v.edge * 2.0, 0.0, 1.0);
        n = clamp(mix(v.hash, edge, 0.35), 0.0, 1.0);
    } else if (alg == PROC_LAB_NOISE_WAVE) {
        n = 0.5 + 0.5 * proc3Wave(q / f, vec3(f), seed);
    } else {
        int oct = clamp(int(proceduralLab.noiseA.z + 0.5), 1, 6);
        float persistence = clamp(proceduralLab.noiseA.w, 0.0, 1.0);
        n = 0.5 + 0.5 * procTileFbm3(q, vec3(f), oct, persistence, 2.0, seed);
    }
    n = clamp((n - 0.5) * max(proceduralLab.noiseB.z, 0.01) + 0.5,
              0.0, 1.0);
    return n;
}

ProcLabWeights procLabComputeWeights(vec3 worldPos) {
    ProcLabWeights r;
    for (int i = 0; i < PROC_LAB_MAX_ENTRIES; ++i) r.w[i] = 0.0;
    r.background = clamp(proceduralLab.background.w, 0.0, 1.0);
    r.materialCoverage = clamp(proceduralLab.backgroundResponse.z, 0.0, 1.0);
    r.coord = procLabBaseCoord(worldPos);
    const int count = procLabActiveCount();
    if (count <= 0) {
        r.background = 1.0;
        r.materialCoverage = 0.0;
        return r;
    }
    float raw[PROC_LAB_MAX_ENTRIES];
    for (int i = 0; i < PROC_LAB_MAX_ENTRIES; ++i) raw[i] = 0.0;
    float sum = 0.0;
    const int style = int(proceduralLab.header.y + 0.5);
    for (int i = 0; i < count; ++i) {
        ProceduralLabEntryGpu e = proceduralLab.entries[i];
        float baseW = max(e.coverage.x, 0.0);
        float n = procLabDistributionNoise(r.coord, e);
        float intensity = clamp(e.coverage.z, 0.0, 1.0);
        float soft = clamp(0.5 * clamp(e.coverage.w, 0.0, 1.0) +
                               0.5 * clamp(proceduralLab.noiseB.w, 0.0, 1.0),
                           0.0, 1.0);
        float variation = clamp(e.identity.z, 0.0, 1.0);
        float mod = 1.0;
        if (style == PROC_LAB_STYLE_SMOOTH) {
            mod = mix(1.0, 0.35 + 1.30 * n, intensity);
        } else if (style == PROC_LAB_STYLE_ORGANIC) {
            float edge = mix(0.08, 0.46, soft);
            float t = smoothstep(0.5 - edge, 0.5 + edge, n);
            mod = mix(1.0, 0.12 + 1.76 * t, intensity);
        } else if (style == PROC_LAB_STYLE_SHARP) {
            float edge = max(0.012, 0.18 * (1.0 - soft));
            float t = smoothstep(0.5 - edge, 0.5 + edge, n);
            mod = mix(1.0, pow(max(t, 1.0e-3), 1.0 + 4.5 * intensity), intensity);
        } else {
            float edge = mix(0.04, 0.34, soft);
            float t = smoothstep(0.24 - edge, 0.68 + edge, n);
            mod = mix(1.0, 0.05 + 1.95 * t * t, intensity);
        }
        mod *= mix(1.0, 0.65 + 0.70 * n, variation * 0.5);
        raw[i] = baseW * max(mod, 1.0e-4);
        sum += raw[i];
    }
    if (sum <= 1.0e-6) {
        sum = 0.0;
        for (int i = 0; i < count; ++i) {
            raw[i] = max(proceduralLab.entries[i].coverage.x, 0.0);
            sum += raw[i];
        }
    }
    if (sum <= 1.0e-6) {
        r.background = 1.0;
        r.materialCoverage = 0.0;
        return r;
    }
    for (int i = 0; i < count; ++i) {
        r.w[i] = r.materialCoverage * raw[i] / sum;
    }
    return r;
}

// World-space signed displacement (metres) of the composed 3D SDF relief:
// weighted sum of each active entry's actual procMaterial3DShiftWorld field
// evaluated at its own tile coordinate and mapping scale. Weights are the
// same normalized spatial weights used by shading, including the explicit
// background share (which contributes no relief).
float procLabGeometryDisplacementMeters(vec3 worldPos, vec2 uvScale,
                                        float contributionScale) {
    const int count = procLabActiveCount();
    if (count <= 0) return 0.0;
    ProcLabWeights lw = procLabComputeWeights(worldPos);
    const float globalScale = max(proceduralLab.backgroundResponse.w, 1.0e-4);
    float total = 0.0;
    for (int i = 0; i < count; ++i) {
        const float w = lw.w[i];
        if (w <= 1.0e-6) continue;
        ProceduralLabEntryGpu e = proceduralLab.entries[i];
        const float relief = procLabEntryReliefMeters(e.params);
        if (relief <= 1.0e-6) continue;
        const float ws = procLabEntryWorldScale(
            uvScale, contributionScale * globalScale * e.coverage.y);
        const vec3 q = lw.coord * ws;
        const float tileWorld = 1.0 / max(ws, 1.0e-6);
        const ProceduralSdfGraphGpu gg = proceduralLab.entryGraphs[i];
        if (gg.header.x > 0u)
            total += w * procGraphShiftWorld(gg, e.params, q, relief);
        else
            total += w * procMaterial3DShiftWorld(e.params, q, tileWorld, relief);
    }
    return total;
}

// Composed conservative Lipschitz bound for the weighted relief field:
// coverage * max per-entry shift bound plus the spatial weight-derivative
// allowance acting on the maximum relief.
float procLabGeometryLipschitzWorld(vec2 uvScale, float contributionScale) {
    const int count = procLabActiveCount();
    if (count <= 0) return 0.0;
    const float coverage = clamp(proceduralLab.backgroundResponse.z, 0.0, 1.0);
    if (coverage <= 1.0e-6) return 0.0;
    const float globalScale = max(proceduralLab.backgroundResponse.w, 1.0e-4);
    float maxL = 0.0;
    float maxRelief = 0.0;
    for (int i = 0; i < count; ++i) {
        ProceduralLabEntryGpu e = proceduralLab.entries[i];
        const float relief = procLabEntryReliefMeters(e.params);
        if (relief <= 1.0e-6) continue;
        const float ws = procLabEntryWorldScale(
            uvScale, contributionScale * globalScale * e.coverage.y);
        const float tileWorld = 1.0 / max(ws, 1.0e-6);
        const ProceduralSdfGraphGpu gg = proceduralLab.entryGraphs[i];
        maxL = max(maxL, procGraphShiftLipschitzWorld(
                             gg, e.params, tileWorld, relief));
        maxRelief = max(maxRelief, relief);
    }
    const float freq = max(2.0, floor(max(proceduralLab.noiseA.y, 1.0) + 0.5));
    const float noiseFreq = max(proceduralLab.noiseA.x, 1.0e-5) *
                            globalScale * freq;
    const float weightLip = noiseFreq * 12.0;
    return coverage * maxL + coverage * maxRelief * weightLip;
}

// Minimum cell-boundary distance across all active entries in their own
// mapping space (conservative for every term of the composed field).
float procLabGeometryCellBoundaryDistance(vec3 worldPos, vec3 worldDir,
                                          vec2 uvScale,
                                          float contributionScale) {
    const int count = procLabActiveCount();
    float best = 1.0e30;
    const float globalScale = max(proceduralLab.backgroundResponse.w, 1.0e-4);
    const vec3 base = procLabBaseCoord(worldPos);
    const vec3 dir = procLabBaseDirection(worldDir);
    for (int i = 0; i < count; ++i) {
        ProceduralLabEntryGpu e = proceduralLab.entries[i];
        const float ws = procLabEntryWorldScale(
            uvScale, contributionScale * globalScale * e.coverage.y);
        best = min(best, proc3CellBoundaryDistance(e.params, base * ws, dir * ws));
    }
    return best;
}

#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
Proc3Sample procEvaluateLabSampleLod(int brush, vec3 worldPos, vec2 uvScale,
                                     float contributionScale,
                                     float pixelWorld) {
    ProcLabWeights lw = procLabComputeWeights(worldPos);
    Proc3Sample res;
    res.height = 0.0;
    res.relief = 0.0;
    res.albedo = vec3(0.0);
    res.roughness = 0.0;
    res.metallic = 0.0;
    res.ao = 0.0;
    res.primaryWeight = 0.0;
    res.secondaryWeight = 0.0;
    res.jointWeight = 0.0;
    res.accentWeight = 0.0;
    res.water = 0.0;
    res.wet = 0.0;

    // Explicit unassigned/background share: a neutral surface record.
    res.albedo += proceduralLab.background.rgb * lw.background;
    res.roughness += clamp(proceduralLab.backgroundResponse.x, 0.02, 1.0) *
                     lw.background;
    res.metallic += clamp(proceduralLab.backgroundResponse.y, 0.0, 1.0) *
                    lw.background;
    res.ao += lw.background;
    res.height += 0.5 * lw.background;

    const int count = procLabActiveCount();
    const float globalScale = max(proceduralLab.backgroundResponse.w, 1.0e-4);
    for (int i = 0; i < count; ++i) {
        float w = lw.w[i];
        if (w <= 1.0e-6) continue;
        ProceduralLabEntryGpu e = proceduralLab.entries[i];
        float ws = procLabEntryWorldScale(
            uvScale, contributionScale * globalScale * e.coverage.y);
        vec3 q = lw.coord * ws;
        const float mappingScale = proceduralLab.mapping.x > 0.5
            ? max(abs(proceduralLab.mapping.y), 1.0e-6) : 1.0;
        const float qPixel = max(pixelWorld, 0.0) * mappingScale * ws;
        const ProceduralSdfGraphGpu gg = proceduralLab.entryGraphs[i];
        Proc3Sample ps = (gg.header.x > 0u)
                             ? procGraphSampleToProc3Lod(gg, e.params, q,
                                                         qPixel)
                             : procEvaluateMaterial3DLod(e.params, q, qPixel);
        res.albedo += ps.albedo * w;
        res.roughness += ps.roughness * w;
        res.metallic += ps.metallic * w;
        res.ao += ps.ao * w;
        res.water += ps.water * w;
        res.wet += ps.wet * w;
        res.relief += ps.relief * w;
        res.height += ps.height * w;
        res.primaryWeight += ps.primaryWeight * w;
        res.secondaryWeight += ps.secondaryWeight * w;
        res.jointWeight += ps.jointWeight * w;
        res.accentWeight += ps.accentWeight * w;
    }
    res.albedo = clamp(res.albedo, 0.0, 1.0);
    res.roughness = clamp(res.roughness, 0.02, 1.0);
    res.metallic = clamp(res.metallic, 0.0, 1.0);
    res.ao = clamp(res.ao, 0.0, 1.0);
    res.water = clamp(res.water, 0.0, 1.0);
    res.wet = clamp(res.wet, 0.0, 1.0);
    res.relief = clamp(res.relief, -1.0, 1.0);
    res.height = clamp(res.height, 0.0, 1.0);
    return res;
}

Proc3Sample procEvaluateLabSample(int brush, vec3 worldPos, vec2 uvScale,
                                  float contributionScale) {
    return procEvaluateLabSampleLod(brush, worldPos, uvScale,
                                    contributionScale, 0.0);
}

struct ProcLabDebug {
    vec3 distributionColor;
    float noise;
    float relief;
    float contour;
    float dominantCellHash;
};

vec3 procLabEntryPalette(float id) {
    float h = fract(id * 0.61803398 + 0.13);
    return clamp(vec3(0.5 + 0.5 * cos(6.2831853 * (h + vec3(0.0, 0.33, 0.67)))),
                 0.0, 1.0);
}

ProcLabDebug procLabDebugSample(int brush, vec3 worldPos, vec2 uvScale,
                                float contributionScale) {
    ProcLabDebug d;
    ProcLabWeights lw = procLabComputeWeights(worldPos);
    const int count = procLabActiveCount();
    d.distributionColor = proceduralLab.background.rgb * lw.background;
    d.noise = 0.0;
    d.relief = 0.0;
    d.contour = 0.0;
    d.dominantCellHash = 0.0;
    float bestW = -1.0;
    float noiseWeight = 0.0;
    for (int i = 0; i < count; ++i) {
        ProceduralLabEntryGpu e = proceduralLab.entries[i];
        float w = lw.w[i];
        vec3 colour = procLabEntryPalette(e.identity.x + e.identity.y * 3.0);
        d.distributionColor += colour * w;
        if (w > 1.0e-6) {
            float n = procLabDistributionNoise(lw.coord, e);
            d.noise += n * w;
            noiseWeight += w;
        }
        if (w > bestW) {
            bestW = w;
            d.dominantCellHash = fract(e.identity.x * 0.137 +
                                       e.params.header.w * 0.0011);
        }
    }
    if (noiseWeight > 1.0e-6) d.noise /= noiseWeight;
    float relief = procLabGeometryReliefMeters();
    float norm = max(relief, 1.0e-3);
    d.relief = clamp(procLabGeometryDisplacementMeters(worldPos, uvScale,
                                                       contributionScale) / norm,
                     -1.0, 1.0);
    float phase = abs(fract(d.relief * 4.0) - 0.5);
    d.contour = 1.0 - smoothstep(0.0, 0.08, phase);
    return d;
}
#endif // OCTREE_PROCEDURAL_GEOMETRY_ONLY

#endif // PROCEDURAL_TEXTURE_LAB_GLSL
