#ifndef OCTREE_RAYMARCH_DYNAMIC_SDF_GLSL
#define OCTREE_RAYMARCH_DYNAMIC_SDF_GLSL
#ifdef OCTREE_STADIUM_COMPACT_SHADE
// Compact RADV live-stadium shading variant: the Football Stadium scene has no
// dynamic SDF bodies. Keep the small interfaces used by the shared shadow/GI/
// shade leaves while compiling out the large brick/character dynamic evaluator.
struct RmDynHit { bool hit; float t; vec3 normal; uint body; vec3 local; int material; };
uint rmDynamicShadowSkipBody = 0xFFFFFFFFu;
RmDynHit rmDynamicIntersect(vec3 ro, vec3 rd, float tMin, float tMax, int maxSteps, bool includeDebris) {
    RmDynHit h; h.hit = false; h.t = tMax; h.normal = vec3(0.0, 1.0, 0.0);
    h.body = 0u; h.local = vec3(0.0); h.material = 0; return h;
}
bool rmDynamicOccluded(vec3 ro, vec3 rd, float tMax, uint skipBody) { return false; }
vec3 rmDynamicAlbedoAt(uint idx, vec3 worldPos) { return vec3(0.5); }
#else
float rmPixelWorldSize(float t);
float rmHairPixelWorldSize(float t);
#ifdef OCTREE_WATER_SHADE_PASS
// Frozen pre-combined-field dynamic SDF module for the water-only pass:
// keeps the RADV cold-compile memory profile/pipeline-cache identity of
// the original water module; character bodies are encoded old-safe.

// ── Dynamic SDF scene layer (set=2 bindings 3/4/5) ─────────────────────────
// Analytic SDF bodies outside the static octree: the procedural brick wall
// (intact or cut after fracture), the dense projectile sphere, Voronoi
// brick-wall fragments (max(wallSDF, half-space planes, -impact cavity)) and
// visual chip/dust spheres. Every field is the shared procedural wall/brick
// SDF algorithm mirrored from src/geometry/physics/SdfBrickWallSdf.cpp; no
// triangle mesh, convex hull or generated SDF array is ever involved.
// Records are DynamicSdfBodyGpu (192 B, 12 x vec4/uvec4).

struct DynamicSdfBody {
    vec4 posType;
    vec4 rot;
    vec4 boundsMin;
    vec4 boundsMax;
    vec4 shape;
    vec4 wall0;       // width, height, thickness, brickWidth
    vec4 wall1;       // brickHeight, mortar, mortarRecess, irregularity
    vec4 home;        // xyz wall-local fragment COM, w carve radius
    vec4 carveCenter; // xyz wall-local carve centre, w enabled
    vec4 cutMin;      // xyz wall-local cut min, w enabled
    vec4 cutMax;      // xyz wall-local cut max
    uvec4 meta;       // x seed, y plane start, z plane count, w type
};

layout(std430, set = 2, binding = 3) readonly buffer RaymarchDynamicBodies {
    DynamicSdfBody rmDynBodies[];
};
layout(std430, set = 2, binding = 4) readonly buffer RaymarchDynamicPlanes {
    vec4 rmDynPlanes[];
};
layout(std430, set = 2, binding = 5) readonly buffer RaymarchDynamicParams {
    uvec4 rmDynParams;
};

// Dynamic shading sets this to its own body index so the shadow ray does not
// self-occlude; static octree shading leaves it at "skip none".
uint rmDynamicShadowSkipBody = 0xFFFFFFFFu;

const uint RM_DYN_SPHERE = 0u;
const uint RM_DYN_BOX = 1u;
const uint RM_DYN_BRICK_WALL = 2u;
const uint RM_DYN_BRICK_FRAGMENT = 3u;
const uint RM_DYN_CHIP = 4u;
const uint RM_DYN_DUST = 5u;
const uint RM_DYN_BRICK_BLOCK = 6u;
const uint RM_DYN_MORTAR_BLOCK = 7u;
const uint RM_DYN_CAPSULE = 8u;
const uint RM_DYN_ELLIPSOID = 9u;
const uint RM_DYN_MORTAR_LATTICE = 10u;
const uint RM_DYN_ROUNDED_BOX = 11u;

// Character material styles (must match CharacterMaterialStyle in
// src/geometry/character/CharacterMaterialStyle.hpp).
const uint RM_CHAR_STYLE_SKIN = 0u;
const uint RM_CHAR_STYLE_SHIRT = 1u;
const uint RM_CHAR_STYLE_PANTS = 2u;
const uint RM_CHAR_STYLE_SHOES = 3u;
const uint RM_CHAR_STYLE_HAIR = 4u;
const uint RM_CHAR_STYLE_EYE = 5u;
const uint RM_CHAR_STYLE_BONE = 6u;
const uint RM_CHAR_STYLE_MUSCLE = 7u;
const uint RM_CHAR_STYLE_TENDON = 8u;
const uint RM_CHAR_STYLE_FASCIA = 9u;
const uint RM_CHAR_STYLE_FAT = 10u;
const uint RM_CHAR_STYLE_VISCERAL_FAT = 11u;
const uint RM_CHAR_STYLE_TEETH = 12u;
const uint RM_CHAR_STYLE_GUMS = 13u;
const uint RM_CHAR_STYLE_NAIL = 14u;
const uint RM_CHAR_STYLE_CARTILAGE = 15u;
const uint RM_CHAR_STYLE_EYE_SCLERA = 16u;
const uint RM_CHAR_STYLE_EYE_IRIS = 17u;
const uint RM_CHAR_STYLE_EYE_PUPIL = 18u;
const uint RM_CHAR_STYLE_SKIN_EPIDERMIS = 19u;
const uint RM_CHAR_STYLE_SKIN_DERMIS = 20u;
const uint RM_CHAR_STYLE_MUCOSA = 21u;
const uint RM_CHAR_STYLE_TONGUE = 22u;
const uint RM_CHAR_STYLE_LIGAMENT = 23u;
const uint RM_CHAR_STYLE_EYE_CORNEA = 24u;

bool rmDynIsCharacterType(uint type) {
    return type == RM_DYN_CAPSULE || type == RM_DYN_ELLIPSOID ||
           type == RM_DYN_ROUNDED_BOX;
}

float rmDynSdBox(vec3 p, vec3 halfExtents) {
    vec3 q = abs(p) - halfExtents;
    return length(max(q, vec3(0.0))) + min(max(q.x, max(q.y, q.z)), 0.0);
}

float rmDynSdRoundBox(vec3 p, vec3 halfExtents, float radius) {
    float r = max(0.0, min(radius,
        min(halfExtents.x, min(halfExtents.y, halfExtents.z)) * 0.95));
    return rmDynSdBox(p, max(halfExtents - vec3(r), vec3(1.0e-4))) - r;
}

// Exact round-cone / tapered capsule signed distance along local Y.
float rmDynSdRoundCone(vec3 p, vec3 a, vec3 b, float r1, float r2) {
    vec3 ba = b - a;
    float l2 = dot(ba, ba);
    if (l2 < 1.0e-10) return length(p - a) - max(r1, r2);
    float rr = r1 - r2;
    float a2 = l2 - rr * rr;
    float il2 = 1.0 / l2;
    vec3 pa = p - a;
    float y = dot(pa, ba);
    float z = y - l2;
    vec3 xv = pa * l2 - ba * y;
    float x2 = dot(xv, xv);
    float y2 = y * y * l2;
    float z2 = z * z * l2;
    float k = sign(rr) * rr * rr * x2;
    if (sign(z) * a2 * z2 > k) return sqrt(x2 + z2) * il2 - r2;
    if (sign(y) * a2 * y2 < k) return sqrt(x2 + y2) * il2 - r1;
    return (sqrt(max(0.0, x2 * a2 * il2)) + y * rr) * il2 - r1;
}

vec3 rmDynRotateInv(vec4 qIn, vec3 v) {
    vec4 q = normalize(qIn);
    // Rotate by the conjugate quaternion: u = -q.xyz, w = q.w.
    vec3 u = -q.xyz;
    return v + 2.0 * q.w * cross(u, v) + 2.0 * cross(u, cross(u, v));
}

uint rmDynHashCell(int col, int row, uint seed) {
    uint h = seed;
    h ^= uint(col) * 374761393u;
    h ^= uint(row) * 668265263u;
    h ^= h >> 13u;
    h *= 1274126177u;
    h ^= h >> 16u;
    h *= 2246822519u;
    h ^= h >> 13u;
    return h;
}

float rmDynUnitHash(uint h) {
    return float(h & 0x00FFFFFFu) / 16777215.0;
}

struct RmDynWallSample {
    float distance;
    float variation;
    uint material; // 0 none/outside, 1 brick, 2 mortar
};

// Shared CPU/GLSL running-bond brick wall SDF. Wall-local coordinates are
// centred on the wall box (x width, y height, z thickness).
RmDynWallSample rmDynWallSample(vec3 p, DynamicSdfBody b) {
    const float width = b.wall0.x;
    const float height = b.wall0.y;
    const float thickness = b.wall0.z;
    const float brickWidth = b.wall0.w;
    const float brickHeight = b.wall1.x;
    const float mortar = b.wall1.y;
    const float mortarRecess = b.wall1.z;
    const float irregularity = b.wall1.w;
    const uint seed = b.meta.x;

    const float cellW = brickWidth + mortar;
    const float cellH = brickHeight + mortar;
    const float yRel = p.y + height * 0.5;
    const float rowF = floor(yRel / cellH);
    const int row = int(rowF);
    const bool odd = (row & 1) != 0;
    const float rowShift = odd ? cellW * 0.5 : 0.0;
    const float xRel = p.x + width * 0.5 - rowShift;
    const int col = int(floor(xRel / cellW));

    const uint h0 = rmDynHashCell(col, row, seed);
    const uint h1 = rmDynHashCell(col + 17, row - 31, seed ^ 0x9e3779b9u);
    const uint h2 = rmDynHashCell(col - 11, row + 23, seed ^ 0x85ebca6bu);
    const uint h3 = rmDynHashCell(col + 5, row + 7, seed ^ 0xc2b2ae35u);
    const float u0 = rmDynUnitHash(h0);
    const float u1 = rmDynUnitHash(h1);
    const float u2 = rmDynUnitHash(h2);
    const float u3 = rmDynUnitHash(h3);

    const float halfX = max(0.005,
        0.5 * (cellW - mortar) * (1.0 + (u1 - 0.5) * 0.16 * irregularity));
    const float halfY = max(0.005,
        0.5 * (cellH - mortar) * (1.0 + (u2 - 0.5) * 0.12 * irregularity));
    const float halfZ = max(0.01,
        thickness * 0.5 * (1.0 - 0.02 * u3 * irregularity));
    const vec3 center = vec3(
        (float(col) + 0.5) * cellW + rowShift - width * 0.5,
        (float(row) + 0.5) * cellH - height * 0.5, 0.0);
    const vec3 q = p - center;
    float brick = rmDynSdRoundBox(q, vec3(halfX, halfY, halfZ),
                                  min(0.008, brickHeight * 0.08));
    if (irregularity > 0.001) {
        const float chipR = 0.008 + 0.022 * irregularity * (0.35 + u0);
        const vec3 cornerSign = vec3((u1 > 0.5) ? 1.0 : -1.0,
                                     (u2 > 0.5) ? 1.0 : -1.0,
                                     (u3 > 0.5) ? 1.0 : -1.0);
        const vec3 corner = cornerSign * vec3(halfX, halfY, halfZ) -
                            cornerSign * vec3(chipR * 0.25);
        const float chip = length(q - corner) - chipR;
        brick = max(brick, -chip);
        const float bump = 0.0012 * irregularity *
            sin(q.x * 47.0 + u0 * 13.0) *
            sin(q.y * 53.0 + u1 * 17.0) *
            sin(q.z * 41.0 + u2 * 19.0);
        brick += bump;
    }

    const vec3 halfBox = vec3(width, height, thickness) * 0.5;
    const float mortarHalfZ = max(0.02, halfBox.z - mortarRecess);
    const float mortarD = rmDynSdRoundBox(
        p, vec3(halfBox.x, halfBox.y, mortarHalfZ),
        min(0.003, mortar * 0.2));
    const float outer = rmDynSdRoundBox(p, halfBox + vec3(0.002), 0.001) - 0.001;
    const float solid = max(min(brick, mortarD), outer);

    RmDynWallSample result;
    result.distance = solid;
    result.variation = u0;
    if (solid > 0.05 && brick > 0.02 && mortarD > 0.02)
        result.material = 0u;
    else if (brick <= 0.0 || brick < mortarD)
        result.material = 1u;
    else
        result.material = 2u;
    return result;
}

vec3 rmDynBodyLocal(uint idx, vec3 worldPos) {
    DynamicSdfBody b = rmDynBodies[idx];
    return rmDynRotateInv(b.rot, worldPos - b.posType.xyz);
}

float rmDynBodySdfLocal(uint idx, vec3 local, out uint material) {
    DynamicSdfBody b = rmDynBodies[idx];
    const uint type = b.meta.w;
    material = 0u;
    if (type == RM_DYN_SPHERE || type == RM_DYN_CHIP || type == RM_DYN_DUST) {
        return length(local) - b.shape.x;
    }
    if (type == RM_DYN_BOX) {
        return rmDynSdBox(local, b.shape.yzw);
    }
    if (type == RM_DYN_BRICK_BLOCK || type == RM_DYN_MORTAR_BLOCK) {
        return rmDynSdRoundBox(local, b.shape.yzw, b.shape.x);
    }
    if (type == RM_DYN_MORTAR_LATTICE) {
        vec3 halfExtents = max(b.shape.yzw, vec3(1.0e-4));
        float d = rmDynSdRoundBox(local, halfExtents, b.shape.x);
        const uint start = b.meta.y;
        const uint count = b.meta.z;
        for (uint i = 0u; i < count; ++i) {
            const uint planeIndex = start + i;
            if (planeIndex >= rmDynParams.y) break;
            const vec4 carve = rmDynPlanes[planeIndex];
            const float hole = length(local - carve.xyz) - carve.w;
            d = max(d, -hole);
        }
        material = 2u;
        return d;
    }
    if (type == RM_DYN_CAPSULE) {
        const float halfLength = max(b.shape.z, 1.0e-4);
        return rmDynSdRoundCone(local, vec3(0.0, -halfLength, 0.0),
                                vec3(0.0, halfLength, 0.0),
                                max(b.shape.x, 1.0e-4),
                                max(b.shape.y, 1.0e-4));
    }
    if (type == RM_DYN_ELLIPSOID) {
        const vec3 r = max(b.shape.xyz, vec3(1.0e-4));
        // Conservative ellipsoid distance (underestimates true distance by the
        // smallest semi-axis), preserving safe ray-march steps.
        return (length(local / r) - 1.0) * min(r.x, min(r.y, r.z));
    }
    if (type == RM_DYN_ROUNDED_BOX) {
        vec3 halfExtents = max(b.shape.yzw, vec3(1.0e-4));
        return rmDynSdRoundBox(local, halfExtents, b.shape.x);
    }
    if (type == RM_DYN_BRICK_WALL) {
        RmDynWallSample s = rmDynWallSample(local, b);
        float d = s.distance;
        if (b.cutMin.w > 0.5) {
            const vec3 cutCenter = (b.cutMin.xyz + b.cutMax.xyz) * 0.5;
            const vec3 cutHalf = max((b.cutMax.xyz - b.cutMin.xyz) * 0.5,
                                     vec3(1.0e-4));
            d = max(d, -rmDynSdBox(local - cutCenter, cutHalf));
        }
        material = s.material;
        return d;
    }
    // Voronoi brick-wall fragment: wall SDF in wall-local coordinates,
    // intersected with the retained box/Voronoi half-spaces (local frame is
    // centred at the fragment COM) and minus the projectile impact cavity.
    const vec3 pWall = local + b.home.xyz;
    RmDynWallSample s = rmDynWallSample(pWall, b);
    float d = s.distance;
    const uint start = b.meta.y;
    const uint count = b.meta.z;
    for (uint i = 0u; i < count; ++i) {
        vec4 pl = rmDynPlanes[start + i];
        d = max(d, dot(pl.xyz, local) - pl.w);
    }
    if (b.carveCenter.w > 0.5 && b.home.w > 0.0) {
        // Cylindrical impact tunnel along the wall-normal Z axis (shared with
        // the CPU fragment SDF and volume integration).
        const float cavity = length(pWall.xy - b.carveCenter.xy) - b.home.w;
        d = max(d, -cavity);
    }
    material = s.material;
    return d;
}

float rmDynBodySdfWorld(uint idx, vec3 worldPos, out uint material) {
    const vec3 local = rmDynBodyLocal(idx, worldPos);
    return rmDynBodySdfLocal(idx, local, material);
}

vec3 rmDynBodyGradient(uint idx, vec3 worldPos) {
    DynamicSdfBody b = rmDynBodies[idx];
    const vec3 size = b.boundsMax.xyz - b.boundsMin.xyz;
    const float e = max(0.0006, max(size.x, max(size.y, size.z)) * 0.0008);
    uint m;
    float dx = rmDynBodySdfWorld(idx, worldPos + vec3(e, 0.0, 0.0), m) -
               rmDynBodySdfWorld(idx, worldPos - vec3(e, 0.0, 0.0), m);
    float dy = rmDynBodySdfWorld(idx, worldPos + vec3(0.0, e, 0.0), m) -
               rmDynBodySdfWorld(idx, worldPos - vec3(0.0, e, 0.0), m);
    float dz = rmDynBodySdfWorld(idx, worldPos + vec3(0.0, 0.0, e), m) -
               rmDynBodySdfWorld(idx, worldPos - vec3(0.0, 0.0, e), m);
    vec3 g = vec3(dx, dy, dz);
    float len = length(g);
    return len > 1.0e-8 ? g / len : vec3(0.0, 1.0, 0.0);
}

int rmDynBodyMaterial(int idx, vec3 worldPos) {
    DynamicSdfBody b = rmDynBodies[int(idx)];
    const uint type = b.meta.w;
    if (type == RM_DYN_SPHERE) return 3;
    if (type == RM_DYN_BOX) return 4;
    if (type == RM_DYN_CHIP) return 4;
    if (type == RM_DYN_DUST) return 5;
    if (rmDynIsCharacterType(type)) return 0;
    if (type == RM_DYN_BRICK_BLOCK) return 1;
    if (type == RM_DYN_MORTAR_BLOCK) return 2;
    uint m = 0u;
    vec3 local = rmDynRotateInv(b.rot, worldPos - b.posType.xyz);
    rmDynBodySdfLocal(uint(idx), local, m);
    if (m == 1u) return 1;
    if (m == 2u) return 2;
    return 1;
}

bool rmDynRayBox(vec3 ro, vec3 rd, vec3 mn, vec3 mx, float tMax,
                 out float t0, out float t1) {
    t0 = 0.0;
    t1 = tMax;
    for (int a = 0; a < 3; ++a) {
        if (abs(rd[a]) < 1.0e-8) {
            if (ro[a] < mn[a] || ro[a] > mx[a]) return false;
        } else {
            float ta = (mn[a] - ro[a]) / rd[a];
            float tb = (mx[a] - ro[a]) / rd[a];
            if (ta > tb) { float tmp = ta; ta = tb; tb = tmp; }
            t0 = max(t0, ta);
            t1 = min(t1, tb);
            if (t0 > t1) return false;
        }
    }
    return t1 >= 0.0 && t0 <= tMax;
}

struct RmDynHit {
    bool hit;
    float t;
    vec3 normal;
    uint body;
    vec3 local;
    int material;
};

RmDynHit rmDynamicIntersect(vec3 ro, vec3 rd, float tMin, float tMax,
                            int maxSteps, bool includeDebris) {
    RmDynHit hitResult;
    hitResult.hit = false;
    hitResult.t = tMax;
    hitResult.normal = vec3(0.0, 1.0, 0.0);
    hitResult.body = 0u;
    hitResult.local = vec3(0.0);
    hitResult.material = 0;
    const uint bodyCount = min(rmDynParams.x, 2048u);
    if (bodyCount == 0u) return hitResult;
    const float rdLen = length(rd);
    if (rdLen < 1.0e-8) return hitResult;
    rd /= rdLen;
    for (uint idx = 0u; idx < bodyCount; ++idx) {
        DynamicSdfBody b = rmDynBodies[idx];
        const uint type = b.meta.w;
        if (!includeDebris &&
            (type == RM_DYN_CHIP || type == RM_DYN_DUST)) continue;
        const vec3 mn = b.boundsMin.xyz - vec3(0.006);
        const vec3 mx = b.boundsMax.xyz + vec3(0.006);
        float t0, t1;
        if (!rmDynRayBox(ro, rd, mn, mx, hitResult.t, t0, t1)) continue;
        float t = max(max(t0, tMin), 0.0) + 0.0002;
        const float tEnd = min(t1, hitResult.t);
        if (t >= tEnd) continue;
        for (int s = 0; s < maxSteps; ++s) {
            vec3 p = ro + rd * t;
            uint mat;
            float d = rmDynBodySdfWorld(idx, p, mat);
            const float eps = max(0.00035, t * 1.0e-5);
            if (d <= eps) {
                hitResult.hit = true;
                hitResult.t = t;
                hitResult.body = idx;
                hitResult.local = rmDynBodyLocal(idx, p);
                hitResult.normal = rmDynBodyGradient(idx, p);
                hitResult.material = rmDynBodyMaterial(int(idx), p);
                break;
            }
            float stepLen = max(d * 0.72, eps * 0.5);
            t += stepLen;
            if (t >= tEnd) break;
        }
    }
    return hitResult;
}

bool rmDynamicOccluded(vec3 ro, vec3 rd, float tMax, uint skipBody) {
    const uint bodyCount = min(rmDynParams.x, 2048u);
    if (bodyCount == 0u) return false;
    const float rdLen = length(rd);
    if (rdLen < 1.0e-8) return false;
    vec3 dir = rd / rdLen;
    for (uint idx = 0u; idx < bodyCount; ++idx) {
        if (idx == skipBody) continue;
        DynamicSdfBody b = rmDynBodies[idx];
        if (b.meta.w == RM_DYN_CHIP || b.meta.w == RM_DYN_DUST) continue;
        const vec3 mn = b.boundsMin.xyz - vec3(0.004);
        const vec3 mx = b.boundsMax.xyz + vec3(0.004);
        float t0, t1;
        if (!rmDynRayBox(ro, dir, mn, mx, tMax, t0, t1)) continue;
        float t = max(t0, 0.0) + 0.0002;
        const float tEnd = min(t1, tMax);
        if (t >= tEnd) continue;
        for (int s = 0; s < 36; ++s) {
            vec3 p = ro + dir * t;
            uint mat;
            float d = rmDynBodySdfWorld(idx, p, mat);
            const float eps = max(0.0006, t * 2.0e-5);
            if (d <= eps) return true;
            t += max(d * 0.75, eps * 0.5);
            if (t >= tEnd) break;
        }
    }
    return false;
}

// Approximate diffuse/reflection albedo of a dynamic body at a world point,
// shared by GI bounce rays, water secondary lobes and shortcut shading.
vec3 rmDynamicAlbedoAt(uint idx, vec3 worldPos) {
    if (idx >= min(rmDynParams.x, 2048u)) return vec3(0.5);
    DynamicSdfBody b = rmDynBodies[idx];
    const uint type = b.meta.w;
    const vec3 local = rmDynRotateInv(b.rot, worldPos - b.posType.xyz);
    if (type == RM_DYN_SPHERE) return vec3(0.30, 0.32, 0.35);
    if (type == RM_DYN_BOX) return vec3(0.42, 0.40, 0.37);
    if (rmDynIsCharacterType(type)) {
        // Wildlife palette records: home.w = 1, home.xyz = resolved RGB,
        // meta.y = slot, meta.z = 63 neutral. Human/insect keep home.w = 0.
        if (b.home.w > 0.5) return b.home.xyz;
        const uint style = b.meta.z;
        if (style == RM_CHAR_STYLE_SHIRT) return vec3(0.12, 0.29, 0.42);
        if (style == RM_CHAR_STYLE_PANTS) return vec3(0.10, 0.12, 0.17);
        if (style == RM_CHAR_STYLE_SHOES) return vec3(0.055, 0.050, 0.045);
        if (style == RM_CHAR_STYLE_HAIR) return vec3(0.050, 0.038, 0.028);
        if (style == RM_CHAR_STYLE_EYE) return vec3(0.070, 0.058, 0.048);
        if (style == RM_CHAR_STYLE_BONE) return vec3(0.82, 0.78, 0.66);
        if (style == RM_CHAR_STYLE_MUSCLE) return vec3(0.46, 0.085, 0.075);
        if (style == RM_CHAR_STYLE_TENDON) return vec3(0.78, 0.72, 0.60);
        if (style == RM_CHAR_STYLE_FASCIA) return vec3(0.75, 0.73, 0.65);
        if (style == RM_CHAR_STYLE_FAT) return vec3(0.86, 0.70, 0.36);
        if (style == RM_CHAR_STYLE_VISCERAL_FAT) return vec3(0.78, 0.56, 0.30);
        if (style == RM_CHAR_STYLE_TEETH) return vec3(0.86, 0.84, 0.76);
        if (style == RM_CHAR_STYLE_GUMS) return vec3(0.62, 0.18, 0.20);
        if (style == RM_CHAR_STYLE_NAIL) return vec3(0.84, 0.62, 0.54);
        if (style == RM_CHAR_STYLE_CARTILAGE) return vec3(0.72, 0.80, 0.82);
        if (style == RM_CHAR_STYLE_EYE_SCLERA) return vec3(0.86, 0.84, 0.80);
        if (style == RM_CHAR_STYLE_EYE_IRIS) return vec3(0.20, 0.30, 0.38);
        if (style == RM_CHAR_STYLE_EYE_PUPIL) return vec3(0.015, 0.015, 0.020);
        if (style == RM_CHAR_STYLE_SKIN_EPIDERMIS) return vec3(0.66, 0.46, 0.35);
        if (style == RM_CHAR_STYLE_SKIN_DERMIS) return vec3(0.68, 0.38, 0.30);
        if (style == RM_CHAR_STYLE_MUCOSA) return vec3(0.70, 0.24, 0.25);
        if (style == RM_CHAR_STYLE_TONGUE) return vec3(0.66, 0.22, 0.24);
        if (style == RM_CHAR_STYLE_LIGAMENT) return vec3(0.72, 0.68, 0.58);
        if (style == RM_CHAR_STYLE_EYE_CORNEA) return vec3(0.78, 0.86, 0.90);
        return vec3(0.66, 0.46, 0.35);
    }
    if (type == RM_DYN_MORTAR_BLOCK || type == RM_DYN_MORTAR_LATTICE) {
        float grain = rmDynUnitHash(rmDynHashCell(
            int(floor(local.x * 113.0 + local.z * 71.0)),
            int(floor(local.y * 109.0 + local.z * 67.0)),
            b.meta.x ^ 0x51ed270bu));
        float damp = 0.85 + 0.15 * rmDynUnitHash(rmDynHashCell(
            int(floor(local.y * 31.0 + local.x * 17.0)),
            int(floor(local.z * 29.0)), b.meta.x ^ 0x27d4eb2fu));
        return mix(vec3(0.43, 0.41, 0.37), vec3(0.68, 0.65, 0.58), grain) * damp;
    }
    if (type == RM_DYN_BRICK_BLOCK) {
        const int col = int(b.meta.y & 0xFFFFu);
        const int row = int((b.meta.y >> 16u) & 0xFFFFu);
        const uint brickSeed = b.meta.x ^ (b.meta.y * 0x9e3779b1u);
        float grain = rmDynUnitHash(rmDynHashCell(
            int(floor(local.x * 231.0 + local.z * 97.0)),
            int(floor(local.y * 227.0 + local.z * 89.0)),
            b.meta.x ^ 0x9e3779b9u));
        float speckle = rmDynUnitHash(rmDynHashCell(
            int(floor(local.x * 613.0 + local.y * 389.0)),
            col * 31 + row * 17, brickSeed ^ 0x7f4a7c15u));
        vec3 brick = mix(vec3(0.40, 0.145, 0.085), vec3(0.69, 0.31, 0.175),
                         rmDynUnitHash(rmDynHashCell(col, row, b.meta.x)));
        // Occasional darker over-fired bricks and pale mortar dust residue.
        brick *= 0.82 + 0.34 * rmDynUnitHash(brickSeed ^ 0x165667b1u);
        brick *= 0.88 + 0.22 * grain;
        brick += vec3(0.055, 0.050, 0.042) * pow(speckle, 4.0) * 0.35;
        return brick;
    }
    if (type == RM_DYN_DUST) {
        float h = rmDynUnitHash(b.meta.x);
        return mix(vec3(0.48, 0.41, 0.33), vec3(0.68, 0.60, 0.49), h);
    }
    if (type == RM_DYN_CHIP) {
        float h = rmDynUnitHash(b.meta.x);
        return mix(vec3(0.42, 0.24, 0.16), vec3(0.62, 0.38, 0.26), h);
    }
    const vec3 pWall = (type == RM_DYN_BRICK_WALL) ? local : local + b.home.xyz;
    RmDynWallSample s = rmDynWallSample(pWall, b);
    vec3 brick = mix(vec3(0.50, 0.22, 0.14), vec3(0.72, 0.37, 0.24),
                     s.variation);
    float brickShade = 0.86 + 0.28 * rmDynUnitHash(rmDynHashCell(
        int(floor((pWall.x + b.wall0.x * 0.5) / (b.wall0.w + b.wall1.y))),
        int(floor((pWall.y + b.wall0.y * 0.5) / (b.wall1.x + b.wall1.y))),
        b.meta.x ^ 0x51ed270bu));
    brick *= brickShade;
    vec3 mortar = vec3(0.54, 0.50, 0.44);
    return (s.material == 2u) ? mortar : brick;
}

// Per-body cavity/edge ambient-occlusion weight and subtle exposed-fracture
// highlight mask. Shared by dynamic shading for individual bricks, mortar
// joints, Voronoi wall fragments and general solid boxes.
void rmDynamicSurfaceDetail(uint idx, vec3 worldPos, out float ao, out float wear) {
    ao = 1.0;
    wear = 0.0;
    if (idx >= min(rmDynParams.x, 2048u)) return;
    DynamicSdfBody b = rmDynBodies[idx];
    const uint type = b.meta.w;
    const vec3 local = rmDynRotateInv(b.rot, worldPos - b.posType.xyz);
    if (type == RM_DYN_BRICK_BLOCK) {
        const vec3 he = max(b.shape.yzw, vec3(1.0e-4));
        const vec3 uvw = abs(local) / he;
        const float maxC = max(uvw.x, max(uvw.y, uvw.z));
        const float edge = smoothstep(0.72, 1.0, maxC);
        const float corner = smoothstep(0.60, 1.0, uvw.x) *
                             smoothstep(0.60, 1.0, uvw.y) *
                             smoothstep(0.60, 1.0, uvw.z);
        const float pores = rmDynUnitHash(rmDynHashCell(
            int(floor(local.x * 401.0 + local.z * 173.0)),
            int(floor(local.y * 389.0 + local.z * 157.0)),
            b.meta.x ^ 0x51ed270bu));
        ao = 1.0 - 0.16 * edge - 0.14 * corner - 0.10 * smoothstep(0.72, 1.0, pores);
        wear = clamp(0.55 * edge + 0.80 * corner, 0.0, 1.0);
        // Freshly exposed fracture edges on detached bricks read slightly
        // brighter and rougher than the fired face.
        if (b.meta.z > 0.5) wear = clamp(wear + 0.25 * edge, 0.0, 1.0);
    } else if (type == RM_DYN_MORTAR_BLOCK || type == RM_DYN_MORTAR_LATTICE) {
        const vec3 he = max(b.shape.yzw, vec3(1.0e-4));
        const vec3 uvw = abs(local) / he;
        const float edge = smoothstep(0.65, 1.0, max(uvw.x, max(uvw.y, uvw.z)));
        const float pores = rmDynUnitHash(rmDynHashCell(
            int(floor(local.x * 337.0 + local.z * 181.0)),
            int(floor(local.y * 331.0 + local.z * 163.0)),
            b.meta.x ^ 0x27d4eb2fu));
        ao = 1.0 - 0.24 * edge - 0.16 * smoothstep(0.62, 1.0, pores);
        wear = 0.20 * edge;
    } else if (type == RM_DYN_BRICK_WALL || type == RM_DYN_BRICK_FRAGMENT) {
        const vec3 pWall = (type == RM_DYN_BRICK_WALL) ? local
                                                       : local + b.home.xyz;
        const float grain = rmDynUnitHash(rmDynHashCell(
            int(floor(pWall.x * 389.0 + pWall.z * 173.0)),
            int(floor(pWall.y * 373.0 + pWall.z * 149.0)),
            b.meta.x ^ 0x7f4a7c15u));
        // Wall face/mortar cavities plus a fracture-facing highlight for
        // Voronoi pieces exposed in the opening.
        ao = 0.92 - 0.14 * smoothstep(0.62, 1.0, grain);
        wear = (type == RM_DYN_BRICK_FRAGMENT)
            ? clamp(0.25 + 0.35 * smoothstep(0.55, 1.0, grain), 0.0, 1.0)
            : 0.18 * smoothstep(0.55, 1.0, grain);
    } else if (type == RM_DYN_CHIP) {
        const float grain = rmDynUnitHash(rmDynHashCell(
            int(floor(local.x * 421.0)), int(floor(local.y * 397.0)),
            b.meta.x ^ 0x9e3779b9u));
        ao = 0.78 + 0.22 * grain;
        wear = 0.35;
    } else if (rmDynIsCharacterType(type)) {
        const uint style = b.meta.z;
        if (style == RM_CHAR_STYLE_SKIN || style == RM_CHAR_STYLE_SKIN_EPIDERMIS ||
            style == RM_CHAR_STYLE_SKIN_DERMIS) {
            // Micro-pores and directional wrinkle/fold modulation.
            const float pores = rmDynUnitHash(rmDynHashCell(
                int(floor(local.x * 910.0 + local.z * 670.0)),
                int(floor(local.y * 880.0 + local.z * 610.0)),
                b.meta.x ^ 0x51ed270bu));
            const float folds = 0.5 + 0.5 * sin(local.y * 260.0 +
                                                local.x * 90.0 + b.meta.x);
            ao = 1.0 - 0.10 * smoothstep(0.72, 1.0, pores) -
                 0.06 * folds * folds;
            wear = 0.08 * smoothstep(0.8, 1.0, pores);
        } else if (style == RM_CHAR_STYLE_MUSCLE) {
            const float fibre = 0.5 + 0.5 * sin(local.y * 520.0 +
                                               local.x * 120.0);
            ao = 0.86 + 0.14 * fibre;
            wear = 0.12 * fibre;
        } else if (style == RM_CHAR_STYLE_BONE) {
            const float pore = rmDynUnitHash(rmDynHashCell(
                int(floor(local.x * 360.0)), int(floor(local.y * 340.0)),
                b.meta.x ^ 0x7f4a7c15u));
            ao = 1.0 - 0.14 * smoothstep(0.72, 1.0, pore);
        } else if (style == RM_CHAR_STYLE_TENDON ||
                   style == RM_CHAR_STYLE_LIGAMENT ||
                   style == RM_CHAR_STYLE_EYE_CORNEA ||
                   style == RM_CHAR_STYLE_FASCIA) {
            const float fibre = 0.5 + 0.5 * sin(local.y * 640.0 +
                                               local.x * 70.0);
            ao = 0.9 + 0.10 * fibre;
        } else if (style == RM_CHAR_STYLE_FAT ||
                   style == RM_CHAR_STYLE_VISCERAL_FAT) {
            const float lobule = rmDynUnitHash(rmDynHashCell(
                int(floor(local.x * 170.0 + local.z * 110.0)),
                int(floor(local.y * 160.0 + local.z * 100.0)),
                b.meta.x ^ 0x27d4eb2fu));
            ao = 0.9 + 0.1 * lobule;
        }
    }
}

#else

// ── Dynamic SDF scene layer (set=2 bindings 3/4/5) ─────────────────────────
// Analytic SDF bodies outside the static octree: the procedural brick wall
// (intact or cut after fracture), the dense projectile sphere, Voronoi
// brick-wall fragments (max(wallSDF, half-space planes, -impact cavity)) and
// visual chip/dust spheres. Every field is the shared procedural wall/brick
// SDF algorithm mirrored from src/geometry/physics/SdfBrickWallSdf.cpp; no
// triangle mesh, convex hull or generated SDF array is ever involved.
// Records are DynamicSdfBodyGpu (192 B, 12 x vec4/uvec4).

struct DynamicSdfBody {
    vec4 posType;
    vec4 rot;
    vec4 boundsMin;
    vec4 boundsMax;
    vec4 shape;
    vec4 wall0;       // width, height, thickness, brickWidth
    vec4 wall1;       // brickHeight, mortar, mortarRecess, irregularity
    vec4 home;        // xyz wall-local fragment COM, w carve radius
    vec4 carveCenter; // xyz wall-local carve centre, w enabled
    vec4 cutMin;      // xyz wall-local cut min, w enabled
    vec4 cutMax;      // xyz wall-local cut max
    uvec4 meta;       // x seed, y plane start, z plane count, w type
};

layout(std430, set = 2, binding = 3) readonly buffer RaymarchDynamicBodies {
    DynamicSdfBody rmDynBodies[];
};
layout(std430, set = 2, binding = 4) readonly buffer RaymarchDynamicPlanes {
    vec4 rmDynPlanes[];
};
layout(std430, set = 2, binding = 5) readonly buffer RaymarchDynamicParams {
    uvec4 rmDynParams; // x bodies, y planes, z character word count, w reserved
};
layout(std430, set = 2, binding = 7) readonly buffer RaymarchCharacterWords {
    vec4 rmCharWords[];
};

// Dynamic shading sets this to its own body index so the shadow ray does not
// self-occlude; static octree shading leaves it at "skip none".
uint rmDynamicShadowSkipBody = 0xFFFFFFFFu;

const uint RM_DYN_SPHERE = 0u;
const uint RM_DYN_BOX = 1u;
const uint RM_DYN_BRICK_WALL = 2u;
const uint RM_DYN_BRICK_FRAGMENT = 3u;
const uint RM_DYN_CHIP = 4u;
const uint RM_DYN_DUST = 5u;
const uint RM_DYN_BRICK_BLOCK = 6u;
const uint RM_DYN_MORTAR_BLOCK = 7u;
const uint RM_DYN_CAPSULE = 8u;
const uint RM_DYN_ELLIPSOID = 9u;
const uint RM_DYN_MORTAR_LATTICE = 10u;
const uint RM_DYN_ROUNDED_BOX = 11u;
const uint RM_DYN_CHARACTER_FIELD = 12u;

// Character material styles (must match CharacterMaterialStyle in
// src/geometry/character/CharacterMaterialStyle.hpp).
const uint RM_CHAR_STYLE_SKIN = 0u;
const uint RM_CHAR_STYLE_SHIRT = 1u;
const uint RM_CHAR_STYLE_PANTS = 2u;
const uint RM_CHAR_STYLE_SHOES = 3u;
const uint RM_CHAR_STYLE_HAIR = 4u;
const uint RM_CHAR_STYLE_EYE = 5u;
const uint RM_CHAR_STYLE_BONE = 6u;
const uint RM_CHAR_STYLE_MUSCLE = 7u;
const uint RM_CHAR_STYLE_TENDON = 8u;
const uint RM_CHAR_STYLE_FASCIA = 9u;
const uint RM_CHAR_STYLE_FAT = 10u;
const uint RM_CHAR_STYLE_VISCERAL_FAT = 11u;
const uint RM_CHAR_STYLE_TEETH = 12u;
const uint RM_CHAR_STYLE_GUMS = 13u;
const uint RM_CHAR_STYLE_NAIL = 14u;
const uint RM_CHAR_STYLE_CARTILAGE = 15u;
const uint RM_CHAR_STYLE_EYE_SCLERA = 16u;
const uint RM_CHAR_STYLE_EYE_IRIS = 17u;
const uint RM_CHAR_STYLE_EYE_PUPIL = 18u;
const uint RM_CHAR_STYLE_SKIN_EPIDERMIS = 19u;
const uint RM_CHAR_STYLE_SKIN_DERMIS = 20u;
const uint RM_CHAR_STYLE_MUCOSA = 21u;
const uint RM_CHAR_STYLE_TONGUE = 22u;
const uint RM_CHAR_STYLE_LIGAMENT = 23u;
const uint RM_CHAR_STYLE_EYE_CORNEA = 24u;
const uint RM_CHAR_STYLE_EYELASH = 25u;
const uint RM_CHAR_STYLE_LIP_VERMILION = 26u;
const uint RM_CHAR_STYLE_BRAIN = 27u;
const uint RM_CHAR_STYLE_DENTAL_ENAMEL = 28u;
const uint RM_CHAR_STYLE_DENTAL_DENTIN = 29u;
const uint RM_CHAR_STYLE_DENTAL_PULP = 30u;
const uint RM_CHAR_STYLE_DENTAL_CEMENTUM = 31u;
const uint RM_CHAR_STYLE_PERIODONTAL_LIGAMENT = 32u;
const uint RM_CHAR_STYLE_ALVEOLAR_BONE = 33u;
const uint RM_CHAR_STYLE_NUCLEUS_PULPOSUS = 34u;

bool rmDynIsCharacterType(uint type) {
    return type == RM_DYN_CAPSULE || type == RM_DYN_ELLIPSOID ||
           type == RM_DYN_ROUNDED_BOX || type == RM_DYN_CHARACTER_FIELD;
}

float rmDynSdBox(vec3 p, vec3 halfExtents) {
    vec3 q = abs(p) - halfExtents;
    return length(max(q, vec3(0.0))) + min(max(q.x, max(q.y, q.z)), 0.0);
}

float rmDynSdRoundBox(vec3 p, vec3 halfExtents, float radius) {
    float r = max(0.0, min(radius,
        min(halfExtents.x, min(halfExtents.y, halfExtents.z)) * 0.95));
    return rmDynSdBox(p, max(halfExtents - vec3(r), vec3(1.0e-4))) - r;
}

// Exact round-cone / tapered capsule signed distance along local Y.
float rmDynSdRoundCone(vec3 p, vec3 a, vec3 b, float r1, float r2) {
    vec3 ba = b - a;
    float l2 = dot(ba, ba);
    if (l2 < 1.0e-10) return length(p - a) - max(r1, r2);
    float rr = r1 - r2;
    float a2 = l2 - rr * rr;
    float il2 = 1.0 / l2;
    vec3 pa = p - a;
    float y = dot(pa, ba);
    float z = y - l2;
    vec3 xv = pa * l2 - ba * y;
    float x2 = dot(xv, xv);
    float y2 = y * y * l2;
    float z2 = z * z * l2;
    float k = sign(rr) * rr * rr * x2;
    if (sign(z) * a2 * z2 > k) return sqrt(x2 + z2) * il2 - r2;
    if (sign(y) * a2 * y2 < k) return sqrt(x2 + y2) * il2 - r1;
    return (sqrt(max(0.0, x2 * a2 * il2)) + y * rr) * il2 - r1;
}

vec3 rmDynRotateInv(vec4 qIn, vec3 v) {
    vec4 q = normalize(qIn);
    // Rotate by the conjugate quaternion: u = -q.xyz, w = q.w.
    vec3 u = -q.xyz;
    return v + 2.0 * q.w * cross(u, v) + 2.0 * cross(u, cross(u, v));
}

// ── Combined character field (set=2 binding=7 word buffer) ────────────────
// Mirrors CharacterSdfModel.hpp/.cpp: a single body record references
// primitives, pre-framed swept-tube segments, primitive BVH nodes, composition domains
// (layer + style + surface group) and a group BVH. Primitives within a domain
// use the ordered polynomial smooth union; domains use a hard minimum.
// All offsets/counts are stored in the body's unused fields (192 B preserved).
struct RmCharField {
    uint primOffset;
    uint sweepOffset;
    uint primNodeOffset;
    uint groupOffset;
    uint groupNodeOffset;
    uint primCount;
    uint sweepCount;
    uint primNodeCount;
    uint groupCount;
    uint groupNodeCount;
    uint groupRoot;
};

RmCharField rmCharFieldFromBody(DynamicSdfBody b) {
    RmCharField f;
    // Character field layout lives in shape/cutMin/cutMax (fields unused by
    // the water-only legacy dynamic SDF fallback path); wall0/wall1/home keep
    // benign far-away wall parameters so a frozen water module safely misses
    // character bodies while solid shading reads the combined field here.
    f.primOffset = uint(b.cutMin.x + 0.5);
    f.sweepOffset = uint(b.cutMin.y + 0.5);
    f.primNodeOffset = uint(b.cutMin.z + 0.5);
    f.groupOffset = uint(b.cutMin.w + 0.5);
    f.groupNodeOffset = uint(b.cutMax.x + 0.5);
    f.groupRoot = uint(b.cutMax.y + 0.5);
    f.groupNodeCount = uint(b.cutMax.w + 0.5);
    f.primCount = uint(b.shape.x + 0.5);
    f.sweepCount = uint(b.shape.y + 0.5);
    f.primNodeCount = uint(b.shape.z + 0.5);
    f.groupCount = uint(b.shape.w + 0.5);
    return f;
}

float rmCharSmoothMin(float a, float b, float k) {
    if (!(k > 1.0e-6)) return min(a, b);
    float h = clamp(0.5 + 0.5 * (b - a) / k, 0.0, 1.0);
    return mix(b, a, h) - k * h * (1.0 - h);
}

float rmCharSmoothMax(float a, float b, float k) {
    return -rmCharSmoothMin(-a, -b, k);
}

// Compact evaluator for subtractive CSG primitives (ellipsoid, sphere,
// rounded box and tapered capsule). Kept separate from rmCharSdPrimitive so
// inlining cut handling into every combined-field evaluation site does not
// duplicate the large swept-tube/CurvedPlate evaluators.
float rmCharSdCutPrimitive(vec3 worldPos, vec4 centerKind, vec4 rot,
                           vec4 radiiBlend, vec4 bevelMeta,
                           out float blendRadius) {
    const uint kind = uint(centerKind.w + 0.5);
    blendRadius = radiiBlend.w;
    vec3 q = rmDynRotateInv(rot, worldPos - centerKind.xyz);
    if (kind == 2u) return length(q) - max(radiiBlend.x, 1.0e-4);
    if (kind == 1u) {
        vec3 r = max(radiiBlend.xyz, vec3(1.0e-4));
        float minR = min(r.x, min(r.y, r.z));
        float k0 = length(q / r);
        float k1 = length(q / (r * r));
        float s = k1 > 1.0e-9 ? k0 / k1 : minR;
        float w = smoothstep(0.35, 0.85, k0);
        return (k0 - 1.0) * mix(minR, s, w);
    }
    if (kind == 3u) {
        vec3 halfExtents = max(radiiBlend.xyz, vec3(1.0e-4));
        return rmDynSdRoundBox(q, halfExtents, bevelMeta.x);
    }
    float halfLength = max(radiiBlend.z, 1.0e-4);
    return rmDynSdRoundCone(q, vec3(0.0, -halfLength, 0.0),
                            vec3(0.0, halfLength, 0.0),
                            max(radiiBlend.x, 1.0e-4),
                            max(radiiBlend.y, 1.0e-4));
}

float rmCharBoxDistance(vec3 p, vec3 mn, vec3 mx) {
    vec3 d = max(max(mn - p, p - mx), vec3(0.0));
    return length(d);
}

// Pre-framed swept-tube segments (4 vec4 each) mirror
// CharacterSdfGpuSweepSegment: aWidth/bWidth carry the endpoints and lateral
// width radii, upAThick/upBThick carry the baked in-plane up frames and
// thickness radii. Each segment evaluates the conservative elliptical metric
// (||v_local / (width, thickness, cap)|| - 1) * cap with cap = min(ra, rb).
float rmCharSweptTube(vec3 q, uint sweepBase, uint start, uint count,
                      float profilePower, float sweepCapScale) {
    if (count == 0u) return length(q) - 0.001;
    float best = 1.0e30;
    for (uint i = 0u; i < count; ++i) {
        uint base = sweepBase + (start + i) * 4u;
        vec4 aw = rmCharWords[base];
        vec4 bw = rmCharWords[base + 1u];
        vec4 ua = rmCharWords[base + 2u];
        vec4 ub = rmCharWords[base + 3u];
        vec3 a = aw.xyz;
        vec3 ab = bw.xyz - a;
        float l2 = dot(ab, ab);
        if (l2 < 1.0e-12) {
            float r = max(min(aw.w, ua.w), 5.0e-6);
            best = min(best, length(q - a) - r);
            continue;
        }
        vec3 tangent = ab * inversesqrt(l2);
        float t = clamp(dot(q - a, ab) / l2, 0.0, 1.0);
        vec3 v = q - (a + ab * t);
        vec3 up = mix(ua.xyz, ub.xyz, t);
        float ul2 = dot(up, up);
        up = ul2 > 1.0e-12 ? up * inversesqrt(ul2) : vec3(0.0, 0.0, 1.0);
        vec3 side = cross(tangent, up);
        float ra = max(mix(max(aw.w, 5.0e-6), max(bw.w, 5.0e-6), t), 5.0e-6);
        float rb = max(mix(max(ua.w, 5.0e-6), max(ub.w, 5.0e-6), t), 5.0e-6);
        float cap = min(ra, rb);
        float x = dot(v, side);
        float y = dot(v, up);
        float z = dot(v, tangent);
        float ux = abs(x) / ra;
        float uy = abs(y) / rb;
        float cross = sqrt(ux * ux + uy * uy);
        if (profilePower > 2.001) {
            cross = pow(pow(ux, profilePower) + pow(uy, profilePower),
                        1.0 / profilePower);
        }
        float capZ = max(cap * sweepCapScale, 5.0e-6);
        float uz = z / capZ;
        float k0 = sqrt(cross * cross + uz * uz);
        float radial = min(cap, capZ);
        float taperSlope = max(abs(bw.w - aw.w), abs(ub.w - ua.w)) *
                           inversesqrt(max(l2, 1.0e-12));
        float dRaw = (k0 - 1.0) * radial;
        float taperK = taperSlope / max(radial, 1.0e-6);
        best = min(best, dRaw /
                   (1.0 + min(max(taperK * dRaw, 0.0), 0.25)));
    }
    return best;
}

// Thin doubly-curved anatomical plate (kind 5): local X=width, Y=length,
// Z=dorsal. Mirrors evaluateCurvedPlateRaw in CharacterSdfModel.cpp exactly.
float rmCharSdCurvedPlate(vec3 q, vec3 radii, float bevel,
                          vec2 curvature, float profilePower, float taperRaw) {
    float W = max(radii.x, 1.0e-4);
    float L = max(radii.y, 1.0e-4);
    float H = max(radii.z, 1.0e-5);
    float ct = clamp(curvature.x, 0.0, 0.45);
    float cl = clamp(curvature.y, 0.0, 0.35);
    float power = clamp(profilePower, 2.0, 4.0);
    float taper = clamp(taperRaw, 0.45, 1.10);
    float yn = q.y / L;
    float taperT = clamp((yn + 0.10) / 0.95, 0.0, 1.0);
    float taperBlend = taperT * taperT * (3.0 - 2.0 * taperT);
    float halfWidthAtY = W * mix(1.0, taper, taperBlend);
    float ux = abs(q.x) / max(halfWidthAtY, 1.0e-5);
    float uy = abs(q.y) / L;
    float rp = pow(pow(ux, power) + pow(uy, power), 1.0 / power);
    float planScale =
        min(W, L) * pow(2.0, 0.5 - 1.0 / power) * 0.82;
    float dPlan = (rp - 1.0) * planScale;
    float zMid = -(ct / W) * q.x * q.x - (cl / L) * q.y * q.y;
    float vn = clamp(yn, -1.5, 1.5);
    float freeBlend = clamp((vn - 0.45) / 0.55, 0.0, 1.0);
    float freeT = freeBlend * freeBlend * (3.0 - 2.0 * freeBlend);
    float rootBlend = clamp((vn + 1.0) / 0.8, 0.0, 1.0);
    float rootT = rootBlend * rootBlend * (3.0 - 2.0 * rootBlend);
    float thickProfile = mix(1.0, 0.72, freeT) * mix(0.92, 1.04, rootT);
    float halfTh = H * thickProfile;
    float slopeX = (2.0 * ct / W) * q.x;
    float slopeY = (2.0 * cl / L) * q.y;
    float zScale = 0.86 / sqrt(1.0 + slopeX * slopeX + slopeY * slopeY);
    float dThick = (abs(q.z - zMid) - halfTh) * zScale;
    float edgeR = clamp(bevel, 0.0, min(min(W, L), H) * 0.85);
    float r = min(edgeR, H * 0.55);
    float a = dPlan + r;
    float b = dThick + r;
    float rounded = length(vec2(max(a, 0.0), max(b, 0.0))) +
                    min(max(a, b), 0.0) - r;
    return rounded * 0.90;
}

float rmCharSdPrimitive(vec3 worldPos, vec4 centerKind, vec4 rot,
                        vec4 radiiBlend, vec4 bevelMeta, uint sweepOffset,
                        float profilePower, float sweepCapScale,
                        out float blendRadius) {
    const uint kind = uint(centerKind.w + 0.5);
    blendRadius = radiiBlend.w;
    vec3 q = rmDynRotateInv(rot, worldPos - centerKind.xyz);
    if (kind == 2u) return length(q) - max(radiiBlend.x, 1.0e-4);
    if (kind == 1u) {
        vec3 r = max(radiiBlend.xyz, vec3(1.0e-4));
        float minR = min(r.x, min(r.y, r.z));
        float k0 = length(q / r);
        float k1 = length(q / (r * r));
        float s = k1 > 1.0e-9 ? k0 / k1 : minR;
        float w = smoothstep(0.35, 0.85, k0);
        return (k0 - 1.0) * mix(minR, s, w);
    }
    if (kind == 3u) {
        vec3 halfExtents = max(radiiBlend.xyz, vec3(1.0e-4));
        return rmDynSdRoundBox(q, halfExtents, bevelMeta.x);
    }
    if (kind == 4u) {
        uint start = uint(bevelMeta.y + 0.5);
        uint count = uint(bevelMeta.z + 0.5);
        return rmCharSweptTube(q, sweepOffset, start, count, profilePower,
                               sweepCapScale);
    }
    if (kind == 5u) {
        return rmCharSdCurvedPlate(q, radiiBlend.xyz, bevelMeta.x,
                                   bevelMeta.yz, profilePower, sweepCapScale);
    }
    // Tapered capsule / round cone (kind 0).
    float halfLength = max(radiiBlend.z, 1.0e-4);
    return rmDynSdRoundCone(q, vec3(0.0, -halfLength, 0.0),
                            vec3(0.0, halfLength, 0.0),
                            max(radiiBlend.x, 1.0e-4),
                            max(radiiBlend.y, 1.0e-4));
}

float rmCharEvalGroup(vec3 p, uint groupIndex, uint primOffset,
                      uint sweepOffset, uint primNodeOffset,
                      uint primNodeCount, uint primCount, uint groupOffset,
                      out uint outRegion, out uint outSubId) {
    outRegion = 0u;
    outSubId = 0u;
    uint gBase = groupOffset + groupIndex * 4u;
    vec4 g0 = rmCharWords[gBase];
    vec4 g2 = rmCharWords[gBase + 2u];
    uint root = uint(g0.w + 0.5);
    float current = 1.0e30;
    float minHard = 1.0e30;
    uint minRegion = 0u;
    uint minSubId = 0u;
    vec4 g3 = rmCharWords[gBase + 3u];
    uint packedCuts = uint(g3.w + 0.5);
    uint cutStart = packedCuts >> 8u;
    uint cutCount = packedCuts & 255u;
    // Single fixed left-then-right BVH traversal. Leaf primitives are folded
    // in the deterministic tree order with the ordered polynomial smooth
    // union; a subtree is skipped only when its conservative lower bound is
    // beyond current + nodeMaxBlend (then every primitive in it is a no-op).
    int stack[16];
    int sp = 0;
    stack[sp++] = int(root);
    while (sp > 0) {
        int ni = stack[--sp];
        if (ni < 0 || uint(ni) >= primNodeCount) continue;
        uint nBase = primNodeOffset + uint(ni) * 4u;
        vec4 n0 = rmCharWords[nBase];
        vec4 n1 = rmCharWords[nBase + 1u];
        vec4 n2 = rmCharWords[nBase + 2u];
        vec4 n3 = rmCharWords[nBase + 3u];
        uint count = uint(n1.w + 0.5);
        float maxBlend = n2.z;
        float dbox = rmCharBoxDistance(p, n0.xyz, n1.xyz);
        float lb = dbox > 1.0e-7 ? n2.w * dbox : n3.x;
        if (current < 1.0e29 && lb >= current + maxBlend) continue;
        if (count > 0u) {
            uint start = uint(n0.w + 0.5);
            for (uint i = 0u; i < count; ++i) {
                uint pi = start + i;
                if (pi >= primCount) break;
                uint pBase = primOffset + pi * 7u;
                vec4 c = rmCharWords[pBase];
                vec4 rot = rmCharWords[pBase + 1u];
                vec4 radii = rmCharWords[pBase + 2u];
                vec4 bevel = rmCharWords[pBase + 3u];
                vec4 profile = rmCharWords[pBase + 4u];
                vec4 meta = rmCharWords[pBase + 6u];
                float distC = length(p - c.xyz);
                uint kind = uint(c.w + 0.5);
                vec3 boundRadii = kind == 1u
                    ? max(radii.xyz, vec3(1.0e-4)) : radii.xyz;
                float maxR = kind == 1u
                    ? max(boundRadii.x, max(boundRadii.y, boundRadii.z))
                    : meta.z;
                float x = distC - maxR;
                float primLb = meta.w;
                if (kind == 1u || kind == 4u || kind == 5u) {
                    if (x > 0.0) primLb = meta.y * x;
                } else {
                    primLb = max(meta.w, meta.y * x);
                }
                float blendRadius = radii.w;
                if (current < 1.0e29 &&
                    primLb >= current + blendRadius) continue;
                float blendOut;
                float d = rmCharSdPrimitive(p, c, rot, radii, bevel,
                                            sweepOffset, profile.y,
                                            profile.x, blendOut);
                if (d < minHard) {
                    minHard = d;
                    minRegion = uint(rmCharWords[pBase + 5u].w + 0.5);
                    minSubId = uint(profile.w + 0.5);
                }
                current = current >= 1.0e29
                    ? d : rmCharSmoothMin(current, d, blendOut);
            }
        } else {
            int left = int(n2.x + 0.5);
            int right = int(n2.y + 0.5);
            if (sp + 2 <= 16) {
                stack[sp++] = right;
                stack[sp++] = left;
            }
        }
    }
    if (current < 1.0e29 && cutCount > 0u) {
        // Must match kMaxGpuCsgCutsPerDomain in CharacterSdfModel.cpp
        // (packed cutCount is 8 bits; the loop exits at nCuts so groups with
        // <= 8 cuts pay no extra iterations).
        const uint kMaxCuts = 32u;
        uint nCuts = min(cutCount, kMaxCuts);
        for (uint ci = 0u; ci < kMaxCuts; ++ci) {
            if (ci >= nCuts) break;
            uint pi = cutStart + ci;
            if (pi >= primCount) break;
            uint pBase = primOffset + pi * 7u;
            vec4 c = rmCharWords[pBase];
            vec4 rot = rmCharWords[pBase + 1u];
            vec4 radii = rmCharWords[pBase + 2u];
            vec4 bevel = rmCharWords[pBase + 3u];
            // Conservative bounding-sphere rejection: a cut can only affect
            // the smooth-max result when dCut < blend - current. Most rays
            // are far from a given cut, so skip its full ellipsoid/box/capsule
            // evaluator. The bounding radius is kind-aware (box corner radius
            // / capsule end radius) so rejection stays conservative.
            uint cutKind = uint(c.w + 0.5);
            vec3 cutRadii = max(radii.xyz, vec3(1.0e-4));
            float maxCutRadius;
            if (cutKind == 4u) {
                // Swept-tube cut: radii.z is the half path extent and x/y are
                // the mean section radii; bound the full station envelope.
                maxCutRadius = cutRadii.z * 1.25 + max(cutRadii.x, cutRadii.y);
            } else if (cutKind == 3u) {
                maxCutRadius = length(cutRadii);
            } else if (cutKind == 0u) {
                maxCutRadius = cutRadii.z + max(cutRadii.x, cutRadii.y);
            } else {
                maxCutRadius = max(cutRadii.x,
                    max(cutRadii.y, cutRadii.z)) * 1.15;
            }
            float cutBound = length(p - c.xyz) - maxCutRadius;
            if (cutBound > radii.w - current + 1.5e-3) continue;
            float blendOut;
            float dCut;
            if (cutKind == 4u) {
                // A hollow garment shell uses swept-tube cavities that match
                // the outer station profile. Evaluate them as swept tubes
                // (not as the legacy round-cone fallback, which carved large
                // holes through thin cloth on GPU).
                const uint sweepStart = uint(bevel.y + 0.5);
                const uint sweepCount = uint(bevel.z + 0.5);
                const vec4 cutProfile = rmCharWords[pBase + 4u];
                const vec3 qCut = rmDynRotateInv(rot, p - c.xyz);
                blendOut = radii.w;
                dCut = rmCharSweptTube(qCut, sweepOffset, sweepStart,
                                       sweepCount, cutProfile.y,
                                       cutProfile.x);
            } else {
                dCut = rmCharSdCutPrimitive(p, c, rot, radii, bevel,
                                            blendOut);
            }
            current = rmCharSmoothMax(current, -dCut, blendOut);
        }
    }
    if (current >= 1.0e29) return 1.0e30;
    outRegion = minRegion;
    outSubId = minSubId;
    return current;
}

uint rmCharLastRegion = 0u;
uint rmCharLastSubId = 0u;

float rmCharacterFieldSdfInfo(uint idx, vec3 worldPos, out uint outStyle,
                              out uint outRegion, out uint outSubId) {
    outStyle = 0u;
    outRegion = 0u;
    outSubId = 0u;
    DynamicSdfBody b = rmDynBodies[idx];
    if (b.meta.w != RM_DYN_CHARACTER_FIELD) return 1.0e30;
    RmCharField f = rmCharFieldFromBody(b);
    const uint wordLimit = rmDynParams.z;
    if (f.primCount == 0u || f.groupCount == 0u ||
        f.groupNodeCount == 0u || f.groupRoot >= f.groupNodeCount)
        return 1.0e30;
    if (f.primOffset + f.primCount * 7u > wordLimit ||
        f.sweepOffset + f.sweepCount * 4u > wordLimit ||
        f.primNodeOffset + f.primNodeCount * 4u > wordLimit ||
        f.groupOffset + f.groupCount * 4u > wordLimit ||
        f.groupNodeOffset + f.groupNodeCount * 4u > wordLimit)
        return 1.0e30;
    // Nearest-first group BVH traversal: hard minimum across composition
    // domains; node/group AABB lower bounds are conservative (slope * box
    // distance - maxBlend), so only the nearest few domains are evaluated.
    float best = 1.0e30;
    int stack[16];
    int sp = 0;
    stack[sp++] = int(f.groupRoot);
    while (sp > 0) {
        int ni = stack[--sp];
        if (ni < 0 || uint(ni) >= f.groupNodeCount) continue;
        uint nBase = f.groupNodeOffset + uint(ni) * 4u;
        vec4 n0 = rmCharWords[nBase];
        vec4 n1 = rmCharWords[nBase + 1u];
        vec4 n2 = rmCharWords[nBase + 2u];
        vec4 n3 = rmCharWords[nBase + 3u];
        float dbox = rmCharBoxDistance(worldPos, n0.xyz, n1.xyz);
        float base = dbox > 1.0e-7 ? n2.w * dbox : n3.x;
        if (best < 1.0e29 && base - n2.z >= best) continue;
        uint count = uint(n1.w + 0.5);
        if (count > 0u) {
            uint start = uint(n0.w + 0.5);
            for (uint i = 0u; i < count; ++i) {
                uint gi = start + i;
                if (gi >= f.groupCount) break;
                uint gBase = f.groupOffset + gi * 4u;
                uint groupRegion = 0u;
                uint groupSubId = 0u;
                float d = rmCharEvalGroup(worldPos, gi, f.primOffset,
                                          f.sweepOffset, f.primNodeOffset,
                                          f.primNodeCount, f.primCount,
                                          f.groupOffset, groupRegion,
                                          groupSubId);
                if (d < best) {
                    best = d;
                    outStyle = uint(rmCharWords[gBase + 3u].x + 0.5);
                    outRegion = groupRegion;
                    outSubId = groupSubId;
                }
            }
        } else {
            int left = int(n2.x + 0.5);
            int right = int(n2.y + 0.5);
            if (sp + 2 <= 16) {
                float dl = 1.0e30;
                float dr = 1.0e30;
                if (left >= 0 && uint(left) < f.groupNodeCount) {
                    uint cb = f.groupNodeOffset + uint(left) * 4u;
                    dl = rmCharBoxDistance(worldPos, rmCharWords[cb].xyz,
                                           rmCharWords[cb + 1u].xyz);
                }
                if (right >= 0 && uint(right) < f.groupNodeCount) {
                    uint cb = f.groupNodeOffset + uint(right) * 4u;
                    dr = rmCharBoxDistance(worldPos, rmCharWords[cb].xyz,
                                           rmCharWords[cb + 1u].xyz);
                }
                if (dl <= dr) {
                    stack[sp++] = right;
                    stack[sp++] = left;
                } else {
                    stack[sp++] = left;
                    stack[sp++] = right;
                }
            }
        }
    }
    if (best >= 1.0e29) return 1.0e30;
    rmCharLastRegion = outRegion;
    rmCharLastSubId = outSubId;
    return best;
}

float rmCharacterFieldSdf(uint idx, vec3 worldPos, out uint outStyle) {
    uint region = 0u;
    uint subId = 0u;
    return rmCharacterFieldSdfInfo(idx, worldPos, outStyle, region, subId);
}


uint rmDynHashCell(int col, int row, uint seed) {
    uint h = seed;
    h ^= uint(col) * 374761393u;
    h ^= uint(row) * 668265263u;
    h ^= h >> 13u;
    h *= 1274126177u;
    h ^= h >> 16u;
    h *= 2246822519u;
    h ^= h >> 13u;
    return h;
}

float rmDynUnitHash(uint h) {
    return float(h & 0x00FFFFFFu) / 16777215.0;
}

#ifndef OCTREE_CHARACTER_COMPACT_SHADE
struct RmDynWallSample {
    float distance;
    float variation;
    uint material; // 0 none/outside, 1 brick, 2 mortar
};

// Shared CPU/GLSL running-bond brick wall SDF. Wall-local coordinates are
// centred on the wall box (x width, y height, z thickness).
RmDynWallSample rmDynWallSample(vec3 p, DynamicSdfBody b) {
    const float width = b.wall0.x;
    const float height = b.wall0.y;
    const float thickness = b.wall0.z;
    const float brickWidth = b.wall0.w;
    const float brickHeight = b.wall1.x;
    const float mortar = b.wall1.y;
    const float mortarRecess = b.wall1.z;
    const float irregularity = b.wall1.w;
    const uint seed = b.meta.x;

    const float cellW = brickWidth + mortar;
    const float cellH = brickHeight + mortar;
    const float yRel = p.y + height * 0.5;
    const float rowF = floor(yRel / cellH);
    const int row = int(rowF);
    const bool odd = (row & 1) != 0;
    const float rowShift = odd ? cellW * 0.5 : 0.0;
    const float xRel = p.x + width * 0.5 - rowShift;
    const int col = int(floor(xRel / cellW));

    const uint h0 = rmDynHashCell(col, row, seed);
    const uint h1 = rmDynHashCell(col + 17, row - 31, seed ^ 0x9e3779b9u);
    const uint h2 = rmDynHashCell(col - 11, row + 23, seed ^ 0x85ebca6bu);
    const uint h3 = rmDynHashCell(col + 5, row + 7, seed ^ 0xc2b2ae35u);
    const float u0 = rmDynUnitHash(h0);
    const float u1 = rmDynUnitHash(h1);
    const float u2 = rmDynUnitHash(h2);
    const float u3 = rmDynUnitHash(h3);

    const float halfX = max(0.005,
        0.5 * (cellW - mortar) * (1.0 + (u1 - 0.5) * 0.16 * irregularity));
    const float halfY = max(0.005,
        0.5 * (cellH - mortar) * (1.0 + (u2 - 0.5) * 0.12 * irregularity));
    const float halfZ = max(0.01,
        thickness * 0.5 * (1.0 - 0.02 * u3 * irregularity));
    const vec3 center = vec3(
        (float(col) + 0.5) * cellW + rowShift - width * 0.5,
        (float(row) + 0.5) * cellH - height * 0.5, 0.0);
    const vec3 q = p - center;
    float brick = rmDynSdRoundBox(q, vec3(halfX, halfY, halfZ),
                                  min(0.008, brickHeight * 0.08));
    if (irregularity > 0.001) {
        const float chipR = 0.008 + 0.022 * irregularity * (0.35 + u0);
        const vec3 cornerSign = vec3((u1 > 0.5) ? 1.0 : -1.0,
                                     (u2 > 0.5) ? 1.0 : -1.0,
                                     (u3 > 0.5) ? 1.0 : -1.0);
        const vec3 corner = cornerSign * vec3(halfX, halfY, halfZ) -
                            cornerSign * vec3(chipR * 0.25);
        const float chip = length(q - corner) - chipR;
        brick = max(brick, -chip);
        const float bump = 0.0012 * irregularity *
            sin(q.x * 47.0 + u0 * 13.0) *
            sin(q.y * 53.0 + u1 * 17.0) *
            sin(q.z * 41.0 + u2 * 19.0);
        brick += bump;
    }

    const vec3 halfBox = vec3(width, height, thickness) * 0.5;
    const float mortarHalfZ = max(0.02, halfBox.z - mortarRecess);
    const float mortarD = rmDynSdRoundBox(
        p, vec3(halfBox.x, halfBox.y, mortarHalfZ),
        min(0.003, mortar * 0.2));
    const float outer = rmDynSdRoundBox(p, halfBox + vec3(0.002), 0.001) - 0.001;
    const float solid = max(min(brick, mortarD), outer);

    RmDynWallSample result;
    result.distance = solid;
    result.variation = u0;
    if (solid > 0.05 && brick > 0.02 && mortarD > 0.02)
        result.material = 0u;
    else if (brick <= 0.0 || brick < mortarD)
        result.material = 1u;
    else
        result.material = 2u;
    return result;
}

vec3 rmDynBodyLocal(uint idx, vec3 worldPos) {
    DynamicSdfBody b = rmDynBodies[idx];
    return rmDynRotateInv(b.rot, worldPos - b.posType.xyz);
}

float rmDynBodySdfLocal(uint idx, vec3 local, out uint material) {
    DynamicSdfBody b = rmDynBodies[idx];
    const uint type = b.meta.w;
    material = 0u;
    if (type == RM_DYN_SPHERE || type == RM_DYN_CHIP || type == RM_DYN_DUST) {
        return length(local) - b.shape.x;
    }
    if (type == RM_DYN_BOX) {
        return rmDynSdBox(local, b.shape.yzw);
    }
    if (type == RM_DYN_BRICK_BLOCK || type == RM_DYN_MORTAR_BLOCK) {
        return rmDynSdRoundBox(local, b.shape.yzw, b.shape.x);
    }
    if (type == RM_DYN_MORTAR_LATTICE) {
        vec3 halfExtents = max(b.shape.yzw, vec3(1.0e-4));
        float d = rmDynSdRoundBox(local, halfExtents, b.shape.x);
        const uint start = b.meta.y;
        const uint count = b.meta.z;
        for (uint i = 0u; i < count; ++i) {
            const uint planeIndex = start + i;
            if (planeIndex >= rmDynParams.y) break;
            const vec4 carve = rmDynPlanes[planeIndex];
            const float hole = length(local - carve.xyz) - carve.w;
            d = max(d, -hole);
        }
        material = 2u;
        return d;
    }
    if (type == RM_DYN_CAPSULE) {
        const float halfLength = max(b.shape.z, 1.0e-4);
        return rmDynSdRoundCone(local, vec3(0.0, -halfLength, 0.0),
                                vec3(0.0, halfLength, 0.0),
                                max(b.shape.x, 1.0e-4),
                                max(b.shape.y, 1.0e-4));
    }
    if (type == RM_DYN_ELLIPSOID) {
        const vec3 r = max(b.shape.xyz, vec3(1.0e-4));
        // Conservative ellipsoid distance (underestimates true distance by the
        // smallest semi-axis), preserving safe ray-march steps.
        return (length(local / r) - 1.0) * min(r.x, min(r.y, r.z));
    }
    if (type == RM_DYN_ROUNDED_BOX) {
        vec3 halfExtents = max(b.shape.yzw, vec3(1.0e-4));
        return rmDynSdRoundBox(local, halfExtents, b.shape.x);
    }
    if (type == RM_DYN_BRICK_WALL) {
        RmDynWallSample s = rmDynWallSample(local, b);
        float d = s.distance;
        if (b.cutMin.w > 0.5) {
            const vec3 cutCenter = (b.cutMin.xyz + b.cutMax.xyz) * 0.5;
            const vec3 cutHalf = max((b.cutMax.xyz - b.cutMin.xyz) * 0.5,
                                     vec3(1.0e-4));
            d = max(d, -rmDynSdBox(local - cutCenter, cutHalf));
        }
        material = s.material;
        return d;
    }
    // Voronoi brick-wall fragment: wall SDF in wall-local coordinates,
    // intersected with the retained box/Voronoi half-spaces (local frame is
    // centred at the fragment COM) and minus the projectile impact cavity.
    const vec3 pWall = local + b.home.xyz;
    RmDynWallSample s = rmDynWallSample(pWall, b);
    float d = s.distance;
    const uint start = b.meta.y;
    const uint count = b.meta.z;
    for (uint i = 0u; i < count; ++i) {
        vec4 pl = rmDynPlanes[start + i];
        d = max(d, dot(pl.xyz, local) - pl.w);
    }
    if (b.carveCenter.w > 0.5 && b.home.w > 0.0) {
        // Cylindrical impact tunnel along the wall-normal Z axis (shared with
        // the CPU fragment SDF and volume integration).
        const float cavity = length(pWall.xy - b.carveCenter.xy) - b.home.w;
        d = max(d, -cavity);
    }
    material = s.material;
    return d;
}

float rmDynBodySdfWorld(uint idx, vec3 worldPos, out uint material) {
    DynamicSdfBody b = rmDynBodies[idx];
    if (b.meta.w == RM_DYN_CHARACTER_FIELD) {
        uint style = 0u;
        float d = rmCharacterFieldSdf(idx, worldPos, style);
        material = style;
        return d;
    }
    const vec3 local = rmDynBodyLocal(idx, worldPos);
    return rmDynBodySdfLocal(idx, local, material);
}

vec3 rmDynBodyGradient(uint idx, vec3 worldPos) {
    DynamicSdfBody b = rmDynBodies[idx];
    const vec3 size = b.boundsMax.xyz - b.boundsMin.xyz;
    const float e = (b.meta.w == RM_DYN_CHARACTER_FIELD)
        ? 0.00008
        : max(0.0006, max(size.x, max(size.y, size.z)) * 0.0008);
    uint m;
    const vec3 k1 = vec3(1.0, -1.0, -1.0);
    const vec3 k2 = vec3(-1.0, -1.0, 1.0);
    const vec3 k3 = vec3(-1.0, 1.0, -1.0);
    const vec3 k4 = vec3(1.0, 1.0, 1.0);
    vec3 g = k1 * rmDynBodySdfWorld(idx, worldPos + k1 * e, m) +
             k2 * rmDynBodySdfWorld(idx, worldPos + k2 * e, m) +
             k3 * rmDynBodySdfWorld(idx, worldPos + k3 * e, m) +
             k4 * rmDynBodySdfWorld(idx, worldPos + k4 * e, m);
    float len = length(g);
    return len > 1.0e-8 ? g / len : vec3(0.0, 1.0, 0.0);
}

int rmDynBodyMaterial(int idx, vec3 worldPos) {
    DynamicSdfBody b = rmDynBodies[int(idx)];
    const uint type = b.meta.w;
    if (type == RM_DYN_CHARACTER_FIELD) {
        uint style = 0u;
        rmCharacterFieldSdf(uint(idx), worldPos, style);
        return int(style);
    }
    if (type == RM_DYN_SPHERE) return 3;
    if (type == RM_DYN_BOX) return 4;
    if (type == RM_DYN_CHIP) return 4;
    if (type == RM_DYN_DUST) return 5;
    if (rmDynIsCharacterType(type)) return 0;
    if (type == RM_DYN_BRICK_BLOCK) return 1;
    if (type == RM_DYN_MORTAR_BLOCK) return 2;
    uint m = 0u;
    vec3 local = rmDynRotateInv(b.rot, worldPos - b.posType.xyz);
    rmDynBodySdfLocal(uint(idx), local, m);
    if (m == 1u) return 1;
    if (m == 2u) return 2;
    return 1;
}

#else
// Compact character-only dynamic module: only the combined character field is
// evaluated (no brick/mortar/fragment bodies in this human validation variant).
float rmDynBodySdfWorld(uint idx, vec3 worldPos, out uint material) {
    material = 0u;
    if (idx >= min(rmDynParams.x, 2048u)) return 1.0e30;
    DynamicSdfBody b = rmDynBodies[idx];
    if (b.meta.w != RM_DYN_CHARACTER_FIELD) return 1.0e30;
    uint style = 0u;
    return rmCharacterFieldSdf(idx, worldPos, style);
}

vec3 rmDynBodyGradient(uint idx, vec3 worldPos) {
    const float e = 0.00008;
    uint m;
    const vec3 k1 = vec3(1.0, -1.0, -1.0);
    const vec3 k2 = vec3(-1.0, -1.0, 1.0);
    const vec3 k3 = vec3(-1.0, 1.0, -1.0);
    const vec3 k4 = vec3(1.0, 1.0, 1.0);
    vec3 g = k1 * rmDynBodySdfWorld(idx, worldPos + k1 * e, m) +
             k2 * rmDynBodySdfWorld(idx, worldPos + k2 * e, m) +
             k3 * rmDynBodySdfWorld(idx, worldPos + k3 * e, m) +
             k4 * rmDynBodySdfWorld(idx, worldPos + k4 * e, m);
    float len = length(g);
    return len > 1.0e-8 ? g / len : vec3(0.0, 1.0, 0.0);
}
#endif

bool rmDynRayBox(vec3 ro, vec3 rd, vec3 mn, vec3 mx, float tMax,
                 out float t0, out float t1) {
    t0 = 0.0;
    t1 = tMax;
    for (int a = 0; a < 3; ++a) {
        if (abs(rd[a]) < 1.0e-8) {
            if (ro[a] < mn[a] || ro[a] > mx[a]) return false;
        } else {
            float ta = (mn[a] - ro[a]) / rd[a];
            float tb = (mx[a] - ro[a]) / rd[a];
            if (ta > tb) { float tmp = ta; ta = tb; tb = tmp; }
            t0 = max(t0, ta);
            t1 = min(t1, tb);
            if (t0 > t1) return false;
        }
    }
    return t1 >= 0.0 && t0 <= tMax;
}

// ── Task 05 compact hair block (appended after the v3 skin sidecar) ────────
// Layout mirrors CharacterHairGpuBuffer.hpp: 8 header vec4, 6 vec4 per
// strand and 4 vec4 per BVH node; offset = skinWordOffset +
// RM_CHAR_SKIN_TOTAL_WORDS (286). Version/flags/bounds are validated against
// rmDynParams.z before any indexed read so truncated/legacy blocks are safe.
const uint RM_CHAR_HAIR_VERSION = 1u;
const uint RM_CHAR_HAIR_HEADER_WORDS = 8u;
const uint RM_CHAR_HAIR_STRAND_WORDS = 6u;
const uint RM_CHAR_HAIR_NODE_WORDS = 4u;
const uint RM_CHAR_HAIR_MAX_STRANDS = 8192u;
const uint RM_CHAR_HAIR_MATERIAL_FLAG = 0x200000u;
const uint RM_CHAR_HAIR_STRAND_MASK = 0xFFFFu;

struct RmCharHairInfo {
    bool valid;
    uint base;
    uint strandOffset;
    uint strandCount;
    uint nodeOffset;
    uint nodeCount;
    uint rootNode;
    uint flags;
    uint diagnosticMode;
    vec4 pigmentation;
    vec4 material;
    vec4 shape;
    vec4 lod;
    vec4 render;
};

uint rmCharHairUint(float value) {
    return uint(max(value, 0.0) + 0.5);
}

RmCharHairInfo rmCharHairRead(uint idx) {
    RmCharHairInfo h;
    h.valid = false;
    h.base = 0u;
    h.strandOffset = 0u;
    h.strandCount = 0u;
    h.nodeOffset = 0u;
    h.nodeCount = 0u;
    h.rootNode = 0u;
    h.flags = 0u;
    h.diagnosticMode = 0u;
    h.pigmentation = vec4(0.46, 0.14, 0.06, 0.22);
    h.material = vec4(0.34, 0.30, 0.28, 0.22);
    h.shape = vec4(45.0, 0.15, 0.35, 32.0);
    h.lod = vec4(0.9, 1.8, 3.2, 1.0);
    h.render = vec4(30.0, 0.35, 0.0, 0.0);
    if (idx >= min(rmDynParams.x, 2048u)) return h;
    DynamicSdfBody b = rmDynBodies[idx];
    if (b.meta.w != RM_DYN_CHARACTER_FIELD) return h;
    const uint skinBase = uint(b.cutMax.z + 0.5);
    if (skinBase == 0u) return h;
    const uint wordLimit = rmDynParams.z;
    if (skinBase + 286u > wordLimit) return h;
    const float skinVersion = rmCharWords[skinBase].x;
    if (skinVersion <= 2.5 || skinVersion > 3.5) return h;
    const uint base = skinBase + 286u;
    if (base + RM_CHAR_HAIR_HEADER_WORDS > wordLimit) return h;
    const vec4 h0 = rmCharWords[base + 0u];
    const vec4 h1 = rmCharWords[base + 1u];
    const vec4 h2 = rmCharWords[base + 2u];
    if (rmCharHairUint(h0.x) != RM_CHAR_HAIR_VERSION ||
        rmCharHairUint(h0.y) != RM_CHAR_HAIR_HEADER_WORDS ||
        rmCharHairUint(h0.z) != RM_CHAR_HAIR_STRAND_WORDS ||
        rmCharHairUint(h0.w) != RM_CHAR_HAIR_NODE_WORDS) return h;
    const uint totalWords = rmCharHairUint(h1.x);
    const uint strandOffset = rmCharHairUint(h1.y);
    const uint strandCount = rmCharHairUint(h1.z);
    const uint nodeOffset = rmCharHairUint(h1.w);
    const uint nodeCount = rmCharHairUint(h2.x);
    const uint rootNode = rmCharHairUint(h2.y);
    const uint flags = rmCharHairUint(h2.z);
    if (strandCount > RM_CHAR_HAIR_MAX_STRANDS ||
        nodeCount > 2u * RM_CHAR_HAIR_MAX_STRANDS) return h;
    if (strandOffset != RM_CHAR_HAIR_HEADER_WORDS ||
        nodeOffset != strandOffset + strandCount * RM_CHAR_HAIR_STRAND_WORDS ||
        totalWords != nodeOffset + nodeCount * RM_CHAR_HAIR_NODE_WORDS)
        return h;
    if (base + totalWords > wordLimit) return h;
    if ((flags & 1u) == 0u || strandCount == 0u) return h;
    if (nodeCount == 0u || rootNode >= nodeCount) return h;
    h.valid = true;
    h.base = base;
    h.strandOffset = strandOffset;
    h.strandCount = strandCount;
    h.nodeOffset = nodeOffset;
    h.nodeCount = nodeCount;
    h.rootNode = rootNode;
    h.flags = flags;
    h.diagnosticMode = min(rmCharHairUint(h2.w), 6u);
    h.pigmentation = rmCharWords[base + 3u];
    h.material = rmCharWords[base + 4u];
    h.shape = rmCharWords[base + 5u];
    h.lod = rmCharWords[base + 6u];
    h.render = rmCharWords[base + 7u];
    return h;
}

void rmCharHairMetaBits(float packed, out uint bits, out uint domain,
                        out uint style, out float clump, out float asym,
                        out uint rank) {
    bits = floatBitsToUint(packed);
    domain = bits & 31u;
    style = (bits >> 5u) & 63u;
    clump = float((bits >> 11u) & 127u) / 127.0;
    asym = float((bits >> 18u) & 127u) / 127.0;
    rank = (bits >> 25u) & 127u;
}

// Linear-light hair pigmentation mirrored exactly from HairPigmentation.cpp.
// Independent from skin chromophores; no gamma-space absorption.
vec3 rmCharHairLinearColor(float eumelanin, float pheomelanin,
                           float greyWhite, float tone) {
    const float e = clamp(eumelanin, 0.0, 1.5);
    const float p = clamp(pheomelanin, 0.0, 1.5);
    const float g = clamp(greyWhite, 0.0, 1.0);
    const float t = clamp(tone, 0.0, 1.0);
    const vec3 absorption = e * vec3(1.55, 2.10, 2.60) +
                            p * vec3(0.52, 0.92, 1.95);
    const vec3 keratin = vec3(0.64, 0.58, 0.50);
    const vec3 coloured = keratin * exp(-absorption);
    const vec3 greyColour = vec3(0.34, 0.33, 0.31);
    vec3 color = mix(coloured, greyColour, g);
    color *= 0.84 + 0.32 * t;
    return clamp(color, vec3(0.0), vec3(1.0));
}

uint rmCharHairRegionFromDomain(uint domain) {
    if (domain <= 4u) return 0u;                    // Head
    if (domain <= 11u) return 17u;                  // Face (sideburn..cheek)
    if (domain == 12u) return 2u;                   // Thorax
    if (domain == 13u) return 3u;                   // Abdomen
    if (domain == 14u) return 2u;                   // Thorax/back
    if (domain == 15u) return 5u;                   // LeftUpperArm
    if (domain == 16u) return 6u;                   // LeftForearm
    if (domain == 17u) return 12u;                  // LeftLowerLeg
    if (domain == 18u) return 7u;                   // LeftHand
    if (domain == 19u) return 13u;                  // LeftFoot
    return 0u;
}

bool rmCharHairSphere(vec3 ro, vec3 rd, vec3 c, float r, float tMin,
                      float tMax, out float hitT) {
    hitT = 1.0e30;
    vec3 oc = ro - c;
    float b = dot(oc, rd);
    float cc = dot(oc, oc) - r * r;
    float disc = b * b - cc;
    if (disc < 0.0) return false;
    float sq = sqrt(disc);
    float t = -b - sq;
    if (t < tMin) t = -b + sq;
    if (t < tMin || t > tMax) return false;
    hitT = t;
    return true;
}

// Analytic ray vs tapered capsule segment. The radius is evaluated at the
// closest axial point and the infinite-cone cylinder equation is solved
// iteratively; endpoint sphere caps cover the tips. Conservative and
// dependency-free for subpixel/hair-width fibres.
bool rmCharHairRaySegment(vec3 ro, vec3 rd, vec3 a, vec3 b, float ra,
                          float rb, float minRadius, float tMin, float tMax,
                          out float hitT, out vec3 hitN) {
    hitT = 1.0e30;
    hitN = vec3(0.0, 1.0, 0.0);
    vec3 ba = b - a;
    float l2 = dot(ba, ba);
    if (l2 < 1.0e-12) {
        float r = max(ra, minRadius);
        float t;
        if (rmCharHairSphere(ro, rd, a, r, tMin, tMax, t)) {
            hitT = t;
            vec3 p = ro + rd * t;
            hitN = normalize(p - a + vec3(1.0e-6, 0.0, 0.0));
            return true;
        }
        return false;
    }
    float len = sqrt(l2);
    vec3 u = ba / len;
    vec3 w0 = ro - a;
    float bDot = dot(rd, u);
    float dDot = dot(rd, w0);
    float eDot = dot(u, w0);
    float denom = max(1.0 - bDot * bDot, 1.0e-6);
    float sClosest = clamp((eDot - bDot * dDot) / denom, 0.0, len);
    float rClosest = max(mix(ra, rb, sClosest / len), minRadius);
    float best = 1.0e30;
    vec3 bestN = vec3(0.0, 1.0, 0.0);
    // Endpoint caps.
    float tA, tB;
    if (rmCharHairSphere(ro, rd, a, max(ra, minRadius), tMin, min(tMax, best),
                         tA)) {
        best = tA;
        vec3 p = ro + rd * tA;
        bestN = normalize(p - a);
    }
    if (rmCharHairSphere(ro, rd, b, max(rb, minRadius), tMin, min(tMax, best),
                         tB)) {
        best = tB;
        vec3 p = ro + rd * tB;
        bestN = normalize(p - b);
    }
    // Cylindrical side surface with local radius refined to hit axial pos.
    vec3 ocp = w0 - u * dot(w0, u);
    vec3 rdp = rd - u * dot(rd, u);
    float A = dot(rdp, rdp);
    if (A > 1.0e-10) {
        for (int iter = 0; iter < 2; ++iter) {
            float r = max(rClosest, minRadius);
            float B = 2.0 * dot(ocp, rdp);
            float C = dot(ocp, ocp) - r * r;
            float disc = B * B - 4.0 * A * C;
            if (disc < 0.0) break;
            float sq = sqrt(disc);
            float t = (-B - sq) / (2.0 * A);
            if (t < tMin) t = (-B + sq) / (2.0 * A);
            if (t < tMin || t > min(tMax, best)) continue;
            vec3 p = ro + rd * t;
            float sHit = dot(p - a, u);
            if (sHit < -r * 0.5 || sHit > len + r * 0.5) continue;
            float sClamped = clamp(sHit, 0.0, len);
            vec3 axisP = a + u * sClamped;
            vec3 radial = p - axisP;
            float rn = length(radial);
            if (rn > r * 1.05 && rn > 1.0e-7) continue;
            best = t;
            bestN = rn > 1.0e-8 ? radial / rn
                                : normalize(rd - u * dot(rd, u));
            // Refine radius from the actual axial hit for the next iteration
            // (also keeps the first accepted root when already consistent).
            rClosest = max(mix(ra, rb, sClamped / len), minRadius);
        }
    }
    if (best < 1.0e29) {
        hitT = best;
        hitN = bestN;
        return true;
    }
    return false;
}

bool rmCharHairIntersect(uint idx, vec3 ro, vec3 rd, float tMin, float tMax,
                         out float hitT, out vec3 hitN, out int hitMaterial) {
    hitT = 1.0e30;
    hitN = vec3(0.0, 1.0, 0.0);
    hitMaterial = 0;
    RmCharHairInfo hair = rmCharHairRead(idx);
    if (!hair.valid || hair.strandCount == 0u) return false;
    DynamicSdfBody body = rmDynBodies[idx];
    vec3 center = 0.5 * (body.boundsMin.xyz + body.boundsMax.xyz);
    float camCenterDist = length(ro - center);
    if (camCenterDist > hair.lod.z) return false;
    // Stable per-ray pixel footprint from the character bounds entry; this
    // also avoids inflated fibre widths on grazing/top-down rays.
    float rootRayDist = max(tMin, 0.0);
    {
        float boxT0, boxT1;
        if (rmDynRayBox(ro, rd, body.boundsMin.xyz, body.boundsMax.xyz,
                        tMax, boxT0, boxT1)) {
            rootRayDist = max(boxT0, tMin);
        }
    }
    int stack[24];
    int sp = 0;
    stack[sp++] = int(hair.rootNode);
    float best = tMax;
    int bestStrand = -1;
    vec3 bestNormal = vec3(0.0, 1.0, 0.0);
    while (sp > 0) {
        int ni = stack[--sp];
        if (ni < 0 || uint(ni) >= hair.nodeCount) continue;
        uint nBase = hair.base + hair.nodeOffset + uint(ni) *
                     RM_CHAR_HAIR_NODE_WORDS;
        vec4 n0 = rmCharWords[nBase + 0u];
        vec4 n1 = rmCharWords[nBase + 1u];
        vec4 n2 = rmCharWords[nBase + 2u];
        float t0, t1;
        if (!rmDynRayBox(ro, rd, n0.xyz, n1.xyz, best, t0, t1)) continue;
        if (t1 < tMin) continue;
        if (n2.x > 0.5) {
            uint start = rmCharHairUint(n2.y);
            uint count = rmCharHairUint(n2.z);
            if (start + count > hair.strandCount) continue;
            for (uint i = 0u; i < count; ++i) {
                uint sBase = hair.base + hair.strandOffset +
                             (start + i) * RM_CHAR_HAIR_STRAND_WORDS;
                vec4 w0 = rmCharWords[sBase + 0u];
                vec4 w1 = rmCharWords[sBase + 1u];
                vec4 w2 = rmCharWords[sBase + 2u];
                float minR = max(hair.render.x * 1.0e-6, 0.0);
                float lodMid = smoothstep(hair.lod.x, hair.lod.y,
                                          camCenterDist);
                vec3 midP = mix(w1.xyz, 0.5 * (w0.xyz + w2.xyz),
                                0.55 * lodMid);
                float radScale = 1.0 + 0.18 * lodMid;
                // Keep every fibre at least ~1.3 px wide at the character
                // entry distance so sub-mm strands stay continuous instead of
                // aliasing into dots, with a conservative safety cap.
                float minPixelR = max(minR,
                    min(1.25 * max(rmHairPixelWorldSize(rootRayDist), 1.0e-5),
                        0.003));
                float bestSegT = 1.0e30;
                vec3 bestSegN = vec3(0.0, 1.0, 0.0);
                float tSeg;
                vec3 nSeg;
                if (rmCharHairRaySegment(ro, rd, w0.xyz, midP,
                                         w0.w * radScale,
                                         w1.w * radScale, minPixelR,
                                         tMin, min(best, bestSegT), tSeg,
                                         nSeg)) {
                    bestSegT = tSeg;
                    bestSegN = nSeg;
                }
                if (rmCharHairRaySegment(ro, rd, midP, w2.xyz,
                                         w1.w * radScale,
                                         w2.w * radScale, minPixelR,
                                         tMin, min(best, bestSegT), tSeg,
                                         nSeg)) {
                    bestSegT = tSeg;
                    bestSegN = nSeg;
                }
                if (bestSegT < best) {
                    best = bestSegT;
                    bestStrand = int(start + i);
                    bestNormal = bestSegN;
                }
            }
        } else {
            int left = int(n0.w + 0.5);
            int right = int(n1.w + 0.5);
            if (sp + 2 <= 24) {
                stack[sp++] = left;
                stack[sp++] = right;
            }
        }
    }
    if (bestStrand < 0) return false;
    hitT = best;
    hitN = bestNormal;
    hitMaterial = int(RM_CHAR_HAIR_MATERIAL_FLAG |
                      (uint(bestStrand) & RM_CHAR_HAIR_STRAND_MASK));
    return true;
}

#ifndef OCTREE_CHARACTER_COMPACT_SHADE
struct RmDynHit {
    bool hit;
    float t;
    vec3 normal;
    uint body;
    vec3 local;
    int material;
};

RmDynHit rmDynamicIntersect(vec3 ro, vec3 rd, float tMin, float tMax,
                            int maxSteps, bool includeDebris) {
    RmDynHit hitResult;
    hitResult.hit = false;
    hitResult.t = tMax;
    hitResult.normal = vec3(0.0, 1.0, 0.0);
    hitResult.body = 0u;
    hitResult.local = vec3(0.0);
    hitResult.material = 0;
    const uint bodyCount = min(rmDynParams.x, 2048u);
    if (bodyCount == 0u) return hitResult;
    const float rdLen = length(rd);
    if (rdLen < 1.0e-8) return hitResult;
    rd /= rdLen;
    for (uint idx = 0u; idx < bodyCount; ++idx) {
        DynamicSdfBody b = rmDynBodies[idx];
        const uint type = b.meta.w;
        if (!includeDebris &&
            (type == RM_DYN_CHIP || type == RM_DYN_DUST)) continue;
        // Diffuse GI bounce rays (maxSteps <= 48 without debris) skip the
        // expensive combined character self-bounce; primary, solid shadow and
        // reflection rays still evaluate the full character field.
        if (!includeDebris && maxSteps <= 48 &&
            type == RM_DYN_CHARACTER_FIELD) continue;
        const vec3 mn = b.boundsMin.xyz - vec3(0.006);
        const vec3 mx = b.boundsMax.xyz + vec3(0.006);
        float t0, t1;
        if (!rmDynRayBox(ro, rd, mn, mx, hitResult.t, t0, t1)) continue;
        float t = max(max(t0, tMin), 0.0) + 0.0002;
        const float tEnd = min(t1, hitResult.t);
        if (t >= tEnd) continue;
        const bool isCharacter = b.meta.w == RM_DYN_CHARACTER_FIELD;
        for (int s = 0; s < maxSteps; ++s) {
            vec3 p = ro + rd * t;
            uint mat;
            float d = rmDynBodySdfWorld(idx, p, mat);
            const float eps = isCharacter ? max(0.000035, t * 2.0e-6)
                                          : max(0.00035, t * 1.0e-5);
            if (d <= eps) {
                hitResult.hit = true;
                hitResult.t = t;
                hitResult.body = idx;
                hitResult.local = (b.meta.w == RM_DYN_CHARACTER_FIELD)
                    ? p : rmDynBodyLocal(idx, p);
                const uint charRegion = (b.meta.w == RM_DYN_CHARACTER_FIELD)
                    ? rmCharLastRegion : 0u;
                const uint charSubId = (b.meta.w == RM_DYN_CHARACTER_FIELD)
                    ? (rmCharLastSubId & 0x1Fu) : 0u;
                hitResult.normal = rmDynBodyGradient(idx, p);
                hitResult.material = b.meta.w == RM_DYN_CHARACTER_FIELD
                    ? int(mat | (charRegion << 8u) | (charSubId << 14u) |
                          0x100000u)
                    : rmDynBodyMaterial(int(idx), p);
                break;
            }
            float stepLen = max(d * (isCharacter ? 0.85 : 0.72), eps * 0.5);
            t += stepLen;
            if (t >= tEnd) break;
        }
        if (isCharacter) {
            float hairT;
            vec3 hairN;
            int hairMat;
            float hairLimit = hitResult.hit ? min(hitResult.t, tEnd)
                                            : tEnd;
            if (rmCharHairIntersect(idx, ro, rd, max(tMin, 0.0), hairLimit,
                                    hairT, hairN, hairMat)) {
                if (!hitResult.hit || hairT < hitResult.t) {
                    hitResult.hit = true;
                    hitResult.t = hairT;
                    hitResult.body = idx;
                    hitResult.local = ro + rd * hairT;
                    hitResult.normal = hairN;
                    hitResult.material = hairMat;
                }
            }
        }
    }
    return hitResult;
}

bool rmDynamicOccluded(vec3 ro, vec3 rd, float tMax, uint skipBody) {
    const uint bodyCount = min(rmDynParams.x, 2048u);
    if (bodyCount == 0u) return false;
    const float rdLen = length(rd);
    if (rdLen < 1.0e-8) return false;
    vec3 dir = rd / rdLen;
    for (uint idx = 0u; idx < bodyCount; ++idx) {
        DynamicSdfBody b = rmDynBodies[idx];
        const bool characterSelf =
            idx == skipBody && b.meta.w == RM_DYN_CHARACTER_FIELD;
        if (idx == skipBody && !characterSelf) continue;
        if (b.meta.w == RM_DYN_CHIP || b.meta.w == RM_DYN_DUST) continue;
        const vec3 mn = b.boundsMin.xyz - vec3(0.004);
        const vec3 mx = b.boundsMax.xyz + vec3(0.004);
        float t0, t1;
        if (!rmDynRayBox(ro, dir, mn, mx, tMax, t0, t1)) continue;
        const bool isCharacter = b.meta.w == RM_DYN_CHARACTER_FIELD;
        float t = max(t0, 0.0) + 0.0002 +
                  (characterSelf ? 0.0035 : 0.0);
        const float tEnd = min(t1, tMax);
        if (t >= tEnd) continue;
        const int shadowSteps = isCharacter ? 32 : 48;
        for (int s = 0; s < shadowSteps; ++s) {
            vec3 p = ro + dir * t;
            uint mat;
            float d = rmDynBodySdfWorld(idx, p, mat);
            const float eps = isCharacter ? max(0.00045, t * 4.0e-6)
                                          : max(0.0006, t * 5.0e-6);
            if (d <= eps) return true;
            t += max(d * (isCharacter ? 0.90 : 0.75), eps * 0.5);
            if (t >= tEnd) break;
        }
        if (isCharacter) {
            // Compact hair fibres also occlude shadow rays (near/medium
            // detail; the existing cap SDF remains active at all distances).
            float ht;
            vec3 hn;
            int hm;
            if (rmCharHairIntersect(idx, ro, dir, t, tMax, ht, hn, hm))
                return true;
        }
    }
    return false;
}

#else
struct RmDynHit {
    bool hit;
    float t;
    vec3 normal;
    uint body;
    vec3 local;
    int material;
};

RmDynHit rmDynamicIntersect(vec3 ro, vec3 rd, float tMin, float tMax,
                            int maxSteps, bool includeDebris) {
    RmDynHit hitResult;
    hitResult.hit = false;
    hitResult.t = tMax;
    hitResult.normal = vec3(0.0, 1.0, 0.0);
    hitResult.body = 0u;
    hitResult.local = vec3(0.0);
    hitResult.material = 0;
    const uint bodyCount = min(rmDynParams.x, 2048u);
    if (bodyCount == 0u) return hitResult;
    const float rdLen = length(rd);
    if (rdLen < 1.0e-8) return hitResult;
    rd /= rdLen;
    for (uint idx = 0u; idx < bodyCount; ++idx) {
        DynamicSdfBody b = rmDynBodies[idx];
        if (b.meta.w != RM_DYN_CHARACTER_FIELD) continue;
        const vec3 mn = b.boundsMin.xyz - vec3(0.006);
        const vec3 mx = b.boundsMax.xyz + vec3(0.006);
        float t0, t1;
        if (!rmDynRayBox(ro, rd, mn, mx, hitResult.t, t0, t1)) continue;
        float t = max(max(t0, tMin), 0.0) + 0.0002;
        const float tEnd = min(t1, hitResult.t);
        if (t >= tEnd) continue;
        for (int s = 0; s < maxSteps; ++s) {
            vec3 p = ro + rd * t;
            uint mat;
            float d = rmDynBodySdfWorld(idx, p, mat);
            const float eps = max(0.000035, t * 2.0e-6);
            if (d <= eps) {
                hitResult.hit = true;
                hitResult.t = t;
                hitResult.body = idx;
                hitResult.local = p;
                const uint charRegion = rmCharLastRegion;
                const uint charSubId = rmCharLastSubId & 0x1Fu;
                hitResult.normal = rmDynBodyGradient(idx, p);
                hitResult.material = int(mat | (charRegion << 8u) |
                                         (charSubId << 14u) | 0x100000u);
                break;
            }
            float stepLen = max(d * 0.85, eps * 0.5);
            t += stepLen;
            if (t >= tEnd) break;
        }
        float hairT;
        vec3 hairN;
        int hairMat;
        float hairLimit = hitResult.hit ? min(hitResult.t, tEnd) : tEnd;
        if (rmCharHairIntersect(idx, ro, rd, max(tMin, 0.0), hairLimit,
                                hairT, hairN, hairMat)) {
            if (!hitResult.hit || hairT < hitResult.t) {
                hitResult.hit = true;
                hitResult.t = hairT;
                hitResult.body = idx;
                hitResult.local = ro + rd * hairT;
                hitResult.normal = hairN;
                hitResult.material = hairMat;
            }
        }
    }
    return hitResult;
}

bool rmDynamicOccluded(vec3 ro, vec3 rd, float tMax, uint skipBody) {
    const uint bodyCount = min(rmDynParams.x, 2048u);
    if (bodyCount == 0u) return false;
    const float rdLen = length(rd);
    if (rdLen < 1.0e-8) return false;
    vec3 dir = rd / rdLen;
    for (uint idx = 0u; idx < bodyCount; ++idx) {
        DynamicSdfBody b = rmDynBodies[idx];
        if (b.meta.w != RM_DYN_CHARACTER_FIELD) continue;
        const bool characterSelf = idx == skipBody;
        if (idx == skipBody && !characterSelf) continue;
        const vec3 mn = b.boundsMin.xyz - vec3(0.004);
        const vec3 mx = b.boundsMax.xyz + vec3(0.004);
        float t0, t1;
        if (!rmDynRayBox(ro, dir, mn, mx, tMax, t0, t1)) continue;
        float t = max(t0, 0.0) + 0.0002 + (characterSelf ? 0.0035 : 0.0);
        const float tEnd = min(t1, tMax);
        if (t >= tEnd) continue;
        for (int s = 0; s < 32; ++s) {
            vec3 p = ro + dir * t;
            uint mat;
            float d = rmDynBodySdfWorld(idx, p, mat);
            const float eps = max(0.00045, t * 4.0e-6);
            if (d <= eps) return true;
            t += max(d * 0.90, eps * 0.5);
            if (t >= tEnd) break;
        }
        float ht;
        vec3 hn;
        int hm;
        if (rmCharHairIntersect(idx, ro, dir, t, tMax, ht, hn, hm))
            return true;
    }
    return false;
}

#endif
vec3 rmCharacterStyleAlbedo(uint style) {
    if (style == RM_CHAR_STYLE_SHIRT) return vec3(0.12, 0.29, 0.42);
    if (style == RM_CHAR_STYLE_PANTS) return vec3(0.10, 0.12, 0.17);
    if (style == RM_CHAR_STYLE_SHOES) return vec3(0.055, 0.050, 0.045);
    if (style == RM_CHAR_STYLE_HAIR) return vec3(0.085, 0.055, 0.035);
    if (style == RM_CHAR_STYLE_EYE) return vec3(0.070, 0.058, 0.048);
    if (style == RM_CHAR_STYLE_BONE) return vec3(0.82, 0.78, 0.66);
    if (style == RM_CHAR_STYLE_MUSCLE) return vec3(0.46, 0.085, 0.075);
    if (style == RM_CHAR_STYLE_TENDON) return vec3(0.78, 0.72, 0.60);
    if (style == RM_CHAR_STYLE_FASCIA) return vec3(0.75, 0.73, 0.65);
    if (style == RM_CHAR_STYLE_FAT) return vec3(0.86, 0.70, 0.36);
    if (style == RM_CHAR_STYLE_VISCERAL_FAT) return vec3(0.78, 0.56, 0.30);
    if (style == RM_CHAR_STYLE_TEETH || style == RM_CHAR_STYLE_DENTAL_ENAMEL)
            return vec3(0.86, 0.84, 0.76);
    if (style == RM_CHAR_STYLE_GUMS || style == RM_CHAR_STYLE_DENTAL_PULP)
            return vec3(0.62, 0.18, 0.20);
    if (style == RM_CHAR_STYLE_NAIL) return vec3(0.56, 0.40, 0.34);
    if (style == RM_CHAR_STYLE_EYELASH) return vec3(0.038, 0.026, 0.017);
    if (style == RM_CHAR_STYLE_LIP_VERMILION) return vec3(0.48, 0.20, 0.19);
    if (style == RM_CHAR_STYLE_CARTILAGE || style == RM_CHAR_STYLE_NUCLEUS_PULPOSUS)
            return vec3(0.72, 0.80, 0.82);
    if (style == RM_CHAR_STYLE_EYE_SCLERA) return vec3(0.64, 0.61, 0.56);
    if (style == RM_CHAR_STYLE_EYE_IRIS) return vec3(0.12, 0.20, 0.22);
    if (style == RM_CHAR_STYLE_EYE_PUPIL) return vec3(0.012, 0.012, 0.016);
    if (style == RM_CHAR_STYLE_SKIN_DERMIS) return vec3(0.54, 0.27, 0.23);
    if (style == RM_CHAR_STYLE_MUCOSA) return vec3(0.30, 0.12, 0.11);
    if (style == RM_CHAR_STYLE_TONGUE) return vec3(0.66, 0.22, 0.24);
    if (style == RM_CHAR_STYLE_LIGAMENT || style == RM_CHAR_STYLE_PERIODONTAL_LIGAMENT)
            return vec3(0.72, 0.68, 0.58);
    if (style == RM_CHAR_STYLE_EYE_CORNEA) return vec3(0.62, 0.72, 0.78);
    if (style == RM_CHAR_STYLE_BRAIN) return vec3(0.62, 0.50, 0.46);
    if (style == RM_CHAR_STYLE_DENTAL_DENTIN ||
        style == RM_CHAR_STYLE_DENTAL_CEMENTUM ||
        style == RM_CHAR_STYLE_ALVEOLAR_BONE)
        return vec3(0.66, 0.54, 0.38);
    return vec3(0.44, 0.30, 0.245);
}

// Approximate diffuse/reflection albedo of a dynamic body at a world point,
// shared by GI bounce rays, water secondary lobes and shortcut shading.
#ifndef OCTREE_CHARACTER_COMPACT_SHADE
vec3 rmDynamicAlbedoAt(uint idx, vec3 worldPos) {
    if (idx >= min(rmDynParams.x, 2048u)) return vec3(0.5);
    DynamicSdfBody b = rmDynBodies[idx];
    const uint type = b.meta.w;
    const vec3 local = rmDynRotateInv(b.rot, worldPos - b.posType.xyz);
    if (type == RM_DYN_SPHERE) return vec3(0.30, 0.32, 0.35);
    if (type == RM_DYN_BOX) return vec3(0.42, 0.40, 0.37);
    if (rmDynIsCharacterType(type)) {
        uint style = b.meta.z;
        if (type == RM_DYN_CHARACTER_FIELD) {
            uint evaluatedStyle = 0u;
            rmCharacterFieldSdf(idx, worldPos, evaluatedStyle);
            style = evaluatedStyle;
        }
        // Wildlife palette records store RGB in home.xyz with home.w = 1 and
        // meta.z = 63 (unmatched style); human/insect keep home.w = 0 so mix
        // returns the exact legacy style albedo.
        return mix(rmCharacterStyleAlbedo(style), b.home.xyz, b.home.w);
    }
    if (type == RM_DYN_MORTAR_BLOCK || type == RM_DYN_MORTAR_LATTICE) {
        float grain = rmDynUnitHash(rmDynHashCell(
            int(floor(local.x * 113.0 + local.z * 71.0)),
            int(floor(local.y * 109.0 + local.z * 67.0)),
            b.meta.x ^ 0x51ed270bu));
        float damp = 0.85 + 0.15 * rmDynUnitHash(rmDynHashCell(
            int(floor(local.y * 31.0 + local.x * 17.0)),
            int(floor(local.z * 29.0)), b.meta.x ^ 0x27d4eb2fu));
        return mix(vec3(0.43, 0.41, 0.37), vec3(0.68, 0.65, 0.58), grain) * damp;
    }
    if (type == RM_DYN_BRICK_BLOCK) {
        const int col = int(b.meta.y & 0xFFFFu);
        const int row = int((b.meta.y >> 16u) & 0xFFFFu);
        const uint brickSeed = b.meta.x ^ (b.meta.y * 0x9e3779b1u);
        float grain = rmDynUnitHash(rmDynHashCell(
            int(floor(local.x * 231.0 + local.z * 97.0)),
            int(floor(local.y * 227.0 + local.z * 89.0)),
            b.meta.x ^ 0x9e3779b9u));
        float speckle = rmDynUnitHash(rmDynHashCell(
            int(floor(local.x * 613.0 + local.y * 389.0)),
            col * 31 + row * 17, brickSeed ^ 0x7f4a7c15u));
        vec3 brick = mix(vec3(0.40, 0.145, 0.085), vec3(0.69, 0.31, 0.175),
                         rmDynUnitHash(rmDynHashCell(col, row, b.meta.x)));
        // Occasional darker over-fired bricks and pale mortar dust residue.
        brick *= 0.82 + 0.34 * rmDynUnitHash(brickSeed ^ 0x165667b1u);
        brick *= 0.88 + 0.22 * grain;
        brick += vec3(0.055, 0.050, 0.042) * pow(speckle, 4.0) * 0.35;
        return brick;
    }
    if (type == RM_DYN_DUST) {
        float h = rmDynUnitHash(b.meta.x);
        return mix(vec3(0.48, 0.41, 0.33), vec3(0.68, 0.60, 0.49), h);
    }
    if (type == RM_DYN_CHIP) {
        float h = rmDynUnitHash(b.meta.x);
        return mix(vec3(0.42, 0.24, 0.16), vec3(0.62, 0.38, 0.26), h);
    }
    const vec3 pWall = (type == RM_DYN_BRICK_WALL) ? local : local + b.home.xyz;
    RmDynWallSample s = rmDynWallSample(pWall, b);
    vec3 brick = mix(vec3(0.50, 0.22, 0.14), vec3(0.72, 0.37, 0.24),
                     s.variation);
    float brickShade = 0.86 + 0.28 * rmDynUnitHash(rmDynHashCell(
        int(floor((pWall.x + b.wall0.x * 0.5) / (b.wall0.w + b.wall1.y))),
        int(floor((pWall.y + b.wall0.y * 0.5) / (b.wall1.x + b.wall1.y))),
        b.meta.x ^ 0x51ed270bu));
    brick *= brickShade;
    vec3 mortar = vec3(0.54, 0.50, 0.44);
    return (s.material == 2u) ? mortar : brick;
}

// Per-body cavity/edge ambient-occlusion weight and subtle exposed-fracture
// highlight mask. Shared by dynamic shading for individual bricks, mortar
// joints, Voronoi wall fragments and general solid boxes.
#else
vec3 rmDynamicAlbedoAt(uint idx, vec3 worldPos) {
    if (idx >= min(rmDynParams.x, 2048u)) return vec3(0.5);
    DynamicSdfBody b = rmDynBodies[idx];
    uint style = b.meta.z;
    if (b.meta.w == RM_DYN_CHARACTER_FIELD) {
        uint evaluatedStyle = 0u;
        rmCharacterFieldSdf(idx, worldPos, evaluatedStyle);
        style = evaluatedStyle;
    }
    return rmCharacterStyleAlbedo(style);
}
#endif
#ifndef OCTREE_CHARACTER_COMPACT_SHADE
void rmDynamicSurfaceDetail(uint idx, vec3 worldPos, uint material,
                            out float ao, out float wear) {
    ao = 1.0;
    wear = 0.0;
    if (idx >= min(rmDynParams.x, 2048u)) return;
    DynamicSdfBody b = rmDynBodies[idx];
    const uint type = b.meta.w;
    const vec3 local = rmDynRotateInv(b.rot, worldPos - b.posType.xyz);
    if (type == RM_DYN_CHARACTER_FIELD) b.meta.z = material;
    if (type == RM_DYN_BRICK_BLOCK) {
        const vec3 he = max(b.shape.yzw, vec3(1.0e-4));
        const vec3 uvw = abs(local) / he;
        const float maxC = max(uvw.x, max(uvw.y, uvw.z));
        const float edge = smoothstep(0.72, 1.0, maxC);
        const float corner = smoothstep(0.60, 1.0, uvw.x) *
                             smoothstep(0.60, 1.0, uvw.y) *
                             smoothstep(0.60, 1.0, uvw.z);
        const float pores = rmDynUnitHash(rmDynHashCell(
            int(floor(local.x * 401.0 + local.z * 173.0)),
            int(floor(local.y * 389.0 + local.z * 157.0)),
            b.meta.x ^ 0x51ed270bu));
        ao = 1.0 - 0.16 * edge - 0.14 * corner - 0.10 * smoothstep(0.72, 1.0, pores);
        wear = clamp(0.55 * edge + 0.80 * corner, 0.0, 1.0);
        // Freshly exposed fracture edges on detached bricks read slightly
        // brighter and rougher than the fired face.
        if (b.meta.z > 0.5) wear = clamp(wear + 0.25 * edge, 0.0, 1.0);
    } else if (type == RM_DYN_MORTAR_BLOCK || type == RM_DYN_MORTAR_LATTICE) {
        const vec3 he = max(b.shape.yzw, vec3(1.0e-4));
        const vec3 uvw = abs(local) / he;
        const float edge = smoothstep(0.65, 1.0, max(uvw.x, max(uvw.y, uvw.z)));
        const float pores = rmDynUnitHash(rmDynHashCell(
            int(floor(local.x * 337.0 + local.z * 181.0)),
            int(floor(local.y * 331.0 + local.z * 163.0)),
            b.meta.x ^ 0x27d4eb2fu));
        ao = 1.0 - 0.24 * edge - 0.16 * smoothstep(0.62, 1.0, pores);
        wear = 0.20 * edge;
    } else if (type == RM_DYN_BRICK_WALL || type == RM_DYN_BRICK_FRAGMENT) {
        const vec3 pWall = (type == RM_DYN_BRICK_WALL) ? local
                                                       : local + b.home.xyz;
        const float grain = rmDynUnitHash(rmDynHashCell(
            int(floor(pWall.x * 389.0 + pWall.z * 173.0)),
            int(floor(pWall.y * 373.0 + pWall.z * 149.0)),
            b.meta.x ^ 0x7f4a7c15u));
        // Wall face/mortar cavities plus a fracture-facing highlight for
        // Voronoi pieces exposed in the opening.
        ao = 0.92 - 0.14 * smoothstep(0.62, 1.0, grain);
        wear = (type == RM_DYN_BRICK_FRAGMENT)
            ? clamp(0.25 + 0.35 * smoothstep(0.55, 1.0, grain), 0.0, 1.0)
            : 0.18 * smoothstep(0.55, 1.0, grain);
    } else if (type == RM_DYN_CHIP) {
        const float grain = rmDynUnitHash(rmDynHashCell(
            int(floor(local.x * 421.0)), int(floor(local.y * 397.0)),
            b.meta.x ^ 0x9e3779b9u));
        ao = 0.78 + 0.22 * grain;
        wear = 0.35;
    } else if (rmDynIsCharacterType(type)) {
        const uint style = b.meta.z;
        if (style == RM_CHAR_STYLE_SKIN || style == RM_CHAR_STYLE_SKIN_EPIDERMIS ||
            style == RM_CHAR_STYLE_SKIN_DERMIS) {
            // Fine skin pore/wrinkle occlusion is evaluated in
            // RaymarchDynamicShade from the parameter sidecar (coherent
            // multiscale noise); keep this pass neutral so no fixed hash-cell
            // pattern or banding is baked into the field.
            ao = 1.0;
            wear = 0.0;
        } else if (style == RM_CHAR_STYLE_MUSCLE) {
            const float fibre = 0.5 + 0.5 * sin(local.y * 520.0 +
                                               local.x * 120.0);
            ao = 0.86 + 0.14 * fibre;
            wear = 0.12 * fibre;
        } else if (style == RM_CHAR_STYLE_BONE) {
            const float pore = rmDynUnitHash(rmDynHashCell(
                int(floor(local.x * 360.0)), int(floor(local.y * 340.0)),
                b.meta.x ^ 0x7f4a7c15u));
            ao = 1.0 - 0.14 * smoothstep(0.72, 1.0, pore);
        } else if (style == RM_CHAR_STYLE_TENDON ||
                   style == RM_CHAR_STYLE_LIGAMENT ||
                   style == RM_CHAR_STYLE_EYE_CORNEA ||
                   style == RM_CHAR_STYLE_FASCIA) {
            const float fibre = 0.5 + 0.5 * sin(local.y * 640.0 +
                                               local.x * 70.0);
            ao = 0.9 + 0.10 * fibre;
        } else if (style == RM_CHAR_STYLE_FAT ||
                   style == RM_CHAR_STYLE_VISCERAL_FAT) {
            const float lobule = rmDynUnitHash(rmDynHashCell(
                int(floor(local.x * 170.0 + local.z * 110.0)),
                int(floor(local.y * 160.0 + local.z * 100.0)),
                b.meta.x ^ 0x27d4eb2fu));
            ao = 0.9 + 0.1 * lobule;
        }
    }
}
#else
void rmDynamicSurfaceDetail(uint idx, vec3 worldPos, uint material,
                            out float ao, out float wear) {
    ao = 1.0;
    wear = 0.0;
}
#endif


#endif
#endif // OCTREE_STADIUM_COMPACT_SHADE
#endif // OCTREE_RAYMARCH_DYNAMIC_SDF_GLSL
