#ifndef OCTREE_RAYMARCH_DYNAMIC_SDF_GLSL
#define OCTREE_RAYMARCH_DYNAMIC_SDF_GLSL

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

#endif // OCTREE_RAYMARCH_DYNAMIC_SDF_GLSL
