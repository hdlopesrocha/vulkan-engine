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

// Deterministic flow phase (biome.z, seconds): translates the noise/material
// coordinate through the base space so the biome detail and boundaries evolve
// over time while the evaluated geometry stays fixed. biome.z == 0 keeps the
// original static coordinate path bit-identical.
vec3 procLabFlowOffset() {
    const float t = proceduralLab.biome.z;
    if (abs(t) < 1.0e-6) return vec3(0.0);
    return vec3(t * 0.9, t * 0.55, t * 0.40);
}

vec3 procLabBaseDirection(vec3 worldDir) {
    if (proceduralLab.mapping.x > 0.5) {
        return procLabRotate(proceduralLab.objectInvRotation, worldDir) *
               proceduralLab.mapping.y;
    }
    return worldDir;
}

float procLabEntryReliefMeters(int entryIndex) {
    const vec4 componentB =
        proceduralLab.entries[entryIndex].params.componentB;
    const vec4 shapeD = proceduralLab.entries[entryIndex].params.shapeD;
    const vec4 shapeB = proceduralLab.entries[entryIndex].params.shapeB;
    return clamp(componentB.y, 0.0, 8.0) *
           clamp(shapeD.w, 0.0, 2.0) *
           clamp(shapeB.w, 0.0, 2.0);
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
float procLabDistributionNoise(vec3 coord, int entryIndex) {
    const int alg = int(proceduralLab.header.z + 0.5);
    const float scale = max(proceduralLab.noiseA.x, 1.0e-5);
    const float freq = max(proceduralLab.noiseA.y, 1.0);
    const float f = max(2.0, floor(freq + 0.5));
    const float mappingScale = max(proceduralLab.backgroundResponse.w, 1.0e-4);
    const float seed = mod(proceduralLab.header.w +
                               proceduralLab.entries[entryIndex].identity.x *
                                   37.13 +
                               proceduralLab.entries[entryIndex]
                                       .params.header.w * 0.731,
                           100000.0);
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

// Entry-independent broad organic field for the biome band boundaries. It is
// evaluated at a lower frequency and a higher warp than the per-entry detail
// noise, so bands flow into large lobes and inlets instead of straight strips.
float procLabMacroNoise(vec3 coord, float seedOffset) {
    const float scale = max(proceduralLab.noiseA.x, 1.0e-5);
    const float freq = max(2.0, floor(max(proceduralLab.noiseA.y, 1.0) + 0.5));
    const float mappingScale = max(proceduralLab.backgroundResponse.w, 1.0e-4);
    const float seed = mod(proceduralLab.header.w + seedOffset, 100000.0);
    const float macroFreq = max(2.0, floor(freq * 0.55 + 0.5));
    vec3 q = coord * (scale * mappingScale) * macroFreq;
    const float warp = clamp(proceduralLab.noiseB.x, 0.0, 4.0);
    if (warp > 1.0e-4) q = proc3Warp(q, warp * 0.11, seed + 9.0);
    float n = 0.5 + 0.5 * procTileFbm3(
        q, vec3(macroFreq), 3, 0.55, 2.0, seed);
    n = clamp((n - 0.5) * max(proceduralLab.noiseB.z, 0.01) + 0.5,
              0.0, 1.0);
    return n;
}

ProcLabWeights procLabComputeWeights(vec3 worldPos) {
    ProcLabWeights r;
    r.background = clamp(proceduralLab.background.w, 0.0, 1.0);
    r.materialCoverage = clamp(proceduralLab.backgroundResponse.z, 0.0, 1.0);
    const vec3 baseCoord = procLabBaseCoord(worldPos);
    r.coord = baseCoord + procLabFlowOffset();
    const int count = procLabActiveCount();
    if (count <= 0) {
        for (int i = 0; i < PROC_LAB_MAX_ENTRIES; ++i) r.w[i] = 0.0;
        r.background = 1.0;
        r.materialCoverage = 0.0;
        return r;
    }
    // Use r.w itself as the raw-weight buffer; the separate raw[] scratch
    // array is unnecessary and only added Function-memory traffic per sample.
    float sum = 0.0;
    const int style = int(proceduralLab.header.y + 0.5);
    const float halfSpan = max(proceduralLab.biome.x, 1.0e-4);
    const float warpAmp = clamp(proceduralLab.biome.y, 0.0, 0.75);
    // Left-to-right normalized test-plane coordinate (plane X axis). Entries
    // carry normalized biome bands [start, end]; a shared low-frequency macro
    // warp bends the bands into organic lobes while each entry's distribution
    // noise adds independent peninsulas/islands and feathers the edge.
    // Biome bands stay anchored to the object's X extent; the flow phase only
    // animates the interior distribution/material coordinates.
    const float planeU = clamp(0.5 + 0.5 * baseCoord.x / halfSpan, 0.0, 1.0);
    const float macro = procLabMacroNoise(r.coord, 0.0);
    for (int i = 0; i < count; ++i) {
        const vec4 coverage = proceduralLab.entries[i].coverage;
        const vec4 region = proceduralLab.entries[i].region;
        float baseW = max(coverage.x, 0.0);
        float n = procLabDistributionNoise(r.coord, i);
        float intensity = clamp(coverage.z, 0.0, 1.0);
        float soft = clamp(0.35 * clamp(coverage.w, 0.0, 1.0) +
                           0.35 * clamp(region.w, 0.0, 1.0) +
                           0.30 * clamp(proceduralLab.noiseB.w, 0.0, 1.0),
                           0.0, 1.0);
        float variation =
            clamp(proceduralLab.entries[i].identity.z, 0.0, 1.0);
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
        const float rs = clamp(region.x, 0.0, 1.0);
        float re = clamp(region.y, 0.0, 1.0);
        if (re < rs + 0.001) re = min(1.0, rs + 0.001);
        float xw = planeU + (macro - 0.5) * warpAmp * 1.65 +
                   (n - 0.5) * warpAmp * 1.10;
        xw = clamp(xw, -0.50, 1.50);
        const float edgeX = mix(0.03, 0.42, soft);
        const float maskStart = rs <= 0.001 ? 1.0
            : smoothstep(rs - edgeX, rs + edgeX, xw);
        const float maskEnd = re >= 0.999 ? 1.0
            : 1.0 - smoothstep(re - edgeX, re + edgeX, xw);
        const float regionMask = max(maskStart * maskEnd, 0.0);
        const float regionIntensity = clamp(region.z, 0.0, 1.0);
        r.w[i] = baseW * regionMask * regionIntensity * max(mod, 1.0e-4);
        sum += r.w[i];
    }
    if (sum <= 1.0e-6) {
        for (int i = 0; i < count; ++i) r.w[i] = 0.0;
        r.background = 1.0;
        r.materialCoverage = 0.0;
        return r;
    }
    for (int i = 0; i < count; ++i) {
        r.w[i] = r.materialCoverage * r.w[i] / sum;
    }
    return r;
}

// World-space signed displacement (metres) of the composed 3D SDF relief.
// Defined in ProceduralMaterialScene.glsl after procProceduralBrushGeometry()
// so the Lab preview path shares the single graph/legacy geometry call site
// instead of inlining a second graph interpreter.
float procLabGeometryDisplacementMeters(vec3 worldPos, vec2 uvScale,
                                        float contributionScale);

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
        const float relief = procLabEntryReliefMeters(i);
        if (relief <= 1.0e-6) continue;
        const ProceduralTextureParamsGpu ep = proceduralLab.entries[i].params;
        const float ws = procLabEntryWorldScale(
            uvScale, contributionScale * globalScale *
                         proceduralLab.entries[i].coverage.y);
        const float worldScale = proc3CoordinateWorldScaleField(
            ep.lipParams.z, ws);
        const float Lbase = proc3ShiftLipschitzWorld(ep, relief, worldScale);
        const bool hasGraph =
            proceduralLab.entryGraphs[i].header.x > 0u;
        maxL = max(maxL, hasGraph ? max(Lbase * 2.0, 1.0e-4) : Lbase);
        maxRelief = max(maxRelief, relief);
    }
    const float freq = max(2.0, floor(max(proceduralLab.noiseA.y, 1.0) + 0.5));
    const float noiseFreq = max(proceduralLab.noiseA.x, 1.0e-5) *
                            globalScale * freq;
    const float warpAmp = clamp(proceduralLab.biome.y, 0.0, 0.75);
    const float weightLip = noiseFreq * (14.0 + 10.0 * warpAmp);
    return coverage * maxL + coverage * maxRelief * weightLip;
}

// Minimum cell-boundary distance across all active entries in their own
// mapping space (conservative for every term of the composed field).
float procLabGeometryCellBoundaryDistance(vec3 worldPos, vec3 worldDir,
                                          vec2 uvScale,
                                          float contributionScale) {
#ifdef OCTREE_NO_LEGACY_PROCEDURAL
    return 1.0e30;
#else
    const int count = procLabActiveCount();
    float best = 1.0e30;
    const float globalScale = max(proceduralLab.backgroundResponse.w, 1.0e-4);
    const vec3 base = procLabBaseCoord(worldPos);
    const vec3 dir = procLabBaseDirection(worldDir);
    for (int i = 0; i < count; ++i) {
        // Graph-backed Lab entries evaluate the graph sd (whose discontinuities
        // are the graph Instance cell faces, not the legacy profile lattice);
        // do not clamp the march to the unrelated legacy material cells.
        if (proceduralLab.entryGraphs[i].header.x > 0u) continue;
        const ProceduralTextureParamsGpu ep = proceduralLab.entries[i].params;
        const float ws = procLabEntryWorldScale(
            uvScale, contributionScale * globalScale *
                         proceduralLab.entries[i].coverage.y);
        const vec4 cellParams = ep.cellParams;
        const vec3 q = proc3CoordinateTransform(ep, base, ws);
        const vec3 dq = proc3CoordinateDirection(ep, dir, ws);
        best = min(best, proc3CellBoundaryDistanceFields(
                             cellParams.xyz, int(cellParams.w + 0.5),
                             vec3(0.0), ep.shapeB.y, ep.header.w, q, dq));
    }
    return best;
#endif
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
    res.emissive = vec3(0.0);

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
        const ProceduralTextureParamsGpu ep = proceduralLab.entries[i].params;
        float ws = procLabEntryWorldScale(
            uvScale, contributionScale * globalScale *
                         proceduralLab.entries[i].coverage.y);
        vec3 q = proc3CoordinateTransform(ep, lw.coord, ws);
        const float mappingScale = proceduralLab.mapping.x > 0.5
            ? max(abs(proceduralLab.mapping.y), 1.0e-6) : 1.0;
        const float qPixel = max(pixelWorld, 0.0) * mappingScale *
                             proc3CoordinateWorldScaleField(ep.lipParams.z, ws);
        const uint paramsSeed = ep.header.w;
        Proc3Sample ps = procEntrySampleLod(true, true, i, paramsSeed, q,
                                            qPixel);
        res.albedo += ps.albedo * w;
        res.roughness += ps.roughness * w;
        res.metallic += ps.metallic * w;
        res.ao += ps.ao * w;
        res.water += ps.water * w;
        res.wet += ps.wet * w;
        res.emissive += ps.emissive * w;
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
        float w = lw.w[i];
        const float identityX = proceduralLab.entries[i].identity.x;
        const float identityY = proceduralLab.entries[i].identity.y;
        vec3 colour = procLabEntryPalette(identityX + identityY * 3.0);
        d.distributionColor += colour * w;
        if (w > 1.0e-6) {
            float n = procLabDistributionNoise(lw.coord, i);
            d.noise += n * w;
            noiseWeight += w;
        }
        if (w > bestW) {
            bestW = w;
            d.dominantCellHash = fract(
                identityX * 0.137 +
                proceduralLab.entries[i].params.header.w * 0.0011);
        }
    }
    if (noiseWeight > 1.0e-6) d.noise /= noiseWeight;
    // Debug visualization uses the distribution field as a cheap relief
    // proxy; the octree shading shader keeps one live Graph geometry call
    // budget for the actual surface field.
    d.relief = clamp(d.noise * 2.0 - 1.0, -1.0, 1.0);
    float phase = abs(fract(d.relief * 4.0) - 0.5);
    d.contour = 1.0 - smoothstep(0.0, 0.08, phase);
    return d;
}
#endif // OCTREE_PROCEDURAL_GEOMETRY_ONLY

#endif // PROCEDURAL_TEXTURE_LAB_GLSL
