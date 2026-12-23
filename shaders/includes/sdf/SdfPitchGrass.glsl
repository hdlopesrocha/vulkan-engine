#ifndef SDF_PITCH_GRASS_GLSL
#define SDF_PITCH_GRASS_GLSL

// Dedicated football-pitch SDF grass primitive (SDF_PRIM_PITCH_GRASS = 14):
//
//   * dense mown turf: every small rectangular cell (requested ~12.5 cm)
//     repeats 48 deterministic curved, tapered round-cone blades (25-45 mm
//     tall, 3-5 mm wide at the root) via low-discrepancy root distribution;
//     the union is evaluated one cell at a time and bounded by the current
//     cell plant box and the distance to neighbour cells, so sphere tracing
//     stays conservative without arrays or geometry.
//   * painted flat turf base: an exact thin slab below local y=0 whose top
//     face is the painted pitch surface. Analytic football markings are
//     evaluated in pitch-local metres (touchlines, goal lines, halfway line,
//     centre circle/spot, 16.5 x 40.32 m penalty areas, 5.5 x 18.32 m
//     six-yard areas, 11 m penalty spots, 9.15 m penalty arcs outside the
//     box and 1 m corner arcs) with soft edges and deterministic wear.
//   * mowing stripes, green variation, root-to-tip shading, subtle wind
//     lean/sway and distance LOD (blades shrink/fade between lodNear and
//     lodFar; beyond lodFar only the painted base is evaluated).
//
// Parameter packing (CPU twin: src/geometry/sdf/types/SdfPitchGrass.hpp/.cpp):
//   params0 = (halfExtentX, halfExtentZ, maxBladeLength, requestedCellSize)
//   params1.x = maxBladeRadius (= bladeWidthMax / 2)
//   params1.y = byte record: bladesPerCell, coverage, minLenFrac, minWidthFrac
//   params1.z = byte record: stripeWidth/0.05, greenVar/0.5,
//               lineWidth/0.002, lineWear
//   params1.w = byte record: windMaxLean/0.005, windGain/0.0005,
//               lodNear/0.5, lodFar
// Packed records are read with floatBitsToUint (CPU uses std::bit_cast).
//
// Material mapping:
//   baseColor.rgb = light stripe green, emission.rgb = dark stripe green,
//   density/absorption/scattering = line paint RGB, roughness = turf.

#ifndef SDF_PRIM_PITCH_GRASS
#define SDF_PRIM_PITCH_GRASS 14u
#endif

const float PITCH_GRASS_SLAB_THICKNESS = 0.02;
const float PITCH_GRASS_SPOT_RADIUS = 0.15;
const float PITCH_GRASS_MAX_CURVE = 0.22;

struct PitchGrassParams {
    float halfX;
    float halfZ;
    float maxH;
    float cell;
    float radiusMax;
    int blades;
    float coverage;
    float minLenFrac;
    float minWidthFrac;
    float stripeWidth;
    float greenVar;
    float lineWidth;
    float lineWear;
    float windMaxLean;
    float windGain;
    float lodNear;
    float lodFar;
};

PitchGrassParams pitchGrassParams(vec4 p0, vec4 p1) {
    PitchGrassParams pr;
    pr.halfX = max(p0.x, 0.05);
    pr.halfZ = max(p0.y, 0.05);
    pr.maxH = max(p0.z, 0.005);
    pr.cell = max(p0.w, 0.02);
    pr.radiusMax = max(p1.x, 0.0002);
    uint ry = floatBitsToUint(p1.y);
    uint rz = floatBitsToUint(p1.z);
    uint rw = floatBitsToUint(p1.w);
    pr.blades = clamp(int(ry & 255u), 0, 64);
    pr.coverage = float((ry >> 8u) & 255u) / 255.0;
    pr.minLenFrac = float((ry >> 16u) & 255u) / 255.0;
    pr.minWidthFrac = float((ry >> 24u) & 255u) / 255.0;
    pr.stripeWidth = max(float(rz & 255u) * 0.05, 0.05);
    pr.greenVar = float((rz >> 8u) & 255u) / 255.0 * 0.5;
    pr.lineWidth = max(float((rz >> 16u) & 255u) * 0.002, 0.01);
    pr.lineWear = float((rz >> 24u) & 255u) / 255.0;
    pr.windMaxLean = float(rw & 255u) * 0.005;
    pr.windGain = float((rw >> 8u) & 255u) * 0.0005;
    pr.lodNear = float((rw >> 16u) & 255u) * 0.5;
    pr.lodFar = max(float((rw >> 24u) & 255u), pr.lodNear + 1.0);
    return pr;
}

// Wind falloff scalars for the shared per-instance wind resolver.
void sdfPitchGrassWind(vec4 p1, out float maxLean, out float gain) {
    uint rw = floatBitsToUint(p1.w);
    maxLean = float(rw & 255u) * 0.005;
    gain = float((rw >> 8u) & 255u) * 0.0005;
}

// Exact box distance to the thin turf slab (top face at local y=0).
float sdPitchGrassBase(vec3 p, float halfX, float halfZ) {
    vec3 hs = vec3(halfX, PITCH_GRASS_SLAB_THICKNESS * 0.5, halfZ);
    vec3 q = abs(p - vec3(0.0, -hs.y, 0.0)) - hs;
    return length(max(q, 0.0)) + min(max(q.x, max(q.y, q.z)), 0.0);
}

// Capped tapered-segment lower bound (conservative, 1-Lipschitz-safe): unlike
// the infinite-line sdfVegTaper used by the wild meadow builder, the axis
// projection is clamped so each blade ends at its authored length with a
// rounded cap; the cos-slope factor keeps the cone side distance safe.
float sdfPitchTaper(vec3 p, vec3 a, vec3 b, float r0, float r1) {
    vec3 ba = b - a;
    float l2 = dot(ba, ba);
    if (l2 < 1.0e-12) return length(p - a) - max(r0, r1);
    vec3 pa = p - a;
    float t = clamp(dot(pa, ba) / l2, 0.0, 1.0);
    float radial = length(pa - ba * t);
    float r = mix(r0, r1, t);
    float slope = (r1 - r0) * inversesqrt(l2);
    return (radial - r) * inversesqrt(1.0 + slope * slope);
}

// Two-segment curved blade rooted at `root`, growing along `up`, bending
// along horizontal `bend` (|bend| = 1) by curve * h. The blade is a union of
// two capped tapered round cones with a pointed but finite tip.
float sdPitchBlade(vec3 p, vec3 root, vec3 up, float h, float radius,
                   float tipFrac, float curve, vec2 bend) {
    float hh = max(h, 1.0e-4);
    vec3 bd = vec3(bend.x, 0.0, bend.y);
    vec3 mid = root + up * (hh * 0.5) + bd * (curve * hh * 0.35);
    vec3 tip = root + up * hh + bd * (curve * hh);
    float r0 = max(radius, 1.0e-5);
    float r1 = mix(r0, r0 * tipFrac, 0.5);
    float r2 = max(r0 * tipFrac, 1.0e-5);
    float d = sdfPitchTaper(p, root, mid, r0, r1);
    return min(d, sdfPitchTaper(p, mid, tip, r1, r2));
}

float sdPitchGrassPatch(vec3 p, vec4 p0, vec4 p1, float seed, float time,
                        float lodT, vec2 windDir, float windAmp) {
    PitchGrassParams pr = pitchGrassParams(p0, p1);
    const vec2 halfExtent = vec2(pr.halfX, pr.halfZ);
    // Plant vertical range: rooted round caps reach slightly below y=0 (the
    // turf slab covers that) and the pointed tip cap reaches maxH + radius.
    const float plantTop = pr.maxH + pr.radiusMax;

    // Conservative bounding box of slab + blades for points outside the
    // pitch rectangle (never a zero-valued slab at the edge).
    vec2 outsideXZ = max(abs(p.xz) - halfExtent, vec2(0.0));
    if (outsideXZ.x > 0.0 || outsideXZ.y > 0.0) {
        vec3 bc = vec3(0.0,
                       0.5 * (plantTop - PITCH_GRASS_SLAB_THICKNESS), 0.0);
        vec3 bh = vec3(pr.halfX,
                       0.5 * (plantTop + PITCH_GRASS_SLAB_THICKNESS),
                       pr.halfZ);
        vec3 qb = abs(p - bc) - bh;
        return length(max(qb, 0.0)) +
               min(max(qb.x, max(qb.y, qb.z)), 0.0);
    }

    const float baseD = sdPitchGrassBase(p, pr.halfX, pr.halfZ);
    // Far LOD: blades have shrunk/faded out; the painted turf base is the
    // whole field out there.
    if (lodT >= pr.lodFar) return baseD;

    const float fullX = 2.0 * pr.halfX;
    const float fullZ = 2.0 * pr.halfZ;
    const float gridNx = max(ceil(fullX / pr.cell - 1.0e-4), 1.0);
    const float gridNz = max(ceil(fullZ / pr.cell - 1.0e-4), 1.0);
    const vec2 cellSize = vec2(fullX / gridNx, fullZ / gridNz);
    const vec2 halfCell = 0.5 * cellSize;
    const float margin = max(min(cellSize.x, cellSize.y) * 0.02, 0.0008);

    vec2 g = floor((p.xz + halfExtent) / cellSize);
    g = clamp(g, vec2(0.0), vec2(gridNx - 1.0, gridNz - 1.0));
    vec2 cellCenter = -halfExtent + (g + 0.5) * cellSize;
    vec3 q = vec3(p.x - cellCenter.x, p.y, p.z - cellCenter.y);

    // Conservative lower bound to every neighbouring cell's plant: every
    // blade is inscribed in its own cell eroded by `margin`, so the nearest
    // neighbour plant is at least horizontal edge distance + margin away and
    // vertically outside [0, maxH].
    float edgeDist = min(halfCell.x - abs(q.x), halfCell.y - abs(q.z));
    float vDist = max(max(-p.y, p.y - plantTop), 0.0);
    float neighbour = length(vec2(max(edgeDist, 0.0) + margin, vDist));

    // Current-cell plant envelope box (the cell plant is inscribed in the
    // cell eroded by `margin`, y in [0, plantTop]).
    vec3 envHalf = vec3(max(halfCell.x - margin, 0.0001),
                        0.5 * plantTop,
                        max(halfCell.y - margin, 0.0001));
    vec3 envQ = abs(q - vec3(0.0, 0.5 * plantTop, 0.0)) - envHalf;
    float envD = length(max(envQ, 0.0)) +
                 min(max(envQ.x, max(envQ.y, envQ.z)), 0.0);
    // Skip the blade loop when the sample is clearly outside the cell plant
    // box: envD is a conservative lower bound for that cell's plant.
    if (envD > 0.008) {
        return min(baseD, min(envD, neighbour));
    }

    float seedMod = mod(abs(seed), 997.0);
    float cellSeed = g.x * 73.13 + g.y * 179.71 + seedMod * 131.7;
    float occ = sdfVegHash1(cellSeed + 1.1);
    float cellD = 1.0e5;
    if (occ <= clamp(pr.coverage, 0.0, 1.0)) {
        float lodBlend = clamp((lodT - pr.lodNear) /
                               max(pr.lodFar - pr.lodNear, 1.0), 0.0, 1.0);
        float sinLean = sin(clamp(pr.windMaxLean, 0.0, 1.2));
        float maxLateral =
            (PITCH_GRASS_MAX_CURVE + sinLean) * pr.maxH + pr.radiusMax;
        vec2 rootMax = max(halfCell - vec2(margin) - vec2(maxLateral), vec2(0.0));
        vec2 windDirN = (dot(windDir, windDir) > 1.0e-8)
            ? normalize(windDir) : vec2(1.0, 0.0);
        vec3 up = sdfVegLeanedUp(windDir, windAmp);
        int count = clamp(pr.blades, 0, 64);
        for (int i = 0; i < 64; ++i) {
            if (i >= count) break;
            float fi = float(i) + cellSeed * 37.0;
            vec2 hRoot = sdfVegHash2(fi + 3.1);
            vec2 hShape = sdfVegHash2(fi + 17.3);
            float hKeep = sdfVegHash1(fi + 29.9);
            float bladeKeep = 1.0;
            if (lodBlend > 0.0) {
                float keep = (1.0 - lodBlend) * 1.20 - hKeep * 0.85;
                bladeKeep = smoothstep(0.0, 0.18, keep);
            }
            if (bladeKeep <= 0.002) continue;
            // Low-discrepancy sequence fills the cell evenly with
            // deterministic per-cell/per-blade variation (no visible grid).
            vec2 seq = fract(vec2(float(i) * 0.61803398875,
                                  float(i) * 0.32471795724) +
                             hRoot * 0.37 + g * vec2(0.173, 0.311));
            vec2 rootXZ = (seq * 2.0 - 1.0) * rootMax;
            vec3 root = vec3(rootXZ.x, 0.0, rootXZ.y);
            float bladeH =
                pr.maxH * mix(pr.minLenFrac, 1.0, hShape.x) * bladeKeep;
            float radius = max(pr.radiusMax *
                                   mix(pr.minWidthFrac, 1.0,
                                       sdfVegHash1(fi + 41.7)),
                               0.0004) * bladeKeep;
            if (bladeH < 0.002 || radius < 0.0002) continue;
            float tipFrac = 0.16 + 0.10 * fract(hShape.y * 3.7);
            float ang = hShape.y * 6.28318530718;
            vec2 bendDir = vec2(cos(ang), sin(ang)) +
                           windDirN * (0.35 + 0.35 * clamp(windAmp * 4.0, 0.0, 1.0));
            float bl = length(bendDir);
            bendDir = (bl > 1.0e-4) ? bendDir / bl : vec2(1.0, 0.0);
            float curve = (0.05 + 0.17 * sdfVegHash1(fi + 53.1));
            float sway = sin(time * 1.7 + fi * 1.3 + rootXZ.x * 17.0);
            curve *= (0.85 + 0.15 * sway) * (0.75 + 0.25 * bladeKeep);
            cellD = min(cellD,
                        sdPitchBlade(q, root, up, bladeH, radius, tipFrac,
                                     curve, bendDir));
        }
    }
    return min(baseD, min(cellD, neighbour));
}

// ── Analytic football markings / mowing stripes ─────────────────────────────
float sdfPitchSegment2D(vec2 p, vec2 a, vec2 b) {
    vec2 pa = p - a;
    vec2 ba = b - a;
    float h = clamp(dot(pa, ba) / max(dot(ba, ba), 1.0e-12), 0.0, 1.0);
    return length(pa - ba * h);
}

float sdfPitchStripe(float x, float halfX, float stripeWidth) {
    float phase = (x + halfX) / max(stripeWidth, 0.05);
    return mod(floor(phase), 2.0);
}

float sdfPitchLineMask(float x, float z, PitchGrassParams pr, float seed) {
    const float halfL = pr.halfX;
    const float halfW = pr.halfZ;
    float d = 1.0e5;
    d = min(d, sdfPitchSegment2D(vec2(x, z), vec2(-halfL, halfW),
                                 vec2(halfL, halfW)));
    d = min(d, sdfPitchSegment2D(vec2(x, z), vec2(-halfL, -halfW),
                                 vec2(halfL, -halfW)));
    d = min(d, sdfPitchSegment2D(vec2(x, z), vec2(halfL, -halfW),
                                 vec2(halfL, halfW)));
    d = min(d, sdfPitchSegment2D(vec2(x, z), vec2(-halfL, -halfW),
                                 vec2(-halfL, halfW)));
    d = min(d, sdfPitchSegment2D(vec2(x, z), vec2(0.0, -halfW),
                                 vec2(0.0, halfW)));
    d = min(d, abs(length(vec2(x, z)) - 9.15));
    for (int end = 0; end < 2; ++end) {
        float sgn = (end == 0) ? 1.0 : -1.0;
        float goalX = sgn * halfL;
        float penFrontX = sgn * (halfL - 16.5);
        float sixFrontX = sgn * (halfL - 5.5);
        d = min(d, sdfPitchSegment2D(vec2(x, z), vec2(penFrontX, -20.16),
                                     vec2(penFrontX, 20.16)));
        d = min(d, sdfPitchSegment2D(vec2(x, z), vec2(penFrontX, -20.16),
                                     vec2(goalX, -20.16)));
        d = min(d, sdfPitchSegment2D(vec2(x, z), vec2(penFrontX, 20.16),
                                     vec2(goalX, 20.16)));
        d = min(d, sdfPitchSegment2D(vec2(x, z), vec2(sixFrontX, -9.16),
                                     vec2(sixFrontX, 9.16)));
        d = min(d, sdfPitchSegment2D(vec2(x, z), vec2(sixFrontX, -9.16),
                                     vec2(goalX, -9.16)));
        d = min(d, sdfPitchSegment2D(vec2(x, z), vec2(sixFrontX, 9.16),
                                     vec2(goalX, 9.16)));
        float spotX = sgn * (halfL - 11.0);
        float spotR = length(vec2(x - spotX, z));
        bool outsideBox = (end == 0) ? (x <= halfL - 16.5)
                                     : (x >= -(halfL - 16.5));
        if (outsideBox) d = min(d, abs(spotR - 9.15));
    }
    for (int cx = 0; cx < 2; ++cx) {
        float sx = (cx == 0) ? 1.0 : -1.0;
        for (int cz = 0; cz < 2; ++cz) {
            float sz = (cz == 0) ? 1.0 : -1.0;
            vec2 r = vec2(x - sx * halfL, z - sz * halfW);
            if (sx * r.x <= 0.0 && sz * r.y <= 0.0) {
                d = min(d, abs(length(r) - 1.0));
            }
        }
    }
    float halfLine = pr.lineWidth * 0.5;
    const float edge = 0.004;
    float mask = 1.0 - smoothstep(halfLine - edge, halfLine + edge, d);
    float centerSpot = length(vec2(x, z));
    float penSpot1 = length(vec2(x - (halfL - 11.0), z));
    float penSpot2 = length(vec2(x + (halfL - 11.0), z));
    float spotD = min(centerSpot, min(penSpot1, penSpot2));
    mask = max(mask, 1.0 - smoothstep(PITCH_GRASS_SPOT_RADIUS - edge,
                                      PITCH_GRASS_SPOT_RADIUS + edge,
                                      spotD));
    float grain = sdfVegHash1(floor(x * 180.0) * 13.7 +
                              floor(z * 180.0) * 71.3 + seed * 0.17);
    float wearPatch = sdfVegHash1(floor(x * 29.0) * 7.3 +
                              floor(z * 29.0) * 39.1 + seed * 0.31);
    float wearAmount = pr.lineWear * smoothstep(0.45, 0.85, wearPatch) *
                       (0.55 + 0.45 * grain);
    mask *= 1.0 - 0.55 * wearAmount;
    mask *= 1.0 - 0.12 * pr.lineWear * grain;
    return clamp(mask, 0.0, 1.0);
}

// Shading colour (green stripes + variation + root/tip gradient + white line
// paint with wear). `paintOut` feeds the roughness/ specular paint mix.
vec3 sdfVegPitchGrassColor(vec3 qLocal, SdfDefinition def, SdfInstance inst,
                           SdfMaterial mat, vec3 foliageTint,
                           float foliageStrength, out float paintOut) {
    PitchGrassParams pr = pitchGrassParams(def.params0, def.params1);
    float strike = sdfPitchStripe(qLocal.x, pr.halfX, pr.stripeWidth);
    vec3 greenA = max(mat.baseColor.rgb, vec3(0.0));
    vec3 greenB = max(mat.emission.rgb, vec3(0.0));
    vec3 col = mix(greenA, greenB, strike);
    float v1 = sdfVegHash1(floor(qLocal.x * 0.5) * 13.7 +
                           floor(qLocal.z * 0.5) * 57.3 + inst.seed * 0.13);
    float v2 = sdfVegHash1(floor(qLocal.x * 4.0) * 7.1 +
                           floor(qLocal.z * 4.0) * 19.3 + inst.seed * 0.27);
    float variation = (v1 * 0.55 + v2 * 0.45) * 2.0 - 1.0;
    col *= 1.0 + pr.greenVar * variation;
    float fine = sdfVegHash1(floor(qLocal.x * 180.0) * 3.1 +
                             floor(qLocal.z * 180.0) * 11.7 +
                             inst.seed * 0.07);
    col *= 0.94 + 0.12 * fine;
    float hN = clamp(qLocal.y / max(pr.maxH, 0.01), 0.0, 1.0);
    col *= mix(vec3(0.62, 0.72, 0.58), vec3(1.10, 1.08, 0.92),
               smoothstep(0.0, 0.9, hN));
    vec3 greenCol = sdfVegSeasonTint(col, foliageTint, foliageStrength);
    float paint = sdfPitchLineMask(qLocal.x, qLocal.z, pr, inst.seed);
    vec3 paintCol =
        vec3(max(mat.density, 0.0), max(mat.absorption, 0.0),
             max(mat.scattering, 0.0));
    paintCol *= 0.92 + 0.08 * fine;
    paintOut = paint;
    return mix(greenCol, paintCol, paint);
}

#endif // SDF_PITCH_GRASS_GLSL
