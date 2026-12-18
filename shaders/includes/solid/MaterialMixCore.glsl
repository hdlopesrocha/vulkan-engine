#ifndef MATERIAL_MIX_CORE_GLSL
#define MATERIAL_MIX_CORE_GLSL

// ─────────────────────────────────────────────────────────────────────────────
// Hierarchical material mixing — shared evaluation core.
//
// Level 1: every Material Group blends its explicitly authored texture
//          variations with its own precomputed noise slice.
// Level 2: the Terrain Group Mixer blends the resulting group contributions
//          with a second, independent noise slice.
//
// The octree stores one int per vertex. That brush index resolves here to a
// direct material, a group blend, or a terrain mix (src/render/gpu/ssbo/MaterialMixRefGpu.hpp).
// No noise is evaluated procedurally: both levels sample the precomputed,
// seamless R8 noise array. No combined texture is ever generated.
//
// Included by the solid/raymarch shading path and by
// computation/vegetation/VegetationPlacement.comp, so terrain shading and
// vegetation distribution consume the exact same blend weights.
// ─────────────────────────────────────────────────────────────────────────────

#include "../noise/MixNoise.glsl"
#include "../BrushIndex.glsl"

struct MaterialVariationGpu {
    uint materialIndex;
    float weight;
    float bias;
    uint flags;
};

struct GroupMixerGpu {
    vec4 noise;   // x layer, y scale, z offsetX, w offsetY
    vec4 blend;   // x intensity, y contrast, z width, w octaves
    vec4 height;  // x influence, y min, z max, w persistence
    uvec4 flags;  // x enabled, y noiseType, z blendMode
    vec4 voronoi; // x cellScale, y jitter, z border, w metric
    vec4 region;  // x center, y width, z bumpInfluence
};

struct MaterialGroupGpu {
    GroupMixerGpu mixer;
    MaterialVariationGpu variations[4];
    uvec4 counts;
    vec4 params;  // x variationInfluence, y textureScale
    vec4 vegetation;      // x grass, y bush, z ground, w tree
    vec4 vegetationTint;  // rgb tint, w canopy coverage
};

struct TerrainGroupEntryGpu {
    uint group;
    uint primaryMaterial;
    float weight;
    uint flags;
};

struct TerrainMixerGpu {
    GroupMixerGpu mixer;
    TerrainGroupEntryGpu groups[4];
    uvec4 counts;
};

struct MaterialMixRefGpu {
    uint mode;     // 0 direct, 1 group, 2 terrain mix, 3 explicit texture mix
    uint index;
    uint primary;
    uint flags;
};

// Explicit weighted blend of existing materials. Shared by many brush indices;
// no noise and no third mixing level.
struct TextureMixerEntryGpu {
    uint material;
    float weight;
    uint group;
    uint flags;
    vec4 vegetation;   // x grass, y bush, z ground, w tree
    vec4 tintCanopy;   // rgb tint, w canopy coverage
};

struct TextureMixerGpu {
    TextureMixerEntryGpu entries[4];
    uvec4 counts;      // x = contribution count
};

layout(set = 0, binding = 15) readonly buffer MaterialGroups {
    MaterialGroupGpu materialGroups[];
};
layout(std430, set = 0, binding = 16) readonly buffer TerrainMixers {
    TerrainMixerGpu terrainMixers[];
};
layout(std430, set = 0, binding = 17) readonly buffer MaterialMixRefs {
    MaterialMixRefGpu materialMixRefs[];
};
layout(std430, set = 0, binding = 18) readonly buffer TextureMixers {
    TextureMixerGpu textureMixers[];
};

const int MATERIAL_MIX_MAX_CONTRIBUTIONS = 4;

struct MixContribution {
    int material;
    int group;   // Material Group id (terrain estimate), -1 for direct
    float weight;
    float scale;
};

struct MaterialMixResult {
    MixContribution contributions[MATERIAL_MIX_MAX_CONTRIBUTIONS];
    int count;
};

MaterialMixResult emptyMaterialMix() {
    MaterialMixResult r;
    r.count = 0;
    for (int i = 0; i < MATERIAL_MIX_MAX_CONTRIBUTIONS; ++i) {
        r.contributions[i].material = 0;
        r.contributions[i].group = -1;
        r.contributions[i].weight = 0.0;
        r.contributions[i].scale = 1.0;
    }
    return r;
}

// Keep the four strongest contributions. The insertion is deterministic
// (ties keep the earlier contribution), so identical inputs always produce
// identical shading on every vendor.
void mixAccumulate(inout MaterialMixResult r, int material, int group,
                   float weight, float scale) {
    if (weight <= 1.0e-5) return;
    if (r.count < MATERIAL_MIX_MAX_CONTRIBUTIONS) {
        r.contributions[r.count].material = material;
        r.contributions[r.count].group = group;
        r.contributions[r.count].weight = weight;
        r.contributions[r.count].scale = scale;
        ++r.count;
        return;
    }
    int weakest = 0;
    for (int i = 1; i < MATERIAL_MIX_MAX_CONTRIBUTIONS; ++i)
        if (r.contributions[i].weight < r.contributions[weakest].weight) weakest = i;
    if (weight <= r.contributions[weakest].weight) return;
    r.contributions[weakest].material = material;
    r.contributions[weakest].group = group;
    r.contributions[weakest].weight = weight;
    r.contributions[weakest].scale = scale;
}

void mixNormalize(inout MaterialMixResult r) {
    float sum = 0.0;
    for (int i = 0; i < r.count; ++i) sum += r.contributions[i].weight;
    if (sum <= 1.0e-6) {
        if (r.count == 0) {
            r.contributions[0].material = 0;
            r.contributions[0].group = -1;
            r.contributions[0].weight = 1.0;
            r.contributions[0].scale = 1.0;
            r.count = 1;
        } else {
            r.contributions[0].weight = 1.0;
        }
        return;
    }
    const float inv = 1.0 / sum;
    for (int i = 0; i < r.count; ++i) r.contributions[i].weight *= inv;
}

// Height gate: fades a contribution out below heightMin and in above
// heightMax. Influence 0 disables it (uniform fast path on the CPU side).
float mixHeightGate(vec4 height, float worldY) {
    if (height.x <= 0.0) return 1.0;
    float g = smoothstep(height.y, max(height.z, height.y + 1.0e-3), worldY);
    return mix(1.0, g, clamp(height.x, 0.0, 1.0));
}

// Smooth 2/3/4-way partition from one or two shaped noise coordinates. The
// weights sum to 1 by construction, which is what keeps the mixed material
// energy-preserving.
void mixPartition(float a, float b, int count, out float w[4]) {
    w[0] = 1.0; w[1] = 0.0; w[2] = 0.0; w[3] = 0.0;
    if (count <= 1) return;
    if (count == 2) {
        w[0] = 1.0 - a;
        w[1] = a;
    } else if (count == 3) {
        w[0] = 1.0 - a;
        w[1] = a * (1.0 - b);
        w[2] = a * b;
    } else {
        w[0] = (1.0 - a) * (1.0 - b);
        w[1] = a * (1.0 - b);
        w[2] = (1.0 - a) * b;
        w[3] = a * b;
    }
}

// Evaluate one Material Group's level-1 mixer and accumulate its variations.
// `pin` is the material the Land Brush assigned (0 = group's first variation).
// The pin keeps the assignment authoritative; `variationInfluence` controls how
// much the rest of the family contributes.
void mixEvaluateGroup(uint groupId, uint pin, vec3 worldPos, vec3 geomN,
                      float worldY, float terrainWeight, bool procedural,
                      inout MaterialMixResult r) {
    MaterialGroupGpu g = materialGroups[groupId];
    int count = clamp(int(g.counts.x), 1, 4);

    float w[4];
    if (g.mixer.flags.x == 0u || count == 1) {
        for (int i = 0; i < 4; ++i) w[i] = (i == 0) ? 1.0 : 0.0;
    } else {
        float a = mixNoiseShapedSelected(worldPos, geomN, g.mixer.noise, g.mixer.blend,
                                         g.mixer.height, g.mixer.voronoi, g.mixer.flags, 0.0);
        float b = 0.0;
        if (count > 2)
            b = mixNoiseShapedSelected(worldPos, geomN, g.mixer.noise, g.mixer.blend,
                                       g.mixer.height, g.mixer.voronoi, g.mixer.flags, 1.0);
        mixPartition(a, b, count, w);
    }

    // Per-variation weights and bias. Bias is a multiplicative gain so artists
    // can favour a variation without reordering the list.
    for (int i = 0; i < count; ++i) {
        float gain = max(g.variations[i].weight, 0.0) *
                     exp2(clamp(g.variations[i].bias, -1.0, 1.0) * 2.0);
        w[i] *= gain;
    }

    // Find the assigned variation and make it authoritative.
    int primary = 0;
    if (pin != 0u) {
        for (int i = 0; i < count; ++i)
            if (g.variations[i].materialIndex == pin) primary = i;
    }
    float influence = clamp(g.params.x, 0.0, 1.0);
    float pinned = max(w[primary], 0.5);
    float sum = 0.0;
    for (int i = 0; i < count; ++i) {
        if (i != primary) w[i] *= influence;
        sum += w[i];
    }
    w[primary] = pinned;
    sum = pinned;
    for (int i = 0; i < count; ++i) if (i != primary) sum += w[i];
    sum = max(sum, 1.0e-6);

    float gate = mixHeightGate(g.mixer.height, worldY);
    float scale = max(g.params.y, 1.0e-4);
    for (int i = 0; i < count; ++i) {
        float cw = terrainWeight * (w[i] / sum) * gate;
        if (cw > 0.0) {
            const int baseMat = brushBaseIndex(int(g.variations[i].materialIndex));
            const int mat = procedural ? brushMakeProcedural(baseMat) : baseMat;
            mixAccumulate(r, mat, int(groupId), cw, scale);
        }
    }
}

// Full hierarchical evaluation for a brush index. `worldPos` is the
// undisplaced world position (triplanar-consistent across chunks) and
// `geomN` the geometric normal. The returned contributions are normalized and
// bounded to four, so callers sample at most four materials per corner.
int mixEncodeProcedural(int baseMat, bool procedural) {
    const int base = brushBaseIndex(baseMat);
    return procedural ? brushMakeProcedural(base) : base;
}

MaterialMixResult mixEvaluateBrush(int brush, vec3 worldPos, vec3 geomN,
                                  float worldY) {
    MaterialMixResult r = emptyMaterialMix();
    const int baseBrush = brushBaseIndex(brush);
    const bool procedural = brushIsProcedural(brush);
    int idx = clamp(baseBrush, 0, int(materialMixRefs.length()) - 1);
    MaterialMixRefGpu ref = materialMixRefs[idx];
    if (ref.mode == 0u) {
        r.contributions[0].material = procedural
            ? brushMakeProcedural(baseBrush) : baseBrush;
        r.contributions[0].group = -1;
        r.contributions[0].weight = 1.0;
        r.contributions[0].scale = 1.0;
        r.count = 1;
        return r;
    }
    if (ref.mode == 1u) {
        mixEvaluateGroup(ref.index, ref.primary, worldPos, geomN, worldY, 1.0,
                         procedural, r);
        if (r.count == 0)
            mixAccumulate(r, mixEncodeProcedural(int(ref.primary != 0u ? ref.primary : uint(baseBrush)), procedural),
                          int(ref.index), 1.0, 1.0);
        mixNormalize(r);
        return r;
    }
    if (ref.mode == 3u) {
        // Explicit authored weights, position-independent by design. Entries
        // may carry the procedural MSB themselves so a single mixer can blend
        // loaded and procedural variants; a procedural brush also propagates
        // its flag to entries that did not specify one.
        TextureMixerGpu mixer = textureMixers[clamp(int(ref.index), 0,
                                                    int(textureMixers.length()) - 1)];
        int count = clamp(int(mixer.counts.x), 0, MATERIAL_MIX_MAX_CONTRIBUTIONS);
        float total = 0.0;
        for (int i = 0; i < count; ++i) total += max(mixer.entries[i].weight, 0.0);
        if (total <= 1.0e-6) {
            mixAccumulate(r, mixEncodeProcedural(int(ref.primary != 0u ? ref.primary : uint(baseBrush)), procedural),
                          -1, 1.0, 1.0);
            return r;
        }
        for (int i = 0; i < count; ++i) {
            int entryMat = int(mixer.entries[i].material);
            if (procedural && !brushIsProcedural(entryMat))
                entryMat = brushMakeProcedural(entryMat);
            mixAccumulate(r, entryMat, int(mixer.entries[i].group),
                          max(mixer.entries[i].weight, 0.0) / total, 1.0);
        }
        mixNormalize(r);
        return r;
    }

    TerrainMixerGpu mixer = terrainMixers[ref.index];
    int groupCount = clamp(int(mixer.counts.x), 1, 4);

    float w[4];
    if (mixer.mixer.flags.x == 0u || groupCount == 1) {
        for (int i = 0; i < 4; ++i) w[i] = (i == 0) ? 1.0 : 0.0;
    } else {
        float a = mixNoiseShapedSelected(worldPos, geomN, mixer.mixer.noise,
                                  mixer.mixer.blend, mixer.mixer.height, mixer.mixer.voronoi, mixer.mixer.flags, 0.0);
        float b = 0.0;
        if (groupCount > 2)
            b = mixNoiseShapedSelected(worldPos, geomN, mixer.mixer.noise,
                                  mixer.mixer.blend, mixer.mixer.height, mixer.mixer.voronoi, mixer.mixer.flags, 1.0);
        mixPartition(a, b, groupCount, w);
    }

    float gate = mixHeightGate(mixer.mixer.height, worldY);
    float total = 0.0;
    for (int i = 0; i < groupCount; ++i) total += w[i] * max(mixer.groups[i].weight, 0.0);
    if (total <= 1.0e-5) {
        int fallback = int(mixer.groups[0].primaryMaterial != 0u
                               ? mixer.groups[0].primaryMaterial
                               : uint(baseBrush));
        mixAccumulate(r, mixEncodeProcedural(fallback, procedural), -1, 1.0, 1.0);
        return r;
    }

    for (int i = 0; i < groupCount; ++i) {
        float gw = w[i] * max(mixer.groups[i].weight, 0.0) / total * gate;
        if (gw <= 0.0) continue;
        mixEvaluateGroup(mixer.groups[i].group, mixer.groups[i].primaryMaterial,
                         worldPos, geomN, worldY, gw, procedural, r);
    }

    if (r.count == 0) {
        int fallback = int(mixer.groups[0].primaryMaterial != 0u
                               ? mixer.groups[0].primaryMaterial
                               : uint(baseBrush));
        mixAccumulate(r, mixEncodeProcedural(fallback, procedural), int(ref.index), 1.0, 1.0);
    }
    mixNormalize(r);
    return r;
}

// Bump-driven mix mode: the mixer's blendMode flag decides whether shading
// should favour the contribution whose height/bump map is visibly higher.
bool mixUsesBump(int brush) {
    int idx = clamp(brushBaseIndex(brush), 0, int(materialMixRefs.length()) - 1);
    MaterialMixRefGpu ref = materialMixRefs[idx];
    if (ref.mode == 1u) return materialGroups[ref.index].mixer.flags.z == 1u;
    if (ref.mode == 2u) return terrainMixers[ref.index].mixer.flags.z == 1u;
    return false;
}

vec4 mixBumpRegion(int brush) {
    int idx = clamp(brushBaseIndex(brush), 0, int(materialMixRefs.length()) - 1);
    MaterialMixRefGpu ref = materialMixRefs[idx];
    if (ref.mode == 1u) return materialGroups[ref.index].mixer.region;
    if (ref.mode == 2u) return terrainMixers[ref.index].mixer.region;
    return vec4(0.5, 0.35, 0.0, 0.0);
}

// Primary Material Group of a brush (-1 for direct materials). Consumers such
// as the grass tint read the group's authored vegetation tint without
// re-running the full mix.
int mixPrimaryGroup(int brush) {
    int idx = clamp(brushBaseIndex(brush), 0, int(materialMixRefs.length()) - 1);
    MaterialMixRefGpu ref = materialMixRefs[idx];
    if (ref.mode == 1u) return int(ref.index);
    if (ref.mode == 2u) return int(terrainMixers[ref.index].groups[0].group);
    if (ref.mode == 3u) return int(textureMixers[clamp(int(ref.index), 0,
                                                       int(textureMixers.length()) - 1)]
                                       .entries[0].group);
    return -1;
}

// Debug helpers: returns the raw {mode, index} of the brush resolution.
uvec2 mixDebugIds(int brush) {
    int idx = clamp(brushBaseIndex(brush), 0, int(materialMixRefs.length()) - 1);
    MaterialMixRefGpu ref = materialMixRefs[idx];
    return uvec2(ref.mode, ref.index);
}

// ── Debug / consumer helpers ────────────────────────────────────────────
// Level-2 partition weights for the terrain mixer of `brush` (xyz + w).
vec4 mixTerrainGroupWeights(int brush, vec3 worldPos, vec3 geomN, float worldY) {
    int idx = clamp(brushBaseIndex(brush), 0, int(materialMixRefs.length()) - 1);
    MaterialMixRefGpu ref = materialMixRefs[idx];
    if (ref.mode != 2u) return vec4(0.0);
    TerrainMixerGpu mixer = terrainMixers[ref.index];
    int groupCount = clamp(int(mixer.counts.x), 1, 4);
    float w[4];
    if (mixer.mixer.flags.x == 0u || groupCount == 1) {
        for (int i = 0; i < 4; ++i) w[i] = (i == 0) ? 1.0 : 0.0;
    } else {
        float a = mixNoiseShapedSelected(worldPos, geomN, mixer.mixer.noise,
                                  mixer.mixer.blend, mixer.mixer.height, mixer.mixer.voronoi, mixer.mixer.flags, 0.0);
        float b = groupCount > 2
            ? mixNoiseShapedSelected(worldPos, geomN, mixer.mixer.noise,
                                  mixer.mixer.blend, mixer.mixer.height, mixer.mixer.voronoi, mixer.mixer.flags, 1.0)
            : 0.0;
        mixPartition(a, b, groupCount, w);
    }
    float sum = 0.0;
    for (int i = 0; i < groupCount; ++i) sum += w[i] * max(mixer.groups[i].weight, 0.0);
    if (sum <= 1.0e-6) return vec4(0.0);
    return vec4(w[0], w[1], w[2], w[3]);
}

// Level-1 variation weights for the primary group of `brush`.
vec4 mixGroupVariationWeights(int brush, vec3 worldPos, vec3 geomN, float worldY) {
    int idx = clamp(brushBaseIndex(brush), 0, int(materialMixRefs.length()) - 1);
    MaterialMixRefGpu ref = materialMixRefs[idx];
    uint groupId = 0u;
    uint pin = 0u;
    if (ref.mode == 1u) {
        groupId = ref.index;
        pin = ref.primary;
    } else if (ref.mode == 2u) {
        TerrainMixerGpu mixer = terrainMixers[ref.index];
        groupId = mixer.groups[0].group;
        pin = mixer.groups[0].primaryMaterial;
    } else {
        return vec4(0.0);
    }
    MaterialGroupGpu g = materialGroups[groupId];
    int count = clamp(int(g.counts.x), 1, 4);
    float w[4];
    if (g.mixer.flags.x == 0u || count == 1) {
        for (int i = 0; i < 4; ++i) w[i] = (i == 0) ? 1.0 : 0.0;
    } else {
        float a = mixNoiseShapedSelected(worldPos, geomN, g.mixer.noise, g.mixer.blend,
                                         g.mixer.height, g.mixer.voronoi, g.mixer.flags, 0.0);
        float b = count > 2
            ? mixNoiseShapedSelected(worldPos, geomN, g.mixer.noise, g.mixer.blend,
                                     g.mixer.height, g.mixer.voronoi, g.mixer.flags, 1.0)
            : 0.0;
        mixPartition(a, b, count, w);
    }
    for (int i = 0; i < count; ++i)
        w[i] *= max(g.variations[i].weight, 0.0) *
                exp2(clamp(g.variations[i].bias, -1.0, 1.0) * 2.0);
    int primary = 0;
    if (pin != 0u)
        for (int i = 0; i < count; ++i)
            if (g.variations[i].materialIndex == pin) primary = i;
    float influence = clamp(g.params.x, 0.0, 1.0);
    float sum = max(w[primary], 0.5);
    for (int i = 0; i < count; ++i) if (i != primary) sum += w[i] * influence;
    float inv = 1.0 / max(sum, 1.0e-6);
    vec4 outw = vec4(0.0);
    for (int i = 0; i < count; ++i) {
        float wi = (i == primary) ? max(w[i], 0.5) : w[i] * influence;
        if (i == 0) outw.x = wi * inv;
        else if (i == 1) outw.y = wi * inv;
        else if (i == 2) outw.z = wi * inv;
        else outw.w = wi * inv;
    }
    return outw;
}

// Material-driven vegetation density for a brushed point: the terrain mix
// weights select each group's configured density. Returns
// {grass, bush, ground, tree} in [0, ~1].
vec4 mixVegetationDensity(int brush, vec3 worldPos, vec3 geomN, float worldY) {
    MaterialMixResult r = mixEvaluateBrush(brush, worldPos, geomN, worldY);
    vec4 d = vec4(0.0);
    int idx = clamp(brushBaseIndex(brush), 0, int(materialMixRefs.length()) - 1);
    MaterialMixRefGpu ref = materialMixRefs[idx];
    if (ref.mode == 3u) {
        TextureMixerGpu mixer = textureMixers[clamp(int(ref.index), 0,
                                                   int(textureMixers.length()) - 1)];
        int count = clamp(int(mixer.counts.x), 0, MATERIAL_MIX_MAX_CONTRIBUTIONS);
        float total = 0.0;
        for (int i = 0; i < count; ++i) total += max(mixer.entries[i].weight, 0.0);
        if (total <= 1.0e-6) return d;
        for (int i = 0; i < count; ++i)
            d += mixer.entries[i].vegetation * (max(mixer.entries[i].weight, 0.0) / total);
        return d;
    }
    for (int i = 0; i < r.count; ++i) {
        int g = r.contributions[i].group;
        if (g >= 0)
            d += materialGroups[g].vegetation * r.contributions[i].weight;
    }
    return d;
}

#endif // MATERIAL_MIX_CORE_GLSL
