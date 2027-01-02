#include "src/render/passes/wildlife/anatomy/WildlifeAnatomyBuilder.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/type_ptr.hpp>

#include "src/world/wildlife/pose/WildlifeArticulatedPose.hpp"
#include "src/world/wildlife/pose/WildlifeTransform.hpp"

namespace {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kGoldenAngle = 2.399963229728653f;
// Numerical safety floor matching the shader's max(radius, 1e-4) SDF guard.
constexpr float kSdfEpsilon = 1.0e-4f;
constexpr float kBoundsPad = 1.0e-5f;
constexpr float kBoundsRelPad = 0.02f;

float degToRad(float deg) { return deg * (kPi / 180.0f); }

float finiteOr(float value, float fallback) {
    return std::isfinite(value) ? value : fallback;
}

float safeDimension(float value) {
    return std::isfinite(value) && value > kSdfEpsilon
               ? value : kSdfEpsilon;
}

glm::vec3 finiteVec3(const glm::vec3& v, const glm::vec3& fallback) {
    glm::vec3 r = v;
    for (int i = 0; i < 3; ++i)
        if (!std::isfinite(r[i])) r[i] = fallback[i];
    return r;
}

glm::vec3 safeRadii(const glm::vec3& radii) {
    return glm::vec3(safeDimension(glm::abs(radii.x)),
                     safeDimension(glm::abs(radii.y)),
                     safeDimension(glm::abs(radii.z)));
}

glm::vec3 sanitizeColor(const glm::vec3& color,
                        const glm::vec3& fallback) {
    if (!std::isfinite(color.x) || !std::isfinite(color.y) ||
        !std::isfinite(color.z))
        return fallback;
    return glm::clamp(color, glm::vec3(0.0f), glm::vec3(1.0f));
}

float safeAngleDeg(float value) {
    return finiteOr(value, 0.0f);
}

glm::quat quatFromEulerDeg(const glm::vec3& euler) {
    const float px = degToRad(safeAngleDeg(euler.x)); // pitch about +Z
    const float yw = degToRad(safeAngleDeg(euler.y)); // yaw about +Y
    const float rl = degToRad(safeAngleDeg(euler.z)); // roll about +X
    const glm::quat qz = glm::angleAxis(px, glm::vec3(0, 0, 1));
    const glm::quat qy = glm::angleAxis(yw, glm::vec3(0, 1, 0));
    const glm::quat qx = glm::angleAxis(rl, glm::vec3(1, 0, 0));
    return glm::normalize(qy * qz * qx);
}

glm::quat quatFromYTo(const glm::vec3& dir) {
    const float len = glm::length(dir);
    const glm::vec3 d = len > 1.0e-6f ? dir / len
                                      : glm::vec3(0, 1, 0);
    const glm::vec3 y(0.0f, 1.0f, 0.0f);
    const float dot = glm::clamp(glm::dot(y, d), -1.0f, 1.0f);
    if (dot > 0.9999f) return glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    if (dot < -0.9999f) return glm::quat(0.0f, 1.0f, 0.0f, 0.0f);
    const glm::vec3 axis = glm::normalize(glm::cross(y, d));
    return glm::angleAxis(std::acos(dot), axis);
}

// Local X = forward dir, local Y = up hint, local Z = X x Y (lateral).
glm::quat basisQuatXUp(const glm::vec3& xDir, const glm::vec3& upHint) {
    glm::vec3 x = xDir;
    if (glm::length(x) < 1.0e-6f) x = glm::vec3(1, 0, 0);
    x = glm::normalize(x);
    glm::vec3 y = upHint - x * glm::dot(upHint, x);
    if (glm::length(y) < 1.0e-5f) {
        y = glm::vec3(0, 1, 0) - x * x.y;
        if (glm::length(y) < 1.0e-5f) y = glm::vec3(0, 0, 1);
    }
    y = glm::normalize(y);
    const glm::vec3 z = glm::normalize(glm::cross(x, y));
    const glm::mat3 m(x, y, z);
    return glm::normalize(glm::quat_cast(m));
}

// Local X = dir, local Y = normal hint (thickness), local Z = X x Y (width).
glm::quat basisQuatXNormal(const glm::vec3& xDir,
                           const glm::vec3& normalHint) {
    glm::vec3 x = xDir;
    if (glm::length(x) < 1.0e-6f) x = glm::vec3(1, 0, 0);
    x = glm::normalize(x);
    glm::vec3 y = normalHint - x * glm::dot(normalHint, x);
    if (glm::length(y) < 1.0e-5f) {
        y = glm::vec3(0, 1, 0) - x * x.y;
        if (glm::length(y) < 1.0e-5f) y = glm::vec3(0, 0, 1);
    }
    y = glm::normalize(y);
    const glm::vec3 z = glm::normalize(glm::cross(x, y));
    const glm::mat3 m(x, y, z);
    return glm::normalize(glm::quat_cast(m));
}

// Local Y = dir (length), local Z = lateral hint (width), local X = Y x Z.
glm::quat basisQuatYLateral(const glm::vec3& yDir,
                            const glm::vec3& lateralHint) {
    glm::vec3 y = yDir;
    if (glm::length(y) < 1.0e-6f) y = glm::vec3(0, 1, 0);
    y = glm::normalize(y);
    glm::vec3 z = lateralHint - y * glm::dot(lateralHint, y);
    if (glm::length(z) < 1.0e-5f) {
        z = glm::vec3(0, 0, 1) - y * y.z;
        if (glm::length(z) < 1.0e-5f) z = glm::vec3(1, 0, 0);
    }
    z = glm::normalize(z);
    const glm::vec3 x = glm::normalize(glm::cross(y, z));
    const glm::mat3 m(x, y, z);
    return glm::normalize(glm::quat_cast(m));
}

std::uint32_t mixSeed(std::uint32_t base, std::uint32_t salt) {
    return base ^ (salt * 0x9E3779B9u) ^ 0x57u;
}

struct Frame {
    float L = 1.0f;
    float H = 0.8f;
    glm::vec3 base{0.0f};
    glm::quat rot{1.0f, 0.0f, 0.0f, 0.0f};
    std::array<glm::vec3, 3> palette{};
    int lod = 0;
    bool nearLod = true;
    bool midLod = false;
    bool farLod = false;
    bool resting = false;
    bool grazing = false;
    bool alert = false;
    bool flying = false;
    float phase = 0.0f;
    float gaitAmplitude = 0.0f;
    std::uint32_t seed = 0u;
    const WildlifeArticulatedPose* pose = nullptr;
    bool articulated = false;
};

Frame makeFrame(const WildlifeAnatomyBuildContext& context) {
    Frame f;
    f.L = safeDimension(context.bodyLengthMeters);
    f.H = safeDimension(context.bodyHeightMeters);
    f.base = finiteVec3(context.worldBase, glm::vec3(0.0f));
    f.rot = context.worldRotation;
    {
        const float qlen = std::sqrt(f.rot.x * f.rot.x + f.rot.y * f.rot.y +
                                     f.rot.z * f.rot.z + f.rot.w * f.rot.w);
        if (!std::isfinite(qlen) || qlen < 1.0e-5f)
            f.rot = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
        else
            f.rot = glm::normalize(f.rot);
    }
    f.palette = {{
        sanitizeColor(context.palette[0], {0.46f, 0.36f, 0.24f}),
        sanitizeColor(context.palette[1], {0.70f, 0.64f, 0.52f}),
        sanitizeColor(context.palette[2], {0.18f, 0.15f, 0.12f})}};
    f.lod = std::clamp(context.lod, 0, 2);
    f.nearLod = f.lod == 0;
    f.midLod = f.lod == 1;
    f.farLod = f.lod == 2;
    f.resting = context.resting;
    f.grazing = context.grazing;
    f.alert = context.alert;
    f.flying = context.flying;
    f.phase = finiteOr(context.locomotionPhase, 0.0f);
    f.gaitAmplitude = std::clamp(finiteOr(context.gaitAmplitude, 0.0f),
                                 0.0f, 1.0f);
    f.seed = context.seed;
    f.pose = context.articulatedPose;
    f.articulated = f.pose != nullptr && f.pose->active;
    return f;
}

bool lodMaskContains(std::uint8_t mask, int lod) {
    const std::uint8_t bit = static_cast<std::uint8_t>(1u << lod);
    return (mask & bit) != 0u;
}

glm::vec3 toLocalMeters(const Frame& f, const glm::vec3& norm) {
    return glm::vec3(norm.x * f.L, norm.y * f.H, norm.z * f.L);
}

glm::vec3 vec3ToMeters(const Frame& f, const glm::vec3& norm) {
    return glm::vec3(norm.x * f.L, norm.y * f.H, norm.z * f.L);
}

float bodyDropNorm(const Frame& f) {
    if (f.articulated) return 0.0f;
    return f.resting ? -0.16f : 0.0f;
}

float headDropNorm(const Frame& f) {
    if (f.articulated) return 0.0f;
    float value = bodyDropNorm(f);
    if (f.grazing) value -= 0.18f;
    else if (f.alert) value += 0.05f;
    return value;
}

glm::vec3 bodyOffsetNorm(const Frame& f) {
    if (f.articulated) return glm::vec3(0.0f);
    return glm::vec3(0.0f, bodyDropNorm(f), 0.0f);
}

glm::vec3 headOffsetNorm(const Frame& f) {
    if (f.articulated) return glm::vec3(0.0f);
    return glm::vec3(0.0f, headDropNorm(f), 0.0f);
}

static inline void bump(std::uint32_t& counter, std::size_t delta) {
    counter += static_cast<std::uint32_t>(delta);
}

void emitEllipsoid(Frame& f, const glm::vec3& localCenter,
                   const glm::vec3& radiiIn, const glm::quat& localRotation,
                   std::uint32_t seed, std::uint32_t paletteSlot,
                   std::vector<DynamicSdfBodyGpu>& out,
                   WildlifeAnatomyBuildStats* stats) {
    if (!std::isfinite(localCenter.x) || !std::isfinite(localCenter.y) ||
        !std::isfinite(localCenter.z) || !std::isfinite(radiiIn.x) ||
        !std::isfinite(radiiIn.y) || !std::isfinite(radiiIn.z)) {
        if (stats) bump(stats->skippedInvalid, 1u);
        return;
    }
    const glm::vec3 radii = safeRadii(radiiIn);
    glm::quat qLocal = localRotation;
    const float qlen = std::sqrt(qLocal.x * qLocal.x + qLocal.y * qLocal.y +
                                 qLocal.z * qLocal.z + qLocal.w * qLocal.w);
    if (!std::isfinite(qlen) || qlen < 1.0e-5f)
        qLocal = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    else
        qLocal = glm::normalize(qLocal);
    const glm::quat worldRot = glm::normalize(f.rot * qLocal);
    const glm::vec3 worldPos = f.base + f.rot * localCenter;
    const glm::mat3 basis = glm::mat3_cast(worldRot);
    glm::vec3 halfExtents(0.0f);
    for (int axis = 0; axis < 3; ++axis) {
        const float c0 = basis[0][axis] * radii.x;
        const float c1 = basis[1][axis] * radii.y;
        const float c2 = basis[2][axis] * radii.z;
        halfExtents[axis] = std::sqrt(c0 * c0 + c1 * c1 + c2 * c2) *
                                (1.0f + kBoundsRelPad) + kBoundsPad;
    }
    const std::uint32_t slot = std::min<std::uint32_t>(
        paletteSlot, kWildlifePaletteSlotCount - 1u);
    DynamicSdfBodyGpu body;
    body.posType = glm::vec4(worldPos, 0.0f);
    body.rot = glm::vec4(worldRot.x, worldRot.y, worldRot.z, worldRot.w);
    body.boundsMin = glm::vec4(worldPos - halfExtents, 0.0f);
    body.boundsMax = glm::vec4(worldPos + halfExtents, 0.0f);
    body.shape = glm::vec4(radii, 0.0f);
    body.home = glm::vec4(f.palette[slot],
                          DynamicSdfBodyGpu::kWildlifePaletteMarker);
    body.meta = glm::uvec4(seed, slot,
                           DynamicSdfBodyGpu::kWildlifePaletteStyle,
                           DynamicSdfBodyGpu::kEllipsoid);
    out.push_back(body);
    if (stats) {
        bump(stats->totalPrimitives, 1u);
        bump(stats->ellipsoids, 1u);
        bump(stats->paletteSlots[slot], 1u);
    }
}

void emitCapsule(Frame& f, const glm::vec3& a, const glm::vec3& b,
                 float radiusA, float radiusB, std::uint32_t seed,
                 std::uint32_t paletteSlot,
                 std::vector<DynamicSdfBodyGpu>& out,
                 WildlifeAnatomyBuildStats* stats) {
    if (!std::isfinite(a.x) || !std::isfinite(a.y) || !std::isfinite(a.z) ||
        !std::isfinite(b.x) || !std::isfinite(b.y) || !std::isfinite(b.z) ||
        !std::isfinite(radiusA) || !std::isfinite(radiusB)) {
        if (stats) bump(stats->skippedInvalid, 1u);
        return;
    }
    const glm::vec3 delta = b - a;
    const float length = glm::length(delta);
    if (!std::isfinite(length) || length < 2.0f * kSdfEpsilon) {
        if (stats) bump(stats->skippedInvalid, 1u);
        return;
    }
    const float rA = safeDimension(radiusA);
    const float rB = safeDimension(radiusB);
    const std::uint32_t slot = std::min<std::uint32_t>(
        paletteSlot, kWildlifePaletteSlotCount - 1u);
    const glm::vec3 worldA = f.base + f.rot * a;
    const glm::vec3 worldB = f.base + f.rot * b;
    const glm::vec3 worldMid = 0.5f * (worldA + worldB);
    const glm::quat worldRot = glm::normalize(f.rot * quatFromYTo(delta));
    const glm::vec3 mn = glm::min(worldA - glm::vec3(rA),
                                  worldB - glm::vec3(rB));
    const glm::vec3 mx = glm::max(worldA + glm::vec3(rA),
                                  worldB + glm::vec3(rB));
    const glm::vec3 pad = (mx - mn) * kBoundsRelPad + glm::vec3(kBoundsPad);
    DynamicSdfBodyGpu body;
    body.posType = glm::vec4(worldMid, 0.0f);
    body.rot = glm::vec4(worldRot.x, worldRot.y, worldRot.z, worldRot.w);
    body.boundsMin = glm::vec4(mn - pad, 0.0f);
    body.boundsMax = glm::vec4(mx + pad, 0.0f);
    body.shape = glm::vec4(rA, rB, 0.5f * length, 0.0f);
    body.home = glm::vec4(f.palette[slot],
                          DynamicSdfBodyGpu::kWildlifePaletteMarker);
    body.meta = glm::uvec4(seed, slot,
                           DynamicSdfBodyGpu::kWildlifePaletteStyle,
                           DynamicSdfBodyGpu::kCapsule);
    out.push_back(body);
    if (stats) {
        bump(stats->totalPrimitives, 1u);
        bump(stats->capsules, 1u);
        bump(stats->paletteSlots[slot], 1u);
    }
}

void emitEllipsoidPartsInternal(
    Frame& f, std::span<const WildlifeEllipsoidPart> parts,
    const glm::vec3& poseOffsetNorm, std::uint32_t categorySalt,
    std::vector<DynamicSdfBodyGpu>& out,
    WildlifeAnatomyBuildStats* stats, std::uint32_t* categoryCounter,
    int poseGroup = 0) {
    for (std::size_t i = 0; i < parts.size(); ++i) {
        const WildlifeEllipsoidPart& part = parts[i];
        if (!lodMaskContains(part.lodMask, f.lod)) continue;
        const glm::vec3 radiiM = toLocalMeters(f, part.radii);
        glm::vec3 centerM;
        glm::quat localRot;
        if (f.articulated) {
            const WildlifeTransform& xf = poseGroup == 1
                ? f.pose->headTransform
                : (i < kWildlifeMaxTorsoParts
                       ? f.pose->torsoTransforms[i]
                       : f.pose->rootTransform);
            centerM = xf.applyPoint(toLocalMeters(f, part.center));
            localRot = glm::normalize(xf.rotation *
                                      quatFromEulerDeg(part.eulerDeg));
        } else {
            const glm::vec3 centerNorm = part.center + poseOffsetNorm;
            centerM = toLocalMeters(f, centerNorm);
            localRot = quatFromEulerDeg(part.eulerDeg);
        }
        const std::size_t before = out.size();
        emitEllipsoid(f, centerM, radiiM, localRot,
                      mixSeed(f.seed, categorySalt +
                              static_cast<std::uint32_t>(i)),
                      static_cast<std::uint32_t>(part.palette), out, stats);
        if (stats && categoryCounter)
            bump(*categoryCounter, out.size() - before);
    }
}

void emitMirroredChainInternal(
    Frame& f, const WildlifeTaperedChain& chain, bool mirroredPair,
    int offsetMode, std::uint8_t extraLodMask,
    std::vector<DynamicSdfBodyGpu>& out,
    WildlifeAnatomyBuildStats* stats, std::uint32_t seedSalt) {
    if (chain.nodeCount < 2u) return;
    const std::uint8_t mask = static_cast<std::uint8_t>(
        chain.lodMask & extraLodMask);
    if (!lodMaskContains(mask, f.lod)) return;
    const int sides = mirroredPair ? 2 : 1;
    for (int sideIndex = 0; sideIndex < sides; ++sideIndex) {
        const float side = mirroredPair ? (sideIndex == 0 ? 1.0f : -1.0f)
                                        : 1.0f;
        const std::uint32_t seedBase = mixSeed(
            f.seed, seedSalt + static_cast<std::uint32_t>(sideIndex) * 17u);
        auto nodeLocal = [&](std::uint8_t idx) {
            const WildlifeTaperedNode& node = chain.nodes[idx];
            glm::vec3 p = node.position;
            p.z *= side;
            if (f.articulated) {
                const WildlifeTransform& xf = offsetMode == 1
                    ? f.pose->headTransform : f.pose->rootTransform;
                return xf.applyPoint(toLocalMeters(f, p));
            }
            const float t = chain.nodeCount > 1u
                ? static_cast<float>(idx) /
                      static_cast<float>(chain.nodeCount - 1u)
                : 0.0f;
            if (offsetMode == 0) {
                p += bodyOffsetNorm(f);
            } else if (offsetMode == 1) {
                p += headOffsetNorm(f);
            } else {
                p += bodyOffsetNorm(f);
                p.y += (headDropNorm(f) - bodyDropNorm(f)) * t;
            }
            return toLocalMeters(f, p);
        };
        const float radiusScale = f.L;
        if (f.farLod) {
            const WildlifeTaperedNode& first = chain.nodes[0];
            const WildlifeTaperedNode& last =
                chain.nodes[chain.nodeCount - 1u];
            emitCapsule(f, nodeLocal(0),
                        nodeLocal(static_cast<std::uint8_t>(
                            chain.nodeCount - 1u)),
                        first.radius * radiusScale, last.radius * radiusScale,
                        seedBase, static_cast<std::uint32_t>(chain.palette),
                        out, stats);
            continue;
        }
        for (std::uint8_t idx = 0; idx + 1u < chain.nodeCount; ++idx) {
            const WildlifeTaperedNode& a = chain.nodes[idx];
            const WildlifeTaperedNode& b = chain.nodes[idx + 1u];
            emitCapsule(f, nodeLocal(idx),
                        nodeLocal(static_cast<std::uint8_t>(idx + 1u)),
                        a.radius * radiusScale, b.radius * radiusScale,
                        seedBase + idx,
                        static_cast<std::uint32_t>(chain.palette), out, stats);
        }
        if (chain.jointSpheres && f.nearLod) {
            for (std::uint8_t idx = 1u; idx + 1u < chain.nodeCount; ++idx) {
                const float r = chain.nodes[idx].radius * radiusScale;
                emitEllipsoid(f, nodeLocal(idx), glm::vec3(r * 1.04f),
                              glm::quat(1.0f, 0.0f, 0.0f, 0.0f),
                              seedBase + 64u + idx,
                              static_cast<std::uint32_t>(chain.palette),
                              out, stats);
            }
        }
    }
}

void emitArticulatedNeck(Frame& f, const WildlifeTaperedChain& chain,
                         const WildlifeArticulatedPose& pose,
                         std::vector<DynamicSdfBodyGpu>& out,
                         WildlifeAnatomyBuildStats* stats,
                         std::uint32_t seedSalt) {
    if (!lodMaskContains(chain.lodMask, f.lod)) return;
    const std::uint8_t count = std::min<std::uint8_t>(
        chain.nodeCount, std::min<std::uint8_t>(pose.neckPointCount,
                                                kWildlifeMaxChainNodes));
    if (count < 2u) return;
    const std::uint32_t seedBase = mixSeed(f.seed, seedSalt);
    const std::uint32_t slot = static_cast<std::uint32_t>(chain.palette);
    if (f.farLod) {
        emitCapsule(f, pose.neckPoints[0], pose.neckPoints[count - 1u],
                    chain.nodes[0].radius * f.L,
                    chain.nodes[count - 1u].radius * f.L,
                    seedBase, slot, out, stats);
        return;
    }
    for (std::uint8_t idx = 0; idx + 1u < count; ++idx) {
        emitCapsule(f, pose.neckPoints[idx], pose.neckPoints[idx + 1u],
                    chain.nodes[idx].radius * f.L,
                    chain.nodes[idx + 1u].radius * f.L,
                    seedBase + idx, slot, out, stats);
    }
    if (chain.jointSpheres && f.nearLod) {
        for (std::uint8_t idx = 1u; idx + 1u < count; ++idx) {
            const float r = chain.nodes[idx].radius * f.L;
            emitEllipsoid(f, pose.neckPoints[idx], glm::vec3(r * 1.04f),
                          glm::quat(1.0f, 0.0f, 0.0f, 0.0f),
                          seedBase + 64u + idx, slot, out, stats);
        }
    }
}

} // namespace

void WildlifeAnatomyBuilder::addEllipsoid(
    const WildlifeAnatomyBuildContext& context, const glm::vec3& localCenterMeters,
    const glm::vec3& radiiMeters, const glm::quat& localRotation,
    std::uint32_t seed, std::uint32_t paletteSlot,
    std::vector<DynamicSdfBodyGpu>& out, WildlifeAnatomyBuildStats* stats) {
    Frame f = makeFrame(context);
    emitEllipsoid(f, localCenterMeters, radiiMeters, localRotation, seed,
                  paletteSlot, out, stats);
}

void WildlifeAnatomyBuilder::addTaperedCapsule(
    const WildlifeAnatomyBuildContext& context, const glm::vec3& aMeters,
    const glm::vec3& bMeters, float radiusA, float radiusB,
    std::uint32_t seed, std::uint32_t paletteSlot,
    std::vector<DynamicSdfBodyGpu>& out, WildlifeAnatomyBuildStats* stats) {
    Frame f = makeFrame(context);
    emitCapsule(f, aMeters, bMeters, radiusA, radiusB, seed, paletteSlot,
                out, stats);
}

void WildlifeAnatomyBuilder::buildEllipsoidParts(
    std::span<const WildlifeEllipsoidPart> parts,
    const WildlifeAnatomyBuildContext& context,
    std::vector<DynamicSdfBodyGpu>& out, WildlifeAnatomyBuildStats* stats,
    std::uint32_t* categoryCounter) {
    Frame f = makeFrame(context);
    emitEllipsoidPartsInternal(f, parts, bodyOffsetNorm(f), 0x0100u, out,
                               stats, categoryCounter, 0);
}

void WildlifeAnatomyBuilder::buildTaperedChain(
    const WildlifeTaperedChain& chain, bool mirroredPair,
    const WildlifeAnatomyBuildContext& context,
    std::vector<DynamicSdfBodyGpu>& out, WildlifeAnatomyBuildStats* stats) {
    Frame f = makeFrame(context);
    emitMirroredChainInternal(f, chain, mirroredPair, 0, kWildlifeLodAll, out,
                              stats, 0x0200u);
}

void WildlifeAnatomyBuilder::buildMuzzle(
    const WildlifeMuzzleSpec& spec,
    const WildlifeAnatomyBuildContext& context,
    std::vector<DynamicSdfBodyGpu>& out, WildlifeAnatomyBuildStats* stats) {
    if (!spec.enabled) return;
    Frame f = makeFrame(context);
    if (!lodMaskContains(spec.lodMask, f.lod)) return;
    const std::size_t before = out.size();
    const std::uint32_t seedBase = mixSeed(f.seed, 0x0300u);
    const glm::vec3 offset = headOffsetNorm(f);
    glm::vec3 baseM;
    glm::vec3 tipM;
    glm::quat tipRot(1.0f, 0.0f, 0.0f, 0.0f);
    if (f.articulated) {
        const WildlifeTransform& hx = f.pose->headTransform;
        baseM = hx.applyPoint(toLocalMeters(f, spec.baseCenter));
        tipM = hx.applyPoint(toLocalMeters(f, spec.tipCenter));
        tipRot = hx.rotation;
    } else {
        baseM = toLocalMeters(f, spec.baseCenter + offset);
        tipM = toLocalMeters(f, spec.tipCenter + offset);
    }
    emitCapsule(f, baseM, tipM, spec.baseRadius * f.L, spec.tipRadius * f.L,
                seedBase, static_cast<std::uint32_t>(spec.palette), out, stats);
    const glm::vec3 tipRadii = spec.hasTipRadii
        ? toLocalMeters(f, spec.tipRadii)
        : glm::vec3(spec.tipRadius * f.L);
    emitEllipsoid(f, tipM, tipRadii, tipRot,
                  seedBase + 1u, static_cast<std::uint32_t>(spec.palette),
                  out, stats);
    if (!f.farLod && spec.hasJaw) {
        const glm::vec3 jawCenter = f.articulated
            ? f.pose->headTransform.applyPoint(toLocalMeters(f, spec.jawCenter))
            : toLocalMeters(f, spec.jawCenter + offset);
        emitEllipsoid(f, jawCenter,
                      toLocalMeters(f, spec.jawRadii),
                      tipRot, seedBase + 2u,
                      static_cast<std::uint32_t>(spec.jawPalette), out, stats);
    }
    if (!f.farLod && spec.hasNose) {
        const glm::vec3 noseCenter = f.articulated
            ? f.pose->headTransform.applyPoint(toLocalMeters(f, spec.noseCenter))
            : toLocalMeters(f, spec.noseCenter + offset);
        emitEllipsoid(f, noseCenter,
                      toLocalMeters(f, spec.noseRadii),
                      tipRot, seedBase + 3u,
                      static_cast<std::uint32_t>(spec.nosePalette), out, stats);
    }
    if (stats) bump(stats->muzzle, out.size() - before);
}

void WildlifeAnatomyBuilder::buildBeak(
    const WildlifeBeakSpec& spec, const WildlifeAnatomyBuildContext& context,
    std::vector<DynamicSdfBodyGpu>& out, WildlifeAnatomyBuildStats* stats) {
    if (!spec.enabled) return;
    Frame f = makeFrame(context);
    if (!lodMaskContains(spec.lodMask, f.lod)) return;
    const std::size_t before = out.size();
    const glm::vec3 offset = headOffsetNorm(f);
    const std::uint32_t seedBase = mixSeed(f.seed, 0x0400u);
    glm::vec3 baseM = toLocalMeters(f, spec.baseCenter + offset);
    glm::vec3 dirM = vec3ToMeters(f, spec.direction);
    glm::vec3 up(0.0f, 1.0f, 0.0f);
    if (f.articulated) {
        const WildlifeTransform& hx = f.pose->headTransform;
        baseM = hx.applyPoint(toLocalMeters(f, spec.baseCenter));
        dirM = hx.applyVector(dirM);
        up = hx.applyVector(glm::vec3(0.0f, 1.0f, 0.0f));
    }
    if (glm::length(dirM) < 1.0e-6f) dirM = glm::vec3(1, 0, 0);
    dirM = glm::normalize(dirM);
    const float lengthM = spec.length * f.L;
    const float widthM = spec.width * f.L;
    const float heightM = spec.height * f.L;
    const glm::quat basis = basisQuatXUp(dirM, up);
    const std::uint32_t upperSlot =
        static_cast<std::uint32_t>(spec.upperPalette);
    const std::uint32_t lowerSlot =
        static_cast<std::uint32_t>(spec.lowerPalette);
    const std::uint32_t tipSlot = static_cast<std::uint32_t>(spec.tipPalette);
    if (spec.kind == WildlifeBeakKind::FlatBill) {
        const glm::vec3 upM = basis * glm::vec3(0, 1, 0);
        const glm::vec3 upperCenter = baseM + dirM * (lengthM * 0.45f) +
                                      upM * (heightM * 0.18f);
        emitEllipsoid(f, upperCenter,
                      glm::vec3(lengthM * 0.50f, heightM * 0.32f,
                                widthM * 0.50f),
                      basis, seedBase, upperSlot, out, stats);
        const glm::vec3 lowerCenter = baseM + dirM * (lengthM * 0.40f) -
                                      upM * (heightM * 0.22f);
        emitEllipsoid(f, lowerCenter,
                      glm::vec3(lengthM * 0.44f * spec.lowerLengthScale,
                                heightM * 0.20f, widthM * 0.42f),
                      basis, seedBase + 1u, lowerSlot, out, stats);
    } else if (spec.kind == WildlifeBeakKind::Hooked) {
        const glm::vec3 upM = basis * glm::vec3(0, 1, 0);
        const glm::vec3 p0 = baseM;
        const glm::vec3 p1 = baseM + dirM * (lengthM * 0.58f) +
                             upM * (heightM * 0.10f);
        const glm::vec3 p2 = baseM + dirM * (lengthM * 0.96f) -
                             upM * (spec.hookDrop * f.L);
        if (f.farLod) {
            emitCapsule(f, p0, p1, widthM * 0.46f, widthM * 0.34f,
                        seedBase, upperSlot, out, stats);
            emitCapsule(f, p1, p2, widthM * 0.34f, widthM * 0.12f,
                        seedBase + 1u, tipSlot, out, stats);
        } else {
            emitCapsule(f, p0, p1, widthM * 0.48f, widthM * 0.35f,
                        seedBase, upperSlot, out, stats);
            emitCapsule(f, p1, p2, widthM * 0.35f, widthM * 0.10f,
                        seedBase + 1u, tipSlot, out, stats);
            const glm::vec3 low0 = baseM - upM * (heightM * 0.28f);
            const glm::vec3 low1 = baseM + dirM *
                (lengthM * 0.55f * spec.lowerLengthScale) -
                upM * (heightM * 0.40f);
            emitCapsule(f, low0, low1, widthM * 0.34f, widthM * 0.14f,
                        seedBase + 2u, lowerSlot, out, stats);
        }
    } else {
        // Tapered galliform/passerine beak.
        const glm::vec3 tip = baseM + dirM * lengthM -
                              up * (heightM * 0.18f);
        emitCapsule(f, baseM, tip, widthM * 0.48f, widthM * 0.07f,
                    seedBase, upperSlot, out, stats);
        if (!f.farLod) {
            const glm::vec3 low0 = baseM - up * (heightM * 0.28f);
            const glm::vec3 low1 = baseM + dirM *
                (lengthM * spec.lowerLengthScale) -
                up * (heightM * 0.40f);
            emitCapsule(f, low0, low1, widthM * 0.34f, widthM * 0.06f,
                        seedBase + 1u, lowerSlot, out, stats);
        }
    }
    if (stats) bump(stats->beak, out.size() - before);
}

void WildlifeAnatomyBuilder::buildJaw(
    const WildlifeJawSpec& spec, const WildlifeAnatomyBuildContext& context,
    std::vector<DynamicSdfBodyGpu>& out, WildlifeAnatomyBuildStats* stats) {
    if (!spec.enabled) return;
    Frame f = makeFrame(context);
    if (!lodMaskContains(spec.lodMask, f.lod)) return;
    const std::size_t before = out.size();
    glm::vec3 centerM;
    glm::quat rot = quatFromEulerDeg(spec.eulerDeg);
    if (f.articulated) {
        centerM = f.pose->headTransform.applyPoint(
            toLocalMeters(f, spec.center));
        rot = glm::normalize(f.pose->headTransform.rotation * rot);
    } else {
        centerM = toLocalMeters(f, spec.center + headOffsetNorm(f));
    }
    emitEllipsoid(f, centerM, toLocalMeters(f, spec.radii), rot,
                  mixSeed(f.seed, 0x0410u),
                  static_cast<std::uint32_t>(spec.palette), out, stats);
    if (stats) bump(stats->jaw, out.size() - before);
}

void WildlifeAnatomyBuilder::buildEyes(
    const WildlifeEyeSpec& spec, const WildlifeAnatomyBuildContext& context,
    std::vector<DynamicSdfBodyGpu>& out, WildlifeAnatomyBuildStats* stats) {
    if (!spec.enabled) return;
    Frame f = makeFrame(context);
    if (!lodMaskContains(spec.lodMask, f.lod)) return;
    const std::size_t before = out.size();
    const glm::vec3 offset = headOffsetNorm(f);
    const glm::vec3 radiiM = toLocalMeters(f, spec.radii);
    for (int sideIndex = 0; sideIndex < 2; ++sideIndex) {
        const float side = sideIndex == 0 ? 1.0f : -1.0f;
        glm::vec3 center = spec.center;
        center.z *= side;
        const glm::vec3 centerM = f.articulated
            ? f.pose->headTransform.applyPoint(toLocalMeters(f, center))
            : toLocalMeters(f, center + offset);
        const glm::quat eyeRot = f.articulated
            ? f.pose->headTransform.rotation
            : glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
        emitEllipsoid(f, centerM, radiiM, eyeRot,
                      mixSeed(f.seed, 0x0500u +
                              static_cast<std::uint32_t>(sideIndex)),
                      static_cast<std::uint32_t>(spec.palette), out, stats);
    }
    if (stats) bump(stats->eyes, out.size() - before);
}

void WildlifeAnatomyBuilder::buildEars(
    const WildlifeEarSpec& spec, const WildlifeAnatomyBuildContext& context,
    std::vector<DynamicSdfBodyGpu>& out, WildlifeAnatomyBuildStats* stats) {
    if (!spec.enabled) return;
    Frame f = makeFrame(context);
    if (!lodMaskContains(spec.lodMask, f.lod)) return;
    const std::size_t before = out.size();
    const glm::vec3 offset = headOffsetNorm(f);
    const float outRad = degToRad(spec.outwardDeg);
    const float sweepRad = degToRad(spec.sweepDeg);
    for (int sideIndex = 0; sideIndex < 2; ++sideIndex) {
        const float side = sideIndex == 0 ? 1.0f : -1.0f;
        const std::uint32_t seedBase = mixSeed(
            f.seed, 0x0600u + static_cast<std::uint32_t>(sideIndex) * 11u);
        glm::vec3 baseNorm = spec.baseCenter;
        baseNorm.z *= side;
        const glm::vec3 restBaseM = toLocalMeters(f, baseNorm);
        glm::vec3 restDir(-std::sin(sweepRad) * std::cos(outRad),
                          std::cos(outRad) * std::cos(sweepRad),
                          side * std::sin(outRad));
        if (glm::length(restDir) < 1.0e-5f) restDir = glm::vec3(0, 1, 0);
        restDir = glm::normalize(restDir);
        const float lengthM = spec.length * f.L;
        const float widthM = spec.width * f.L;
        const float thicknessM = spec.thickness * f.L;
        const glm::quat restQ = basisQuatYLateral(
            restDir, glm::vec3(0.0f, 0.0f, 1.0f));
        glm::vec3 baseM;
        glm::vec3 dir;
        glm::quat q;
        if (f.articulated) {
            const WildlifeTransform earXf = wildlifeTransformCompose(
                f.pose->headTransform, f.pose->earLocalTransforms[sideIndex]);
            baseM = earXf.applyPoint(restBaseM);
            dir = glm::normalize(earXf.applyVector(restDir));
            q = glm::normalize(earXf.rotation * restQ);
        } else {
            baseM = toLocalMeters(f, baseNorm + offset);
            dir = restDir;
            q = restQ;
        }
        const glm::vec3 center = baseM + dir * (lengthM * 0.5f);
        emitEllipsoid(f, center,
                      glm::vec3(thicknessM * 0.5f, lengthM * 0.5f,
                                widthM * 0.5f),
                      q, seedBase, static_cast<std::uint32_t>(spec.palette),
                      out, stats);
        if (spec.pointed > 0.0f) {
            const glm::vec3 tipBase = baseM + dir * (lengthM * 0.32f);
            const glm::vec3 tip = baseM + dir *
                (lengthM * (1.0f + 0.35f * spec.pointed));
            emitCapsule(f, tipBase, tip, widthM * 0.24f,
                        std::max(kSdfEpsilon, widthM * 0.05f),
                        seedBase + 1u,
                        static_cast<std::uint32_t>(spec.palette),
                        out, stats);
        }
        if (spec.hasInner && f.nearLod) {
            glm::vec3 innerCenter;
            if (f.articulated) {
                const WildlifeTransform earXf = wildlifeTransformCompose(
                    f.pose->headTransform, f.pose->earLocalTransforms[sideIndex]);
                const glm::vec3 restInner = restBaseM + restDir *
                    (lengthM * 0.5f) + restDir * (lengthM * 0.02f) +
                    glm::vec3(0.010f * f.L, 0.0f, 0.0f);
                innerCenter = earXf.applyPoint(restInner);
            } else {
                innerCenter = center + dir * (lengthM * 0.02f) +
                              glm::vec3(0.010f * f.L, 0.0f, 0.0f);
            }
            emitEllipsoid(f, innerCenter,
                          glm::vec3(thicknessM * 0.32f, lengthM * 0.34f,
                                    widthM * 0.30f),
                          q, seedBase + 2u,
                          static_cast<std::uint32_t>(spec.innerPalette),
                          out, stats);
        }
    }
    if (stats) bump(stats->ears, out.size() - before);
}

void WildlifeAnatomyBuilder::buildAntennae(
    const WildlifeAntennaSpec& spec, const WildlifeAnatomyBuildContext& context,
    std::vector<DynamicSdfBodyGpu>& out, WildlifeAnatomyBuildStats* stats) {
    if (!spec.enabled) return;
    Frame f = makeFrame(context);
    if (!lodMaskContains(spec.lodMask, f.lod)) return;
    const std::size_t before = out.size();
    const glm::vec3 offset = headOffsetNorm(f);
    const std::uint8_t segments = std::clamp<std::uint8_t>(
        spec.segments, 1u, kWildlifeMaxAntennaSegments);
    const float forwardRad = degToRad(spec.forwardDeg);
    const float upwardRad = degToRad(spec.upwardDeg);
    const float outwardRad = degToRad(spec.outwardDeg);
    const float bendRad = degToRad(spec.bendDeg);
    const float segmentLengthM =
        (spec.length * f.L) / static_cast<float>(segments);
    for (int sideIndex = 0; sideIndex < 2; ++sideIndex) {
        const float side = sideIndex == 0 ? 1.0f : -1.0f;
        const std::uint32_t seedBase = mixSeed(
            f.seed, 0x0700u + static_cast<std::uint32_t>(sideIndex) * 13u);
        glm::vec3 baseNorm = spec.baseCenter;
        baseNorm.z *= side;
        glm::vec3 prev = f.articulated
            ? toLocalMeters(f, baseNorm)
            : toLocalMeters(f, baseNorm + offset);
        glm::vec3 dirBase(std::cos(upwardRad) * std::cos(forwardRad),
                          std::sin(upwardRad),
                          side * std::sin(outwardRad));
        if (glm::length(dirBase) < 1.0e-5f) dirBase = glm::vec3(0, 1, 0);
        dirBase = glm::normalize(dirBase);
        const WildlifeTransform antennaXf = f.articulated
            ? wildlifeTransformCompose(
                  f.pose->headTransform, f.pose->antennaLocalTransforms[sideIndex])
            : wildlifeTransformIdentity();
        if (f.articulated) prev = antennaXf.applyPoint(prev);
        const std::uint8_t emittedSegments = f.farLod ? 1u : segments;
        if (f.farLod) {
            glm::vec3 end = f.articulated
                ? toLocalMeters(f, baseNorm)
                : toLocalMeters(f, baseNorm + offset);
            for (std::uint8_t s = 0; s < segments; ++s) {
                const float angle = -bendRad * static_cast<float>(s);
                const glm::vec3 d = glm::angleAxis(
                    angle, glm::vec3(0, 0, 1)) * dirBase;
                end += d * segmentLengthM;
            }
            if (f.articulated) end = antennaXf.applyPoint(end);
            emitCapsule(f, prev, end, spec.baseRadius * f.L,
                        spec.tipRadius * f.L, seedBase,
                        static_cast<std::uint32_t>(spec.palette), out, stats);
            continue;
        }
        for (std::uint8_t s = 0; s < emittedSegments; ++s) {
            const float angle = -bendRad * static_cast<float>(s);
            const glm::vec3 d = glm::angleAxis(
                angle, glm::vec3(0, 0, 1)) * dirBase;
            glm::vec3 next = prev + d * segmentLengthM;
            if (f.articulated) {
                // Apply the head-attached secondary transform to the direction
                // so every segment stays rigidly attached to the head.
                next = prev + antennaXf.applyVector(d) * segmentLengthM;
            }
            const float t0 = static_cast<float>(s) /
                             static_cast<float>(segments);
            const float t1 = static_cast<float>(s + 1u) /
                             static_cast<float>(segments);
            const float r0 = spec.baseRadius * (1.0f - t0) +
                             spec.tipRadius * t0;
            const float r1 = spec.baseRadius * (1.0f - t1) +
                             spec.tipRadius * t1;
            emitCapsule(f, prev, next, r0 * f.L, r1 * f.L,
                        seedBase + s,
                        static_cast<std::uint32_t>(spec.palette), out, stats);
            prev = next;
        }
    }
    if (stats) bump(stats->antennae, out.size() - before);
}

void WildlifeAnatomyBuilder::buildTusks(
    const WildlifeTuskSpec& spec, const WildlifeAnatomyBuildContext& context,
    std::vector<DynamicSdfBodyGpu>& out, WildlifeAnatomyBuildStats* stats) {
    if (!spec.enabled) return;
    Frame f = makeFrame(context);
    if (!lodMaskContains(spec.lodMask, f.lod)) return;
    const std::size_t before = out.size();
    emitMirroredChainInternal(f, spec.chain, true, 1, spec.lodMask,
                              out, stats, 0x0800u);
    if (stats) bump(stats->tusks, out.size() - before);
}

void WildlifeAnatomyBuilder::buildAntlers(
    const WildlifeAntlerSpec& spec, const WildlifeAnatomyBuildContext& context,
    std::vector<DynamicSdfBodyGpu>& out, WildlifeAnatomyBuildStats* stats) {
    if (!spec.enabled) return;
    Frame f = makeFrame(context);
    if (!lodMaskContains(spec.lodMask, f.lod)) return;
    if (spec.beam.nodeCount < 2u) return;
    const std::size_t before = out.size();
    const glm::vec3 offset = headOffsetNorm(f);
    const std::uint32_t paletteSlot = static_cast<std::uint32_t>(spec.palette);
    std::uint8_t activeTines = 0u;
    if (f.nearLod) activeTines = spec.tineCount;
    else if (f.midLod) activeTines = std::min(spec.midTines, spec.tineCount);
    else activeTines = std::min(spec.farTines, spec.tineCount);
    for (int sideIndex = 0; sideIndex < 2; ++sideIndex) {
        const float side = sideIndex == 0 ? 1.0f : -1.0f;
        const std::uint32_t seedBase = mixSeed(
            f.seed, 0x0900u + static_cast<std::uint32_t>(sideIndex) * 19u);
        auto beamPoint = [&](std::uint8_t idx) {
            glm::vec3 p = spec.beam.nodes[idx].position;
            p.z *= side;
            if (f.articulated)
                return f.pose->headTransform.applyPoint(toLocalMeters(f, p));
            p += offset;
            return toLocalMeters(f, p);
        };
        // Beam.
        if (f.farLod) {
            emitCapsule(f, beamPoint(0),
                        beamPoint(static_cast<std::uint8_t>(
                            spec.beam.nodeCount - 1u)),
                        spec.beam.nodes[0].radius * f.L,
                        spec.beam.nodes[spec.beam.nodeCount - 1u].radius * f.L,
                        seedBase, paletteSlot, out, stats);
        } else {
            for (std::uint8_t idx = 0; idx + 1u < spec.beam.nodeCount; ++idx) {
                emitCapsule(f, beamPoint(idx),
                            beamPoint(static_cast<std::uint8_t>(idx + 1u)),
                            spec.beam.nodes[idx].radius * f.L,
                            spec.beam.nodes[idx + 1u].radius * f.L,
                            seedBase + idx, paletteSlot, out, stats);
            }
        }
        // Tines: attach along the beam polyline by arc length.
        float segLen[kWildlifeMaxChainNodes]{};
        float totalLen = 0.0f;
        for (std::uint8_t idx = 0; idx + 1u < spec.beam.nodeCount; ++idx) {
            segLen[idx] = glm::length(beamPoint(
                static_cast<std::uint8_t>(idx + 1u)) - beamPoint(idx));
            totalLen += segLen[idx];
        }
        for (std::uint8_t t = 0; t < activeTines; ++t) {
            const WildlifeAntlerTine& tine = spec.tines[t];
            const float target = std::clamp(tine.attachFraction, 0.0f, 1.0f) *
                                 totalLen;
            float accum = 0.0f;
            glm::vec3 attach = beamPoint(0);
            for (std::uint8_t idx = 0; idx + 1u < spec.beam.nodeCount; ++idx) {
                if (target <= accum + segLen[idx] || idx + 1u ==
                                                       spec.beam.nodeCount) {
                    const float local = segLen[idx] > 1.0e-6f
                        ? (target - accum) / segLen[idx] : 0.0f;
                    attach = glm::mix(
                        beamPoint(idx),
                        beamPoint(static_cast<std::uint8_t>(idx + 1u)),
                        std::clamp(local, 0.0f, 1.0f));
                    break;
                }
                accum += segLen[idx];
            }
            glm::vec3 tipNorm = tine.tip;
            tipNorm.z *= side;
            glm::vec3 tipM = f.articulated
                ? f.pose->headTransform.applyPoint(toLocalMeters(f, tipNorm))
                : toLocalMeters(f, tipNorm + offset);
            if (glm::length(tipM - attach) < 2.0f * kSdfEpsilon) continue;
            const float baseR = tine.baseRadius * f.L;
            const glm::vec3 midM = glm::mix(attach, tipM, 0.55f);
            if (f.farLod) {
                emitCapsule(f, attach, tipM, baseR,
                            std::max(kSdfEpsilon, baseR * 0.16f),
                            seedBase + 32u + t, paletteSlot, out, stats);
            } else if (f.midLod) {
                emitCapsule(f, attach, tipM, baseR,
                            std::max(kSdfEpsilon, baseR * 0.15f),
                            seedBase + 32u + t, paletteSlot, out, stats);
            } else {
                emitCapsule(f, attach, midM, baseR, baseR * 0.62f,
                            seedBase + 32u + t * 2u, paletteSlot, out, stats);
                emitCapsule(f, midM, tipM, baseR * 0.62f,
                            std::max(kSdfEpsilon, baseR * 0.12f),
                            seedBase + 33u + t * 2u, paletteSlot, out, stats);
            }
        }
    }
    if (stats) bump(stats->antlers, out.size() - before);
}

void WildlifeAnatomyBuilder::buildHorns(
    const WildlifeHornSpec& spec, const WildlifeAnatomyBuildContext& context,
    std::vector<DynamicSdfBodyGpu>& out, WildlifeAnatomyBuildStats* stats) {
    if (!spec.enabled) return;
    Frame f = makeFrame(context);
    if (!lodMaskContains(spec.lodMask, f.lod)) return;
    const std::size_t before = out.size();
    emitMirroredChainInternal(f, spec.chain, true, 1, spec.lodMask, out, stats,
                              0x0A00u);
    if (stats) bump(stats->horns, out.size() - before);
}

void WildlifeAnatomyBuilder::buildFoot(
    const WildlifeFootSpec& spec, const glm::vec3& localFootMeters,
    float sideSign, const WildlifeAnatomyBuildContext& context,
    std::vector<DynamicSdfBodyGpu>& out, WildlifeAnatomyBuildStats* stats,
    const WildlifeFootPose* footPose) {
    if (spec.kind == WildlifeFootKind::None) return;
    Frame f = makeFrame(context);
    if (!lodMaskContains(spec.lodMask, f.lod)) return;
    if (f.farLod) return;
    const std::size_t before = out.size();
    const std::uint32_t seedBase = mixSeed(
        f.seed, 0x0B00u + (sideSign < 0.0f ? 29u : 0u));
    const float yaw = degToRad(spec.yawDeg) * sideSign;
    const glm::vec3 forward = glm::angleAxis(yaw, glm::vec3(0, 1, 0)) *
                              glm::vec3(1, 0, 0);
    const glm::quat restFootBasis = basisQuatXUp(forward,
                                                 glm::vec3(0, 1, 0));
    const glm::quat footBasis = footPose && footPose->valid
        ? glm::normalize(footPose->rotation * restFootBasis)
        : restFootBasis;
    const glm::vec3 up = footBasis * glm::vec3(0, 1, 0);
    const glm::vec3 lateral = footBasis * glm::vec3(0, 0, 1);
    const float lengthM = spec.length * f.L;
    const float widthM = spec.width * f.L;
    const float heightM = spec.height * f.L;
    const float clawM = spec.clawLength * f.L;
    const float webM = spec.webSpan * f.L;
    const std::uint32_t footSlot = static_cast<std::uint32_t>(spec.palette);
    const std::uint32_t clawSlot =
        static_cast<std::uint32_t>(spec.clawPalette);
    const glm::vec3 origin = localFootMeters;
    const glm::vec3 padCenter = origin + forward * (lengthM * 0.30f) +
                                up * (heightM * 0.20f);
    const std::uint8_t toeCount = std::min<std::uint8_t>(
        spec.toeCount, kWildlifeMaxFootToes);
    auto emitToe = [&](std::uint8_t toeIndex, float toeLengthScale,
                       bool withClaw) {
        const float denom = toeCount > 1u
            ? static_cast<float>(toeCount - 1u) : 1.0f;
        const float u = toeCount > 1u
            ? static_cast<float>(toeIndex) / denom - 0.5f : 0.0f;
        const float spread = degToRad(55.0f) * u;
        const glm::vec3 dir = glm::angleAxis(spread, up) * forward;
        const glm::vec3 base = origin + forward * (lengthM * 0.22f) +
                               lateral * (u * widthM * 0.55f) +
                               up * (heightM * 0.18f);
        const glm::vec3 tip = base + dir * (lengthM * 0.62f * toeLengthScale) -
                              up * (heightM * 0.05f);
        const float r = std::max(kSdfEpsilon, widthM * 0.11f);
        emitCapsule(f, base, tip, r, r * 0.55f,
                    seedBase + 8u + toeIndex, footSlot, out, stats);
        if (withClaw && clawM > 1.0e-4f) {
            const glm::vec3 clawDir = glm::normalize(
                dir * 0.85f - up * 0.35f);
            emitCapsule(f, tip, tip + clawDir * clawM, r * 0.55f,
                        std::max(kSdfEpsilon, r * 0.12f),
                        seedBase + 24u + toeIndex, clawSlot, out, stats);
        }
    };
    switch (spec.kind) {
        case WildlifeFootKind::Hoof: {
            const glm::vec3 halfOffset = lateral * (widthM * 0.20f);
            const glm::vec3 radii(lengthM * 0.34f, heightM * 0.42f,
                                  widthM * 0.22f);
            const glm::vec3 center = origin + forward * (lengthM * 0.28f) +
                                     up * (heightM * 0.42f);
            if (f.nearLod) {
                emitEllipsoid(f, center + halfOffset, radii, footBasis,
                              seedBase, footSlot, out, stats);
                emitEllipsoid(f, center - halfOffset, radii, footBasis,
                              seedBase + 1u, footSlot, out, stats);
            } else {
                emitEllipsoid(f, center, glm::vec3(radii.x, radii.y,
                                                   radii.z * 1.8f),
                              footBasis, seedBase, footSlot, out, stats);
            }
            break;
        }
        case WildlifeFootKind::Webbed: {
            const float halfWeb = std::max(widthM * 0.5f, webM * 0.5f);
            const glm::vec3 webRadii(lengthM * 0.46f, heightM * 0.16f,
                                     halfWeb);
            emitEllipsoid(f, origin + forward * (lengthM * 0.38f) +
                              up * (heightM * 0.12f),
                          webRadii, footBasis, seedBase, footSlot, out, stats);
            if (f.nearLod) {
                for (std::uint8_t toeIndex = 0; toeIndex < toeCount;
                     ++toeIndex) {
                    const float denom = toeCount > 1u
                        ? static_cast<float>(toeCount - 1u) : 1.0f;
                    const float u = toeCount > 1u
                        ? static_cast<float>(toeIndex) / denom - 0.5f : 0.0f;
                    const glm::vec3 dot = origin +
                        forward * (lengthM * 0.44f) +
                        lateral * (u * halfWeb * 1.25f) +
                        up * (heightM * 0.20f);
                    emitEllipsoid(f, dot,
                                  glm::vec3(lengthM * 0.36f,
                                            heightM * 0.10f,
                                            widthM * 0.07f),
                                  footBasis, seedBase + 4u + toeIndex,
                                  clawSlot, out, stats);
                }
            }
            break;
        }
        case WildlifeFootKind::Talon: {
            emitEllipsoid(f, padCenter,
                          glm::vec3(lengthM * 0.34f, heightM * 0.35f,
                                    widthM * 0.36f),
                          footBasis, seedBase, footSlot, out, stats);
            const std::uint8_t toes = f.nearLod ? toeCount : 2u;
            for (std::uint8_t toeIndex = 0; toeIndex < toes; ++toeIndex)
                emitToe(toeIndex, f.nearLod ? 1.0f : 0.85f, true);
            break;
        }
        case WildlifeFootKind::Clawed: {
            emitEllipsoid(f, padCenter,
                          glm::vec3(lengthM * 0.32f, heightM * 0.28f,
                                    widthM * 0.32f),
                          footBasis, seedBase, footSlot, out, stats);
            const std::uint8_t toes = f.nearLod ? toeCount : 2u;
            for (std::uint8_t toeIndex = 0; toeIndex < toes; ++toeIndex)
                emitToe(toeIndex, 1.0f, f.nearLod);
            break;
        }
        case WildlifeFootKind::Paw:
        default: {
            emitEllipsoid(f, padCenter,
                          glm::vec3(lengthM * 0.34f, heightM * 0.34f,
                                    widthM * 0.38f),
                          footBasis, seedBase, footSlot, out, stats);
            if (f.nearLod) {
                for (std::uint8_t toeIndex = 0; toeIndex < toeCount;
                     ++toeIndex)
                    emitToe(toeIndex, 0.72f, false);
            }
            break;
        }
    }
    if (stats) bump(stats->feet, out.size() - before);
}

void WildlifeAnatomyBuilder::buildLimbPair(
    const WildlifeLimbPairSpec& spec,
    const WildlifeAnatomyBuildContext& context,
    std::vector<DynamicSdfBodyGpu>& out, WildlifeAnatomyBuildStats* stats,
    std::uint8_t limbPairIndex) {
    if (spec.nodeCount < 2u) return;
    Frame f = makeFrame(context);
    if (!lodMaskContains(spec.lodMask, f.lod)) return;
    const std::size_t before = out.size();
    std::size_t limbEmitted = 0u;
    const std::uint8_t nodeCount = std::min<std::uint8_t>(
        spec.nodeCount, kWildlifeMaxLimbNodes);
    for (int sideIndex = 0; sideIndex < 2; ++sideIndex) {
        const float side = sideIndex == 0 ? 1.0f : -1.0f;
        const std::uint32_t seedBase = mixSeed(
            f.seed, 0x0C00u + static_cast<std::uint32_t>(sideIndex) * 31u);
        glm::vec3 nodes[kWildlifeMaxLimbNodes];
        float radii[kWildlifeMaxLimbNodes];
        const std::uint8_t poseLimbIndex = static_cast<std::uint8_t>(
            limbPairIndex * 2u + static_cast<std::uint8_t>(sideIndex));
        for (std::uint8_t idx = 0; idx < nodeCount; ++idx) {
            glm::vec3 p = spec.nodes[idx].position;
            p.z *= side;
            if (f.articulated && f.pose &&
                poseLimbIndex < kWildlifeMaxLimbPairs * 2u &&
                f.pose->limbs[poseLimbIndex].valid) {
                nodes[idx] = f.pose->limbs[poseLimbIndex].nodes[idx];
            } else {
                // Resting lowers the upper limb while the terminal foot stays
                // on the ground; flying tucks optional bird legs backwards/up.
                p.y += bodyDropNorm(f) * (1.0f - idx /
                    static_cast<float>(nodeCount - 1u));
                const float t = static_cast<float>(idx) /
                                static_cast<float>(nodeCount - 1u);
                if (f.flying && spec.tuckWhenFlying) {
                    p.x -= 0.16f * t;
                    p.y += 0.10f * t;
                }
                if (idx > 0u && f.gaitAmplitude > 1.0e-4f) {
                    const float sidePhase = side < 0.0f ? kPi : 0.0f;
                    const float swing = std::sin(
                        f.phase + spec.gaitPhaseOffsetRad + sidePhase) *
                        f.gaitAmplitude * spec.gaitSwingFactor;
                    p.x += swing * t * 0.30f;
                }
                nodes[idx] = toLocalMeters(f, p);
            }
            radii[idx] = std::max(kSdfEpsilon,
                                  spec.nodes[idx].radius * f.L);
        }
        const std::uint32_t slot = static_cast<std::uint32_t>(spec.palette);
        if (f.farLod) {
            const std::size_t pre = out.size();
            emitCapsule(f, nodes[0], nodes[nodeCount - 1u],
                        radii[0] * 0.9f, radii[nodeCount - 1u],
                        seedBase, slot, out, stats);
            limbEmitted += out.size() - pre;
            continue;
        }
        for (std::uint8_t idx = 0; idx + 1u < nodeCount; ++idx) {
            const std::size_t pre = out.size();
            emitCapsule(f, nodes[idx], nodes[idx + 1u], radii[idx],
                        radii[idx + 1u], seedBase + idx, slot, out, stats);
            limbEmitted += out.size() - pre;
        }
        if (spec.jointSpheres && f.nearLod) {
            for (std::uint8_t idx = 1u; idx + 1u < nodeCount; ++idx) {
                const std::size_t pre = out.size();
                emitEllipsoid(f, nodes[idx],
                              glm::vec3(radii[idx] * 1.06f),
                              glm::quat(1.0f, 0.0f, 0.0f, 0.0f),
                              seedBase + 40u + idx, slot, out, stats);
                limbEmitted += out.size() - pre;
            }
        }
        if (spec.foot.kind != WildlifeFootKind::None &&
            lodMaskContains(spec.foot.lodMask, f.lod)) {
            const WildlifeFootPose* footPose = nullptr;
            if (f.articulated && f.pose &&
                poseLimbIndex < kWildlifeMaxLimbPairs * 2u &&
                f.pose->feet[poseLimbIndex].valid)
                footPose = &f.pose->feet[poseLimbIndex];
            buildFoot(spec.foot, nodes[nodeCount - 1u], side, context, out,
                      stats, footPose);
        }
    }
    if (stats) {
        bump(stats->limbSegments, limbEmitted);
        (void)before;
    }
}

void WildlifeAnatomyBuilder::buildWingPair(
    const WildlifeWingSpec& spec,
    const WildlifeAnatomyBuildContext& context,
    std::vector<DynamicSdfBodyGpu>& out, WildlifeAnatomyBuildStats* stats,
    std::uint8_t wingPairIndex) {
    if (!spec.enabled) return;
    Frame f = makeFrame(context);
    if (!lodMaskContains(spec.lodMask, f.lod)) return;
    const std::size_t before = out.size();
    const bool articulated = f.articulated && f.pose;
    const glm::vec3 offset = bodyOffsetNorm(f);
    const bool extended = f.flying;
    const float flap = extended
        ? std::sin(f.phase * 2.0f) * 0.55f : 0.0f;
    const float sinFlap = std::sin(flap);
    glm::vec3 rootN = (extended ? spec.root : spec.root) + offset;
    glm::vec3 midN = (extended ? spec.extendedMid : spec.foldedMid) + offset;
    glm::vec3 tipN = (extended ? spec.extendedTip : spec.foldedTip) + offset;
    // Flap raises/lowers the wing tip symmetrically on both sides.
    auto flapN = [&](glm::vec3 p, glm::vec3 source) {
        const float outward = std::max(0.0f, source.z);
        p.y += outward * sinFlap;
        return p;
    };
    rootN = flapN(rootN, spec.root);
    midN = flapN(midN, extended ? spec.extendedMid : spec.foldedMid);
    tipN = flapN(tipN, extended ? spec.extendedTip : spec.foldedTip);
    const float featherLength =
        (extended ? spec.extendedFeatherLength : spec.foldedFeatherLength) *
        f.L;
    const std::uint8_t featherCount = f.nearLod
        ? spec.featherCountNear
        : (f.midLod ? spec.featherCountMid : spec.featherCountFar);
    const int sides = 2;
    for (int sideIndex = 0; sideIndex < sides; ++sideIndex) {
        const float side = sideIndex == 0 ? 1.0f : -1.0f;
        const std::uint32_t seedBase = mixSeed(
            f.seed, 0x0D00u + static_cast<std::uint32_t>(sideIndex) * 37u);
        auto sideLocal = [&](const glm::vec3& norm) {
            glm::vec3 p = norm;
            p.z *= side;
            return toLocalMeters(f, p);
        };
        glm::vec3 rootM;
        glm::vec3 midM;
        glm::vec3 tipM;
        glm::quat wingRot(1.0f, 0.0f, 0.0f, 0.0f);
        float extension = extended ? 1.0f : 0.0f;
        bool extendedSide = extended;
        if (articulated) {
            const std::uint8_t wingIndex = static_cast<std::uint8_t>(
                wingPairIndex * 2u + static_cast<std::uint8_t>(sideIndex));
            if (wingIndex >= kWildlifeMaxWingPairs * 2u ||
                !f.pose->wings[wingIndex].valid)
                continue;
            const WildlifeWingPose& wp = f.pose->wings[wingIndex];
            rootM = wp.root;
            midM = wp.mid;
            tipM = wp.tip;
            wingRot = wp.rotation;
            extension = std::clamp(wp.extension, 0.0f, 1.0f);
            extendedSide = extension > 0.5f;
        } else {
            rootM = sideLocal(rootN);
            midM = sideLocal(midN);
            tipM = sideLocal(tipN);
        }
        const float featherLengthSide = articulated
            ? glm::mix(spec.foldedFeatherLength, spec.extendedFeatherLength,
                       extension) * f.L
            : featherLength;
        const std::uint32_t armSlot = static_cast<std::uint32_t>(spec.palette);
        const std::uint32_t featherSlot =
            static_cast<std::uint32_t>(spec.featherPalette);
        const std::uint32_t tipSlot =
            static_cast<std::uint32_t>(spec.tipPalette);
        if (spec.kind == WildlifeWingKind::InsectMembrane) {
            const glm::vec3 delta = tipM - rootM;
            const float span = glm::length(delta);
            if (span < 2.0f * kSdfEpsilon) continue;
            const glm::vec3 dir = delta / span;
            const glm::vec3 foldedNormal(0.10f, 0.75f, side * 0.65f);
            const glm::vec3 extendedNormal(0.0f, 1.0f, 0.0f);
            glm::vec3 normalHint = extendedSide ? extendedNormal
                                                : foldedNormal;
            if (articulated) {
                const glm::vec3 restNormal = glm::mix(
                    foldedNormal, extendedNormal, extension);
                normalHint = glm::normalize(wingRot * restNormal);
            }
            const glm::quat q = basisQuatXNormal(dir, normalHint);
            const glm::vec3 center = 0.5f * (rootM + tipM);
            const float widthM = spec.featherWidth * f.L;
            const float thicknessM = spec.featherThickness * f.L;
            emitEllipsoid(f, center,
                          glm::vec3(span * 0.5f, thicknessM * 0.5f,
                                    widthM * 0.5f),
                          q, seedBase, featherSlot, out, stats);
            if (stats) bump(stats->wingFeathers, 1u);
            continue;
        }
        // Bird feathered wing: leading edge arm chain + layered feathers.
        if (f.farLod) {
            emitCapsule(f, rootM, tipM, spec.rootRadius * f.L,
                        spec.tipRadius * f.L, seedBase, armSlot, out, stats);
        } else {
            emitCapsule(f, rootM, midM, spec.rootRadius * f.L,
                        spec.midRadius * f.L, seedBase, armSlot, out, stats);
            emitCapsule(f, midM, tipM, spec.midRadius * f.L,
                        spec.tipRadius * f.L, seedBase + 1u, armSlot, out,
                        stats);
        }
        const glm::vec3 foldedNormal(0.0f, 0.15f, side);
        const glm::vec3 extendedNormal(0.0f, 1.0f, 0.0f);
        glm::vec3 normalHint = extendedSide ? extendedNormal : foldedNormal;
        if (articulated) {
            normalHint = glm::normalize(wingRot * glm::mix(
                foldedNormal, extendedNormal, extension));
        }
        const float spreadRad = degToRad(spec.featherSpreadDeg);
        const float widthM = spec.featherWidth * f.L;
        const float thicknessM = spec.featherThickness * f.L;
        for (std::uint8_t j = 0; j < featherCount; ++j) {
            const float t = featherCount > 1u
                ? static_cast<float>(j) /
                      static_cast<float>(featherCount - 1u)
                : 0.5f;
            const float leadT = 0.12f + t * 0.88f;
            glm::vec3 attach;
            if (leadT <= 0.5f) {
                attach = glm::mix(rootM, midM, leadT / 0.5f);
            } else {
                attach = glm::mix(midM, tipM, (leadT - 0.5f) / 0.5f);
            }
            const float fanAngle = (t - 0.45f) * spreadRad;
            const glm::vec3 baseDir =
                glm::normalize(glm::vec3(-1.0f, -0.08f, side * 0.18f));
            glm::vec3 dir = glm::normalize(
                glm::angleAxis(fanAngle, glm::vec3(0, 1, 0)) * baseDir);
            if (articulated) dir = glm::normalize(wingRot * dir);
            const float lenFactor = 0.82f + 0.30f * t;
            const float len = featherLengthSide * lenFactor;
            const glm::vec3 center = attach + dir * (len * 0.5f);
            const glm::quat q = basisQuatXNormal(dir, normalHint);
            const std::uint32_t slot =
                (t > 0.55f && featherCount > 1u) ? tipSlot : featherSlot;
            emitEllipsoid(f, center,
                          glm::vec3(len * 0.5f, thicknessM * 0.5f,
                                    widthM * 0.42f),
                          q, seedBase + 10u + j, slot, out, stats);
            if (stats) bump(stats->wingFeathers, 1u);
        }
    }
    if (stats) bump(stats->wings, out.size() - before);
}

void WildlifeAnatomyBuilder::buildTail(
    const WildlifeTailSpec& spec, const WildlifeAnatomyBuildContext& context,
    std::vector<DynamicSdfBodyGpu>& out, WildlifeAnatomyBuildStats* stats) {
    if (!spec.enabled) return;
    Frame f = makeFrame(context);
    if (!lodMaskContains(spec.lodMask, f.lod)) return;
    const std::size_t before = out.size();
    const glm::vec3 offset = bodyOffsetNorm(f);
    const std::uint32_t seedBase = mixSeed(f.seed, 0x0E00u);
    const std::uint32_t chainSlot = static_cast<std::uint32_t>(
        spec.chain.palette);
    if (spec.chain.nodeCount >= 2u &&
        lodMaskContains(spec.chain.lodMask, f.lod)) {
        auto nodeLocal = [&](std::uint8_t idx) {
            if (f.articulated && f.pose && f.pose->tail.valid &&
                idx < f.pose->tail.nodeCount)
                return f.pose->tail.nodes[idx];
            glm::vec3 p = spec.chain.nodes[idx].position;
            p += offset;
            return toLocalMeters(f, p);
        };
        if (f.farLod) {
            emitCapsule(f, nodeLocal(0),
                        nodeLocal(static_cast<std::uint8_t>(
                            spec.chain.nodeCount - 1u)),
                        spec.chain.nodes[0].radius * f.L,
                        spec.chain.nodes[spec.chain.nodeCount - 1u].radius *
                            f.L,
                        seedBase, chainSlot, out, stats);
        } else {
            for (std::uint8_t idx = 0; idx + 1u < spec.chain.nodeCount;
                 ++idx) {
                emitCapsule(f, nodeLocal(idx),
                            nodeLocal(static_cast<std::uint8_t>(idx + 1u)),
                            spec.chain.nodes[idx].radius * f.L,
                            spec.chain.nodes[idx + 1u].radius * f.L,
                            seedBase + idx, chainSlot, out, stats);
            }
            if (spec.chain.jointSpheres && f.nearLod) {
                for (std::uint8_t idx = 1u;
                     idx + 1u < spec.chain.nodeCount; ++idx) {
                    const float r = spec.chain.nodes[idx].radius * f.L;
                    emitEllipsoid(f, nodeLocal(idx),
                                  glm::vec3(r * 1.05f),
                                  glm::quat(1.0f, 0.0f, 0.0f, 0.0f),
                                  seedBase + 32u + idx, chainSlot, out, stats);
                }
            }
        }
        if (!f.farLod && spec.bushyLobes > 0u) {
            float totalLen = 0.0f;
            for (std::uint8_t i = 0; i + 1u < spec.chain.nodeCount; ++i)
                totalLen += glm::length(nodeLocal(static_cast<std::uint8_t>(i + 1u)) -
                                        nodeLocal(i));
            const float axialBase = totalLen /
                (static_cast<float>(spec.bushyLobes) + 0.5f) * 0.80f;
            for (std::uint8_t j = 0; j < spec.bushyLobes; ++j) {
                const float t = static_cast<float>(j + 1u) /
                                static_cast<float>(spec.bushyLobes + 1u);
                const float fidx = t * static_cast<float>(
                    spec.chain.nodeCount - 1u);
                const std::uint8_t i0 = static_cast<std::uint8_t>(
                    std::floor(fidx));
                const std::uint8_t i1 = std::min<std::uint8_t>(
                    i0 + 1u,
                    static_cast<std::uint8_t>(spec.chain.nodeCount - 1u));
                const float local = fidx - static_cast<float>(i0);
                const glm::vec3 p0 = nodeLocal(i0);
                const glm::vec3 p1 = nodeLocal(i1);
                const glm::vec3 p = glm::mix(p0, p1, local);
                const float r = glm::mix(spec.chain.nodes[i0].radius,
                                         spec.chain.nodes[i1].radius,
                                         local) * f.L;
                glm::vec3 tangent = p1 - p0;
                if (glm::length(tangent) < 1.0e-5f)
                    tangent = glm::vec3(-1, 0, 0);
                const glm::quat lobeRot = basisQuatXUp(
                    tangent, glm::vec3(0.0f, 1.0f, 0.0f));
                const float axial = std::max(r * 1.8f, axialBase);
                const float cross = r * spec.bushyWidthScale * 1.05f;
                emitEllipsoid(f, p, glm::vec3(axial, cross, cross * 0.96f),
                              lobeRot, seedBase + 48u + j, chainSlot, out,
                              stats);
            }
        }
    }
    if (spec.hasTip) {
        glm::vec3 tipCenterM;
        glm::quat tipRot(1.0f, 0.0f, 0.0f, 0.0f);
        if (f.articulated && f.pose && f.pose->tail.valid &&
            f.pose->tail.hasTip) {
            tipCenterM = f.pose->tail.tipTransform.applyPoint(
                toLocalMeters(f, spec.tipCenter));
            tipRot = f.pose->tail.tipTransform.rotation;
        } else {
            tipCenterM = toLocalMeters(f, spec.tipCenter + offset);
        }
        emitEllipsoid(f, tipCenterM, toLocalMeters(f, spec.tipRadii),
                      tipRot, seedBase + 60u,
                      static_cast<std::uint32_t>(spec.tipPalette), out, stats);
    }
    const std::uint8_t featherCount = f.nearLod
        ? spec.featherCountNear
        : (f.midLod ? spec.featherCountMid : spec.featherCountFar);
    if (featherCount > 0u) {
        glm::vec3 rootM(0.0f);
        glm::vec3 axisM(-1.0f, 0.0f, 0.0f);
        if (f.articulated && f.pose && f.pose->tail.valid &&
            spec.chain.nodeCount >= 2u) {
            rootM = f.pose->tail.nodes[0];
            const std::uint8_t lastIdx = std::min<std::uint8_t>(
                static_cast<std::uint8_t>(spec.chain.nodeCount - 1u),
                static_cast<std::uint8_t>(f.pose->tail.nodeCount - 1u));
            axisM = f.pose->tail.nodes[lastIdx] - rootM;
        } else if (spec.chain.nodeCount >= 2u) {
            glm::vec3 rootN = spec.chain.nodes[0].position + offset;
            glm::vec3 endN = spec.chain.nodes[spec.chain.nodeCount - 1u]
                                 .position + offset;
            rootM = toLocalMeters(f, rootN);
            axisM = toLocalMeters(f, endN) - rootM;
        } else if (spec.hasTip) {
            glm::vec3 rootN = spec.tipCenter + offset;
            rootM = toLocalMeters(f, rootN) +
                    glm::vec3(0.10f * f.L, 0.0f, 0.0f);
            axisM = toLocalMeters(f, spec.tipCenter + offset) - rootM;
        }
        if (glm::length(axisM) < 1.0e-5f) axisM = glm::vec3(-1, 0, 0);
        axisM = glm::normalize(axisM);
        const float spreadRad = degToRad(spec.featherSpreadDeg);
        const float liftRad = degToRad(spec.featherLiftDeg);
        const float featherLen = spec.featherLength * f.L;
        const float widthM = spec.featherWidth * f.L;
        const float thicknessM = spec.featherThickness * f.L;
        for (std::uint8_t j = 0; j < featherCount; ++j) {
            const float u = featherCount > 1u
                ? static_cast<float>(j) /
                      static_cast<float>(featherCount - 1u) - 0.5f
                : 0.0f;
            const float yaw = u * spreadRad;
            glm::vec3 dir = glm::angleAxis(yaw, glm::vec3(0, 1, 0)) * axisM;
            dir.y += std::sin(liftRad) * (0.4f + std::abs(u));
            dir = glm::normalize(dir);
            const float len = featherLen * (1.0f - 0.18f * std::abs(u) * 2.0f);
            const float layer = ((j % 2u) == 0u ? 0.02f : -0.02f) * f.L;
            const glm::vec3 layerVec = f.articulated
                ? f.pose->rootTransform.rotation * glm::vec3(0.0f, layer, 0.0f)
                : glm::vec3(0.0f, layer, 0.0f);
            const glm::vec3 center = rootM + dir * (len * 0.5f) + layerVec;
            const glm::vec3 normalHint = f.articulated
                ? f.pose->rootTransform.rotation * glm::vec3(0, 1, 0)
                : glm::vec3(0, 1, 0);
            const glm::quat q = basisQuatXNormal(dir, normalHint);
            const std::uint32_t slot =
                (std::abs(u) > 0.28f && featherCount > 2u)
                    ? static_cast<std::uint32_t>(spec.featherTipPalette)
                    : static_cast<std::uint32_t>(spec.featherPalette);
            const std::size_t pre = out.size();
            emitEllipsoid(f, center,
                          glm::vec3(len * 0.5f, thicknessM * 0.5f,
                                    widthM * 0.5f),
                          q, seedBase + 80u + j, slot, out, stats);
            if (stats && out.size() > pre)
                bump(stats->tailFeathers, out.size() - pre);
        }
    }
    if (stats) bump(stats->tail, out.size() - before);
}

void WildlifeAnatomyBuilder::buildSpines(
    const WildlifeSpineSpec& spec, const WildlifeAnatomyBuildContext& context,
    std::vector<DynamicSdfBodyGpu>& out, WildlifeAnatomyBuildStats* stats) {
    if (!spec.enabled) return;
    Frame f = makeFrame(context);
    if (!lodMaskContains(spec.lodMask, f.lod)) return;
    const std::uint8_t count = f.nearLod
        ? spec.countNear
        : (f.midLod ? spec.countMid : spec.countFar);
    if (count == 0u) return;
    const std::size_t before = out.size();
    const glm::vec3 center = spec.regionCenter + bodyOffsetNorm(f);
    const glm::vec3 radii = spec.regionRadii;
    const float lengthM = spec.length * f.L;
    const float baseR = spec.baseRadius * f.L;
    const float tipR = spec.tipRadius * f.L;
    const std::uint32_t palette = static_cast<std::uint32_t>(spec.palette);
    std::uint32_t emitted = 0u;
    const std::uint32_t maxAttempts = static_cast<std::uint32_t>(count) * 3u;
    for (std::uint32_t i = 0; i < maxAttempts && emitted < count; ++i) {
        const float u = (static_cast<float>(i) + 0.5f) /
                        static_cast<float>(count);
        const float yf = 1.0f - u * 0.84f; // 1.0 top -> ~0.16 dorsal ring
        const float r = std::sqrt(std::max(0.0f, 1.0f - yf * yf));
        const float phi = static_cast<float>(i) * kGoldenAngle;
        const float xf = r * std::cos(phi);
        const float zf = r * std::sin(phi);
        glm::vec3 normPoint = center + glm::vec3(
            radii.x * xf, radii.y * yf, radii.z * zf);
        if (normPoint.x > spec.maxForward) continue;
        const glm::vec3 metricNormal = glm::normalize(glm::vec3(
            xf / std::max(1.0e-4f, radii.x * f.L),
            yf / std::max(1.0e-4f, radii.y * f.H),
            zf / std::max(1.0e-4f, radii.z * f.L)));
        glm::vec3 dir = glm::normalize(metricNormal +
                                       glm::vec3(-spec.sweepBack, 0.25f, 0.0f));
        glm::vec3 surfaceM = toLocalMeters(f, normPoint);
        if (f.articulated && f.pose) {
            // Spines are a rigid group child of the torso transform: the whole
            // dorsal quill array follows body bob/pitch/roll coherently without
            // animating hundreds of individual quills.
            surfaceM = f.pose->spineTransform.applyPoint(surfaceM);
            dir = glm::normalize(f.pose->spineTransform.applyVector(dir));
        }
        const float lenScale = 0.82f +
            0.36f * static_cast<float>((i * 37u) % 11u) / 10.0f;
        const glm::vec3 basePt = surfaceM - dir * (lengthM * 0.12f);
        const glm::vec3 tipPt = surfaceM + dir * (lengthM * lenScale);
        const std::size_t pre = out.size();
        emitCapsule(f, basePt, tipPt, baseR, tipR,
                    mixSeed(f.seed, 0x0F00u + i), palette, out, stats);
        if (out.size() > pre) ++emitted;
    }
    if (stats) bump(stats->spines, out.size() - before);
}

void WildlifeAnatomyBuilder::buildInsectBody(
    const WildlifeInsectBodySpec& spec,
    const WildlifeAnatomyBuildContext& context,
    std::vector<DynamicSdfBodyGpu>& out, WildlifeAnatomyBuildStats* stats) {
    if (!spec.enabled) return;
    Frame f = makeFrame(context);
    if (!lodMaskContains(spec.lodMask, f.lod)) return;
    const std::size_t before = out.size();
    const glm::vec3 offset = bodyOffsetNorm(f);
    const std::uint32_t seedBase = mixSeed(f.seed, 0x1000u);
    const glm::quat identity(1.0f, 0.0f, 0.0f, 0.0f);
    glm::vec3 headCenterM;
    glm::vec3 thoraxCenterM;
    glm::vec3 abdomenCenterM;
    glm::quat headRot = identity;
    glm::quat thoraxRot = identity;
    glm::quat abdomenRot = identity;
    if (f.articulated && f.pose) {
        const WildlifeTransform& hxf = f.pose->insectHeadTransform;
        const WildlifeTransform& txf = f.pose->insectThoraxTransform;
        const WildlifeTransform& axf = f.pose->insectAbdomenTransform;
        headCenterM = hxf.applyPoint(toLocalMeters(f, spec.headCenter));
        thoraxCenterM = txf.applyPoint(toLocalMeters(f, spec.thoraxCenter));
        abdomenCenterM = axf.applyPoint(toLocalMeters(f, spec.abdomenCenter));
        headRot = hxf.rotation;
        thoraxRot = txf.rotation;
        abdomenRot = axf.rotation;
    } else {
        headCenterM = toLocalMeters(f, spec.headCenter + offset);
        thoraxCenterM = toLocalMeters(f, spec.thoraxCenter + offset);
        abdomenCenterM = toLocalMeters(f, spec.abdomenCenter + offset);
    }
    emitEllipsoid(f, headCenterM,
                  toLocalMeters(f, spec.headRadii), headRot, seedBase,
                  static_cast<std::uint32_t>(spec.headPalette), out, stats);
    emitEllipsoid(f, thoraxCenterM,
                  toLocalMeters(f, spec.thoraxRadii), thoraxRot, seedBase + 1u,
                  static_cast<std::uint32_t>(spec.thoraxPalette), out, stats);
    emitEllipsoid(f, abdomenCenterM,
                  toLocalMeters(f, spec.abdomenRadii), abdomenRot, seedBase + 2u,
                  static_cast<std::uint32_t>(spec.abdomenPalette), out, stats);
    const std::uint8_t stripes = f.nearLod
        ? spec.stripeCountNear
        : (f.midLod ? spec.stripeCountMid : spec.stripeCountFar);
    for (std::uint8_t j = 0; j < stripes; ++j) {
        const float uf = stripes > 1u
            ? (static_cast<float>(j) /
               static_cast<float>(stripes - 1u)) * 2.0f - 1.0f
            : 0.35f;
        glm::vec3 stripeCenter = spec.abdomenCenter;
        stripeCenter.x += uf * spec.abdomenRadii.x * 0.68f;
        stripeCenter += offset;
        const glm::vec3 stripeRadii(
            spec.abdomenRadii.x * spec.stripeWidthScale,
            spec.abdomenRadii.y * spec.stripeRadiusScale,
            spec.abdomenRadii.z * spec.stripeRadiusScale);
        if (f.articulated && f.pose) {
            const WildlifeTransform& axf = f.pose->insectAbdomenTransform;
            const glm::vec3 restStripe = spec.abdomenCenter;
            glm::vec3 restStripeWithOffset = restStripe;
            restStripeWithOffset.x += uf * spec.abdomenRadii.x * 0.68f;
            emitEllipsoid(f, axf.applyPoint(toLocalMeters(f, restStripeWithOffset)),
                          toLocalMeters(f, stripeRadii), axf.rotation,
                          seedBase + 4u + j,
                          static_cast<std::uint32_t>(spec.stripePalette),
                          out, stats);
        } else {
            emitEllipsoid(f, toLocalMeters(f, stripeCenter),
                          toLocalMeters(f, stripeRadii), identity,
                          seedBase + 4u + j,
                          static_cast<std::uint32_t>(spec.stripePalette),
                          out, stats);
        }
    }
    if (stats) bump(stats->insect, out.size() - before);
}

void WildlifeAnatomyBuilder::build(const WildlifeSpeciesAnatomy& anatomy,
                                   const WildlifeAnatomyBuildContext& context,
                                   std::vector<DynamicSdfBodyGpu>& out,
                                   WildlifeAnatomyBuildStats* stats) {
    Frame f = makeFrame(context);
    if (stats) *stats = WildlifeAnatomyBuildStats{};

    emitEllipsoidPartsInternal(
        f, std::span<const WildlifeEllipsoidPart>(
               anatomy.torsoParts.data(), anatomy.torsoPartCount),
        bodyOffsetNorm(f), 0x0100u, out, stats,
        stats ? &stats->torso : nullptr, 0);

    buildInsectBody(anatomy.insect, context, out, stats);

    {
        const std::size_t pre = out.size();
        if (f.articulated && f.pose) {
            emitArticulatedNeck(f, anatomy.neck, *f.pose, out, stats, 0x0200u);
        } else {
            emitMirroredChainInternal(f, anatomy.neck, false, 2,
                                      kWildlifeLodAll, out, stats, 0x0200u);
        }
        if (stats) bump(stats->neck, out.size() - pre);
    }

    emitEllipsoidPartsInternal(
        f, std::span<const WildlifeEllipsoidPart>(
               anatomy.headParts.data(), anatomy.headPartCount),
        headOffsetNorm(f), 0x0110u, out, stats,
        stats ? &stats->head : nullptr, 1);

    buildMuzzle(anatomy.muzzle, context, out, stats);
    buildBeak(anatomy.beak, context, out, stats);
    buildJaw(anatomy.jaw, context, out, stats);
    buildEyes(anatomy.eyes, context, out, stats);
    buildEars(anatomy.ears, context, out, stats);
    buildAntennae(anatomy.antennae, context, out, stats);
    buildTusks(anatomy.tusks, context, out, stats);
    buildAntlers(anatomy.antlers, context, out, stats);
    buildHorns(anatomy.horns, context, out, stats);

    for (std::uint8_t i = 0; i < anatomy.limbPairCount &&
                            i < kWildlifeMaxLimbPairs; ++i)
        buildLimbPair(anatomy.limbs[i], context, out, stats, i);

    for (std::uint8_t i = 0; i < anatomy.wingPairCount &&
                            i < kWildlifeMaxWingPairs; ++i)
        buildWingPair(anatomy.wings[i], context, out, stats, i);

    buildTail(anatomy.tail, context, out, stats);
    buildSpines(anatomy.spines, context, out, stats);
}
