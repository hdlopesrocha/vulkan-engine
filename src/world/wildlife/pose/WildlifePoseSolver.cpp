#include "src/world/wildlife/pose/WildlifePoseSolver.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

#include <glm/gtc/quaternion.hpp>

#include "src/world/wildlife/anatomy/WildlifeAnatomyLimits.hpp"
#include "src/world/wildlife/ground/WildlifeGroundProvider.hpp"
#include "src/world/wildlife/ground/WildlifeGroundSample.hpp"
#include "src/world/wildlife/ground/WildlifeGroundStatus.hpp"
#include "src/world/wildlife/pose/WildlifePoseLimits.hpp"
#include "src/world/wildlife/pose/WildlifePoseSolveStats.hpp"
#include "src/world/wildlife/pose/WildlifeTransform.hpp"

namespace {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kTwoPi = 6.28318530717958647692f;
constexpr float kEps = 1.0e-5f;
// Traversability cut-off for terrain-backed foot contact (~56.6 degrees from
// vertical). Steeper walls/cliffs stay valid provider samples but are not
// claimed as foot contact.
constexpr float kMinTraversableNormalY = 0.55f;
constexpr float kSupportRestraintScale = 1.0f;

float finiteOr(float value, float fallback) {
    return std::isfinite(value) ? value : fallback;
}

float clampFinite(float value, float fallback, float lo, float hi) {
    return std::clamp(finiteOr(value, fallback), lo, hi);
}

float degToRad(float deg) { return deg * (kPi / 180.0f); }

glm::quat normalizeQuat(const glm::quat& q) {
    const float len = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z +
                                q.w * q.w);
    if (!std::isfinite(len) || len < 1.0e-6f)
        return glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    return q / len;
}

glm::quat pitchQuat(float rad) {
    return glm::angleAxis(rad, glm::vec3(0.0f, 0.0f, 1.0f));
}
glm::quat yawQuat(float rad) {
    return glm::angleAxis(rad, glm::vec3(0.0f, 1.0f, 0.0f));
}
glm::quat rollQuat(float rad) {
    return glm::angleAxis(rad, glm::vec3(1.0f, 0.0f, 0.0f));
}

glm::quat nlerpQuat(const glm::quat& a, const glm::quat& b, float t) {
    glm::quat bb = b;
    if (glm::dot(a, b) < 0.0f) bb = -b;
    const glm::quat r = a * (1.0f - t) + bb * t;
    return normalizeQuat(r);
}

glm::vec3 safeNormalize(const glm::vec3& v, const glm::vec3& fallback) {
    const float len = glm::length(v);
    if (!std::isfinite(len) || len < 1.0e-6f)
        return fallback;
    return v / len;
}

glm::quat rotateFromTo(const glm::vec3& fromIn, const glm::vec3& toIn) {
    const float fl = glm::length(fromIn);
    const float tl = glm::length(toIn);
    if (fl < 1.0e-7f || tl < 1.0e-7f)
        return glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    const glm::vec3 a = fromIn / fl;
    const glm::vec3 b = toIn / tl;
    const float d = std::clamp(glm::dot(a, b), -1.0f, 1.0f);
    if (d > 0.999999f) return glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    if (d < -0.99999f) {
        glm::vec3 axis = glm::cross(a, glm::vec3(0.0f, 1.0f, 0.0f));
        if (glm::length(axis) < 1.0e-4f)
            axis = glm::cross(a, glm::vec3(1.0f, 0.0f, 0.0f));
        if (glm::length(axis) < 1.0e-4f)
            axis = glm::vec3(0.0f, 0.0f, 1.0f);
        return glm::angleAxis(kPi, glm::normalize(axis));
    }
    const glm::vec3 axis = glm::normalize(glm::cross(a, b));
    return glm::angleAxis(std::acos(d), axis);
}

float wrapFraction(float v) {
    if (!std::isfinite(v)) return 0.0f;
    return v - std::floor(v);
}

float smoothstep01(float edge0, float edge1, float x) {
    if (!(edge1 > edge0)) return x >= edge1 ? 1.0f : 0.0f;
    const float t = std::clamp((x - edge0) / (edge1 - edge0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

WildlifeTransform transformFromJoint(const WildlifeJoint& j) {
    WildlifeTransform t;
    t.rotation = j.worldRotation;
    t.translation = j.worldTranslation;
    return t;
}

WildlifeGaitMode builtinMode(WildlifeGaitFamily family) {
    WildlifeGaitMode m;
    m.family = family;
    if (family == WildlifeGaitFamily::Flight) {
        m.cycleSeconds = 0.32f;
        m.speedStartNorm = 0.0f;
        m.speedEndNorm = 1.0f;
        m.wingFlapAmpDeg = 40.0f;
        m.wingFrequencyScale = 2.0f;
        m.wingLagDeg = 10.0f;
        m.bodyBobNorm = 0.02f;
        m.bodyBobFrequency = 1.0f;
        m.headStabilisation = 0.8f;
        m.legTuckDeg = 55.0f;
        m.tailAmpDeg = 8.0f;
    } else {
        m.family = family == WildlifeGaitFamily::Idle
            ? WildlifeGaitFamily::QuadrupedWalk : family;
        m.cycleSeconds = 1.0f;
        m.speedStartNorm = 0.0f;
        m.speedEndNorm = 1.0f;
        m.limbPhaseRad = {{0.0f, kPi * 0.5f, 0.0f, 0.0f}};
        m.stanceFraction = {{0.62f, 0.62f, 0.62f, 0.62f}};
        m.strideScale = {{1.0f, 1.0f, 1.0f, 1.0f}};
        m.liftScale = {{1.0f, 1.0f, 1.0f, 1.0f}};
        m.bodyBobNorm = 0.012f;
        m.bodyBobFrequency = 2.0f;
        m.headStabilisation = 0.65f;
        m.tailAmpDeg = 5.0f;
        m.tailLateralFraction = 0.35f;
    }
    return m;
}

struct JointLimit {
    glm::vec3 minDeg{-180.0f};
    glm::vec3 maxDeg{180.0f};
};

JointLimit scalarLimit(float degrees) {
    JointLimit l;
    l.minDeg = glm::vec3(-degrees);
    l.maxDeg = glm::vec3(degrees);
    return l;
}

std::uint8_t appendJoint(WildlifeArticulatedPose& pose,
                         WildlifeJointRole role, std::uint8_t limbPair,
                         WildlifeLimbPairId limbId, std::uint8_t segment,
                         int8_t side, std::uint8_t parent,
                         const WildlifeTransform& desiredWorld,
                         const glm::vec3& restPivot, const JointLimit& limits) {
    if (pose.jointCount >= kWildlifePoseMaxJoints) return 255u;
    WildlifeTransform world;
    world.rotation = normalizeQuat(desiredWorld.rotation);
    world.translation = desiredWorld.translation;
    WildlifeTransform local = world;
    if (parent != kWildlifePoseNoParent && parent < pose.jointCount) {
        const WildlifeTransform parentWorld =
            transformFromJoint(pose.joints[parent]);
        local = wildlifeTransformCompose(
            wildlifeTransformInverse(parentWorld), world);
    }
    WildlifeJoint j;
    j.role = role;
    j.limbPair = limbPair;
    j.limbId = limbId;
    j.segment = segment;
    j.side = side;
    j.parent = parent;
    j.active = true;
    j.restPivot = restPivot;
    j.localRotation = normalizeQuat(local.rotation);
    j.localTranslation = local.translation;
    j.worldRotation = world.rotation;
    j.worldTranslation = world.translation;
    j.limitMinDeg = limits.minDeg;
    j.limitMaxDeg = limits.maxDeg;
    const std::uint8_t idx = pose.jointCount++;
    pose.joints[idx] = j;
    return idx;
}

std::uint8_t appendNodeChainJoints(
    WildlifeArticulatedPose& pose, WildlifeJointRole role,
    std::uint8_t limbPair, WildlifeLimbPairId limbId, int8_t side,
    std::uint8_t parentJoint, const std::array<glm::vec3, kWildlifeMaxChainNodes>& rest,
    const std::array<glm::vec3, kWildlifeMaxChainNodes>& posed,
    std::uint8_t nodeCount, const JointLimit& limits) {
    if (parentJoint >= pose.jointCount) return 255u;
    WildlifeTransform current = transformFromJoint(pose.joints[parentJoint]);
    std::uint8_t prevJoint = parentJoint;
    for (std::uint8_t i = 0; i < nodeCount; ++i) {
        WildlifeTransform desired = current;
        if (i + 1u < nodeCount) {
            const glm::vec3 mappedVec =
                current.applyVector(rest[i + 1u] - rest[i]);
            const glm::vec3 targetVec = posed[i + 1u] - posed[i];
            const glm::quat qLocal = rotateFromTo(mappedVec, targetVec);
            const WildlifeTransform local =
                wildlifeTransformAroundPivot(rest[i], qLocal);
            desired = wildlifeTransformCompose(current, local);
        }
        const std::uint8_t idx = appendJoint(
            pose, role, limbPair, limbId, i, side, prevJoint, desired,
            rest[i], limits);
        if (idx == 255u) return prevJoint;
        current = desired;
        prevJoint = idx;
    }
    return prevJoint;
}

struct TwoBoneResult {
    glm::vec3 mid{0.0f};
    glm::vec3 end{0.0f};
    bool clamped = false;
};

TwoBoneResult solveTwoBone(const glm::vec3& root, const glm::vec3& target,
                           float l1, float l2, const glm::vec3& restDir,
                           const glm::vec3& restBend, float hipLimitRad,
                           float kneeMinRad, float kneeMaxRad) {
    TwoBoneResult out;
    l1 = std::max(l1, 1.0e-4f);
    l2 = std::max(l2, 1.0e-4f);
    glm::vec3 dVec = target - root;
    float dist = glm::length(dVec);
    glm::vec3 dir = dist > 1.0e-6f ? dVec / dist
                                   : (glm::length(restDir) > 1.0e-5f
                                          ? glm::normalize(restDir)
                                          : glm::vec3(0.0f, -1.0f, 0.0f));
    const float cosMin = std::cos(kneeMinRad);
    const float cosMax = std::cos(kneeMaxRad);
    const float dKneeMin = std::sqrt(std::max(
        0.0f, l1 * l1 + l2 * l2 - 2.0f * l1 * l2 * cosMin));
    const float dKneeMax = std::sqrt(std::max(
        0.0f, l1 * l1 + l2 * l2 - 2.0f * l1 * l2 * cosMax));
    const float dLow = std::max(std::fabs(l1 - l2) + 1.0e-4f, dKneeMin);
    const float dHigh = std::min(l1 + l2 - 1.0e-4f, dKneeMax);
    if (dLow <= dHigh) {
        if (dist < dLow) { dist = dLow; out.clamped = true; }
        if (dist > dHigh) { dist = dHigh; out.clamped = true; }
    } else {
        dist = std::clamp(dist, std::fabs(l1 - l2) + 1.0e-4f,
                          l1 + l2 - 1.0e-4f);
    }
    if (glm::length(restDir) > 1.0e-5f && hipLimitRad > 1.0e-4f) {
        const glm::vec3 rd = glm::normalize(restDir);
        const float dot = std::clamp(glm::dot(rd, dir), -1.0f, 1.0f);
        const float angle = std::acos(dot);
        if (angle > hipLimitRad) {
            glm::vec3 axis = glm::cross(rd, dir);
            if (glm::length(axis) > 1.0e-5f)
                dir = glm::normalize(glm::angleAxis(hipLimitRad,
                                                    glm::normalize(axis)) * rd);
            else
                dir = rd;
            out.clamped = true;
        }
    }
    const float a = (l1 * l1 - l2 * l2 + dist * dist) /
                    std::max(2.0f * dist, 1.0e-5f);
    const float aClamped = std::clamp(a, -l1, l1);
    const float h = std::sqrt(std::max(0.0f, l1 * l1 - aClamped * aClamped));
    glm::vec3 bend = restBend;
    if (glm::length(bend) < 1.0e-5f) bend = glm::vec3(0.0f, 0.0f, 1.0f);
    bend -= dir * glm::dot(bend, dir);
    if (glm::length(bend) < 1.0e-5f) {
        bend = glm::cross(dir, glm::vec3(0.0f, 1.0f, 0.0f));
        if (glm::length(bend) < 1.0e-5f)
            bend = glm::cross(dir, glm::vec3(1.0f, 0.0f, 0.0f));
    }
    bend = glm::normalize(bend);
    out.end = root + dir * dist;
    out.mid = root + dir * aClamped + bend * h;
    return out;
}


// Same animal root world frame as WildlifeRenderer's builder: forward heading
// on world XZ, up = snapshot ground normal (world Y while flying), origin at
// elevation + altitude. Terrain queries are expressed in this exact frame.
glm::quat basisQuatWorld(const glm::vec3& forwardIn, const glm::vec3& upIn) {
    glm::vec3 up = safeNormalize(upIn, glm::vec3(0.0f, 1.0f, 0.0f));
    glm::vec3 f = forwardIn - up * glm::dot(forwardIn, up);
    if (glm::length(f) < 1.0e-5f)
        f = glm::vec3(1.0f, 0.0f, 0.0f) - up * up.x;
    if (glm::length(f) < 1.0e-5f) f = glm::vec3(0.0f, 0.0f, 1.0f);
    f = glm::normalize(f);
    const glm::vec3 r = glm::normalize(glm::cross(f, up));
    const glm::mat3 m(f, up, r);
    return glm::normalize(glm::quat_cast(m));
}

struct FootGroundPlan {
    bool active = false;
    bool degenerate = false;
    bool stance = false;
    bool swing = false;
    bool idle = false;
    float beta = 0.62f;
    float stride = 0.0f;
    float lift = 0.0f;
    float swingProgress = 0.0f;
    float footPitchRad = 0.0f;
    glm::vec3 restFoot{0.0f};
    glm::vec3 desiredLocal{0.0f};
    glm::vec3 desiredWorld{0.0f};
    glm::vec3 supportLocal{0.0f};
    glm::vec3 localNormal{0.0f, 1.0f, 0.0f};
    bool terrainUsed = false;
    bool sampleValid = false;
    bool traversable = false;
    bool direct = false;
    WildlifeGroundStatus status = WildlifeGroundStatus::Unavailable;
};

struct GroundQueryCache {
    struct Entry {
        float x = 0.0f;
        float z = 0.0f;
        WildlifeGroundSample sample;
        bool used = false;
    };
    std::array<Entry, 16> entries{};
    const WildlifeGroundProvider* provider = nullptr;
    WildlifePoseSolveStats* stats = nullptr;

    WildlifeGroundSample query(float x, float z) {
        WildlifeGroundSample invalid;
        invalid.status = WildlifeGroundStatus::InvalidQuery;
        if (!provider) {
            invalid.status = WildlifeGroundStatus::Unavailable;
            return invalid;
        }
        if (!std::isfinite(x) || !std::isfinite(z)) {
            if (stats) {
                ++stats->groundQueries;
                ++stats->groundQueryFailures;
            }
            return invalid;
        }
        for (const Entry& e : entries) {
            if (e.used && e.x == x && e.z == z) {
                if (stats) ++stats->duplicateQueriesSaved;
                return e.sample;
            }
        }
        const WildlifeGroundSample sample = provider->sampleGround(x, z);
        if (stats) {
            ++stats->groundQueries;
            if (sample.valid()) ++stats->groundQuerySuccess;
            else ++stats->groundQueryFailures;
        }
        for (Entry& e : entries) {
            if (!e.used) {
                e.used = true;
                e.x = x;
                e.z = z;
                e.sample = sample;
                break;
            }
        }
        return sample;
    }
};

struct SupportEstimate {
    bool valid = false;
    bool partial = false;
    std::uint8_t contactCount = 0u;
    float elevationOffset = 0.0f;
    float pitchDeg = 0.0f;
    float rollDeg = 0.0f;
};

// Bounded deterministic multi-segment chain solver (FABRIK with fixed passes
// plus joint-limit/bend-plane projection). Used for 4/5-node vertebrate limbs
// and all insect legs, replacing Task 04's rigid distal extension. No heap
// allocation; fixed bounded iterations; exact segment lengths; finite fallback.
struct ChainSolveResult {
    std::array<glm::vec3, kWildlifeMaxLimbNodes> nodes{};
    bool reached = false;
    bool limited = false;
    bool limitViolated = false;
    std::uint32_t iterations = 0u;
};

ChainSolveResult solveMultiSegmentChain(
    const std::array<glm::vec3, kWildlifeMaxLimbNodes>& rest,
    const std::array<glm::vec3, kWildlifeMaxLimbNodes>& initialPosed,
    std::uint8_t count, const glm::vec3& rootPos, const glm::vec3& target,
    const glm::vec3& restDirWorld, const glm::vec3& restBendWorld,
    float hipLimitRad, float kneeMinRad, float kneeMaxRad, bool insect,
    WildlifePoseSolveStats* stats) {
    ChainSolveResult out;
    if (count < 2u || count > kWildlifeMaxLimbNodes) return out;
    std::array<float, kWildlifeMaxLimbNodes> lengths{};
    float total = 0.0f;
    for (std::uint8_t i = 0; i + 1u < count; ++i) {
        lengths[i] = std::max(1.0e-4f,
            glm::length(rest[i + 1u] - rest[i]));
        total += lengths[i];
    }
    for (std::uint8_t i = 0; i < count; ++i)
        out.nodes[i] = initialPosed[i];
    out.nodes[0] = rootPos;
    // Ensure the initial chain uses exact rest lengths.
    for (std::uint8_t i = 0; i + 1u < count; ++i) {
        glm::vec3 d = out.nodes[i + 1u] - out.nodes[i];
        if (glm::length(d) < 1.0e-5f)
            d = glm::vec3(0.0f, -1.0f, 0.0f);
        out.nodes[i + 1u] = out.nodes[i] + glm::normalize(d) * lengths[i];
    }
    const glm::vec3 restDir = safeNormalize(restDirWorld,
                                            glm::vec3(0.0f, -1.0f, 0.0f));
    glm::vec3 targetClamped = target;
    glm::vec3 toTarget = targetClamped - rootPos;
    float dist = glm::length(toTarget);
    glm::vec3 dir = dist > 1.0e-6f ? toTarget / dist : restDir;
    bool hipClamped = false;
    if (hipLimitRad > 1.0e-4f) {
        const float angle = std::acos(std::clamp(glm::dot(restDir, dir),
                                                 -1.0f, 1.0f));
        if (angle > hipLimitRad) {
            glm::vec3 axis = glm::cross(restDir, dir);
            if (glm::length(axis) > 1.0e-5f)
                dir = glm::normalize(glm::angleAxis(hipLimitRad,
                                                    glm::normalize(axis)) *
                                     restDir);
            else
                dir = restDir;
            hipClamped = true;
            out.limited = true;
        }
    }
    const float maxReach = total - 1.0e-4f;
    bool unreachable = false;
    if (dist > maxReach) {
        unreachable = true;
        dist = maxReach;
        out.limited = true;
    }
    if (hipClamped) {
        targetClamped = rootPos + dir * std::min(dist,
            glm::length(target - rootPos));
    } else {
        targetClamped = rootPos + dir * dist;
    }
    if (dist < 1.0e-4f) targetClamped = rootPos + dir * 1.0e-4f;
    if (unreachable) {
        // Fully extended straight chain toward the target direction preserves
        // every segment length without stretching; limit clamping below may
        // bend the knee slightly within its anatomical range.
        float acc = 0.0f;
        out.nodes[0] = rootPos;
        for (std::uint8_t i = 0; i + 1u < count; ++i) {
            acc += lengths[i];
            out.nodes[i + 1u] = rootPos + dir * acc;
        }
        targetClamped = out.nodes[count - 1u];
    }

    const float kneeMin = std::clamp(std::min(kneeMinRad, kneeMaxRad),
                                     0.0f, kPi);
    const float kneeMax = std::clamp(std::max(kneeMinRad, kneeMaxRad),
                                     kneeMin, kPi);
    // Insect legs use a relaxed splay/chain constraint instead of the
    // mammalian knee interior-angle model.
    const float interiorMin = insect ? std::min(kneeMin, degToRad(15.0f))
                                     : kneeMin;
    const float interiorMax = insect ? kPi
                                     : std::min(kneeMax, degToRad(178.0f));

    auto enforceLengthsForward = [&]() {
        out.nodes[0] = rootPos;
        for (std::uint8_t i = 0; i + 1u < count; ++i) {
            glm::vec3 d = out.nodes[i + 1u] - out.nodes[i];
            if (glm::length(d) < 1.0e-6f) d = dir;
            out.nodes[i + 1u] = out.nodes[i] +
                glm::normalize(d) * lengths[i];
        }
    };
    auto fabrikPass = [&](bool& changedAngle) {
        // Backward pass: end at (clamped) target.
        out.nodes[count - 1u] = targetClamped;
        for (int i = static_cast<int>(count) - 2; i >= 0; --i) {
            glm::vec3 d = out.nodes[i] - out.nodes[i + 1];
            if (glm::length(d) < 1.0e-6f) d = -dir;
            out.nodes[i] = out.nodes[i + 1] +
                glm::normalize(d) * lengths[static_cast<std::uint8_t>(i)];
        }
        // Forward pass: root fixed.
        out.nodes[0] = rootPos;
        for (std::uint8_t i = 0; i + 1u < count; ++i) {
            glm::vec3 d = out.nodes[i + 1u] - out.nodes[i];
            if (glm::length(d) < 1.0e-6f) d = dir;
            out.nodes[i + 1u] = out.nodes[i] +
                glm::normalize(d) * lengths[i];
        }
        (void)changedAngle;
    };
    const std::uint8_t innerPasses = 8u;
    const std::uint8_t outerPasses = 8u;
    for (std::uint8_t outer = 0; outer < outerPasses; ++outer) {
        for (std::uint8_t k = 0; k < innerPasses; ++k) {
            bool dummy = false;
            fabrikPass(dummy);
            ++out.iterations;
            if (unreachable) break;
        }
        const bool hadLimited = out.limited;
        if (!insect && !unreachable) {
            // Hip limit projection.
            if (hipLimitRad > 1.0e-4f) {
                glm::vec3 v1 = out.nodes[1] - out.nodes[0];
                const float l1 = glm::length(v1);
                if (l1 > 1.0e-6f) {
                    v1 /= l1;
                    const float angle = std::acos(std::clamp(
                        glm::dot(restDir, v1), -1.0f, 1.0f));
                    if (angle > hipLimitRad + 1.0e-4f) {
                        glm::vec3 axis = glm::cross(v1, restDir);
                        if (glm::length(axis) > 1.0e-5f) {
                            const glm::quat q = glm::angleAxis(
                                angle - hipLimitRad,
                                glm::normalize(axis));
                            for (std::uint8_t i = 1; i < count; ++i)
                                out.nodes[i] = rootPos +
                                    q * (out.nodes[i] - rootPos);
                            out.limited = true;
                        }
                    }
                }
            }
            // Interior joint angle limits. Rotate downstream subtree around
            // the joint to the nearest allowed interior angle.
            for (std::uint8_t i = 1; i + 1u < count; ++i) {
                glm::vec3 v1 = out.nodes[i - 1u] - out.nodes[i];
                glm::vec3 v2 = out.nodes[i + 1u] - out.nodes[i];
                const float l1 = glm::length(v1);
                const float l2 = glm::length(v2);
                if (l1 < 1.0e-6f || l2 < 1.0e-6f) continue;
                v1 /= l1;
                v2 /= l2;
                const float angle = std::acos(
                    std::clamp(glm::dot(v1, v2), -1.0f, 1.0f));
                float targetAngle = angle;
                if (angle < interiorMin) targetAngle = interiorMin;
                if (angle > interiorMax) targetAngle = interiorMax;
                if (std::fabs(targetAngle - angle) > 1.0e-4f) {
                    glm::vec3 axis = glm::cross(v1, v2);
                    if (glm::length(axis) < 1.0e-5f) {
                        glm::vec3 pref = restBendWorld;
                        pref -= v1 * glm::dot(pref, v1);
                        if (glm::length(pref) < 1.0e-5f) {
                            axis = glm::cross(v1, glm::vec3(1.0f, 0.0f, 0.0f));
                            if (glm::length(axis) < 1.0e-5f)
                                axis = glm::cross(v1, glm::vec3(0.0f, 0.0f, 1.0f));
                        } else {
                            axis = glm::cross(v1, pref);
                        }
                    }
                    if (glm::length(axis) > 1.0e-5f) {
                        const glm::quat q = glm::angleAxis(
                            targetAngle - angle, glm::normalize(axis));
                        for (std::uint8_t j = i + 1u; j < count; ++j)
                            out.nodes[j] = out.nodes[i] +
                                q * (out.nodes[j] - out.nodes[i]);
                        out.limited = true;
                    }
                }
            }
            if (count >= 4u) {
                // Preserve anatomical bend direction: if the main knee offset
                // relative to the root->end chord lies opposite the parent-
                // transformed rest bend, mirror the interior chain across the
                // rest bend plane (isometry: lengths and endpoints preserved).
                glm::vec3 chord = out.nodes[count - 1u] - out.nodes[0];
                const float chordLen = glm::length(chord);
                if (chordLen > 1.0e-5f) {
                    const glm::vec3 chordDir = chord / chordLen;
                    glm::vec3 bendDir = restBendWorld -
                        chordDir * glm::dot(restBendWorld, chordDir);
                    if (glm::length(bendDir) > 1.0e-5f) {
                        bendDir = glm::normalize(bendDir);
                        const glm::vec3 kneeOffset = out.nodes[1] - out.nodes[0];
                        if (glm::dot(kneeOffset, bendDir) < -1.0e-5f) {
                            for (std::uint8_t i = 1; i + 1u < count; ++i) {
                                const glm::vec3 rel = out.nodes[i] - out.nodes[0];
                                out.nodes[i] = out.nodes[i] -
                                    2.0f * glm::dot(rel, bendDir) * bendDir;
                            }
                        }
                    }
                }
            }
        }
        if (!insect && !unreachable) enforceLengthsForward();
        const float innerErr = glm::length(out.nodes[count - 1u] - targetClamped);
        const bool clamped = out.limited != hadLimited;
        if (!unreachable && !clamped &&
            innerErr <= 1.0e-4f * std::max(total, 0.05f))
            break;
    }
    // Final length preservation and reach evaluation.
    enforceLengthsForward();
    const glm::vec3 end = out.nodes[count - 1u];
    const float endError = glm::length(end - target);
    // Small reach saturation (for example gait body bob pushing a stance
    // target a few millimetres past full extension) is still a valid planted
    // contact at the reach-clamped endpoint; materially unreachable targets
    // remain explicit (reached=false, no stretching).
    const float reachTol = 0.02f * std::max(total, 0.05f);
    out.reached = !hipClamped && endError <= reachTol;
    // Check for unresolved hip/knee violations for diagnostics.
    if (!insect) {
        const glm::vec3 v1 = glm::normalize(out.nodes[1] - out.nodes[0]);
        if (hipLimitRad > 1.0e-4f &&
            std::acos(std::clamp(glm::dot(restDir, v1), -1.0f, 1.0f)) >
                hipLimitRad + degToRad(2.0f))
            out.limitViolated = true;
        for (std::uint8_t i = 1; i + 1u < count; ++i) {
            const glm::vec3 a = out.nodes[i - 1u] - out.nodes[i];
            const glm::vec3 b = out.nodes[i + 1u] - out.nodes[i];
            if (glm::length(a) < 1.0e-6f || glm::length(b) < 1.0e-6f) continue;
            const float angle = std::acos(std::clamp(glm::dot(
                glm::normalize(a), glm::normalize(b)), -1.0f, 1.0f));
            if (angle < interiorMin - degToRad(2.0f) ||
                angle > interiorMax + degToRad(2.0f))
                out.limitViolated = true;
        }
    }
    if (stats) {
        stats->solverIterations += out.iterations;
        if (out.limited) ++stats->jointLimitClamps;
        if (out.limitViolated) ++stats->jointLimitViolations;
    }
    return out;
}

struct LimbRest {
    std::array<glm::vec3, kWildlifeMaxLimbNodes> nodes{};
    std::uint8_t count = 0u;
};

LimbRest limbRestMeters(const WildlifeLimbPairSpec& limb, float L, float H,
                        float sideSign) {
    LimbRest r;
    r.count = std::min<std::uint8_t>(limb.nodeCount, kWildlifeMaxLimbNodes);
    for (std::uint8_t i = 0; i < r.count; ++i) {
        const glm::vec3& n = limb.nodes[i].position;
        r.nodes[i] = glm::vec3(n.x * L, n.y * H, n.z * L * sideSign);
    }
    return r;
}

float chainLengthMeters(const LimbRest& r) {
    float total = 0.0f;
    for (std::uint8_t i = 0; i + 1u < r.count; ++i)
        total += glm::length(r.nodes[i + 1u] - r.nodes[i]);
    return total;
}

struct TorsoFrame {
    WildlifeTransform transform{};
    int index = 0;
};

TorsoFrame nearestTorso(const WildlifeArticulatedPose& pose,
                        const std::array<glm::vec3, kWildlifeMaxTorsoParts>& restCenters,
                        std::uint8_t count, const glm::vec3& point) {
    TorsoFrame out;
    out.index = 0;
    out.transform = pose.rootTransform;
    if (count == 0u) return out;
    float best = 1.0e9f;
    for (std::uint8_t i = 0; i < count; ++i) {
        const float d = std::fabs(restCenters[i].x - point.x);
        if (d < best) {
            best = d;
            out.index = i;
            out.transform = pose.torsoTransforms[i];
        }
    }
    return out;
}

WildlifeGaitMode modeFor(const WildlifeSpeciesAnatomy& anatomy,
                         std::uint8_t modeIndex,
                         WildlifeGaitFamily family, bool idleBase) {
    if (!idleBase && modeIndex < anatomy.gait.modeCount &&
        modeIndex < kWildlifeMaxGaitModes) {
        return anatomy.gait.modes[modeIndex];
    }
    if (idleBase) {
        WildlifeGaitMode zero;
        zero.family = family;
        zero.bodyBobNorm = 0.0f;
        zero.bodyBobFrequency = 1.0f;
        zero.bodyPitchAmpDeg = 0.0f;
        zero.bodyPitchBaseDeg = 0.0f;
        zero.bodyRollAmpDeg = 0.0f;
        zero.bodySwayLateralNorm = 0.0f;
        zero.bodyCrouchNorm = 0.0f;
        zero.bodyCrouchPulseNorm = 0.0f;
        zero.shoulderDipDeg = 0.0f;
        zero.undulationAmpNorm = 0.0f;
        zero.undulationYawDeg = 0.0f;
        zero.neckPitchAmpDeg = 0.0f;
        zero.neckPitchBaseDeg = 0.0f;
        zero.headPitchAmpDeg = 0.0f;
        zero.headYawAmpDeg = 0.0f;
        zero.tailAmpDeg = 0.0f;
        zero.earSecondaryDeg = 0.0f;
        zero.antennaSecondaryDeg = 0.0f;
        zero.abdomenSecondaryDeg = 0.0f;
        zero.wingFlapAmpDeg = 0.0f;
        return zero;
    }
    return builtinMode(family);
}

WildlifeArticulatedPose solveSingleMode(
    const WildlifePoseInput& input, const WildlifeGaitSelection& selection,
    const WildlifeSpeciesAnatomy& anatomy, WildlifeGaitFamily family,
    std::uint8_t modeIndex, bool idleBase, int lod,
    const WildlifeGroundProvider* groundProvider,
    WildlifePoseSolveStats* stats, GroundQueryCache* sharedCache) {
    WildlifeArticulatedPose pose;
    pose.active = true;
    pose.lod = static_cast<std::uint8_t>(std::clamp(lod, 0, 2));
    const float L = std::max(input.bodyLengthMeters, 1.0e-4f);
    const float H = std::max(input.bodyHeightMeters, 1.0e-4f);
    const float phase = finiteOr(selection.phaseRad, 0.0f);
    const float secondaryScale = lod == 0 ? 1.0f : (lod == 1 ? 0.65f : 0.35f);
    const float gaitScale = lod == 2 ? 0.85f : 1.0f;
    const WildlifeGaitProfile& profile = anatomy.gait;
    const WildlifeGaitMode mode =
        modeFor(anatomy, modeIndex, family, idleBase);
    const bool isFlight = !idleBase && family == WildlifeGaitFamily::Flight;

    const float grazeW = input.grazing ? 1.0f : 0.0f;
    const float alertW = input.alert ? (input.escaping ? 0.5f : 1.0f) : 0.0f;
    pose.postureGrazing = grazeW;
    pose.postureAlert = alertW;

    auto pointM = [&](const glm::vec3& norm) {
        return glm::vec3(norm.x * L, norm.y * H, norm.z * L);
    };

    // ----- Terrain ground sampling pre-pass (single query per foot/animal) --
    const bool builderFlying = input.canFly && input.hasWings &&
        (input.altitudeMeters > 0.35f || input.escaping);
    const bool contactAltitudeOk =
        input.altitudeMeters <= 0.02f * std::max(H, 1.0e-4f);
    const bool terrainMode = groundProvider != nullptr && pose.lod < 2 &&
        !isFlight && !builderFlying && contactAltitudeOk;
    WildlifeTransform rootWorld;
    rootWorld.rotation = basisQuatWorld(
        glm::vec3(input.heading.x, 0.0f, input.heading.y),
        builderFlying ? glm::vec3(0.0f, 1.0f, 0.0f) : input.groundNormal);
    rootWorld.translation = glm::vec3(
        input.position.x,
        input.elevationMeters + std::max(0.0f, input.altitudeMeters),
        input.position.y);
    const WildlifeTransform rootWorldInv = wildlifeTransformInverse(rootWorld);
    auto toWorld = [&](const glm::vec3& p) { return rootWorld.applyPoint(p); };
    auto toLocal = [&](const glm::vec3& p) { return rootWorldInv.applyPoint(p); };
    auto toLocalDir = [&](const glm::vec3& v) {
        return rootWorldInv.applyVector(v);
    };
    GroundQueryCache localQueryCache;
    localQueryCache.provider = groundProvider;
    localQueryCache.stats = stats;
    GroundQueryCache& queryCache =
        sharedCache != nullptr ? *sharedCache : localQueryCache;
    bool midQueried = false;
    WildlifeGroundSample midSample;
    std::array<FootGroundPlan, kWildlifeMaxLimbPairs * 2> plans{};
    std::array<glm::vec3, kWildlifeMaxTorsoParts * 2> supportPositions{};
    std::array<glm::vec3, kWildlifeMaxTorsoParts * 2> supportNormals{};
    std::uint8_t supportContactCount = 0u;
    std::uint32_t groundFootCount = 0u;

    for (std::uint8_t p = 0; p < anatomy.limbPairCount &&
                            p < kWildlifeMaxLimbPairs; ++p) {
        const WildlifeLimbPairSpec& spec = anatomy.limbs[p];
        if (spec.nodeCount < 2u) continue;
        for (int s = 0; s < 2; ++s) {
            const float sideSign = s == 0 ? 1.0f : -1.0f;
            const LimbRest rest = limbRestMeters(spec, L, H, sideSign);
            if (rest.count < 2u) continue;
            const std::uint8_t idx = static_cast<std::uint8_t>(p * 2u + s);
            FootGroundPlan& plan = plans[idx];
            plan.active = true;
            plan.restFoot = rest.nodes[rest.count - 1u];
            plan.desiredLocal = plan.restFoot;
            plan.desiredWorld = toWorld(plan.desiredLocal);
            plan.supportLocal = plan.desiredLocal;
            plan.localNormal = glm::vec3(0.0f, 1.0f, 0.0f);
            plan.status = WildlifeGroundStatus::Unavailable;
            for (std::uint8_t n = 0; n + 1u < rest.count; ++n) {
                if (glm::length(rest.nodes[n + 1u] - rest.nodes[n]) < 1.0e-4f)
                    plan.degenerate = true;
            }
            if (isFlight) {
                plan.idle = false;
                plan.stance = false;
                plan.swing = false;
                continue;
            }
            ++groundFootCount;
            const float limbPhase =
                phase + mode.limbPhaseRad[p] + (s == 1 ? mode.sidePhaseRad : 0.0f);
            const float u = wrapFraction(limbPhase / kTwoPi);
            const float beta = clampFinite(mode.stanceFraction[p], 0.62f,
                                           0.22f, 0.88f);
            const float totalLen = chainLengthMeters(rest);
            float stride = input.speedMps * mode.cycleSeconds * beta;
            stride = std::clamp(stride, 0.0f, 0.25f * totalLen);
            plan.beta = beta;
            plan.stride = stride;
            float lift = 0.0f;
            float swingProgress = 0.0f;
            float footPitchRad = 0.0f;
            bool stance = true;
            if (idleBase) {
                plan.idle = true;
                stance = true;
                plan.desiredLocal = plan.restFoot;
                plan.lift = 0.0f;
                plan.swingProgress = 0.0f;
                plan.footPitchRad = 0.0f;
            } else {
                stance = u < beta;
                if (stance) {
                    const float sFrac = u / std::max(beta, 1.0e-4f);
                    glm::vec3 target = rest.nodes[rest.count - 1u];
                    target.x += stride * (0.5f - sFrac);
                    target.y = rest.nodes[rest.count - 1u].y;
                    plan.desiredLocal = target;
                    plan.lift = 0.0f;
                } else {
                    swingProgress = (u - beta) /
                        std::max(1.0f - beta, 1.0e-4f);
                    const float ss = smoothstep01(0.0f, 1.0f, swingProgress);
                    lift = mode.footLiftNorm * H * mode.liftScale[p] *
                           (0.8f + 0.2f * mode.strideScale[p]) *
                           std::sin(kPi * swingProgress) *
                           std::sin(kPi * swingProgress) * gaitScale;
                    const float swingPitch = degToRad(clampFinite(
                        mode.footSwingPitchDeg, 10.0f, 0.0f, 60.0f)) *
                        std::sin(kTwoPi * swingProgress);
                    footPitchRad = std::clamp(swingPitch,
                        -degToRad(profile.ankleLimitDeg),
                        degToRad(profile.ankleLimitDeg));
                    glm::vec3 target = rest.nodes[rest.count - 1u];
                    target.x += stride * (-0.5f + ss);
                    target.y = rest.nodes[rest.count - 1u].y + lift;
                    plan.desiredLocal = target;
                    plan.lift = lift;
                }
            }
            plan.stance = stance;
            plan.swing = !stance;
            plan.swingProgress = swingProgress;
            plan.footPitchRad = footPitchRad;
            plan.desiredWorld = toWorld(plan.desiredLocal);
            if (!terrainMode || plan.degenerate) continue;

            const float restFootOffsetY = rest.nodes[rest.count - 1u].y;
            if (pose.lod == 0) {
                const WildlifeGroundSample sample =
                    queryCache.query(plan.desiredWorld.x, plan.desiredWorld.z);
                plan.status = sample.status;
                plan.direct = true;
                plan.sampleValid = sample.valid();
                if (sample.valid()) {
                    plan.traversable = sample.normal.y >= kMinTraversableNormalY;
                    plan.terrainUsed = true;
                    if (plan.traversable) {
                        glm::vec3 localP = toLocal(sample.position);
                        localP.y += restFootOffsetY;
                        plan.supportLocal = localP;
                        glm::vec3 n = toLocalDir(sample.normal);
                        const float nl = glm::length(n);
                        plan.localNormal = nl > 1.0e-5f
                            ? n / nl : glm::vec3(0.0f, 1.0f, 0.0f);
                    } else {
                        if (stats) ++stats->invalidTargets;
                    }
                } else {
                    if (stats) ++stats->invalidTargets;
                }
            } else {
                // Mid LOD: one real terrain tangent-plane sample per animal
                // (measured reduced query policy), applied to every foot.
                if (!midQueried) {
                    midQueried = true;
                    const glm::vec3 bodyXZ = rootWorld.translation;
                    midSample = queryCache.query(bodyXZ.x, bodyXZ.z);
                }
                plan.status = midSample.status;
                plan.direct = false;
                plan.sampleValid = midSample.valid();
                if (midSample.valid()) {
                    plan.traversable = midSample.normal.y >=
                        kMinTraversableNormalY;
                    plan.terrainUsed = true;
                    if (plan.traversable) {
                        const float sx = midSample.position.x;
                        const float sy = midSample.position.y;
                        const float sz = midSample.position.z;
                        const float nx = midSample.normal.x;
                        const float ny = midSample.normal.y;
                        const float nz = midSample.normal.z;
                        const float px = plan.desiredWorld.x;
                        const float pz = plan.desiredWorld.z;
                        const float py = sy -
                            (nx * (px - sx) + nz * (pz - sz)) /
                            std::max(ny, 1.0e-3f);
                        glm::vec3 localP = toLocal(glm::vec3(px, py, pz));
                        localP.y += restFootOffsetY;
                        plan.supportLocal = localP;
                        glm::vec3 n = toLocalDir(midSample.normal);
                        const float nl = glm::length(n);
                        plan.localNormal = nl > 1.0e-5f
                            ? n / nl : glm::vec3(0.0f, 1.0f, 0.0f);
                    } else {
                        if (stats) ++stats->invalidTargets;
                    }
                } else {
                    if (stats) ++stats->invalidTargets;
                }
            }
            if (plan.stance && plan.terrainUsed && plan.sampleValid &&
                plan.traversable && supportContactCount < supportPositions.size()) {
                const std::uint8_t k = supportContactCount++;
                supportPositions[k] = plan.supportLocal -
                    glm::vec3(0.0f, restFootOffsetY, 0.0f);
                supportNormals[k] = plan.localNormal;
            }
        }
    }

    SupportEstimate support;
    if (supportContactCount > 0u) {
        support.valid = true;
        support.contactCount = supportContactCount;
        const std::uint32_t fullNeed =
            std::min<std::uint32_t>(3u, std::max<std::uint32_t>(1u, groundFootCount));
        support.partial = supportContactCount < fullNeed;
        float meanOffset = 0.0f;
        glm::vec3 normalSum(0.0f);
        for (std::uint8_t i = 0; i < supportContactCount; ++i) {
            // supportPositions store terrain elevation relative to the root
            // base ground plane. On a flat plane this is zero.
            meanOffset += supportPositions[i].y;
            normalSum += supportNormals[i];
        }
        meanOffset /= static_cast<float>(supportContactCount);
        glm::vec3 supportNormal = normalSum;
        if (glm::length(supportNormal) < 1.0e-4f)
            supportNormal = glm::vec3(0.0f, 1.0f, 0.0f);
        supportNormal = glm::normalize(supportNormal);
        if (supportNormal.y < 0.05f)
            supportNormal = glm::vec3(0.0f, 1.0f, 0.0f);
        const float confidence = std::clamp(
            static_cast<float>(supportContactCount) / 3.0f, 0.0f, 1.0f);
        const float restraint = anatomy.insect.enabled
            ? 0.15f : (profile.bodyPitchLimitDeg <= 12.0f ? 0.22f : 0.35f);
        const float rawPitch = std::atan2(-supportNormal.x, supportNormal.y);
        const float rawRoll = std::atan2(supportNormal.z, supportNormal.y);
        const float pitchCap = std::min(degToRad(profile.bodyPitchLimitDeg) * 0.5f,
                                        degToRad(8.0f));
        const float rollCap = std::min(degToRad(profile.bodyRollLimitDeg) * 0.5f,
                                       degToRad(8.0f));
        support.pitchDeg = std::clamp(rawPitch * restraint * confidence *
                                          kSupportRestraintScale,
                                      -pitchCap, pitchCap) * (180.0f / kPi);
        support.rollDeg = std::clamp(rawRoll * restraint * confidence *
                                         kSupportRestraintScale,
                                     -rollCap, rollCap) * (180.0f / kPi);
        support.elevationOffset = std::clamp(
            meanOffset * restraint * confidence,
            -0.10f * H, 0.10f * H);
        if (!std::isfinite(support.elevationOffset)) support.elevationOffset = 0.0f;
    }
    pose.terrainContactActive = terrainMode && supportContactCount > 0u;
    pose.supportContactCount = supportContactCount;
    pose.supportPartial = support.partial;
    pose.supportValid = support.valid;
    pose.supportElevationMeters = support.elevationOffset;
    pose.supportPitchDeg = support.pitchDeg;
    pose.supportRollDeg = support.rollDeg;

    // ----- Body root: bob/crouch/sway/pitch/roll. -------------------------
    const float bob = mode.bodyBobNorm * H *
        std::sin(mode.bodyBobFrequency * phase + mode.bodyBobPhaseRad);
    const float crouchPulse = mode.bodyCrouchPulseNorm * H *
        (0.5f + 0.5f * std::sin(phase - 0.5f * kPi));
    const float crouch = mode.bodyCrouchNorm * H + crouchPulse;
    const float bodyY = (bob - crouch) * gaitScale + support.elevationOffset;
    const float rawPitch = mode.bodyPitchBaseDeg +
        mode.bodyPitchAmpDeg * std::sin(phase + mode.bodyPitchPhaseRad) +
        support.pitchDeg;
    const float pitchDeg = std::clamp(rawPitch, -profile.bodyPitchLimitDeg,
                                      profile.bodyPitchLimitDeg);
    const float rawRoll =
        mode.bodyRollAmpDeg * std::sin(phase + mode.bodyRollPhaseRad) +
        support.rollDeg;
    const float rollDeg = std::clamp(rawRoll, -profile.bodyRollLimitDeg,
                                     profile.bodyRollLimitDeg);
    const float swayZ = mode.bodySwayLateralNorm * L *
        std::sin(phase + mode.bodyRollPhaseRad);
    const float pitchRad = degToRad(pitchDeg);
    const float rollRad = degToRad(rollDeg);
    const glm::vec3 rootPivot = anatomy.insect.enabled
        ? pointM(anatomy.insect.thoraxCenter)
        : pointM(anatomy.centerOfMass);
    const glm::quat rootRot = normalizeQuat(
        pitchQuat(pitchRad) * rollQuat(rollRad));
    pose.rootTransform = wildlifeTransformFromPivotOffset(
        rootPivot, rootRot, glm::vec3(0.0f, bodyY, swayZ));
    pose.bodyBobMeters = bodyY;
    pose.bodyPitchDeg = pitchDeg;
    pose.bodyRollDeg = rollDeg;

    // ----- Torso transforms, lateral undulation and shoulder response. ----
    std::array<glm::vec3, kWildlifeMaxTorsoParts> torsoRestCenters{};
    int frontTorso = 0, rearTorso = 0;
    for (std::uint8_t i = 0; i < anatomy.torsoPartCount &&
                            i < kWildlifeMaxTorsoParts; ++i) {
        torsoRestCenters[i] = pointM(anatomy.torsoParts[i].center);
        pose.torsoTransforms[i] = pose.rootTransform;
        if (i > 0 && anatomy.torsoParts[i].center.x >
                         anatomy.torsoParts[frontTorso].center.x)
            frontTorso = i;
        if (i > 0 && anatomy.torsoParts[i].center.x <
                         anatomy.torsoParts[rearTorso].center.x)
            rearTorso = i;
    }
    float frontTorsoYawDeg = 0.0f;
    for (std::uint8_t i = 0; i < anatomy.torsoPartCount &&
                            i < kWildlifeMaxTorsoParts; ++i) {
        WildlifeTransform xf = pose.rootTransform;
        if (mode.undulationAmpNorm > 1.0e-5f ||
            std::fabs(mode.undulationYawDeg) > 1.0e-4f) {
            const float phi = phase -
                static_cast<float>(i) * mode.undulationPhaseLagRad;
            const float lateral = mode.undulationAmpNorm * L *
                std::sin(phi) * secondaryScale * gaitScale;
            const float yawDeg = std::clamp(
                mode.undulationYawDeg * std::sin(phi + 0.6f) *
                    secondaryScale * gaitScale, -24.0f, 24.0f);
            const WildlifeTransform local = wildlifeTransformCompose(
                wildlifeTransformFromPivotOffset(glm::vec3(0.0f), glm::quat(
                    1.0f, 0.0f, 0.0f, 0.0f), glm::vec3(0.0f, 0.0f, lateral)),
                wildlifeTransformAroundPivot(torsoRestCenters[i],
                                             yawQuat(degToRad(yawDeg))));
            xf = wildlifeTransformCompose(pose.rootTransform, local);
            if (i == static_cast<std::uint8_t>(frontTorso))
                frontTorsoYawDeg = yawDeg;
        }
        if (std::fabs(mode.shoulderDipDeg) > 1.0e-4f &&
            anatomy.torsoParts[i].center.x > 0.02f) {
            const float s = std::sin(2.0f * phase + 0.7f);
            const float shDeg = std::clamp(
                mode.shoulderDipDeg * s * secondaryScale * gaitScale,
                -24.0f, 24.0f);
            const float shY = -0.004f * H * (mode.shoulderDipDeg * 0.5f) *
                              s * secondaryScale * gaitScale;
            const WildlifeTransform local = wildlifeTransformCompose(
                wildlifeTransformFromPivotOffset(glm::vec3(0.0f),
                                                 glm::quat(1.0f, 0.0f, 0.0f, 0.0f),
                                                 glm::vec3(0.0f, shY, 0.0f)),
                wildlifeTransformAroundPivot(torsoRestCenters[i],
                                             pitchQuat(degToRad(shDeg))));
            xf = wildlifeTransformCompose(xf, local);
        }
        pose.torsoTransforms[i] = xf;
    }
    const WildlifeTransform frontTorsoXf = anatomy.torsoPartCount > 0u
        ? pose.torsoTransforms[frontTorso] : pose.rootTransform;
    const WildlifeTransform rearTorsoXf = anatomy.torsoPartCount > 0u
        ? pose.torsoTransforms[rearTorso] : pose.rootTransform;

    // ----- Spine group follows its nearest torso section. -----------------
    if (anatomy.spines.enabled) {
        const TorsoFrame tf = nearestTorso(
            pose, torsoRestCenters, anatomy.torsoPartCount,
            pointM(anatomy.spines.regionCenter));
        pose.spineTransform = tf.transform;
    } else {
        pose.spineTransform = pose.rootTransform;
    }

    // ----- Insect body secondary rotation. --------------------------------
    if (anatomy.insect.enabled) {
        pose.insectThoraxTransform = pose.rootTransform;
        const float abDeg = std::clamp(
            mode.abdomenSecondaryDeg * std::sin(2.0f * phase + 1.0f) *
                secondaryScale, -15.0f, 15.0f);
        pose.insectAbdomenTransform = wildlifeTransformCompose(
            pose.rootTransform,
            wildlifeTransformAroundPivot(pointM(anatomy.insect.abdomenCenter),
                                         pitchQuat(degToRad(abDeg))));
    }

    // ----- Neck, head articulation and head-attached child transforms. ----
    const float neckOscPitchDeg = mode.neckPitchBaseDeg +
        mode.neckPitchAmpDeg * std::sin(phase + mode.neckPitchPhaseRad);
    const float postureNeckPitchDeg = -30.0f * grazeW + 8.0f * alertW;
    const float neckPitchTotalDeg = std::clamp(
        neckOscPitchDeg + postureNeckPitchDeg,
        -profile.neckLimitDeg, profile.neckLimitDeg);
    const float postureHeadPitchDeg = -24.0f * grazeW + 7.0f * alertW;
    float headPitchDegTarget =
        -mode.headStabilisation *
            (pitchDeg + neckOscPitchDeg * 0.5f) +
        mode.headPitchAmpDeg *
            std::sin(mode.bodyBobFrequency * phase + mode.headPitchPhaseRad) +
        postureHeadPitchDeg;
    headPitchDegTarget = std::clamp(headPitchDegTarget,
                                    -profile.headPitchLimitDeg,
                                    profile.headPitchLimitDeg);
    float headYawDegTarget =
        -mode.headStabilisation * frontTorsoYawDeg +
        mode.headYawAmpDeg * std::sin(phase + mode.headPitchPhaseRad);
    headYawDegTarget = std::clamp(headYawDegTarget,
                                  -profile.headYawLimitDeg,
                                  profile.headYawLimitDeg);
    const float headRollDegTarget = std::clamp(
        -mode.headStabilisation * rollDeg,
        -profile.headRollLimitDeg, profile.headRollLimitDeg);
    const glm::quat headLocalRot = normalizeQuat(
        pitchQuat(degToRad(headPitchDegTarget)) *
        yawQuat(degToRad(headYawDegTarget)) *
        rollQuat(degToRad(headRollDegTarget)));

    glm::vec3 headPivotRest{0.0f};
    if (anatomy.insect.enabled) {
        headPivotRest = pointM(anatomy.insect.headCenter);
        pose.insectHeadTransform = wildlifeTransformCompose(
            pose.rootTransform,
            wildlifeTransformAroundPivot(headPivotRest, headLocalRot));
        pose.headTransform = pose.insectHeadTransform;
    } else if (anatomy.neck.nodeCount >= 2u) {
        const std::uint8_t n = std::min<std::uint8_t>(
            anatomy.neck.nodeCount, kWildlifeMaxChainNodes);
        std::array<glm::vec3, kWildlifeMaxChainNodes> restNeck{};
        for (std::uint8_t i = 0; i < n; ++i)
            restNeck[i] = pointM(anatomy.neck.nodes[i].position);
        pose.neckPointCount = n;
        pose.neckPoints[0] = frontTorsoXf.applyPoint(restNeck[0]);
        const float perSeg = degToRad(neckPitchTotalDeg /
                                      static_cast<float>(n - 1u));
        glm::quat cumulative(1.0f, 0.0f, 0.0f, 0.0f);
        for (std::uint8_t i = 0; i + 1u < n; ++i) {
            cumulative = normalizeQuat(pitchQuat(perSeg * (i + 1u)));
            const glm::vec3 restVec = restNeck[i + 1u] - restNeck[i];
            pose.neckPoints[i + 1u] = pose.neckPoints[i] +
                frontTorsoXf.rotation * (cumulative * restVec);
        }
        const std::uint8_t last = n - 1u;
        const glm::quat parentRot = normalizeQuat(
            frontTorsoXf.rotation * cumulative);
        const glm::quat worldRot = normalizeQuat(parentRot * headLocalRot);
        headPivotRest = restNeck[last];
        pose.headTransform.rotation = worldRot;
        pose.headTransform.translation =
            pose.neckPoints[last] - worldRot * headPivotRest;
    } else {
        if (anatomy.headPartCount > 0u)
            headPivotRest = pointM(anatomy.headParts[0].center);
        else if (anatomy.neck.nodeCount == 1u)
            headPivotRest = pointM(anatomy.neck.nodes[0].position);
        else
            headPivotRest = pointM(anatomy.centerOfMass);
        pose.headTransform = wildlifeTransformCompose(
            frontTorsoXf,
            wildlifeTransformAroundPivot(headPivotRest, headLocalRot));
    }

    // Ear and antenna local secondary transforms (relative to head).
    for (int s = 0; s < 2; ++s) {
        const float sideSign = s == 0 ? 1.0f : -1.0f;
        const float earDeg = std::clamp(
            mode.earSecondaryDeg * secondaryScale *
                std::sin(2.0f * phase + (s == 0 ? 0.0f : 0.35f)),
            -30.0f, 30.0f);
        const glm::vec3 earBase = pointM(glm::vec3(
            anatomy.ears.baseCenter.x, anatomy.ears.baseCenter.y,
            anatomy.ears.baseCenter.z * sideSign));
        pose.earLocalTransforms[s] = wildlifeTransformAroundPivot(
            earBase, pitchQuat(degToRad(earDeg)));
        const float antDeg = std::clamp(
            mode.antennaSecondaryDeg * secondaryScale *
                std::sin(2.0f * phase + (s == 0 ? 0.0f : 0.5f)),
            -profile.antennaLimitDeg, profile.antennaLimitDeg);
        const glm::vec3 antBase = pointM(glm::vec3(
            anatomy.antennae.baseCenter.x, anatomy.antennae.baseCenter.y,
            anatomy.antennae.baseCenter.z * sideSign));
        pose.antennaLocalTransforms[s] = wildlifeTransformAroundPivot(
            antBase, normalizeQuat(pitchQuat(degToRad(antDeg)) *
                                   yawQuat(degToRad(antDeg * 0.4f))));
    }

    // ----- Tail chain wave (delayed, damped, attached to rear torso). -----
    if (anatomy.tail.enabled && anatomy.tail.chain.nodeCount >= 2u) {
        const std::uint8_t n = std::min<std::uint8_t>(
            anatomy.tail.chain.nodeCount, kWildlifeMaxChainNodes);
        std::array<glm::vec3, kWildlifeMaxChainNodes> restTail{};
        for (std::uint8_t i = 0; i < n; ++i)
            restTail[i] = pointM(anatomy.tail.chain.nodes[i].position);
        pose.tail.valid = true;
        pose.tail.nodeCount = n;
        pose.tail.nodes[0] = rearTorsoXf.applyPoint(restTail[0]);
        const float ampDeg = std::clamp(
            mode.tailAmpDeg * secondaryScale * gaitScale,
            -profile.tailBendLimitDeg * 2.0f,
            profile.tailBendLimitDeg * 2.0f);
        const float lateral = clampFinite(mode.tailLateralFraction, 0.5f,
                                          0.0f, 1.0f);
        const float damping = clampFinite(mode.tailDamping, 0.28f, 0.0f, 0.85f);
        const float delay = clampFinite(mode.tailDelayRad, 0.5f, 0.0f, kPi);
        glm::quat cumulative(1.0f, 0.0f, 0.0f, 0.0f);
        for (std::uint8_t i = 0; i + 1u < n; ++i) {
            const float wave = std::sin(phase - static_cast<float>(i) * delay);
            const float decay = std::pow(std::max(0.05f, 1.0f - damping),
                                         static_cast<float>(i));
            const float angleDeg = std::clamp(
                ampDeg * decay * wave,
                -profile.tailBendLimitDeg, profile.tailBendLimitDeg);
            const float angle = degToRad(angleDeg);
            const glm::quat qInc = normalizeQuat(
                yawQuat(angle * lateral) *
                pitchQuat(angle * (1.0f - lateral)));
            cumulative = normalizeQuat(cumulative * qInc);
            pose.tail.segmentRotations[i] = cumulative;
            const glm::vec3 restVec = restTail[i + 1u] - restTail[i];
            pose.tail.nodes[i + 1u] = pose.tail.nodes[i] +
                rearTorsoXf.rotation * (cumulative * restVec);
        }
        if (anatomy.tail.hasTip) {
            const glm::vec3 restTip = pointM(anatomy.tail.tipCenter);
            const glm::vec3 offset = restTip - restTail[n - 1u];
            const glm::quat lastRot = normalizeQuat(
                rearTorsoXf.rotation * cumulative);
            const glm::vec3 tipPosed =
                pose.tail.nodes[n - 1u] + lastRot * offset;
            pose.tail.hasTip = true;
            pose.tail.tipTransform.rotation = lastRot;
            pose.tail.tipTransform.translation =
                tipPosed - lastRot * restTip;
        }
    }

    // ----- Limbs: terrain-aware stance/swing + full multi-segment solve. ----
    bool anyGroundContact = false;
    for (std::uint8_t p = 0; p < anatomy.limbPairCount &&
                            p < kWildlifeMaxLimbPairs; ++p) {
        const WildlifeLimbPairSpec& spec = anatomy.limbs[p];
        if (spec.nodeCount < 2u) continue;
        for (int s = 0; s < 2; ++s) {
            const float sideSign = s == 0 ? 1.0f : -1.0f;
            const LimbRest rest = limbRestMeters(spec, L, H, sideSign);
            if (rest.count < 2u) continue;
            const std::uint8_t idx = static_cast<std::uint8_t>(p * 2u + s);
            const FootGroundPlan& plan = plans[idx];
            const TorsoFrame tf = nearestTorso(
                pose, torsoRestCenters, anatomy.torsoPartCount, rest.nodes[0]);
            const WildlifeTransform& parentXf = tf.transform;

            WildlifeLimbPose& limbPose = pose.limbs[idx];
            limbPose.valid = true;
            limbPose.nodeCount = rest.count;
            limbPose.limbPairIndex = p;
            limbPose.side = static_cast<int8_t>(sideSign);
            limbPose.contactSolved = false;

            WildlifeFootPose& foot = pose.feet[idx];
            foot.valid = true;
            foot.supportPoint = rest.nodes[rest.count - 1u];
            foot.desiredPoint = plan.desiredLocal;
            foot.desiredWorldPoint = plan.desiredWorld;
            foot.groundNormal = plan.localNormal;
            foot.groundStatus = static_cast<std::uint8_t>(plan.status);
            foot.terrainSampleValid = plan.sampleValid;
            foot.terrainDirectSample = plan.direct;
            foot.terrainContact = false;
            foot.unreachable = false;
            foot.contact = false;
            foot.liftMeters = plan.lift;
            foot.strideMeters = plan.stride;
            foot.stanceFraction = plan.beta;
            foot.swingProgress = plan.swingProgress;

            auto setPlanarSupport = [&]() {
                foot.supportPoint = glm::vec3(
                    plan.desiredLocal.x, rest.nodes[rest.count - 1u].y,
                    plan.desiredLocal.z);
            };

            if (isFlight) {
                WildlifeTransform xf = parentXf;
                if (spec.tuckWhenFlying && mode.legTuckDeg > 1.0e-4f) {
                    const float tuck = degToRad(std::clamp(mode.legTuckDeg,
                                                           0.0f, 115.0f));
                    xf = wildlifeTransformCompose(
                        parentXf, wildlifeTransformAroundPivot(
                                      rest.nodes[0],
                                      pitchQuat(-tuck * secondaryScale)));
                }
                for (std::uint8_t n = 0; n < rest.count; ++n)
                    limbPose.nodes[n] = xf.applyPoint(rest.nodes[n]);
                limbPose.contactSolved = false;
                foot.position = limbPose.nodes[rest.count - 1u];
                foot.rotation = normalizeQuat(xf.rotation);
                foot.stance = false;
                foot.swing = false;
                foot.contact = false;
                foot.contactSolved = false;
                foot.terrainSampleValid = false;
                foot.terrainContact = false;
                foot.supportPoint = foot.position;
                continue;
            }

            if (pose.lod >= 2) {
                // Far LOD: bounded rigid limb swing approximation, no ground
                // query or per-foot contact solve.
                const float limbPhase =
                    phase + mode.limbPhaseRad[p] +
                    (s == 1 ? mode.sidePhaseRad : 0.0f);
                const float swingDeg = std::clamp(
                    14.0f * mode.strideScale[p] *
                        (0.55f + 0.45f * input.speedNorm), 0.0f, 32.0f);
                const glm::quat qSwing = pitchQuat(degToRad(
                    swingDeg * std::sin(limbPhase) * gaitScale));
                const WildlifeTransform xf = wildlifeTransformCompose(
                    parentXf, wildlifeTransformAroundPivot(rest.nodes[0], qSwing));
                for (std::uint8_t n = 0; n < rest.count; ++n)
                    limbPose.nodes[n] = xf.applyPoint(rest.nodes[n]);
                limbPose.contactSolved = false;
                foot.position = limbPose.nodes[rest.count - 1u];
                foot.rotation = normalizeQuat(xf.rotation);
                foot.stance = false;
                foot.swing = false;
                foot.contact = false;
                foot.contactSolved = false;
                foot.terrainSampleValid = false;
                foot.terrainContact = false;
                foot.supportPoint = rest.nodes[rest.count - 1u];
                foot.stanceFraction = plan.beta;
                foot.strideMeters = plan.stride;
                foot.strideMeters = plan.stride;
                continue;
            }

            const bool stance = plan.stance;
            const float lift = plan.lift;
            glm::vec3 target = plan.desiredLocal;
            if (plan.terrainUsed && plan.sampleValid && plan.traversable) {
                target = plan.supportLocal;
                if (!stance && !idleBase) target.y += lift;
            }
            foot.stance = stance;
            foot.swing = !stance;
            foot.liftMeters = lift;
            foot.strideMeters = plan.stride;
            if (plan.terrainUsed && plan.sampleValid && plan.traversable) {
                // supportPoint is the confirmed sampled ground target; the
                // desired gait target remains separately recorded.
                foot.supportPoint = plan.supportLocal;
            } else {
                setPlanarSupport();
            }
            if (plan.terrainUsed && plan.sampleValid && plan.traversable) {
                // Foot orientation: local ground normal + species rest yaw.
                const float yaw = degToRad(spec.foot.yawDeg) * sideSign;
                const glm::vec3 restForward = glm::angleAxis(
                    yaw, glm::vec3(0.0f, 1.0f, 0.0f)) * glm::vec3(1.0f, 0.0f, 0.0f);
                const glm::quat restFootBasis = basisQuatWorld(
                    restForward, glm::vec3(0.0f, 1.0f, 0.0f));
                glm::vec3 localForward = restForward -
                    plan.localNormal * glm::dot(restForward, plan.localNormal);
                if (glm::length(localForward) < 1.0e-5f)
                    localForward = glm::vec3(1.0f, 0.0f, 0.0f) -
                        plan.localNormal * plan.localNormal.x;
                if (glm::length(localForward) < 1.0e-5f)
                    localForward = glm::vec3(0.0f, 0.0f, 1.0f);
                localForward = glm::normalize(localForward);
                glm::quat desiredBasis = basisQuatWorld(
                    localForward, plan.localNormal);
                if (std::fabs(plan.footPitchRad) > 1.0e-6f) {
                    desiredBasis = normalizeQuat(
                        desiredBasis * glm::angleAxis(plan.footPitchRad,
                                                      glm::vec3(0.0f, 0.0f, 1.0f)));
                }
                foot.rotation = normalizeQuat(
                    desiredBasis * glm::inverse(restFootBasis));
            } else {
                foot.rotation = normalizeQuat(pitchQuat(plan.footPitchRad));
            }
            anyGroundContact = true;

            bool degenerateLimb = plan.degenerate;
            if (degenerateLimb) {
                for (std::uint8_t n = 0; n < rest.count; ++n)
                    limbPose.nodes[n] = parentXf.applyPoint(rest.nodes[n]);
                limbPose.contactSolved = false;
                foot.position = limbPose.nodes[rest.count - 1u];
                foot.rotation = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
                foot.stance = false;
                foot.swing = false;
                foot.contact = false;
                foot.contactSolved = false;
                foot.terrainContact = false;
                foot.supportPoint = foot.position;
                foot.liftMeters = 0.0f;
                continue;
            }
            const glm::vec3 rootPos = parentXf.applyPoint(rest.nodes[0]);
            const float totalLen = chainLengthMeters(rest);
            bool reached = true;
            bool hipClamped = false;
            bool limitViolated = false;
            if (rest.count == 2u) {
                const float len = glm::length(rest.nodes[1] - rest.nodes[0]);
                glm::vec3 d = target - rootPos;
                const float dist = glm::length(d);
                if (dist < 1.0e-6f)
                    d = parentXf.applyVector(rest.nodes[1] - rest.nodes[0]);
                else if (dist > len + 1.0e-4f)
                    reached = false;
                d = safeNormalize(d, glm::vec3(0.0f, -1.0f, 0.0f));
                limbPose.nodes[0] = rootPos;
                limbPose.nodes[1] = rootPos + d * len;
            } else if (rest.count == 3u &&
                       !(groundProvider != nullptr && anatomy.insect.enabled)) {
                const float l1 = glm::length(rest.nodes[1] - rest.nodes[0]);
                const float l2 = glm::length(rest.nodes[2] - rest.nodes[1]);
                const glm::vec3 restAnkle = parentXf.applyPoint(rest.nodes[2]);
                const glm::vec3 restDir = restAnkle - rootPos;
                const glm::vec3 rd = glm::length(restDir) > 1.0e-5f
                    ? restDir / glm::length(restDir)
                    : glm::vec3(0.0f, -1.0f, 0.0f);
                const glm::vec3 restDirLocal = safeNormalize(
                    rest.nodes[2] - rest.nodes[0], glm::vec3(0.0f, -1.0f, 0.0f));
                const glm::vec3 restBendLocal =
                    (rest.nodes[1] - rest.nodes[0]) -
                    restDirLocal *
                        glm::dot(rest.nodes[1] - rest.nodes[0], restDirLocal);
                const glm::vec3 restBend = parentXf.applyVector(restBendLocal);
                const glm::vec3 toTarget = target - rootPos;
                const float targetDist = glm::length(toTarget);
                hipClamped = false;
                if (targetDist > l1 + l2 - 1.0e-4f) reached = false;
                if (targetDist > 1.0e-6f && profile.hipSwingLimitDeg > 0.0f) {
                    const float angle = std::acos(std::clamp(
                        glm::dot(rd, toTarget / targetDist), -1.0f, 1.0f));
                    hipClamped = angle > degToRad(profile.hipSwingLimitDeg);
                }
                const TwoBoneResult r = solveTwoBone(
                    rootPos, target, l1, l2, rd, restBend,
                    degToRad(profile.hipSwingLimitDeg),
                    degToRad(profile.kneeMinInteriorDeg),
                    degToRad(profile.kneeMaxInteriorDeg));
                limbPose.nodes[0] = rootPos;
                limbPose.nodes[1] = r.mid;
                limbPose.nodes[2] = r.end;
                if (r.clamped || hipClamped) {
                    reached = false;
                    hipClamped = true;
                }
                if (glm::length(r.end - target) > 2.0e-3f * std::max(totalLen, 0.05f)) {
                    reached = false;
                    if (!r.clamped && !hipClamped) hipClamped = true;
                }
                if (stats && (r.clamped || hipClamped)) ++stats->jointLimitClamps;
            } else {
                std::array<glm::vec3, kWildlifeMaxLimbNodes> restArr{};
                std::array<glm::vec3, kWildlifeMaxLimbNodes> initArr{};
                for (std::uint8_t n = 0; n < rest.count; ++n) {
                    restArr[n] = rest.nodes[n];
                    initArr[n] = parentXf.applyPoint(rest.nodes[n]);
                }
                const glm::vec3 restDirLocal = safeNormalize(
                    rest.nodes[1] - rest.nodes[0], glm::vec3(0.0f, -1.0f, 0.0f));
                const glm::vec3 restDir = parentXf.applyVector(restDirLocal);
                const glm::vec3 endRestLocal = rest.nodes[rest.count - 1u];
                const glm::vec3 restChord = safeNormalize(
                    endRestLocal - rest.nodes[0], glm::vec3(0.0f, -1.0f, 0.0f));
                const glm::vec3 restBendLocal =
                    (rest.nodes[1] - rest.nodes[0]) -
                    restChord *
                        glm::dot(rest.nodes[1] - rest.nodes[0], restChord);
                // Keep a non-zero preferred bend even for nearly straight rest
                // chains (e.g. stretched legs) so the plane is deterministic.
                glm::vec3 restBend = parentXf.applyVector(restBendLocal);
                if (glm::length(restBend) < 1.0e-5f) {
                    restBend = parentXf.applyVector(
                        glm::vec3(0.0f, 0.0f, 1.0f));
                }
                ChainSolveResult r = solveMultiSegmentChain(
                    restArr, initArr, rest.count, rootPos, target, restDir,
                    restBend,
                    degToRad(profile.hipSwingLimitDeg),
                    degToRad(profile.kneeMinInteriorDeg),
                    degToRad(profile.kneeMaxInteriorDeg),
                    anatomy.insect.enabled, stats);
                for (std::uint8_t n = 0; n < rest.count; ++n)
                    limbPose.nodes[n] = r.nodes[n];
                reached = r.reached;
                hipClamped = false; // r.reached already includes reach/hip checks
                limitViolated = r.limitViolated;
                if (stats && limitViolated) ++stats->jointLimitViolations;
            }
            foot.position = limbPose.nodes[rest.count - 1u];
            foot.unreachable = !reached || hipClamped;
            limbPose.contactSolved = true;
            if (stance) {
                if (terrainMode) {
                    if (plan.terrainUsed && plan.sampleValid &&
                        plan.traversable && reached && !foot.unreachable) {
                        foot.contact = true;
                        foot.contactSolved = true;
                        foot.terrainContact = true;
                        if (stats) {
                            ++stats->terrainContacts;
                            if (!plan.direct) ++stats->midTangentContacts;
                        }
                    } else {
                        // Provider present but sample invalid/untraversable or
                        // target unreachable: no fabricated contact.
                        foot.contact = false;
                        foot.contactSolved = false;
                        foot.terrainContact = false;
                        if (foot.unreachable && stats)
                            ++stats->unreachableTargets;
                    }
                } else {
                    // Task 04 explicit planar support-plane fallback path.
                    foot.contact = true;
                    foot.contactSolved = true;
                    foot.terrainContact = false;
                    if (stats) ++stats->planarContacts;
                }
            } else {
                foot.contact = false;
                foot.terrainContact = false;
                if (groundProvider != nullptr && terrainMode &&
                    !(plan.terrainUsed && plan.sampleValid && plan.traversable)) {
                    foot.contactSolved = false;
                } else {
                    foot.contactSolved = true;
                }
                if (foot.unreachable && stats) ++stats->unreachableTargets;
            }
            if (stats) {
                for (std::uint8_t n = 0; n + 1u < rest.count; ++n) {
                    const float restLen = glm::length(
                        rest.nodes[n + 1u] - rest.nodes[n]);
                    const float posedLen = glm::length(
                        limbPose.nodes[n + 1u] - limbPose.nodes[n]);
                    stats->maxSegmentLengthError = std::max(
                        stats->maxSegmentLengthError,
                        std::fabs(posedLen - restLen));
                }
            }
        }
    }
    pose.contactSolved = anyGroundContact && pose.lod < 2;

    // ----- Wings: folded default, extended/flapped flight, 4-wing bee. ----
    float wingPhase = 0.0f;
    float wingFreq = 1.0f;
    for (std::uint8_t w = 0; w < anatomy.wingPairCount &&
                            w < kWildlifeMaxWingPairs; ++w) {
        const WildlifeWingSpec& spec = anatomy.wings[w];
        if (!spec.enabled) continue;
        const TorsoFrame tf = nearestTorso(
            pose, torsoRestCenters, anatomy.torsoPartCount,
            pointM(spec.root));
        const WildlifeTransform& parentXf = tf.transform;
        for (int s = 0; s < 2; ++s) {
            const float sideSign = s == 0 ? 1.0f : -1.0f;
            auto wingPointRest = [&](const glm::vec3& norm) {
                return glm::vec3(norm.x * L, norm.y * H,
                                 norm.z * L * sideSign);
            };
            const std::uint8_t idx = static_cast<std::uint8_t>(w * 2u + s);
            WildlifeWingPose& wp = pose.wings[idx];
            wp.valid = true;
            wp.wingPairIndex = w;
            wp.side = static_cast<int8_t>(sideSign);
            wp.extension = isFlight ? 1.0f : 0.0f;
            const glm::vec3 rootRest = wingPointRest(spec.root);
            const glm::vec3 midRest = wingPointRest(
                isFlight ? spec.extendedMid : spec.foldedMid);
            const glm::vec3 tipRest = wingPointRest(
                isFlight ? spec.extendedTip : spec.foldedTip);
            wp.root = parentXf.applyPoint(rootRest);
            if (isFlight) {
                wingFreq = clampFinite(mode.wingFrequencyScale, 2.0f,
                                       0.25f, 8.0f);
                wingPhase = phase * wingFreq;
                const float pairAmp = w < 2u
                    ? clampFinite(mode.wingPairAmplitudeScale[w], 1.0f,
                                  0.0f, 1.5f) : 1.0f;
                const float pairPhase = w < 2u
                    ? mode.wingPairPhaseRad[w] : 0.0f;
                const float ampDeg = std::min(
                    mode.wingFlapAmpDeg * pairAmp,
                    profile.wingFlapLimitDeg);
                const float flapDeg = mode.wingBaseElevationDeg +
                    ampDeg * std::sin(wingPhase + pairPhase);
                const float clampedFlap = std::clamp(flapDeg,
                    -profile.wingFlapLimitDeg, profile.wingFlapLimitDeg);
                const glm::quat qFlap =
                    glm::angleAxis(-sideSign * degToRad(clampedFlap),
                                   glm::vec3(1.0f, 0.0f, 0.0f));
                const float lagDeg = mode.wingLagDeg *
                    std::sin(wingPhase + pairPhase - 0.8f) * secondaryScale;
                const glm::quat qLag =
                    glm::angleAxis(-sideSign * degToRad(lagDeg),
                                   glm::vec3(1.0f, 0.0f, 0.0f));
                const glm::vec3 vMid = midRest - rootRest;
                const glm::vec3 vTip = tipRest - midRest;
                const glm::vec3 midPosedLocal = rootRest + qFlap * vMid;
                const glm::vec3 tipPosedLocal = midPosedLocal +
                    qFlap * (qLag * vTip);
                wp.mid = parentXf.applyPoint(midPosedLocal);
                wp.tip = parentXf.applyPoint(tipPosedLocal);
                wp.rotation = normalizeQuat(parentXf.rotation * qFlap);
                wp.flapDeg = clampedFlap;
            } else {
                wp.mid = parentXf.applyPoint(midRest);
                wp.tip = parentXf.applyPoint(tipRest);
                wp.rotation = parentXf.rotation;
                wp.flapDeg = 0.0f;
            }
        }
    }
    pose.wingPhaseRad = wingPhase;
    pose.wingFrequencyScale = wingFreq;

    // ----- Bounded joint hierarchy populated from the posed geometry. -----
    const std::uint8_t rootJoint = appendJoint(
        pose, WildlifeJointRole::Root, 0u, WildlifeLimbPairId::Fore, 0u, 0,
        kWildlifePoseNoParent, pose.rootTransform, rootPivot,
        scalarLimit(std::max(profile.bodyPitchLimitDeg,
                             profile.bodyRollLimitDeg)));
    std::array<std::uint8_t, kWildlifeMaxTorsoParts> torsoJoints{};
    torsoJoints.fill(255u);
    for (std::uint8_t i = 0; i < anatomy.torsoPartCount &&
                            i < kWildlifeMaxTorsoParts; ++i) {
        torsoJoints[i] = appendJoint(
            pose, WildlifeJointRole::Torso, 0u, WildlifeLimbPairId::Fore, i,
            0, rootJoint, pose.torsoTransforms[i], torsoRestCenters[i],
            scalarLimit(std::max(profile.bodyPitchLimitDeg,
                                 profile.bodyRollLimitDeg)));
    }
    auto torsoParentJoint = [&](std::uint8_t torsoIndex) {
        if (torsoIndex < kWildlifeMaxTorsoParts &&
            torsoJoints[torsoIndex] != 255u)
            return torsoJoints[torsoIndex];
        return rootJoint;
    };

    std::uint8_t headParentJoint = torsoParentJoint(
        static_cast<std::uint8_t>(frontTorso));
    if (anatomy.insect.enabled) {
        const glm::vec3 thoraxRest = pointM(anatomy.insect.thoraxCenter);
        const std::uint8_t thoraxJoint = appendJoint(
            pose, WildlifeJointRole::InsectThorax, 0u,
            WildlifeLimbPairId::Fore, 0u, 0, rootJoint,
            pose.insectThoraxTransform, thoraxRest,
            scalarLimit(profile.bodyPitchLimitDeg));
        appendJoint(pose, WildlifeJointRole::InsectAbdomen, 0u,
                    WildlifeLimbPairId::Fore, 0u, 0, thoraxJoint,
                    pose.insectAbdomenTransform,
                    pointM(anatomy.insect.abdomenCenter),
                    scalarLimit(profile.tailBendLimitDeg));
        headParentJoint = thoraxJoint;
    } else if (pose.neckPointCount >= 2u) {
        std::array<glm::vec3, kWildlifeMaxChainNodes> restNeck{};
        std::array<glm::vec3, kWildlifeMaxChainNodes> posedNeck{};
        const std::uint8_t n = std::min<std::uint8_t>(
            pose.neckPointCount, kWildlifeMaxChainNodes);
        for (std::uint8_t i = 0; i < n; ++i) {
            restNeck[i] = pointM(anatomy.neck.nodes[i].position);
            posedNeck[i] = pose.neckPoints[i];
        }
        const std::uint8_t neckLast = appendNodeChainJoints(
            pose, WildlifeJointRole::Neck, 0u, WildlifeLimbPairId::Fore, 0,
            torsoParentJoint(static_cast<std::uint8_t>(frontTorso)),
            restNeck, posedNeck, n, scalarLimit(profile.neckLimitDeg));
        if (neckLast != 255u) headParentJoint = neckLast;
    }
    const JointLimit headLimit = [&]() {
        JointLimit l;
        l.minDeg = glm::vec3(-profile.headRollLimitDeg,
                             -profile.headYawLimitDeg,
                             -profile.headPitchLimitDeg);
        l.maxDeg = glm::vec3(profile.headRollLimitDeg,
                             profile.headYawLimitDeg,
                             profile.headPitchLimitDeg);
        return l;
    }();
    const std::uint8_t headJoint = appendJoint(
        pose, WildlifeJointRole::Head, 0u, WildlifeLimbPairId::Fore, 0u, 0,
        headParentJoint, pose.headTransform, headPivotRest, headLimit);

    // Head-attached features (rigid to head; ear/antenna local secondary).
    if (anatomy.muzzle.enabled) {
        appendJoint(pose, WildlifeJointRole::Muzzle, 0u,
                    WildlifeLimbPairId::Fore, 0u, 0, headJoint,
                    pose.headTransform, pointM(anatomy.muzzle.baseCenter),
                    headLimit);
    }
    if (anatomy.jaw.enabled) {
        appendJoint(pose, WildlifeJointRole::Jaw, 0u, WildlifeLimbPairId::Fore,
                    0u, 0, headJoint, pose.headTransform,
                    pointM(anatomy.jaw.center), headLimit);
    }
    if (anatomy.beak.enabled) {
        appendJoint(pose, WildlifeJointRole::Beak, 0u,
                    WildlifeLimbPairId::Fore, 0u, 0, headJoint,
                    pose.headTransform, pointM(anatomy.beak.baseCenter),
                    headLimit);
    }
    if (anatomy.eyes.enabled) {
        appendJoint(pose, WildlifeJointRole::Eye, 0u, WildlifeLimbPairId::Fore,
                    0u, 0, headJoint, pose.headTransform,
                    pointM(anatomy.eyes.center), headLimit);
    }
    if (anatomy.ears.enabled) {
        for (int s = 0; s < 2; ++s) {
            const float sideSign = s == 0 ? 1.0f : -1.0f;
            const glm::vec3 base = pointM(glm::vec3(
                anatomy.ears.baseCenter.x, anatomy.ears.baseCenter.y,
                anatomy.ears.baseCenter.z * sideSign));
            const WildlifeTransform earWorld = wildlifeTransformCompose(
                pose.headTransform, pose.earLocalTransforms[s]);
            appendJoint(pose, WildlifeJointRole::Ear, 0u,
                        WildlifeLimbPairId::Fore, 0u,
                        static_cast<int8_t>(sideSign), headJoint, earWorld,
                        base, scalarLimit(20.0f));
        }
    }
    if (anatomy.antennae.enabled) {
        for (int s = 0; s < 2; ++s) {
            const float sideSign = s == 0 ? 1.0f : -1.0f;
            const glm::vec3 base = pointM(glm::vec3(
                anatomy.antennae.baseCenter.x, anatomy.antennae.baseCenter.y,
                anatomy.antennae.baseCenter.z * sideSign));
            const WildlifeTransform antWorld = wildlifeTransformCompose(
                pose.headTransform, pose.antennaLocalTransforms[s]);
            appendJoint(pose, WildlifeJointRole::Antenna, 0u,
                        WildlifeLimbPairId::Fore, 0u,
                        static_cast<int8_t>(sideSign), headJoint, antWorld,
                        base, scalarLimit(profile.antennaLimitDeg));
        }
    }
    if (anatomy.tusks.enabled && anatomy.tusks.chain.nodeCount > 0u) {
        appendJoint(pose, WildlifeJointRole::Tusk, 0u,
                    WildlifeLimbPairId::Fore, 0u, 0, headJoint,
                    pose.headTransform,
                    pointM(anatomy.tusks.chain.nodes[0].position), headLimit);
    }
    if (anatomy.antlers.enabled && anatomy.antlers.beam.nodeCount > 0u) {
        appendJoint(pose, WildlifeJointRole::Antler, 0u,
                    WildlifeLimbPairId::Fore, 0u, 0, headJoint,
                    pose.headTransform,
                    pointM(anatomy.antlers.beam.nodes[0].position), headLimit);
    }
    if (anatomy.horns.enabled && anatomy.horns.chain.nodeCount > 0u) {
        appendJoint(pose, WildlifeJointRole::Horn, 0u,
                    WildlifeLimbPairId::Fore, 0u, 0, headJoint,
                    pose.headTransform,
                    pointM(anatomy.horns.chain.nodes[0].position), headLimit);
    }

    // Limb joint chains + foot joints.
    for (std::uint8_t p = 0; p < anatomy.limbPairCount &&
                            p < kWildlifeMaxLimbPairs; ++p) {
        const WildlifeLimbPairSpec& spec = anatomy.limbs[p];
        if (spec.nodeCount < 2u) continue;
        for (int s = 0; s < 2; ++s) {
            const std::uint8_t idx = static_cast<std::uint8_t>(p * 2u + s);
            const WildlifeLimbPose& lp = pose.limbs[idx];
            if (!lp.valid) continue;
            const float sideSign = s == 0 ? 1.0f : -1.0f;
            const LimbRest rest = limbRestMeters(spec, L, H, sideSign);
            std::array<glm::vec3, kWildlifeMaxLimbNodes> posed{};
            for (std::uint8_t n = 0; n < lp.nodeCount; ++n)
                posed[n] = lp.nodes[n];
            const TorsoFrame tf = nearestTorso(
                pose, torsoRestCenters, anatomy.torsoPartCount,
                rest.nodes[0]);
            std::uint8_t prevJoint = torsoParentJoint(
                static_cast<std::uint8_t>(tf.index));
            WildlifeTransform current = prevJoint != 255u
                ? transformFromJoint(pose.joints[prevJoint])
                : pose.rootTransform;
            for (std::uint8_t n = 0; n < lp.nodeCount; ++n) {
                WildlifeTransform desired = current;
                if (n + 1u < lp.nodeCount) {
                    const glm::quat qLocal = rotateFromTo(
                        current.applyVector(rest.nodes[n + 1u] - rest.nodes[n]),
                        posed[n + 1u] - posed[n]);
                    desired = wildlifeTransformCompose(
                        current,
                        wildlifeTransformAroundPivot(rest.nodes[n], qLocal));
                }
                JointLimit limit;
                if (n == 0u) limit = scalarLimit(profile.hipSwingLimitDeg);
                else if (n == 1u) limit = scalarLimit(
                    std::max(profile.kneeMaxInteriorDeg,
                             profile.hipSwingLimitDeg));
                else limit = scalarLimit(profile.ankleLimitDeg);
                const std::uint8_t j = appendJoint(
                    pose, WildlifeJointRole::Limb, p, spec.id, n,
                    static_cast<int8_t>(sideSign), prevJoint, desired,
                    rest.nodes[n], limit);
                if (j == 255u) break;
                current = desired;
                prevJoint = j;
            }
            if (prevJoint != 255u) {
                const WildlifeFootPose& fp = pose.feet[idx];
                const glm::vec3 restFoot = rest.nodes[lp.nodeCount - 1u];
                WildlifeTransform footWorld;
                footWorld.rotation = normalizeQuat(fp.rotation);
                footWorld.translation = fp.position - footWorld.rotation * restFoot;
                appendJoint(pose, WildlifeJointRole::Foot, p, spec.id,
                            lp.nodeCount, static_cast<int8_t>(sideSign),
                            prevJoint, footWorld, restFoot,
                            scalarLimit(profile.ankleLimitDeg));
            }
        }
    }

    // Tail joints (parent rear torso; tip attached to last tail joint).
    if (pose.tail.valid && pose.tail.nodeCount >= 2u) {
        std::array<glm::vec3, kWildlifeMaxChainNodes> restTail{};
        std::array<glm::vec3, kWildlifeMaxChainNodes> posedTail{};
        const std::uint8_t n = std::min<std::uint8_t>(
            pose.tail.nodeCount, kWildlifeMaxChainNodes);
        for (std::uint8_t i = 0; i < n; ++i) {
            restTail[i] = pointM(anatomy.tail.chain.nodes[i].position);
            posedTail[i] = pose.tail.nodes[i];
        }
        const std::uint8_t tailLast = appendNodeChainJoints(
            pose, WildlifeJointRole::Tail, 0u, WildlifeLimbPairId::Fore, 0,
            torsoParentJoint(static_cast<std::uint8_t>(rearTorso)),
            restTail, posedTail, n, scalarLimit(profile.tailBendLimitDeg));
        if (tailLast != 255u && pose.tail.hasTip) {
            appendJoint(pose, WildlifeJointRole::Tail, 0u,
                        WildlifeLimbPairId::Fore, n, 0, tailLast,
                        pose.tail.tipTransform, restTail[n - 1u],
                        scalarLimit(profile.tailBendLimitDeg));
        }
    }

    // Wing joints (root/mid/tip + feather/membrane attachment child).
    for (std::uint8_t w = 0; w < anatomy.wingPairCount &&
                            w < kWildlifeMaxWingPairs; ++w) {
        const WildlifeWingSpec& spec = anatomy.wings[w];
        if (!spec.enabled) continue;
        for (int s = 0; s < 2; ++s) {
            const std::uint8_t idx = static_cast<std::uint8_t>(w * 2u + s);
            const WildlifeWingPose& wp = pose.wings[idx];
            if (!wp.valid) continue;
            const float sideSign = s == 0 ? 1.0f : -1.0f;
            auto wingPointRest = [&](const glm::vec3& norm) {
                return glm::vec3(norm.x * L, norm.y * H,
                                 norm.z * L * sideSign);
            };
            const glm::vec3 rootRest = wingPointRest(spec.root);
            const TorsoFrame tf = nearestTorso(
                pose, torsoRestCenters, anatomy.torsoPartCount, rootRest);
            const std::uint8_t parentJoint = torsoParentJoint(
                static_cast<std::uint8_t>(tf.index));
            WildlifeTransform rootXf;
            rootXf.rotation = normalizeQuat(wp.rotation);
            rootXf.translation = wp.root - rootXf.rotation * rootRest;
            const std::uint8_t wingRootJoint = appendJoint(
                pose, WildlifeJointRole::Wing, w, WildlifeLimbPairId::Fore,
                0u, static_cast<int8_t>(sideSign), parentJoint, rootXf,
                rootRest, scalarLimit(profile.wingFlapLimitDeg));
            const glm::vec3 midRest = wingPointRest(
                wp.extension > 0.5f ? spec.extendedMid : spec.foldedMid);
            const glm::vec3 tipRest = wingPointRest(
                wp.extension > 0.5f ? spec.extendedTip : spec.foldedTip);
            std::array<glm::vec3, kWildlifeMaxChainNodes> restW{{
                rootRest, midRest, tipRest}};
            std::array<glm::vec3, kWildlifeMaxChainNodes> posedW{{
                wp.root, wp.mid, wp.tip}};
            if (wingRootJoint != 255u) {
                std::uint8_t last = appendNodeChainJoints(
                    pose, WildlifeJointRole::Wing, w,
                    WildlifeLimbPairId::Fore, static_cast<int8_t>(sideSign),
                    wingRootJoint, restW, posedW, 3u,
                    scalarLimit(profile.wingFlapLimitDeg));
                (void)last;
                appendJoint(pose, WildlifeJointRole::WingFeather, w,
                            WildlifeLimbPairId::Fore, 0u,
                            static_cast<int8_t>(sideSign), wingRootJoint,
                            rootXf, rootRest,
                            scalarLimit(profile.wingFlapLimitDeg));
            }
        }
    }

    // Spine group joint follows the torso.
    if (anatomy.spines.enabled) {
        const TorsoFrame tf = nearestTorso(
            pose, torsoRestCenters, anatomy.torsoPartCount,
            pointM(anatomy.spines.regionCenter));
        appendJoint(pose, WildlifeJointRole::Spine, 0u, WildlifeLimbPairId::Fore,
                    0u, 0, torsoParentJoint(static_cast<std::uint8_t>(tf.index)),
                    pose.spineTransform, pointM(anatomy.spines.regionCenter),
                    scalarLimit(std::max(profile.bodyPitchLimitDeg,
                                         profile.bodyRollLimitDeg)));
    }

    return pose;
}

WildlifeTransform blendTransform(const WildlifeTransform& a,
                                 const WildlifeTransform& b, float t) {
    WildlifeTransform out;
    out.rotation = nlerpQuat(a.rotation, b.rotation, t);
    out.translation = glm::mix(a.translation, b.translation, t);
    return out;
}

void blendPose(WildlifeArticulatedPose& a, const WildlifeArticulatedPose& b,
               float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    if (t <= 0.0f) return;
    if (t >= 1.0f) {
        a = b;
        return;
    }
    auto blendVec = [&](glm::vec3& x, const glm::vec3& y) {
        x = glm::mix(x, y, t);
    };
    a.rootTransform = blendTransform(a.rootTransform, b.rootTransform, t);
    for (int i = 0; i < kWildlifeMaxTorsoParts; ++i)
        a.torsoTransforms[i] = blendTransform(a.torsoTransforms[i],
                                              b.torsoTransforms[i], t);
    a.neckPointCount = b.neckPointCount;
    for (std::uint8_t i = 0; i < a.neckPointCount &&
                            i < kWildlifeMaxChainNodes; ++i)
        blendVec(a.neckPoints[i], b.neckPoints[i]);
    a.headTransform = blendTransform(a.headTransform, b.headTransform, t);
    for (int i = 0; i < 2; ++i) {
        a.earLocalTransforms[i] = blendTransform(a.earLocalTransforms[i],
                                                 b.earLocalTransforms[i], t);
        a.antennaLocalTransforms[i] = blendTransform(
            a.antennaLocalTransforms[i], b.antennaLocalTransforms[i], t);
    }
    a.insectHeadTransform = blendTransform(a.insectHeadTransform,
                                           b.insectHeadTransform, t);
    a.insectThoraxTransform = blendTransform(a.insectThoraxTransform,
                                             b.insectThoraxTransform, t);
    a.insectAbdomenTransform = blendTransform(a.insectAbdomenTransform,
                                              b.insectAbdomenTransform, t);
    a.spineTransform = blendTransform(a.spineTransform, b.spineTransform, t);

    a.tail.valid = b.tail.valid;
    a.tail.nodeCount = b.tail.nodeCount;
    for (std::uint8_t i = 0; i < a.tail.nodeCount &&
                            i < kWildlifeMaxChainNodes; ++i) {
        blendVec(a.tail.nodes[i], b.tail.nodes[i]);
        a.tail.segmentRotations[i] = nlerpQuat(a.tail.segmentRotations[i],
                                               b.tail.segmentRotations[i], t);
    }
    a.tail.hasTip = b.tail.hasTip;
    a.tail.tipTransform = blendTransform(a.tail.tipTransform,
                                         b.tail.tipTransform, t);

    for (int i = 0; i < kWildlifeMaxLimbPairs * 2; ++i) {
        WildlifeLimbPose& la = a.limbs[i];
        const WildlifeLimbPose& lb = b.limbs[i];
        la.valid = lb.valid;
        la.nodeCount = lb.nodeCount;
        la.contactSolved = t >= 0.5f ? lb.contactSolved : la.contactSolved;
        for (std::uint8_t n = 0; n < la.nodeCount &&
                                n < kWildlifeMaxLimbNodes; ++n)
            blendVec(la.nodes[n], lb.nodes[n]);
        WildlifeFootPose& fa = a.feet[i];
        const WildlifeFootPose& fb = b.feet[i];
        const bool useB = t >= 0.5f;
        fa.valid = fb.valid;
        fa.stance = useB ? fb.stance : fa.stance;
        fa.swing = useB ? fb.swing : fa.swing;
        fa.contact = useB ? fb.contact : fa.contact;
        fa.contactSolved = useB ? fb.contactSolved : fa.contactSolved;
        fa.stanceFraction = glm::mix(fa.stanceFraction, fb.stanceFraction, t);
        fa.swingProgress = glm::mix(fa.swingProgress, fb.swingProgress, t);
        fa.liftMeters = glm::mix(fa.liftMeters, fb.liftMeters, t);
        fa.strideMeters = glm::mix(fa.strideMeters, fb.strideMeters, t);
        blendVec(fa.position, fb.position);
        blendVec(fa.supportPoint, fb.supportPoint);
        blendVec(fa.desiredPoint, fb.desiredPoint);
        blendVec(fa.desiredWorldPoint, fb.desiredWorldPoint);
        blendVec(fa.groundNormal, fb.groundNormal);
        fa.groundStatus = useB ? fb.groundStatus : fa.groundStatus;
        fa.terrainSampleValid = useB ? fb.terrainSampleValid : fa.terrainSampleValid;
        fa.terrainDirectSample = useB ? fb.terrainDirectSample : fa.terrainDirectSample;
        fa.terrainContact = useB ? fb.terrainContact : fa.terrainContact;
        fa.unreachable = useB ? fb.unreachable : fa.unreachable;
        fa.rotation = nlerpQuat(fa.rotation, fb.rotation, t);
    }

    for (int i = 0; i < kWildlifeMaxWingPairs * 2; ++i) {
        WildlifeWingPose& wa = a.wings[i];
        const WildlifeWingPose& wb = b.wings[i];
        wa.valid = wb.valid;
        wa.extension = glm::mix(wa.extension, wb.extension, t);
        wa.flapDeg = glm::mix(wa.flapDeg, wb.flapDeg, t);
        blendVec(wa.root, wb.root);
        blendVec(wa.mid, wb.mid);
        blendVec(wa.tip, wb.tip);
        wa.rotation = nlerpQuat(wa.rotation, wb.rotation, t);
    }

    // Blend joint local transforms and re-propagate world transforms so the
    // parent-child composition invariant holds for blended poses.
    const std::uint8_t count = std::min(a.jointCount, b.jointCount);
    a.jointCount = count;
    for (std::uint8_t i = 0; i < count; ++i) {
        WildlifeJoint& ja = a.joints[i];
        const WildlifeJoint& jb = b.joints[i];
        ja.localRotation = nlerpQuat(ja.localRotation, jb.localRotation, t);
        ja.localTranslation = glm::mix(ja.localTranslation,
                                       jb.localTranslation, t);
        ja.active = ja.active || jb.active;
        WildlifeTransform world;
        world.rotation = ja.localRotation;
        world.translation = ja.localTranslation;
        if (ja.parent != kWildlifePoseNoParent && ja.parent < i) {
            const WildlifeTransform parent = transformFromJoint(a.joints[ja.parent]);
            world = wildlifeTransformCompose(parent, world);
        }
        ja.worldRotation = world.rotation;
        ja.worldTranslation = world.translation;
    }

    a.bodyBobMeters = glm::mix(a.bodyBobMeters, b.bodyBobMeters, t);
    a.bodyPitchDeg = glm::mix(a.bodyPitchDeg, b.bodyPitchDeg, t);
    a.bodyRollDeg = glm::mix(a.bodyRollDeg, b.bodyRollDeg, t);
    a.contactSolved = t >= 0.5f ? b.contactSolved : a.contactSolved;
    a.terrainContactActive = t >= 0.5f ? b.terrainContactActive
                                       : a.terrainContactActive;
    a.supportContactCount = t >= 0.5f ? b.supportContactCount
                                      : a.supportContactCount;
    a.supportPartial = t >= 0.5f ? b.supportPartial : a.supportPartial;
    a.supportValid = t >= 0.5f ? b.supportValid : a.supportValid;
    a.supportElevationMeters = glm::mix(a.supportElevationMeters,
                                        b.supportElevationMeters, t);
    a.supportPitchDeg = glm::mix(a.supportPitchDeg, b.supportPitchDeg, t);
    a.supportRollDeg = glm::mix(a.supportRollDeg, b.supportRollDeg, t);
}

void enforceLimbLengths(WildlifeArticulatedPose& pose,
                        const WildlifeSpeciesAnatomy& anatomy, float L, float H) {
    for (std::uint8_t p = 0; p < anatomy.limbPairCount &&
                            p < kWildlifeMaxLimbPairs; ++p) {
        const WildlifeLimbPairSpec& spec = anatomy.limbs[p];
        const std::uint8_t count = std::min<std::uint8_t>(
            spec.nodeCount, kWildlifeMaxLimbNodes);
        if (count < 2u) continue;
        for (int s = 0; s < 2; ++s) {
            const std::uint8_t idx = static_cast<std::uint8_t>(p * 2u + s);
            WildlifeLimbPose& lp = pose.limbs[idx];
            if (!lp.valid || lp.nodeCount < 2u) continue;
            const float sideSign = s == 0 ? 1.0f : -1.0f;
            std::array<glm::vec3, kWildlifeMaxLimbNodes> rest{};
            for (std::uint8_t n = 0; n < count; ++n) {
                const glm::vec3& q = spec.nodes[n].position;
                rest[n] = glm::vec3(q.x * L, q.y * H, q.z * L * sideSign);
            }
            for (std::uint8_t n = 0; n + 1u < lp.nodeCount; ++n) {
                const float restLen = glm::length(rest[n + 1u] - rest[n]);
                if (!(restLen > 1.0e-4f)) continue;
                const glm::vec3 cur = lp.nodes[n + 1u] - lp.nodes[n];
                const glm::vec3 dir = safeNormalize(
                    cur, safeNormalize(rest[n + 1u] - rest[n],
                                       glm::vec3(0.0f, -1.0f, 0.0f)));
                lp.nodes[n + 1u] = lp.nodes[n] + dir * restLen;
            }
            WildlifeFootPose& fp = pose.feet[idx];
            if (fp.valid) fp.position = lp.nodes[lp.nodeCount - 1u];
        }
    }
}

} // namespace

WildlifeArticulatedPose WildlifePoseSolver::solve(
    const WildlifePoseInput& input, const WildlifeGaitSelection& selection,
    const WildlifeSpeciesAnatomy& anatomy, int lod,
    const WildlifeGroundProvider* groundProvider,
    WildlifePoseSolveStats* stats) {
    if (stats) *stats = WildlifePoseSolveStats{};
    const int clampedLod = std::clamp(lod, 0, 2);
    const float grazeW = input.grazing ? 1.0f : 0.0f;
    const float alertW = input.alert ? (input.escaping ? 0.5f : 1.0f) : 0.0f;
    const bool postureActive = grazeW > 0.0f || alertW > 0.0f;
    const bool anyActiveMode = selection.activeModeCount > 0u &&
                               (1.0f - selection.idleWeight) > 1.0e-5f;

    if (!anyActiveMode && !postureActive) {
        WildlifeArticulatedPose rest;
        rest.active = false;
        rest.lod = static_cast<std::uint8_t>(clampedLod);
        rest.gaitFamily = WildlifeGaitFamily::Idle;
        rest.blendFamily = WildlifeGaitFamily::Idle;
        rest.phaseRad = selection.phaseRad;
        rest.cycleFraction = selection.cycleFraction;
        rest.speedNorm = selection.speedNorm;
        rest.flightWeight = input.flightWeight;
        rest.gaitWeight = 0.0f;
        rest.idleWeight = 1.0f;
        rest.legacyResting = input.legacyResting;
        rest.legacyGrazing = input.legacyGrazing;
        rest.legacyAlert = input.legacyAlert;
        rest.legacyFlying = input.legacyFlying;
        rest.legacyLocomotionPhase = input.legacyLocomotionPhase;
        rest.legacyGaitAmplitude = input.legacyGaitAmplitude;
        return rest;
    }

    WildlifeArticulatedPose accum;
    float accumWeight = 0.0f;
    GroundQueryCache sharedQueryCache;
    sharedQueryCache.provider = groundProvider;
    sharedQueryCache.stats = stats;
    bool hasAccum = false;
    if (selection.idleWeight > 1.0e-5f || !anyActiveMode) {
        accum = solveSingleMode(input, selection, anatomy,
                                WildlifeGaitFamily::Idle, 255u, true,
                                clampedLod, groundProvider, stats,
                                &sharedQueryCache);
        accumWeight = std::max(selection.idleWeight, 0.0f);
        if (!anyActiveMode) accumWeight = 1.0f;
        hasAccum = true;
    }
    for (std::uint8_t i = 0; i < selection.activeModeCount &&
                            i < kWildlifePoseMaxActiveModes; ++i) {
        const float w = selection.weights[i];
        if (w <= 1.0e-5f) continue;
        WildlifeArticulatedPose modePose = solveSingleMode(
            input, selection, anatomy, selection.families[i],
            selection.modeIndices[i], false, clampedLod, groundProvider,
            stats, &sharedQueryCache);
        if (!hasAccum) {
            accum = modePose;
            accumWeight = w;
            hasAccum = true;
        } else {
            const float total = accumWeight + w;
            const float blend = total > 1.0e-5f ? w / total : 0.0f;
            blendPose(accum, modePose, blend);
            accumWeight = total;
        }
    }
    if (!hasAccum) {
        // Degenerate selection fallback to rest.
        WildlifeArticulatedPose rest;
        rest.active = false;
        rest.lod = static_cast<std::uint8_t>(clampedLod);
        rest.gaitFamily = WildlifeGaitFamily::Idle;
        rest.legacyResting = input.legacyResting;
        rest.legacyGrazing = input.legacyGrazing;
        rest.legacyAlert = input.legacyAlert;
        rest.legacyFlying = input.legacyFlying;
        rest.legacyGaitAmplitude = input.legacyGaitAmplitude;
        rest.legacyLocomotionPhase = input.legacyLocomotionPhase;
        return rest;
    }

    WildlifeArticulatedPose& out = accum;
    out.active = true;
    out.lod = static_cast<std::uint8_t>(clampedLod);
    out.gaitFamily = selection.activeModeCount > 0u
        ? selection.families[0] : WildlifeGaitFamily::Idle;
    out.blendFamily = selection.activeModeCount > 1u
        ? selection.families[1] : WildlifeGaitFamily::Idle;
    if (selection.activeModeCount > 1u) {
        const float wsum = selection.weights[0] + selection.weights[1];
        out.gaitBlend = wsum > 1.0e-6f ? selection.weights[1] / wsum : 0.0f;
    } else {
        out.gaitBlend = 0.0f;
    }
    out.gaitWeight = std::clamp(1.0f - selection.idleWeight, 0.0f, 1.0f);
    out.idleWeight = selection.idleWeight;
    out.phaseRad = selection.phaseRad;
    out.cycleFraction = selection.cycleFraction;
    out.speedNorm = selection.speedNorm;
    out.flightWeight = selection.flightWeight;
    out.gaitStrength = selection.gaitStrength;
    out.postureGrazing = grazeW;
    out.postureAlert = alertW;
    out.legacyResting = input.legacyResting;
    out.legacyGrazing = input.legacyGrazing;
    out.legacyAlert = input.legacyAlert;
    out.legacyFlying = input.legacyFlying;
    out.legacyLocomotionPhase = input.legacyLocomotionPhase;
    out.legacyGaitAmplitude = input.legacyGaitAmplitude;
    enforceLimbLengths(out, anatomy, input.bodyLengthMeters,
                       input.bodyHeightMeters);
    // Recompute stance/swing counts and contact flag from final feet.
    out.stanceFootCount = 0u;
    out.swingFootCount = 0u;
    bool anyContactSolved = false;
    for (int i = 0; i < kWildlifeMaxLimbPairs * 2; ++i) {
        const WildlifeFootPose& f = out.feet[i];
        if (!f.valid) continue;
        if (f.stance) ++out.stanceFootCount;
        if (f.swing) ++out.swingFootCount;
        if (f.contactSolved) anyContactSolved = true;
    }
    out.contactSolved = anyContactSolved && clampedLod < 2;
    return out;
}
