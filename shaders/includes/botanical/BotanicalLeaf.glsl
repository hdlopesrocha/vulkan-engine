#ifndef BOTANICAL_LEAF_GLSL
#define BOTANICAL_LEAF_GLSL

// Shared procedural leaf morphology SDF + shading helpers. Shape code:
//   1 elliptic, 2 lanceolate, 3 ovate, 4 cordate, 5 lobed, 6 serrated,
//   7 needle, 8 scale, 9 triangular, 10 palmate.
// All shapes use the same compact local frame: x along leaf length in [-0.5,0.5]
// (0 = petiole base, +0.5 = tip), z across width, y thickness.
// Surface detail/margins are shading; the conservative SDF remains a stable
// flattened ellipsoid/lobe bound so sphere tracing never oversteps.

float botanicalLeafWidth(float t, float shapeCode, float shapePower,
                         float lobeCount, float lobeDepth) {
    float u = clamp(t, 0.0, 1.0);
    if (u <= 0.0 || u >= 1.0) return 0.0;
    float e = 1.0 - u;
    float p = max(shapePower, 0.15);
    float w;
    if (shapeCode == 2.0) { // lanceolate
        w = pow(max(u, 0.0), 0.55 * p) * pow(max(e, 0.0), 0.85 * p) * 2.55;
    } else if (shapeCode == 3.0) { // ovate
        w = pow(max(u, 0.0), 0.45 * p) * pow(max(e, 0.0), 1.10 * p) * 2.55;
    } else if (shapeCode == 4.0) { // cordate
        w = pow(max(u, 0.0), 0.34 * p) * pow(max(e, 0.0), 0.92 * p) *
            (1.0 + 0.30 * sin(3.14159265 * u)) * 2.30;
    } else if (shapeCode == 5.0 || shapeCode == 10.0) { // lobed / palmate
        float baseW = pow(max(sin(3.14159265 * u), 0.0), p);
        float wave = cos(6.2831853 * max(1.0, lobeCount) * (u - 0.5));
        w = clamp(baseW * (1.0 + lobeDepth * 0.45 * wave), 0.0, 1.0);
    } else if (shapeCode == 6.0) { // serrated elliptic
        w = pow(max(sin(3.14159265 * u), 0.0), p) *
            (0.96 + 0.04 * sin(u * 6.2831853 * 4.0));
    } else if (shapeCode == 7.0) { // needle
        w = clamp(pow(max(sin(3.14159265 * u), 0.0), 0.12) *
                  (1.0 - 0.15 * u), 0.0, 1.0);
    } else if (shapeCode == 8.0) { // scale
        w = clamp(pow(max(u, 0.0), 0.35) * pow(max(e, 0.0), 0.45) * 1.85,
                  0.0, 1.0);
    } else if (shapeCode == 9.0) { // triangular / deltoid
        w = clamp(pow(max(u, 0.0), 0.22) * pow(max(e, 0.0), 0.85) * 1.70,
                  0.0, 1.0);
    } else { // elliptic
        w = pow(max(sin(3.14159265 * u), 0.0), p);
    }
    if (shapeCode == 4.0) w *= 1.0 - 0.35 * exp(-u * 14.0);
    return clamp(w, 0.0, 1.0);
}

float botanicalLeafMargin(vec3 local, float t, float marginType,
                          float marginDepth, float marginFreq) {
    if (marginType < 0.5 || marginDepth <= 0.0) return 0.0;
    float u = clamp(t, 0.0, 1.0);
    float teeth = abs(sin(u * 3.14159265 * max(2.0, marginFreq * 0.5)));
    if (marginType < 1.5) return marginDepth * teeth;                 // serrate
    if (marginType < 2.5) return marginDepth * pow(teeth, 0.65);      // dentate
    if (marginType < 3.5) {                                            // undulate
        return marginDepth * (0.5 + 0.5 * sin(u * 6.2831853 *
                                             max(1.0, marginFreq * 0.22)));
    }
    if (marginType < 4.5) return marginDepth * 0.35 * teeth;           // ciliate
    return marginDepth * (0.35 + 0.65 * u);                            // rolled
}

float botanicalLeafSdf(vec3 q, float major, float minor, float thick,
                       float shapeCode, float marginType, float marginDepth,
                       float marginFreq, float lobeCount, float lobeDepth,
                       out float tOut) {
    // q.x along length [-major, major], q.z across width, q.y thickness.
    float t = clamp(q.x / max(major * 2.0, 1e-4) + 0.5, 0.0, 1.0);
    tOut = t;
    float w = botanicalLeafWidth(t, shapeCode, 1.0, lobeCount, lobeDepth);
    float margin = botanicalLeafMargin(q, t, marginType, marginDepth,
                                       marginFreq);
    float edge = max(w + margin * 0.15, 0.02);
    float widthScale = shapeCode == 7.0 ? 0.16 : (shapeCode == 8.0 ? 0.55 : 1.0);
    float rz = minor * widthScale * edge;
    float ry = max(thick * (0.55 + 0.45 * (1.0 - abs(t - 0.5) * 2.0)), 0.002);
    // Conservative tapered leaf slab bound; exact silhouette is refined in
    // shading/material path, keeping sphere tracing Lipschitz-safe.
    float dx = max(abs(q.x) - major, 0.0);
    float dz = max(abs(q.z) - rz, 0.0);
    float dy = max(abs(q.y) - ry, 0.0);
    return length(vec3(dx, dy, dz)) - min(min(rz, ry), major * 0.08);
}

vec3 botanicalLeafVeinColor(vec3 base, vec3 veinColor, float t, float shapeCode,
                            float veinVisibility, float across) {
    if (veinVisibility <= 0.01) return base;
    float midrib = exp(-abs(across) * 28.0) * (1.0 - smoothstep(0.92, 1.0, t));
    float side = abs(sin((t * 14.0 + abs(across) * 0.8) * 3.14159265));
    side = pow(1.0 - side, 7.0) * smoothstep(0.06, 0.4, t) *
           (shapeCode == 7.0 || shapeCode == 8.0 ? 0.0 : 1.0);
    return mix(base, veinColor, clamp((midrib * 0.8 + side * 0.42) *
                                     veinVisibility, 0.0, 0.85));
}

vec3 botanicalLeafSurfaceColor(vec3 upper, vec3 lower, float frontFacing,
                               float t, float drying, vec3 seasonTint) {
    vec3 base = frontFacing > 0.0 ? upper : lower;
    vec3 col = mix(base, lower, (1.0 - smoothstep(0.0, 0.25, t)) * 0.12);
    col = mix(col, vec3(0.38, 0.26, 0.12), clamp(drying, 0.0, 1.0) * 0.72);
    col *= mix(vec3(1.0), seasonTint, 0.35);
    return clamp(col, vec3(0.0), vec3(1.0));
}

#endif // BOTANICAL_LEAF_GLSL
