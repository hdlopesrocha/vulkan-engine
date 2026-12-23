#ifndef PROC3_LATTICE_GLSL
#define PROC3_LATTICE_GLSL

#include "Proc3Math.glsl"

// Integer-periodic 3D cell lattice. `bond`: 0 regular, 1 alternating X/Z row
// offset (3D interleaved running bond: every odd Y layer shifts both X and Z
// by half a brick, so every junction is covered by a full brick on the next
// layer and all four vertical faces read as running bond), 2 1/3 row offset
// in X. Cell indices wrap exactly at the tile boundary, so both geometry and
// hashes tile seamlessly.
Proc3Cell proc3Cell(vec3 q, vec3 counts, int bond, float seed) {
    vec3 cnt = max(floor(counts + 0.5), vec3(1.0));
    vec3 scaled = q * cnt;
    if (bond == 1) {
        float row = mod(floor(scaled.y), cnt.y);
        float stagger = mod(row, 2.0) * 0.5;
        scaled.x += stagger;
        scaled.z += stagger;
    } else if (bond == 2) {
        float row = mod(floor(scaled.y), cnt.y);
        scaled.x += mod(row, 3.0) / 3.0;
    }
    vec3 cellFloor = floor(scaled);
    vec3 local = fract(scaled) - 0.5;
    vec3 wrapped = mod(cellFloor, cnt);
    Proc3Cell c;
    c.local = local;
    c.cell = wrapped;
    c.hash = procSdfHash3(wrapped + vec3(3.1, 7.7, 11.3), seed);
    c.hash2 = procSdfHash3(wrapped + vec3(17.3, 5.1, 23.9), seed + 19.0);
    vec3 edge = 0.5 - abs(local);
    c.edge = min(min(edge.x, edge.y), edge.z);
    return c;
}

float proc3Count(float x) { return max(floor(x + 0.5), 1.0); }

// The integer cell lattice used by the geometry (SDF) evaluation of a profile.
// Mirrors every proc3Cell() call that feeds f.sdSolid/f.sdAccent: counts,
// bond shift (0 regular, 1 alternating X/Z row offset, 2 1/3 X offset,
// 3 half-row X), constant pre-scale offset, and whether the cell coordinate
// uses the warped coordinate wq or unwarped q (concrete pores). Returns false
// for recipes whose geometry is purely continuous (no cell hash/local jump).
bool proc3CellLattice(const ProceduralTextureParamsGpu p, out vec3 counts,
                      out int bond, out vec3 offset, out bool useWarp) {
    const int flags = int(p.cellParams.w + 0.5);
    counts = max(floor(p.cellParams.xyz + 0.5), vec3(1.0));
    bond = flags & 3;
    useWarp = (flags & 4) != 0;
    // bit4 records the old constant gravel lattice offset; cellOffset.xyz is
    // now the material-local coordinate origin (see Proc3Math coordinate
    // helpers), so the constant lattice offset is reconstructed here.
    offset = ((flags & 16) != 0) ? vec3(0.37, 0.61, 0.19) : vec3(0.0);
    return (flags & 8) != 0;
}

// Conservative world-ray step bound to the next discontinuity plane of the
// material cell lattice ("0" on a face). The material field is smooth inside
// each actual proc3Cell cell with the declared Lipschitz bound and jumps only
// at cell faces (local/hash changes). We evaluate the actual warped cell
// coordinate c = (wq(q) + offset) * counts (+ bond stagger) and bound its
// speed along the world ray per axis by
// |dc_i/dt| <= counts_i*(|dq_i| + 2*pi*amount*(|dq_j|+|dq_k|)),
// where dq is the tile-space rate and proc3Warp contributes sin(4*pi*(q_j+q_k))
// with amplitude 0.5*amount. When the axial term dominates the off-diagonal
// warp derivative, the coordinate's direction is guaranteed and only the next
// face in the direction of travel can be crossed; otherwise the nearest face
// in either direction bounds the crossing time. Taking the minimum over axes is
// conservative; on a face the distance is zero and the march nudges across and
// compares signs on the far side.
// Scalar-field form used directly by table-backed callers (the Lab table
// records live in the studio SSBO; passing a 288-byte profile by value would
// copy it on every march step).
float proc3CellBoundaryDistanceFields(vec3 cnt, int flags, vec3 offset,
                                      float warpShape, uint headerSeed,
                                      const vec3 q, const vec3 dq) {
    if ((flags & 8) == 0) return 1.0e30;
    const int bond = flags & 3;
    const bool useWarp = (flags & 4) != 0;
    cnt = max(floor(cnt + 0.5), vec3(1.0));
    const float amount = useWarp ? clamp(warpShape, 0.0, 2.0) * 0.02 : 0.0;
    vec3 base = q;
    if (useWarp && amount > 1.0e-4)
        base = proc3Warp(q, amount, float(headerSeed % 100000u) + 13.0);
    const vec3 latticeOffset = ((flags & 16) != 0)
        ? vec3(0.37, 0.61, 0.19) : vec3(0.0);
    vec3 c = (base + latticeOffset) * cnt;
    if (bond == 1) {
        const float row = mod(floor(c.y), cnt.y);
        const float st = mod(row, 2.0) * 0.5;
        c.x += st; c.z += st;
    } else if (bond == 2) {
        const float row = mod(floor(c.y), cnt.y);
        c.x += mod(row, 3.0) / 3.0;
    } else if (bond == 3) {
        const float row = mod(floor(c.y), cnt.y);
        c.x += mod(row, 2.0) * 0.5;
    }
    const vec3 dqAbs = abs(dq);
    if (!(max(dqAbs.x, max(dqAbs.y, dqAbs.z)) > 1.0e-12)) return 1.0e30;
    const vec3 fr = fract(c);
    const vec3 faceEither = min(fr, 1.0 - fr);
    if (faceEither.x < 1.0e-6 || faceEither.y < 1.0e-6 ||
        faceEither.z < 1.0e-6) return 0.0;
    // The off-diagonal warp derivatives are bounded per axis by
    // 2*pi*amount*(|dq_j| + |dq_k|) (proc3Warp uses sin(4*pi*(q_j+q_k)) with
    // amplitude 0.5*amount). Per-axis velocity bounds keep a ray that is
    // nearly parallel to a cell plane from being clamped to that plane's tiny
    // distance forever. When the axial term dominates, the coordinate's
    // direction is guaranteed, so only the next face in the direction of
    // travel can be crossed; otherwise fall back to the nearer of both faces.
    const float warpRate = 6.28318530718 * amount;
    const vec3 warpOther = vec3(dqAbs.y + dqAbs.z, dqAbs.z + dqAbs.x,
                                dqAbs.x + dqAbs.y);
    const vec3 vel = cnt * (dqAbs + warpRate * warpOther);
    const vec3 known = step(warpRate * warpOther + 1.0e-12, dqAbs);
    const vec3 faceForward = vec3(
        dq.x > 0.0 ? 1.0 - fr.x : fr.x,
        dq.y > 0.0 ? 1.0 - fr.y : fr.y,
        dq.z > 0.0 ? 1.0 - fr.z : fr.z);
    const vec3 faceDist = mix(faceEither, faceForward, known);
    const vec3 t = faceDist / max(vel, vec3(1.0e-9));
    return max(min(t.x, min(t.y, t.z)), 0.0);
}

float proc3CellBoundaryDistance(const ProceduralTextureParamsGpu p,
                                const vec3 q, const vec3 dq) {
    return proc3CellBoundaryDistanceFields(
        p.cellParams.xyz, int(p.cellParams.w + 0.5f), vec3(0.0),
        p.shapeB.y, p.header.w, q, dq);
}

Proc3Cell proc3CellFor(const ProceduralTextureParamsGpu p, vec3 q, int family,
                       float rows, float aspect, float jw, float seed) {
    // Kept as a small helper for the dominant lattice families; individual
    // family recipes call proc3Cell directly when they need custom counts.
    float cellY = max(2.0, rows);
    float cellX = max(2.0, floor(cellY * max(aspect, 0.5) + 0.5));
    float cellZ = max(2.0, floor(cellY * 0.55 + 0.5));
    int bond = 0;
    if (family == 6 || family == 7 || family == 10) {
        bond = 1;
        if (mod(cellY, 2.0) > 0.5) cellY += 1.0;
    }
    return proc3Cell(q, vec3(cellX, cellY, cellZ), bond, seed);
}

#endif // PROC3_LATTICE_GLSL
