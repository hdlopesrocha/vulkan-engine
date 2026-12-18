// Bit-exact ports of the CPU cell functions the offline Blender exporter uses:
//
//   SDF::eval()                  -> sdfEvalType()
//   SDF::getPosition()           -> sdfCellPosition()  (Surface-Nets mass point)
//   SDF::getNormalFromPosition() -> sdfCellNormal()      (trilinear gradient)
//
// This is the runtime's ONLY Cartesian cell solver (OctreeTriangles.comp calls
// it). The CPU implementations exist for the
// offline Blender exporter only; the engine never solves a chunk vertex on the
// host and never reads one back.
//
// The functions are pure (they take the 8 stored corner values and the cell
// cube, not a node table), so a caller with any storage layout can use them.
//
// Two details make the results bit-identical to the CPU rather than merely
// close:
//   * `precise` on the accumulation, so the compiler may not reassociate it;
//   * GLSL builtins are only required to be accurate to a few ulp, so
//     dot/length/outerProduct are spelled out exactly as GLM evaluates them.

#ifndef SDF_CELL_GLSL
#define SDF_CELL_GLSL

// Positive infinity as a bit pattern: comparing against it keeps the sentinel
// test exact.
#define SDF_INF (uintBitsToFloat(0x7F800000u))

const int SDF_TYPE_EMPTY = 0;
const int SDF_TYPE_SURFACE = 1;
const int SDF_TYPE_SOLID = 2;

// CUBE_CORNERS: bit2 = x, bit1 = y, bit0 = z (src/core/math/BoundingCube.hpp).
const vec3 SDF_CELL_CORNERS[8] = vec3[](
    vec3(0, 0, 0), vec3(0, 0, 1), vec3(0, 1, 0), vec3(0, 1, 1),
    vec3(1, 0, 0), vec3(1, 0, 1), vec3(1, 1, 0), vec3(1, 1, 1)
);
// SDF_EDGES (src/geometry/sdf/core/SDF.hpp) — same order as the CPU edge loop.
const ivec2 SDF_CELL_EDGES[12] = ivec2[](
    ivec2(0, 1), ivec2(1, 3), ivec2(2, 3), ivec2(0, 2),
    ivec2(4, 5), ivec2(5, 7), ivec2(6, 7), ivec2(4, 6),
    ivec2(0, 4), ivec2(1, 5), ivec2(2, 6), ivec2(3, 7)
);

bool sdfIsFinite(float v) { return !(isnan(v) || isinf(v)); }

vec3 sdfCellCorner(vec3 mn, float sz, int idx) { return mn + SDF_CELL_CORNERS[idx] * sz; }

// SDF::eval — sign classification with the INFINITY sentinel skipped.
int sdfEvalType(float sdf[8]) {
    bool hasPositive = false;
    bool hasNegative = false;
    for (int i = 0; i < 8; ++i) {
        float v = sdf[i];
        if (v == SDF_INF) {
            continue; // skip untouched corners
        } else if (v >= 0.0f) {
            hasPositive = true;
        } else {
            hasNegative = true;
        }
    }
    if (!hasPositive && !hasNegative) return SDF_TYPE_EMPTY;
    return (hasNegative && hasPositive) ? SDF_TYPE_SURFACE : (hasPositive ? SDF_TYPE_EMPTY : SDF_TYPE_SOLID);
}

// SDF::getNormalFromPosition — analytic trilinear gradient at `position`.
vec3 sdfCellNormal(float sdf[8], vec3 mn, float sz, vec3 position) {
    precise vec3 local = (position - mn) / sz;
    float s0 = sdf[0], s1 = sdf[1], s2 = sdf[2], s3 = sdf[3];
    float s4 = sdf[4], s5 = sdf[5], s6 = sdf[6], s7 = sdf[7];
    precise float dx = (
        (1.0 - local.y) * (1.0 - local.z) * (s4 - s0) +
        (1.0 - local.y) * local.z * (s5 - s1) +
        local.y * (1.0 - local.z) * (s6 - s2) +
        local.y * local.z * (s7 - s3)
    );
    precise float dy = (
        (1.0 - local.x) * (1.0 - local.z) * (s2 - s0) +
        (1.0 - local.x) * local.z * (s3 - s1) +
        local.x * (1.0 - local.z) * (s6 - s4) +
        local.x * local.z * (s7 - s5)
    );
    precise float dz = (
        (1.0 - local.x) * (1.0 - local.y) * (s1 - s0) +
        (1.0 - local.x) * local.y * (s3 - s2) +
        local.x * (1.0 - local.y) * (s5 - s4) +
        local.x * local.y * (s7 - s6)
    );
    precise vec3 normal = vec3(dx, dy, dz) / sz;
    precise float nl = sqrt(normal.x * normal.x + normal.y * normal.y + normal.z * normal.z);
    if (!sdfIsFinite(nl) || nl < 1e-6) {
        return vec3(0.0, 1.0, 0.0);
    }
    return normal / nl;
}

// SDF::getPosition — Surface-Nets mass point with corner snap, sentinel
// guards and fallbacks. No linear system is solved.
vec3 sdfCellPosition(float sdf[8], vec3 mn, float sz) {
    if (sdfEvalType(sdf) != SDF_TYPE_SURFACE) {
        return mn + vec3(sz * 0.5); // cube centre
    }
    // Exact-zero corner: snap onto it so neighbouring cells sharing the corner
    // emit the identical position (the CPU does the same).
    for (int i = 0; i < 8; ++i) {
        if (sdf[i] == 0.0) {
            return sdfCellCorner(mn, sz, i);
        }
    }

    // Average the crossings on the finite, straddling edges. This is the
    // mass-point vertex rule: it is C0, but it needs no linear solve and cannot
    // be underconstrained.
    precise vec3 massPoint = vec3(0.0);
    int count = 0;
    for (int i = 0; i < 12; ++i) {
        ivec2 edge = SDF_CELL_EDGES[i];
        float d0 = sdf[edge.x];
        float d1 = sdf[edge.y];
        // Sentinels: INFINITY marks corners with no SDF data.
        if (!sdfIsFinite(d0) || !sdfIsFinite(d1)) {
            continue;
        }
        bool sign0 = d0 < 0.0;
        bool sign1 = d1 < 0.0;
        if (sign0 == sign1) {
            continue;
        }
        float denom = d0 - d1;
        precise float t = (denom != 0.0) ? clamp(d0 / denom, 0.0, 1.0) : 0.5;
        massPoint += sdfCellCorner(mn, sz, edge.x) * (1.0 - t)
                   + sdfCellCorner(mn, sz, edge.y) * t;
        ++count;
    }

    if (count == 0) {
        return mn + vec3(sz * 0.5);
    }

    precise vec3 result = massPoint / float(count);
    return clamp(result, mn, mn + vec3(sz));
}

#endif // SDF_CELL_GLSL
