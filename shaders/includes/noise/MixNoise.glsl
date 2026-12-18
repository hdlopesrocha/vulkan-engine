#ifndef MIX_NOISE_GLSL
#define MIX_NOISE_GLSL

// Precomputed seamless noise sampled by the two material mixing levels.
// One R8 slice per field, uploaded once by src/geometry/procedural/NoiseTextureLibrary.
layout(set = 0, binding = 14) uniform sampler2DArray mixNoiseArray;

// Pick the 2D projection that matches the surface orientation, so a cliff does
// not stretch the blend pattern and the mask stays consistent with the
// triplanar texture mapping (world-space, chunk-independent).
vec2 mixNoiseProject(vec3 worldPos, vec3 geomN) {
    vec3 a = abs(geomN);
    if (a.y >= a.x && a.y >= a.z) return worldPos.xz;
    if (a.x >= a.z) return worldPos.zy;
    return worldPos.xy;
}

// One shaped fBm mask in [0,1].
//   noise  = {layer, scale, offsetX, offsetY}
//   blend  = {intensity, contrast, width, octaves}
//   height = {influence, min, max, persistence} (height gate is applied by the
//            caller; persistence is reused here as the octave falloff)
// `coordIndex` decorrelates the second partition coordinate used by >2-way
// mixes without uploading a second texture.
float mixNoiseShaped(vec3 worldPos, vec3 geomN, vec4 noise, vec4 blend,
                     vec4 height, float coordIndex) {
    vec2 p = mixNoiseProject(worldPos, geomN) * max(noise.y, 1.0e-5) +
             noise.zw;
    p += vec2(coordIndex * 37.17, coordIndex * -19.31);

    float layer = clamp(noise.x, 0.0,
                        float(max(textureSize(mixNoiseArray, 0).z - 1, 1)));
    int octaves = clamp(int(blend.w + 0.5), 1, 4);
    float sum = 0.0;
    float norm = 0.0;
    float amplitude = 1.0;
    float frequency = 1.0;
    for (int i = 0; i < 4; ++i) {
        if (i >= octaves) break;
        sum += amplitude *
               texture(mixNoiseArray, vec3(p * frequency, layer)).r;
        norm += amplitude;
        frequency *= 2.03;
        amplitude *= clamp(height.w, 0.0, 1.0);
    }
    float n = sum / max(norm, 1.0e-5);

    // Contrast around the 0.5 midpoint, then width controls the transition
    // band (small width = crisp seam, large width = soft interpenetration).
    n = clamp((n - 0.5) * max(blend.y, 0.0) + 0.5, 0.0, 1.0);
    float halfWidth = clamp(blend.z, 0.001, 1.0) * 0.5;
    n = smoothstep(0.5 - halfWidth, 0.5 + halfWidth, n);

    // Intensity 0 collapses the mask to the first entry, which makes both
    // levels fall back to the assigned material without a shader branch.
    return clamp(n * clamp(blend.x, 0.0, 1.0), 0.0, 1.0);
}

// ── Analytic tileable Voronoi mask ─────────────────────────────────────────
// Unlike Perlin, Voronoi parameters are per-mixer: the field is evaluated from
// world position so cell size, jitter, border width and metric stay editable.
float mixVoronoiHash(vec2 cell, float seed) {
    vec3 p = fract(vec3(cell.x, cell.y, cell.x) * vec3(0.1031, 0.1030, 0.0973) + seed);
    p += dot(p, vec3(p.y, p.z, p.x) + 33.33);
    return fract((p.x + p.y) * p.z);
}

float mixVoronoiValue(vec2 p, vec4 voronoi, float seed) {
    vec2 q = p * max(voronoi.x, 1.0e-5) + vec2(seed * 13.17, seed * -7.31);
    vec2 base = floor(q);
    float best = 8.0;
    for (int j = -1; j <= 1; ++j) {
        for (int i = -1; i <= 1; ++i) {
            vec2 cell = base + vec2(float(i), float(j));
            vec2 h = vec2(mixVoronoiHash(cell, seed),
                          mixVoronoiHash(cell + vec2(17.3, 9.7), seed));
            vec2 site = cell + 0.5 + (h - 0.5) * clamp(voronoi.y, 0.0, 1.0);
            vec2 d = abs(q - site);
            float dist = voronoi.w > 0.5 ? d.x + d.y : length(d);
            best = min(best, dist);
        }
    }
    float halfBorder = clamp(voronoi.z, 0.01, 1.0) * 0.5;
    return 1.0 - smoothstep(0.5 - halfBorder, 0.5 + halfBorder, best);
}

float mixNoiseShapedVoronoi(vec3 worldPos, vec3 geomN, vec4 noise, vec4 blend,
                            vec4 height, vec4 voronoi, float coordIndex) {
    vec2 p = mixNoiseProject(worldPos, geomN) * max(noise.y, 1.0e-5) + noise.zw;
    p += vec2(coordIndex * 37.17, coordIndex * -19.31);
    // The layer id is still used as a deterministic decorrelation seed so two
    // mixers sharing a slice do not produce identical Voronoi fields.
    float n = mixVoronoiValue(p, voronoi, floor(noise.x) + coordIndex * 3.7);
    n = clamp((n - 0.5) * max(blend.y, 0.0) + 0.5, 0.0, 1.0);
    float halfWidth = clamp(blend.z, 0.001, 1.0) * 0.5;
    n = smoothstep(0.5 - halfWidth, 0.5 + halfWidth, n);
    return clamp(n * clamp(blend.x, 0.0, 1.0), 0.0, 1.0);
}

// Dispatch used by both mixing levels. flags.y = 1 selects Voronoi.
float mixNoiseShapedSelected(vec3 worldPos, vec3 geomN, vec4 noise, vec4 blend,
                             vec4 height, vec4 voronoi, uvec4 flags,
                             float coordIndex) {
    return flags.y == 1u
               ? mixNoiseShapedVoronoi(worldPos, geomN, noise, blend, height,
                                       voronoi, coordIndex)
               : mixNoiseShaped(worldPos, geomN, noise, blend, height, coordIndex);
}

#endif // MIX_NOISE_GLSL
