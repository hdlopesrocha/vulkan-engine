#ifndef SDF_VEGETATION_GLSL
#define SDF_VEGETATION_GLSL

// Wind-reactive SDF vegetation primitives (SDF_PRIM_GRASS / SDF_PRIM_LEAF_CLUSTER):
//
//   * GRASS is a finite patch whose plant clumps are placed by SDF domain
//     repetition over a world-space cell grid (~0.8 m cells). Each cell
//     deterministically selects an empty slot, one of four grass clump
//     variants, a flower or a small broad-leaf plant. The union is evaluated one cell at a time: the
//     returned field is min(cellPlant, cellBoundary), a conservative lower
//     bound for the repeated field because every plant is inscribed in its
//     own cell.
//   * LEAF_CLUSTER is a tree-crown volume filled by repeated 3D leaf cells.
//     Near the camera individual leaf ellipsoids inside the current cell are
//     evaluated; beyond the fade band the crown envelope becomes a smooth
//     conservative impostor, blended with an offset surface so the near/far
//     hand-off does not pop.
//
// Both primitives sample the shared wind field once per instance (cached by
// the caller in SdfRenderer.frag) and lean their local up axis downwind.
//
// Parameter packing (CPU twin: src/geometry/sdf/types/SdfPrimitiveType.hpp and
// SdfScene::localHalfExtents):
//   GRASS:
//     params0 = (patch half extent XZ, max plant height, cell size, coverage)
//     params1 = (max lean radians, lean gain s/m, flower probability,
//                small-plant probability)
//   LEAF_CLUSTER:
//     params0 = (crown radius XZ, crown half height, cell size, density)
//     params1 = (max lean radians, lean gain s/m, leaf size, shape id
//                (0 = ellipsoid, 1 = cone, >= 100 = 100*leafShape + crown))
#include "../botanical/BotanicalLeaf.glsl"

float sdfVegHash1(float n) {
    uint u = floatBitsToUint(n + 0.1234567);
    u = (u ^ (u >> 16u)) * 0x7feb352du;
    u = (u ^ (u >> 15u)) * 0x846ca68bu;
    u = u ^ (u >> 16u);
    return float(u) * (1.0 / 4294967295.0);
}

vec2 sdfVegHash2(float n) {
    return vec2(sdfVegHash1(n), sdfVegHash1(n + 17.357));
}

vec3 sdfVegHash3(float n) {
    return vec3(sdfVegHash1(n), sdfVegHash1(n + 17.357), sdfVegHash1(n + 41.913));
}

// Conservative 1-Lipschitz ellipsoid bound: zero set is the exact ellipsoid,
// magnitude never exceeds the true Euclidean distance.
float sdfVegEllipsoid(vec3 p, vec3 r) {
    vec3 rr = max(r, vec3(1e-4));
    return (length(p / rr) - 1.0) * min(rr.x, min(rr.y, rr.z));
}

// Exact round cone (IQ); falls back to the containing capsule when the taper
// is degenerate, keeping the bound conservative for sphere tracing.
float sdfVegRoundCone(vec3 p, vec3 a, vec3 b, float r1, float r2) {
    vec3 ba = b - a;
    float l2 = dot(ba, ba);
    float rr = r1 - r2;
    float a2 = l2 - rr * rr;
    if (l2 < 1e-10 || a2 < 1e-8) {
        vec3 pa = p - a;
        float h = (l2 > 1e-10) ? clamp(dot(pa, ba) / l2, 0.0, 1.0) : 0.0;
        return length(pa - ba * h) - max(r1, r2);
    }
    float il2 = 1.0 / l2;
    vec3 pa = p - a;
    float y = dot(pa, ba);
    float z = y - l2;
    vec3 q = pa * l2 - ba * y;
    float x2 = dot(q, q);
    float y2 = y * y * l2;
    float z2 = z * z * l2;
    float k = sign(rr) * rr * rr * x2;
    if (sign(z) * a2 * z2 > k) return sqrt(x2 + z2) * il2 - r2;
    if (sign(y) * a2 * y2 < k) return sqrt(x2 + y2) * il2 - r1;
    return (sqrt(x2 * a2 * il2) + y * rr) * il2 - r1;
}

// Cheap conservative tapered segment (the curved-blade building block).
float sdfVegTaper(vec3 p, vec3 a, vec3 n, float invL, float r0, float dr, float cosA) {
    vec3 pa = p - a;
    float t = dot(pa, n);
    float h = clamp(t * invL, 0.0, 1.0);
    return length(pa - n * t) * cosA - r0 - dr * h;
}

// Two-segment curved blade, rooted at `root`, growing along `up`, bending
// along horizontal `bend` (|bend| <= 1) by curve * h.
float sdfVegBlade(vec3 p, vec3 root, vec3 up, float h, float width,
                  float tipFrac, float curve, vec2 bend) {
    float hh = max(h, 1e-4);
    vec3 bd = vec3(bend.x, 0.0, bend.y);
    vec3 mid = root + up * (hh * 0.5) + bd * (curve * hh * 0.35);
    vec3 tip = root + up * hh + bd * (curve * hh);
    float r0 = max(width, 1e-5);
    float r1 = mix(r0, r0 * tipFrac, 0.5);
    float r2 = max(r0 * tipFrac, 1e-5);
    vec3 ba1 = mid - root;
    vec3 ba2 = tip - mid;
    float invL1 = inversesqrt(max(dot(ba1, ba1), 1e-12));
    float invL2 = inversesqrt(max(dot(ba2, ba2), 1e-12));
    float s1 = (r1 - r0) * invL1;
    float s2 = (r2 - r1) * invL2;
    float c1 = sqrt(max(1.0 - s1 * s1, 0.0));
    float c2 = sqrt(max(1.0 - s2 * s2, 0.0));
    float d1 = sdfVegTaper(p, root, ba1 * invL1, invL1, r0, r1 - r0, c1);
    float d2 = sdfVegTaper(p, mid, ba2 * invL2, invL2, r1, r2 - r1, c2);
    return min(d1, d2);
}

// Lean +Y toward the local wind direction by `lean` radians (Rigid rotation:
// distances are preserved, so the SDF stays 1-Lipschitz).
vec3 sdfVegLeanedUp(vec2 windDir, float lean) {
    vec3 up = vec3(0.0, 1.0, 0.0);
    float l = clamp(lean, 0.0, 1.2);
    float l2 = dot(windDir, windDir);
    if (l > 1e-4 && l2 > 1e-8) {
        vec2 wd = windDir * inversesqrt(l2);
        vec3 axis = vec3(wd.y, 0.0, -wd.x);
        float c = cos(l);
        float s = sin(l);
        up = normalize(vec3(0.0, c, 0.0) + cross(axis, vec3(0.0, 1.0, 0.0)) * s);
    }
    return up;
}

// Rotate q around the horizontal axis perpendicular to windDir by -lean,
// bringing world/local geometry into the leaned canopy frame.
vec3 sdfVegLeanPoint(vec3 q, vec2 windDir, float lean) {
    float l = clamp(lean, 0.0, 1.2);
    float l2 = dot(windDir, windDir);
    if (l <= 1e-4 || l2 <= 1e-8) return q;
    vec2 wd = windDir * inversesqrt(l2);
    vec3 axis = normalize(vec3(wd.y, 0.0, -wd.x));
    float c = cos(-l);
    float s = sin(-l);
    return q * c + cross(axis, q) * s + axis * dot(axis, q) * (1.0 - c);
}

// Orthonormal frame around `up` (right, up, forward).
void sdfVegFrame(vec3 up, out vec3 ux, out vec3 uz) {
    vec3 ref = (abs(up.y) > 0.95) ? vec3(1.0, 0.0, 0.0) : vec3(0.0, 1.0, 0.0);
    ux = normalize(cross(ref, up));
    uz = cross(up, ux);
}

// ── Grass cell plant SDF ────────────────────────────────────────────────────
// p is in cell-local space: cell center on XZ at origin, ground plane y=0.
// Every shape stays inside horizontal radius 0.47*cell and y in [0, h].
float sdfVegGrassCell(vec3 p, float h, float cell, int type, float typeSeed,
                      float time, vec3 up, vec2 windDir, float windAmp) {
    float d = 1e5;
    if (type == 0 || type == 1 || type == 2 || type == 3) {
        // Four meadow variants: lush tuft, tall reed, broad short, dry tuft.
        // Blades fill the whole cell (no single clump at the centre) so
        // repeated cells blend into a continuous carpet.
        int count = (type == 2) ? 18 : ((type == 1) ? 22 : ((type == 3) ? 20 : 26));
        float hScale = (type == 1) ? 1.0 : ((type == 2) ? 0.58 : (type == 3 ? 0.82 : 0.86));
        float widthMul = (type == 2) ? 1.65 : ((type == 1) ? 1.20 : 1.0);
        float tipFrac = (type == 2) ? 0.28 : (type == 1 ? 0.10 : 0.16);
        for (int i = 0; i < 26; ++i) {
            if (i >= count) break;
            float fi = float(i) + typeSeed * 37.0 + float(type) * 13.7;
            vec2 rh = sdfVegHash2(fi) * 2.0 - 1.0;
            float rl = length(rh);
            rh = (rl > 1e-4) ? rh / rl : vec2(1.0, 0.0);
            vec2 sh = sdfVegHash2(fi + 9.1);
            vec2 sh2 = sdfVegHash2(fi + 23.7);
            float rootR = cell * 0.17 * sqrt(sh.x);
            vec3 root = vec3(rh.x, 0.0, rh.y) * rootR;
            float bladeH = h * hScale * (0.42 + 0.58 * sh.y);
            bladeH = min(bladeH, cell * 0.60);
            float width = max(cell * 0.0050 * widthMul * (0.7 + 0.6 * fract(sh.x * 7.31)),
                              0.0018);
            // Per-blade wind bend: blend the radial bend toward the local wind.
            vec2 bend = mix(rh, windDir,
                            clamp(windAmp * (1.1 + 1.4 * fract(sh.x * 3.77)),
                                  0.0, 1.0));
            // Arching curl + wind deflection, kept inside the cell margin.
            float curve = (0.20 + 0.10 * fract(sh2.y * 5.17)) *
                          (cell / max(bladeH, 1e-3));
            curve = min(curve, 0.34);
            d = min(d, sdfVegBlade(p, root, up, bladeH, width, tipFrac,
                                   curve, bend));
        }
        return d;
    }

    if (type == 4) {
        // Flower: tapered stem, radial-repeated petal ellipsoids, yellow eye.
        float stemH = min(h, cell * 0.84) * (0.74 + 0.12 * fract(typeSeed * 7.7));
        float stemR = max(cell * 0.020, 0.006);
        vec3 stemRoot = vec3(0.0);
        vec3 stemDir = up;
        float stemInv = 1.0 / max(stemH, 1e-4);
        float dStem = sdfVegTaper(p, stemRoot, stemDir, stemInv, stemR,
                                  -stemR * 0.45, 1.0);
        vec3 head = stemDir * stemH;
        vec3 ux, uz;
        sdfVegFrame(stemDir, ux, uz);
        float dHead = length(p - head) - max(cell * 0.045, 0.012);
        // Petal ring: SDF angular repetition of 5 petals around the stem axis.
        vec3 q = p - head;
        vec3 ql = vec3(dot(q, ux), dot(q, stemDir), dot(q, uz));
        const float PETALS = 5.0;
        float sector = 6.28318530718 / PETALS;
        float phase = fract(typeSeed * 3.3) * sector;
        float ang = atan(ql.z, ql.x) - phase;
        float folded = ang - sector * floor(ang / sector + 0.5);
        float r = length(ql.xz);
        vec3 qp = vec3(r * cos(folded), ql.y, r * sin(folded));
        float petalR = cell * (0.13 + 0.025 * fract(typeSeed * 11.3));
        float dPetal = sdfVegEllipsoid(
            qp - vec3(petalR * 0.85, 0.0, 0.0),
            vec3(petalR, max(cell * 0.016, 0.004), petalR * 0.62));
        // Slight petal tilt is folded into the y offset by the wind lean.
        float dFlower = min(min(dStem, dHead), dPetal);
        return dFlower;
    }

    // Small broad-leaf plant: radial rosette of 5 leaves around a short stem.
    float plantH = h * 0.44;
    vec3 ux, uz;
    sdfVegFrame(up, ux, uz);
    float ang = atan(p.z, p.x);
    const float LEAVES = 5.0;
    float sector = 6.28318530718 / LEAVES;
    float phase = fract(typeSeed * 5.1) * sector;
    float folded = ang - sector * floor((ang - phase) / sector + 0.5);
    float r = length(p.xz);
    // Leaf local frame in the folded radial plane.
    float ca = cos(folded + phase);
    float sa = sin(folded + phase);
    vec3 radial = vec3(ca, 0.0, sa);
    vec3 side = vec3(-sa, 0.0, ca);
    vec3 lp;
    lp.x = dot(p, radial) - cell * 0.21;
    lp.y = dot(p, up) - cell * 0.085;
    lp.z = dot(p, side);
    float dLeaf = sdfVegEllipsoid(lp, vec3(cell * 0.23, cell * 0.026, cell * 0.115));
    // Short central stem/rosette core.
    float dCore = sdfVegEllipsoid(p - up * (plantH * 0.25),
                                  vec3(cell * 0.07, plantH * 0.30, cell * 0.07));
    return min(min(dLeaf, dCore), 1e5);
}

float sdGrassPatch(vec3 p, vec4 p0, vec4 p1, float seed, float time,
                   float lodT, vec2 windDir, float windAmp) {
    float extent = max(p0.x, 0.05);
    float h = max(p0.y, 0.05);
    float requestedCell = max(p0.z, 0.05);
    float gridNf = max(ceil(2.0 * extent / requestedCell - 1.0e-4), 1.0);
    int gridN = int(gridNf);
    float cell = (2.0 * extent) / gridNf;
    float halfCell = 0.5 * cell;
    // Conservative bound for every neighbouring cell: each plant is
    // inscribed inside its cell with a small margin, so the distance to any
    // neighbour shape is >= boundary + margin. Keeping the margin positive
    // prevents the cell wall itself from becoming a spurious SDF surface.
    float margin = cell * 0.06;
    // Outside the patch footprint: distance to the patch bounding rectangle
    // plus the same positive margin (never a zero-valued slab at the edge).
    vec2 outsideXZ = max(abs(p.xz) - vec2(extent), vec2(0.0));
    float outsideDist = length(outsideXZ);
    if (outsideDist > 0.0) return outsideDist + margin;

    // Current repetition cell (nearest cell contains the local coordinates).
    vec2 g = floor((p.xz + extent) / cell);
    g = clamp(g, vec2(0.0), vec2(gridNf - 1.0));
    vec2 cellCenter = vec2(-extent) + (g + 0.5) * cell;
    vec3 q = vec3(p.x - cellCenter.x, p.y, p.z - cellCenter.y);
    float boundary = halfCell - max(abs(q.x), abs(q.z)) + margin;

    float cellSeed = g.x * 73.13 + g.y * 179.71 + seed * 131.7;
    float occ = sdfVegHash1(cellSeed + 1.1);
    if (occ > clamp(p0.w, 0.0, 1.0)) return boundary;

    float typePick = sdfVegHash1(cellSeed + 7.7);
    float flowerP = clamp(p1.z, 0.0, 1.0);
    float plantP = clamp(p1.w, 0.0, 1.0);
    int type;
    if (typePick < flowerP) {
        type = 4;
    } else if (typePick < flowerP + plantP) {
        type = 5;
    } else {
        type = int(floor(sdfVegHash1(cellSeed + 21.3) * 4.0));
        type = clamp(type, 0, 3);
    }
    float typeSeed = sdfVegHash1(cellSeed + 33.1);
    vec3 up = sdfVegLeanedUp(windDir, windAmp);
    float cellH = min(h, cell * 0.84);

    // Cheap vertical cell envelope: when the sample is far from the plant the
    // envelope distance is returned, skipping the blade/petal evaluation.
    float envR = cell * 0.47;
    float envD = sdfVegRoundCone(q, vec3(0.0), vec3(0.0, cellH, 0.0),
                                 envR, envR * 0.86);
    float detail = max(cell * 0.16, 0.02);
    if (envD > detail) return min(envD, boundary);

    float d = sdfVegGrassCell(q, cellH, cell, type, typeSeed, time,
                              up, windDir, windAmp);
    return min(d, boundary);
}

// ── Leaf cluster SDF ────────────────────────────────────────────────────────
float sdfVegCrownEnvelope(vec3 q, vec4 p0, float shapeId) {
    vec3 radii = vec3(max(p0.x, 0.05), max(p0.y, 0.05), max(p0.x, 0.05));
    if (shapeId > 0.5) {
        // Conical conifer crown: widest near the lower third, pointed tip.
        vec3 a = vec3(0.0, -radii.y, 0.0);
        vec3 b = vec3(0.0, radii.y, 0.0);
        return sdfVegRoundCone(q, a, b, radii.x * 0.78, radii.x * 0.10);
    }
    return sdfVegEllipsoid(q, radii);
}

float sdfVegLeafCell(vec3 q, float cell, float leafSize, float seed,
                     vec3 up, vec3 ux, vec3 uz, float flutter,
                     vec3 cellCenter, vec4 crownP0, float shapeId,
                     float leafShapeCode) {
    // Sixteen leaf ellipsoids per cell, each oriented by a deterministic
    // hash frame and scattered across the full cell so neighbouring cells
    // interlock instead of forming a visible lattice. Leaves whose centre
    // falls outside the crown envelope are dropped individually, so the
    // canopy silhouette is formed by leaves rather than by whole grid cells.
    float d = 1e5;
    float s = max(leafSize, cell * 0.04);
    float jitter = max(0.5 * cell - s * 1.02 - cell * 0.04, cell * 0.015);
    for (int i = 0; i < 16; ++i) {
        vec3 h = sdfVegHash3(seed * 53.1 + float(i) * 17.3 + 2.7);
        if (h.z > 0.985) continue;
        vec3 center = (sdfVegHash3(seed * 29.7 + float(i) * 7.9) - 0.5) *
                      (2.0 * jitter);
        if (sdfVegCrownEnvelope(cellCenter + center, crownP0, shapeId) >
            cell * 0.08) {
            continue;
        }
        // Random leaf axis; flutter tilts it slightly around the cell center.
        vec3 axis = normalize(h * 2.0 - 1.0 + 1e-3);
        float ang = flutter * (0.5 + h.x) * sin(seed * 2.1 + float(i) * 1.7);
        float ca = cos(ang), sa = sin(ang);
        vec3 ax = normalize(axis * ca + up * sa);
        vec3 ref = (abs(ax.y) > 0.95) ? ux : vec3(0.0, 1.0, 0.0);
        vec3 lx = normalize(cross(ref, ax));
        vec3 lz = cross(ax, lx);
        vec3 lp = q - center;
        vec3 lq = vec3(dot(lp, ax), dot(lp, lx), dot(lp, lz));
        float major = s * (0.82 + 0.18 * h.x);
        float minor = s * (0.46 + 0.20 * h.y);
        float thick = max(s * 0.22, 0.005);
        if (leafShapeCode >= 1.0) {
            float bladeT = 0.0;
            float leafD = botanicalLeafSdf(vec3(lq.x, lq.z, lq.y), major,
                                           minor, thick, leafShapeCode,
                                           0.0, 0.0, 8.0, 5.0, 0.0,
                                           bladeT);
            // Keep the legacy ellipsoid as a conservative outer bound.
            leafD = max(leafD, sdfVegEllipsoid(lq, vec3(major, minor, thick)));
            d = min(d, leafD);
        } else {
            d = min(d, sdfVegEllipsoid(lq, vec3(major, minor, thick)));
        }
    }
    return d;
}

float sdLeafCluster(vec3 q, vec4 p0, vec4 p1, float seed, float time,
                    float lodT, float instWorldScale, vec2 windDir,
                    float windAmp) {
    float radius = max(p0.x, 0.05);
    float halfH = max(p0.y, 0.05);
    float cell = max(p0.z, 0.05);
    float density = clamp(p0.w, 0.0, 1.0);
    float maxLean = clamp(p1.x, 0.0, 1.2);
    float leafSize = clamp(p1.z, cell * 0.05, cell * 0.31);
    float shapeId = p1.w;
    float leafShapeCode = 0.0;
    float crownShapeId = shapeId;
    if (shapeId >= 100.0) {
        leafShapeCode = floor(shapeId / 100.0);
        crownShapeId = shapeId - leafShapeCode * 100.0;
    }
    float lean = clamp(windAmp, 0.0, maxLean);

    // Lean the crown rigidly into the local wind; distances are preserved.
    vec3 ql = sdfVegLeanPoint(q, windDir, lean);
    float envD = sdfVegCrownEnvelope(ql, p0, crownShapeId);
    float camScale = lodT / max(max(radius, halfH) * instWorldScale, 0.1);
    // Far LOD: beyond ~160 crown radii (leaf clusters are sub-pixel) use the
    // smooth conservative envelope as the canopy impostor.
    const float FAR_IMPOSTOR_SCALE = 160.0;
    if (camScale >= FAR_IMPOSTOR_SCALE) return max(envD, 0.0);

    // Leaves are centred inside the crown envelope and have a largest
    // semi-axis below `leafSize` (<= 0.31*cell), so outside the envelope the
    // envelope offset by 0.36*cell is a conservative bound for the whole leaf
    // cloud. There is no solid inner core: gaps between clusters stay open and
    // the silhouette is formed entirely by repeated leaves.
    float outerBound = envD - cell * 0.36;
    if (outerBound > 0.0) return outerBound;

    // 3D cell repetition inside the crown local box [-R,R] x [-H,H] x [-R,R].
    // ceil() guarantees the grid covers the whole box.
    vec3 gridN3 = max(ceil(vec3(2.0 * radius, 2.0 * halfH, 2.0 * radius) / cell - vec3(1.0e-4)), vec3(1.0));
    ivec3 g = clamp(ivec3(floor((ql + vec3(radius, halfH, radius)) / cell)),
                    ivec3(0), ivec3(gridN3) - ivec3(1));
    vec3 cellCenter = -vec3(radius, halfH, radius) +
                      (vec3(g) + 0.5) * cell;
    vec3 qc = ql - cellCenter;

    float leafD = 1e5;
    if (sdfVegCrownEnvelope(cellCenter, p0, crownShapeId) < cell * 1.05) {
        float cellSeed = float(g.x) * 71.3 + float(g.y) * 137.9 +
                         float(g.z) * 199.1 + seed * 47.3;
        float occ = sdfVegHash1(cellSeed + 1.7);
        if (occ <= density) {
            vec3 up = vec3(0.0, 1.0, 0.0);
            vec3 ux, uz;
            sdfVegFrame(up, ux, uz);
            float flutter = 0.16 + 0.16 * clamp(p1.y * 8.0, 0.0, 1.0);
            leafD = sdfVegLeafCell(qc, cell, leafSize, cellSeed,
                                   up, ux, uz,
                                   flutter * sin(time * 2.3 + cellSeed),
                                   cellCenter, p0, crownShapeId,
                                   leafShapeCode);
        }
    }
    // Cap the step inside the leaf cloud so sphere tracing visits enough leaf
    // cells instead of skipping through small clusters.
    return min(leafD, cell * 0.45);
}

// ── Shading helpers ─────────────────────────────────────────────────────────
vec3 sdfVegSeasonTint(vec3 col, vec3 foliageTint, float strength) {
    // Multiplicative seasonal modulation: keeps the authored grass/leaf
    // shading variation and avoids washing small vegetation to neon green.
    vec3 tint = max(foliageTint, vec3(0.0)) * 1.45 + vec3(0.38);
    return col * mix(vec3(1.0), tint, clamp(strength, 0.0, 1.0) * 0.65);
}

vec3 sdfVegGrassColor(vec3 qLocal, SdfDefinition def, SdfInstance inst,
                      SdfMaterial mat, vec3 foliageTint, float foliageStrength) {
    float extent = max(def.params0.x, 0.05);
    float h = max(def.params0.y, 0.05);
    float gridNf = max(ceil(2.0 * extent / max(def.params0.z, 0.05) - 1.0e-4), 1.0);
    float cell = (2.0 * extent) / gridNf;
    vec2 g = clamp(floor((qLocal.xz + extent) / cell), vec2(0.0), vec2(gridNf - 1.0));
    vec2 cellCenter = vec2(-extent) + (g + 0.5) * cell;
    float cellSeed = g.x * 73.13 + g.y * 179.71 + inst.seed * 131.7;
    float typePick = sdfVegHash1(cellSeed + 7.7);
    float flowerP = clamp(def.params1.z, 0.0, 1.0);
    float plantP = clamp(def.params1.w, 0.0, 1.0);
    vec3 base = max(mat.baseColor.rgb, vec3(0.0));
    vec3 col = base;
    if (typePick < flowerP) {
        // Flower: petal colour above the stem, green below.
        float yLocal = qLocal.y - 0.0;
        if (yLocal > h * 0.55) {
            float hue = sdfVegHash1(cellSeed + 3.3);
            vec3 petal;
            if (hue < 0.34) petal = vec3(0.95, 0.94, 0.88);      // white
            else if (hue < 0.62) petal = vec3(0.96, 0.78, 0.16); // yellow
            else if (hue < 0.84) petal = vec3(0.76, 0.34, 0.74); // purple/pink
            else petal = vec3(0.48, 0.58, 0.94);                 // blue
            float center = 1.0 - smoothstep(0.0, 0.16 * h,
                                            yLocal - h * 0.78);
            col = mix(petal, vec3(0.95, 0.70, 0.12), 0.35 * center);
        } else {
            col = base * vec3(0.90, 1.08, 0.86);
        }
    } else if (typePick < flowerP + plantP) {
        col = base * vec3(0.86, 1.12, 0.80);
    } else {
        float variant = floor(sdfVegHash1(cellSeed + 21.3) * 4.0);
        if (variant < 0.5) col = base * vec3(0.95, 1.08, 0.88);
        else if (variant < 1.5) col = base * vec3(0.82, 0.98, 0.78);
        else if (variant < 2.5) col = base * vec3(1.06, 1.02, 0.72);
        else col = base * vec3(1.15, 0.98, 0.56); // dry straw tuft
        col = mix(col, col.bgr * vec3(1.08, 1.0, 0.82),
                  0.25 * sdfVegHash1(cellSeed + 41.7));
    }
    return sdfVegSeasonTint(col, foliageTint, foliageStrength);
}

vec3 sdfVegLeafColor(vec3 qLocal, SdfDefinition def, SdfInstance inst,
                     SdfMaterial mat, vec3 foliageTint, float foliageStrength) {
    float seed = inst.seed * 47.3 + qLocal.x * 0.61 + qLocal.y * 0.43 +
                 qLocal.z * 0.57;
    float v = sdfVegHash1(floor(seed * 1.7));
    vec3 base = max(mat.baseColor.rgb, vec3(0.0));
    vec3 col = base * mix(vec3(0.78, 0.90, 0.74), vec3(1.18, 1.10, 0.84), v);
    // Upper leaves catch more light; lower interior leaves stay darker.
    float hN = clamp(qLocal.y / max(def.params0.y, 0.05) * 0.5 + 0.5, 0.0, 1.0);
    col *= mix(0.72, 1.12, hN);
    return sdfVegSeasonTint(col, foliageTint, foliageStrength);
}

#endif // SDF_VEGETATION_GLSL
