#ifndef SURFACE_EFFECT_MASK_CORE_GLSL
#define SURFACE_EFFECT_MASK_CORE_GLSL

// Compact reusable SDF mask/pattern core shared by the geometric field
// evaluator (traversal variants) and the full visual effect shading library.
// Self-contained hash/noise/Voronoi/primitive helpers keep the geometry-only
// tracing modules small; the local implementation replaces the much larger
// procedural material primitives/noise include.

#include "SurfaceEffectCommon.glsl"

struct SurfaceEffectMaskSample {
    float distance;
    float coverage;
    float gradient;
    float featureScale;
};

struct SurfaceEffectVoronoi {
    float f1;
    float edge;
    float hash;
};

vec3 seSafeNormalize(vec3 v, vec3 fallback) {
    float l2 = dot(v, v);
    return l2 > 1.0e-12 ? v * inversesqrt(l2) : fallback;
}

float seCoverageFromDistance(float d, float edge, float pixelQ) {
    float e = max(max(edge, 1.0e-5), pixelQ);
    return 1.0 - smoothstep(-e, e, d);
}

float seLodFade(float pixelQ, float featureQ, float lodScale, float lodBias) {
    float feature = max(featureQ, 1.0e-4) * exp2(clamp(lodBias, -4.0, 4.0));
    float pixels = feature / max(pixelQ, 1.0e-6);
    return smoothstep(0.0, max(lodScale, 0.25), pixels);
}

float seSmoothMin(float a, float b, float k) {
    k = max(k, 1.0e-5);
    float h = clamp(0.5 + 0.5 * (b - a) / k, 0.0, 1.0);
    return mix(b, a, h) - k * h * (1.0 - h);
}

float seSmoothMax(float a, float b, float k) {
    return -seSmoothMin(-a, -b, k);
}

float seHash13(vec3 p) {
    p = fract(p * vec3(0.1031, 0.1030, 0.0973));
    p += dot(p, p.yzx + 33.33);
    return fract((p.x + p.y) * p.z);
}

float seCellHash01(vec3 cell, float seed, float channel) {
    return seHash13(cell + vec3(channel * 5.3, channel * 2.1, channel * 7.7) +
                    vec3(seed * 0.137, seed * 0.091, seed * 0.173));
}

float seValueNoise3(vec3 p, float seed) {
    vec3 i = floor(p);
    vec3 f = fract(p);
    vec3 u = f * f * (3.0 - 2.0 * f);
    float n000 = seHash13(i + vec3(seed, 0.0, 0.0));
    float n100 = seHash13(i + vec3(1.0 + seed, 0.0, 0.0));
    float n010 = seHash13(i + vec3(seed, 1.0, 0.0));
    float n110 = seHash13(i + vec3(1.0 + seed, 1.0, 0.0));
    float n001 = seHash13(i + vec3(seed, 0.0, 1.0));
    float n101 = seHash13(i + vec3(1.0 + seed, 0.0, 1.0));
    float n011 = seHash13(i + vec3(seed, 1.0, 1.0));
    float n111 = seHash13(i + vec3(1.0 + seed, 1.0, 1.0));
    return mix(mix(mix(n000, n100, u.x), mix(n010, n110, u.x), u.y),
               mix(mix(n001, n101, u.x), mix(n011, n111, u.x), u.y), u.z);
}

float seOctaveBudget(float qPixel) {
    return clamp(4.0 - log2(max(qPixel * 4.0, 1.0e-4)), 0.0, 4.0);
}

float seFbm3(vec3 q, float seed, float budget) {
    float total = 0.0;
    float norm = 0.0;
    float amp = 1.0;
    vec3 p = q * 2.0;
    for (int i = 0; i < 4; ++i) {
        const float w = clamp(budget - float(i), 0.0, 1.0);
        if (w <= 0.0) break;
        float n = seValueNoise3(p + vec3(seed * 0.13 + float(i) * 7.1), seed + float(i) * 17.0);
        total += amp * w * (n * 2.0 - 1.0);
        norm += amp * w;
        amp *= 0.55;
        p *= 2.0;
    }
    return norm > 1.0e-5 ? total / norm : 0.0;
}

float seRidged3(vec3 q, float seed, float budget) {
    float total = 0.0;
    float norm = 0.0;
    float amp = 1.0;
    vec3 p = q * 2.0;
    for (int i = 0; i < 4; ++i) {
        const float w = clamp(budget - float(i), 0.0, 1.0);
        if (w <= 0.0) break;
        float n = seValueNoise3(p + vec3(seed * 0.17 + float(i) * 3.1), seed + float(i) * 19.0);
        float ridge = 1.0 - abs(n * 2.0 - 1.0);
        total += amp * w * ridge * ridge;
        norm += amp * w;
        amp *= 0.55;
        p *= 2.0;
    }
    return norm > 1.0e-5 ? clamp(total / norm, 0.0, 1.0) * 2.0 - 1.0 : 0.0;
}

SurfaceEffectVoronoi seVoronoi3(vec3 q, float seed, float jitter) {
    vec3 p = q * 2.0;
    vec3 base = floor(p);
    jitter = clamp(jitter, 0.0, 1.0);
    float f1 = 1.0e9;
    float f2 = 1.0e9;
    float best = 0.0;
    for (int z = 0; z < 2; ++z) {
        for (int y = 0; y < 2; ++y) {
            for (int x = 0; x < 2; ++x) {
                vec3 cell = base + vec3(float(x), float(y), float(z));
                vec3 j = vec3(seHash13(cell + vec3(seed + 1.7, 0.3, 0.9)),
                              seHash13(cell + vec3(0.5, seed + 4.3, 1.1)),
                              seHash13(cell + vec3(2.1, 0.7, seed + 7.1)));
                vec3 fp = cell + 0.5 + (j - 0.5) * jitter;
                float d = length(fp - p);
                if (d < f1) { f2 = f1; f1 = d; best = j.x; }
                else if (d < f2) f2 = d;
            }
        }
    }
    return SurfaceEffectVoronoi(f1, max(f2 - f1, 0.0), best);
}

vec3 seDomainWarp(vec3 q, float warp, float seed) {
    if (warp <= 1.0e-4) return q;
    vec3 w = vec3(seValueNoise3(q * 2.0 + vec3(seed * 0.11), seed + 3.0),
                  seValueNoise3(q * 2.0 + vec3(13.7, seed * 0.07 + 1.0, 2.0), seed + 17.0),
                  seValueNoise3(q * 2.0 + vec3(-7.1, seed * 0.05, 4.3), seed + 29.0));
    return q + (w * 2.0 - 1.0) * (warp * 0.18);
}

float sePointSegmentDistance(vec3 p, vec3 a, vec3 b) {
    vec3 pa = p - a;
    vec3 ba = b - a;
    float h = clamp(dot(pa, ba) / max(dot(ba, ba), 1.0e-8), 0.0, 1.0);
    return length(pa - ba * h);
}

float seSdBox(vec3 p, vec3 b) {
    vec3 q = abs(p) - b;
    return length(max(q, vec3(0.0))) + min(max(q.x, max(q.y, q.z)), 0.0);
}

float seSdTruncatedCone(vec3 p, float h, float r1, float r2) {
    float r = mix(r1, r2, clamp(p.y / (2.0 * h) + 0.5, 0.0, 1.0));
    float d = max(length(p.xz) - r, abs(p.y) - h);
    return d;
}

float sePrimitiveDistance(int maskType, vec3 p, vec4 shape) {
    float radius = max(shape.x, 1.0e-4);
    float lengthY = max(shape.y, 1.0e-4);
    float width = max(shape.z, 1.0e-4);
    float height = max(shape.w, 1.0e-4);
    if (maskType == SE_MASK_SPHERE) return length(p) - radius;
    if (maskType == SE_MASK_TORUS)
        return length(vec2(length(p.xz) - radius, p.y)) - width;
    if (maskType == SE_MASK_ROUNDED_BOX)
        return seSdBox(p, vec3(width, lengthY, height) * 0.5) - radius;
    if (maskType == SE_MASK_BOX)
        return seSdBox(p, vec3(width, lengthY, height) * 0.5);
    if (maskType == SE_MASK_CYLINDER)
        return max(length(p.xz) - radius, abs(p.y) - lengthY * 0.5);
    if (maskType == SE_MASK_CONE)
        return seSdTruncatedCone(p, lengthY * 0.5, radius, 0.0);
    if (maskType == SE_MASK_REPEATED_PRIMITIVE)
        return seSdBox(p, vec3(width, lengthY, height) * 0.25) - max(radius * 0.25, 0.001);
    float halfLen = lengthY * 0.5;
    float segRadius = maskType == SE_MASK_SEGMENT
        ? max(width * 0.5, radius * 0.05) : radius;
    return sePointSegmentDistance(p, vec3(0.0, -halfLen, 0.0),
                                  vec3(0.0, halfLen, 0.0)) - segRadius;
}

SurfaceEffectMaskSample seMaskEvaluate(
        int maskType, vec3 q, vec3 worldPos, vec3 normal, vec4 shape,
        vec4 mparams, vec4 mdirection, vec4 morientation, vec4 mextra,
        uint seed, float pixelQ) {
    SurfaceEffectMaskSample s;
    s.distance = -1.0;
    s.coverage = 1.0;
    s.gradient = 0.0;
    s.featureScale = 1.0;
    if (maskType == SE_MASK_NONE) return s;
    const float seedF = float(seed % 65521u);
    const float edge = max(mparams.w, 1.0e-4);
    const float threshold = clamp(mparams.z, 0.0, 1.0);
    const float repeat = max(mparams.x, 0.01);
    const float density = max(mparams.y, 0.0);
    const float variation = clamp(mextra.x, 0.0, 1.0);
    const float warp = clamp(mextra.y, 0.0, 4.0);
    const float lodFade = seLodFade(pixelQ, 0.5, mextra.z, mextra.w);

    if (maskType >= SE_MASK_SPHERE && maskType <= SE_MASK_REPEATED_PRIMITIVE) {
        vec3 cell = floor(q / repeat);
        vec3 local = (fract(q / repeat) - 0.5) * repeat;
        vec3 jitter = vec3(seCellHash01(cell, seedF, 1.0),
                           seCellHash01(cell, seedF, 2.0),
                           seCellHash01(cell, seedF, 3.0)) - 0.5;
        local -= jitter * (repeat * 0.35 * variation);
        float scale = 1.0 - 0.25 * variation * seCellHash01(cell, seedF, 4.0);
        float d = sePrimitiveDistance(maskType, local / max(scale, 0.25), shape) * scale;
        s.distance = d;
        s.featureScale = max(max(shape.x, max(shape.z, shape.w)) * scale, 0.01);
        s.coverage = seCoverageFromDistance(d, edge, pixelQ) *
                     seLodFade(pixelQ, s.featureScale, mextra.z, mextra.w);
        return s;
    }

    vec3 qw = seDomainWarp(q, warp, seedF);
    if (maskType == SE_MASK_VORONOI || maskType == SE_MASK_FRACTURE ||
        maskType == SE_MASK_WORLEY) {
        float jitter = maskType == SE_MASK_WORLEY ? 0.6 : 0.55 + 0.35 * variation;
        SurfaceEffectVoronoi v = seVoronoi3(qw, seedF, jitter);
        if (maskType == SE_MASK_WORLEY) {
            float field = 1.0 - clamp(v.f1, 0.0, 1.0);
            s.distance = threshold - field;
            s.coverage = smoothstep(threshold - edge, threshold + edge, field) *
                         lodFade * smoothstep(0.0, 0.25, density);
        } else {
            float width = max(edge, 0.01) * 1.5;
            float line = 1.0 - smoothstep(0.0, width, v.edge);
            if (maskType == SE_MASK_FRACTURE) {
                s.distance = threshold * 0.35 - line;
                s.coverage = smoothstep(0.0, edge, line) * lodFade *
                             smoothstep(0.0, 0.25, density);
            } else {
                float cellMask = 1.0 - smoothstep(threshold * 0.5,
                                                  threshold * 0.5 + edge, v.f1);
                float field = mix(v.hash, cellMask, 0.35);
                s.distance = threshold - field;
                s.coverage = smoothstep(threshold, threshold + edge, field) * lodFade;
            }
        }
        s.featureScale = 0.5;
        return s;
    }

    vec3 qa = qw;
    if (maskType == SE_MASK_ANISOTROPIC || maskType == SE_MASK_DIRECTIONAL) {
        vec3 d = seSafeNormalize(mdirection.xyz, vec3(1.0, 0.0, 0.0));
        qa *= mix(vec3(1.0), abs(d) * 3.0 + vec3(0.35), 0.5);
    }
    float n;
    if (maskType == SE_MASK_PERLIN) {
        n = seValueNoise3(qa * 4.0 + vec3(seedF), seedF) * 2.0 - 1.0;
    } else if (maskType == SE_MASK_RIDGED) {
        n = seRidged3(qa, seedF, seOctaveBudget(pixelQ));
    } else {
        n = seFbm3(qa, seedF, seOctaveBudget(pixelQ));
    }
    float field = clamp(0.5 + 0.5 * n, 0.0, 1.0);
    s.distance = threshold - field;
    s.coverage = seCoverageFromDistance(s.distance, edge, pixelQ) * lodFade;
    return s;
}

float seScratchCoverage(vec3 q, vec3 normal, vec3 dirW, vec4 params,
                        vec4 maskParams, vec4 maskExtra, uint seed,
                        float pixelQ, out float featureScale) {
    const float edge = max(params.z, 0.001);
    const float threshold = clamp(params.y, 0.0, 1.0);
    const float gate = clamp(maskParams.y * 0.45 + (0.5 - threshold) * 0.35,
                             0.02, 1.0);
    const float halfWidth = max(edge * 0.32, 0.006);
    const float soft = max(edge * 0.55, 0.008);
    const float var = clamp(maskExtra.x, 0.0, 1.0);
    const float seedF = float(seed % 65521u);
    float best = 0.0;
    for (int pass = 0; pass < 2; ++pass) {
        vec3 coord = pass == 0 ? q : q * 2.37 + vec3(3.1, 7.7, 1.3);
        float passGate = gate * (pass == 0 ? 1.0 : 0.9);
        float passHalf = halfWidth * (pass == 0 ? 1.0 : 0.65);
        float passSoft = soft * (pass == 0 ? 1.0 : 0.7);
        vec3 cell = floor(coord);
        vec3 f = fract(coord) - 0.5;
        float h0 = seCellHash01(cell, seedF + float(pass) * 31.0, 0.0);
        if (h0 > passGate) continue;
        float h1 = seCellHash01(cell, seedF + float(pass) * 31.0, 1.0);
        float h2 = seCellHash01(cell, seedF + float(pass) * 31.0, 2.0);
        float h3 = seCellHash01(cell, seedF + float(pass) * 31.0, 3.0);
        vec3 T = seSafeNormalize(cross(normal, abs(normal.y) < 0.9 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0)),
                                 vec3(1.0, 0.0, 0.0));
        vec3 B = normalize(cross(normal, T));
        vec3 dT = seSafeNormalize(dirW, T);
        float ang = atan(dot(dT, B), dot(dT, T)) + (h1 - 0.5) * 6.283185 * var;
        vec3 dir = normalize(T * cos(ang) + B * sin(ang));
        vec2 center = (vec2(h2, h3) - 0.5) * 0.3;
        vec2 f2 = vec2(dot(f, T), dot(f, B));
        vec2 axis = vec2(dot(dir, T), dot(dir, B));
        float h = clamp(dot(f2 - center, axis) / max(dot(axis, axis), 1e-6) * 0.5 + 0.5, 0.0, 1.0);
        float len = (0.28 + 0.48 * h3) * 0.55;
        float d = length(f2 - center - axis * len * (h * 2.0 - 1.0));
        float line = 1.0 - smoothstep(passHalf, passHalf + passSoft, d);
        best = max(best, line * (pass == 0 ? 1.0 : 0.75));
    }
    featureScale = max(1.0 / 2.37, halfWidth * 2.0);
    return clamp(best * seLodFade(pixelQ, featureScale, maskExtra.z, maskExtra.w), 0.0, 1.0);
}

// Unified pattern coverage for geometry and appearance layers. All effect
// types share one compact set of noise evaluations; the type selects the
// shaping formula, threshold and feature scale.
float sePatternCoverage(int li, vec3 q, vec3 geomNormal, float pixelQ,
                        out float featureScale) {
    const int type = int(surfaceEffectLayers[li].info.x);
    const float seedF = float(surfaceEffectLayers[li].info.z % 65521u);
    const vec4 params = surfaceEffectLayers[li].params;
    const vec4 direction = surfaceEffectLayers[li].direction;
    const vec4 orientation = surfaceEffectLayers[li].orientation;
    const vec4 maskParams = surfaceEffectLayers[li].maskParams;
    const vec4 maskExtra = surfaceEffectLayers[li].maskExtra;
    const float threshold = clamp(params.y, 0.0, 1.0);
    const float edge = max(params.z, 0.004);
    const vec3 n = seSafeNormalize(geomNormal, vec3(0.0, 1.0, 0.0));
    const float warp = clamp(orientation.w, 0.0, 4.0);
    const float budget = seOctaveBudget(pixelQ);
    featureScale = 0.5;
    if (type == SE_TYPE_SCRATCHES)
        return seScratchCoverage(q, n, direction.xyz, params, maskParams,
                                 maskExtra, surfaceEffectLayers[li].info.z,
                                 pixelQ, featureScale);
    if (type == SE_TYPE_POLISH || type == SE_TYPE_GRAPH ||
        type == SE_TYPE_MATERIAL_LAYER || type == SE_TYPE_SMOOTH_SDF)
        return 1.0;
    vec3 qw = seDomainWarp(q, warp, seedF);
    float f = seFbm3(qw, seedF, budget);
    float r = 0.0;
    if (type == SE_TYPE_RUST || type == SE_TYPE_CORROSION ||
        type == SE_TYPE_DIRT || type == SE_TYPE_MOSS ||
        type == SE_TYPE_EROSION) {
        r = seRidged3(qw * 1.3 + vec3(2.1, 5.3, 8.1), seedF + 7.0, budget);
    }
    SurfaceEffectVoronoi v;
    if (type == SE_TYPE_CRACKS || type == SE_TYPE_EROSION ||
        type == SE_TYPE_PORES || type == SE_TYPE_CHIPS ||
        type == SE_TYPE_CORROSION || type == SE_TYPE_LICHEN ||
        type == SE_TYPE_PAINTWEAR || type == SE_TYPE_MINERAL) {
        float vscale = (type == SE_TYPE_EROSION || type == SE_TYPE_CORROSION) ? 0.83 : 1.2;
        v = seVoronoi3(qw * vscale, seedF + 3.0, 0.62);
    }
    float lo = threshold;
    float field = 0.5 + 0.5 * f;
    if (type == SE_TYPE_RUST || type == SE_TYPE_CORROSION) {
        field = 0.5 + 0.28 * f + 0.22 * r;
        if (type == SE_TYPE_CORROSION)
            field = field * 0.78 + 0.22 * (1.0 - clamp(v.edge * 2.0, 0.0, 1.0));
    } else if (type == SE_TYPE_DIRT) {
        field = (0.5 + 0.35 * f + 0.15 * r) * clamp(0.55 + 0.45 * n.y, 0.15, 1.0);
    } else if (type == SE_TYPE_MOSS || type == SE_TYPE_LICHEN) {
        float bias = clamp(0.55 + 0.45 * n.y, 0.2, 1.0);
        field = ((type == SE_TYPE_LICHEN)
            ? 0.35 + 0.35 * v.hash + 0.25 * (0.5 + 0.5 * f)
            : 0.5 + 0.32 * f + 0.16 * r) * bias;
    } else if (type == SE_TYPE_GRAIN) {
        lo = threshold * 0.4;
        featureScale = 0.3;
    } else if (type == SE_TYPE_EROSION) {
        field = 0.5 + 0.34 * f + 0.18 * r - 0.10 * (1.0 - clamp(v.f1, 0.0, 1.0));
        featureScale = 0.45;
    } else if (type == SE_TYPE_WEATHERING) {
        vec3 dir = seSafeNormalize(direction.xyz, vec3(1.0, 0.0, 0.0));
        field = 0.5 + 0.5 * f * (0.75 + 0.25 * abs(dot(n, dir)));
    } else if (type == SE_TYPE_PAINTWEAR) {
        float crack = 1.0 - smoothstep(0.0, max(edge * 0.7, 0.01), v.edge);
        field = 0.5 + 0.35 * f + 0.2 * crack;
        featureScale = 0.45;
    } else if (type == SE_TYPE_MINERAL) {
        field = v.hash * (0.55 + 0.45 * (1.0 - clamp(v.f1, 0.0, 1.0)));
        featureScale = 0.35;
    } else if (type == SE_TYPE_CRACKS) {
        float width = max(edge * 0.9, 0.012);
        float line = 1.0 - smoothstep(0.0, width, v.edge);
        float branch = smoothstep(0.55, 0.85, v.hash) *
                       (1.0 - smoothstep(0.0, width * 1.5, v.f1));
        float val = max(line, branch * 0.72);
        featureScale = max(1.0 / 2.13, width);
        float cov = smoothstep(threshold * 0.35, threshold * 0.35 + edge, val);
        return clamp(cov * seLodFade(pixelQ, featureScale, maskExtra.z, maskExtra.w), 0.0, 1.0);
    } else if (type == SE_TYPE_PORES) {
        float radius = mix(0.42, 0.16, threshold) * max(maskParams.y, 0.1);
        float cov = 1.0 - smoothstep(radius, radius + edge, v.f1);
        featureScale = 0.35;
        return clamp(cov * seLodFade(pixelQ, 0.35, maskExtra.z, maskExtra.w), 0.0, 1.0);
    } else if (type == SE_TYPE_CHIPS) {
        float cov = smoothstep(threshold, threshold + edge, v.hash) *
                    (1.0 - smoothstep(0.42, 0.5, v.edge));
        return clamp(cov * seLodFade(pixelQ, 0.5, maskExtra.z, maskExtra.w), 0.0, 1.0);
    }
    float cov = smoothstep(lo, lo + edge, field);
    return clamp(cov * seLodFade(pixelQ, featureScale, maskExtra.z, maskExtra.w),
                 0.0, 1.0);
}

#endif // SURFACE_EFFECT_MASK_CORE_GLSL
