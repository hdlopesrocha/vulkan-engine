#include "src/geometry/character/CharacterSdfModel.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <set>
#include <tuple>
#include <utility>

#include <glm/gtc/quaternion.hpp>

#include "src/geometry/character/CharacterSdfGpuBvhNode.hpp"
#include "src/geometry/character/CharacterSdfGpuGroup.hpp"
#include "src/geometry/character/CharacterSdfGpuPrimitive.hpp"
#include "src/geometry/character/CharacterSdfGpuSweepSegment.hpp"
#include "src/geometry/character/CharacterGeometryTemplate.hpp"
#include "src/geometry/character/CharacterPrimitiveKind.hpp"

namespace {

constexpr float kInf = 1.0e30f;
constexpr int kTraversalStack = 64;
constexpr size_t kMaxSweepSamples = 32;

float clampBevel(float bevel, const glm::vec3& halfExtents) {
    const float maxBevel = std::max(0.0f, std::min(halfExtents.x,
                                        std::min(halfExtents.y,
                                                 halfExtents.z)) * 0.95f);
    if (!std::isfinite(bevel)) return 0.0f;
    return std::clamp(bevel, 0.0f, maxBevel);
}

float smoothMinDistance(float a, float b, float blendRadius) {
    if (!(blendRadius > 1.0e-6f)) return std::min(a, b);
    const float h = std::clamp(0.5f + 0.5f * (b - a) / blendRadius, 0.0f,
                               1.0f);
    return glm::mix(b, a, h) - blendRadius * h * (1.0f - h);
}

void sanitizePrimitive(CharacterPrimitive& p, float blendScale) {
    p.center = glm::vec3(
        std::isfinite(p.center.x) ? p.center.x : 0.0f,
        std::isfinite(p.center.y) ? p.center.y : 0.0f,
        std::isfinite(p.center.z) ? p.center.z : 0.0f);
    if (glm::dot(p.rotation, p.rotation) < 1.0e-12f)
        p.rotation = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    p.rotation = glm::normalize(p.rotation);
    for (int i = 0; i < 3; ++i) {
        if (!std::isfinite(p.radii[i]) || p.radii[i] <= 0.0f)
            p.radii[i] = 0.01f;
    }
    if (p.kind == CharacterPrimitiveKind::Sphere) {
        p.radii.y = p.radii.x;
        p.radii.z = p.radii.x;
        p.bevel = 0.0f;
    } else if (p.kind == CharacterPrimitiveKind::TaperedCapsule) {
        p.radii.z = std::max(p.radii.z, 0.005f);
        p.bevel = 0.0f;
    } else if (p.kind == CharacterPrimitiveKind::RoundedBox) {
        p.bevel = clampBevel(p.bevel, p.radii);
    } else if (p.kind == CharacterPrimitiveKind::SweptTube) {
        p.bevel = 0.0f;
        if (p.sweep.size() > kMaxSweepSamples)
            p.sweep.resize(kMaxSweepSamples);
        for (CharacterSweepSample& sample : p.sweep) {
            sample.position = glm::vec3(
                std::isfinite(sample.position.x) ? sample.position.x : 0.0f,
                std::isfinite(sample.position.y) ? sample.position.y : 0.0f,
                std::isfinite(sample.position.z) ? sample.position.z : 0.0f);
            if (!std::isfinite(sample.radii.x) || sample.radii.x <= 0.0f)
                sample.radii.x = 0.004f;
            if (!std::isfinite(sample.radii.y) || sample.radii.y <= 0.0f)
                sample.radii.y = 0.004f;
            if (!std::isfinite(sample.normal.x) ||
                !std::isfinite(sample.normal.y) ||
                !std::isfinite(sample.normal.z))
                sample.normal = glm::vec3(0.0f);
        }
        if (p.sweep.empty()) p.kind = CharacterPrimitiveKind::Ellipsoid;
    } else if (p.kind == CharacterPrimitiveKind::CurvedPlate) {
        p.sweep.clear();
        p.curvature.x = std::isfinite(p.curvature.x)
            ? std::clamp(p.curvature.x, 0.0f, 0.45f) : 0.0f;
        p.curvature.y = std::isfinite(p.curvature.y)
            ? std::clamp(p.curvature.y, 0.0f, 0.35f) : 0.0f;
        p.bevel = clampBevel(p.bevel, p.radii);
    } else {
        p.bevel = 0.0f;
    }
    if (!std::isfinite(p.profilePower)) p.profilePower = 2.0f;
    p.profilePower = std::clamp(p.profilePower, 2.0f, 4.0f);
    if (!std::isfinite(p.sweepCapScale)) p.sweepCapScale = 1.0f;
    p.sweepCapScale = std::clamp(p.sweepCapScale, 0.05f, 1.5f);
    if (p.kind == CharacterPrimitiveKind::CurvedPlate) {
        p.profilePower = std::clamp(p.profilePower, 2.0f, 4.0f);
        p.sweepCapScale = std::clamp(p.sweepCapScale, 0.45f, 1.10f);
    } else if (p.kind != CharacterPrimitiveKind::SweptTube) {
        p.profilePower = 2.0f;
        p.sweepCapScale = 1.0f;
    }
    if (!std::isfinite(p.blendRadius) || p.blendRadius < 0.0f)
        p.blendRadius = 0.0f;
    if (!std::isfinite(blendScale) || blendScale < 0.0f) blendScale = 1.0f;
    p.blendRadius = std::min(p.blendRadius * blendScale, 0.25f);
    if (static_cast<uint32_t>(p.layer) >= kAnatomicalLayerCount)
        p.layer = AnatomicalLayer::SkinDermis;
    if (static_cast<uint32_t>(p.style) >= kCharacterMaterialStyleCount)
        p.style = CharacterMaterialStyle::Skin;
    if (static_cast<uint32_t>(p.bone) >= kCharacterBoneCount)
        p.bone = CharacterBoneId::Root;
    if (static_cast<uint32_t>(p.region) >= kCharacterRegionCount)
        p.region = CharacterRegion::Head;
    if (p.depthLayer > 3u) p.depthLayer = 0u;
}

glm::vec3 perpendicularAxis(const glm::vec3& tangent) {
    const glm::vec3 ref = std::abs(tangent.y) < 0.9f
        ? glm::vec3(0.0f, 1.0f, 0.0f) : glm::vec3(1.0f, 0.0f, 0.0f);
    const glm::vec3 u = glm::cross(tangent, ref);
    const float len = glm::length(u);
    return len > 1.0e-6f ? u / len : glm::vec3(1.0f, 0.0f, 0.0f);
}

glm::vec3 sweepUpAt(const glm::vec3& rawNormal, const glm::vec3& tangent) {
    glm::vec3 ref = rawNormal;
    const float refLen = glm::length(ref);
    glm::vec3 up = perpendicularAxis(tangent);
    if (refLen > 1.0e-8f && std::isfinite(refLen)) {
        ref /= refLen;
        const glm::vec3 projected = ref - tangent * glm::dot(ref, tangent);
        const float plen = glm::length(projected);
        if (plen > 1.0e-6f) up = projected / plen;
    }
    return up;
}

struct RawSegment {
    glm::vec3 a{0.0f};
    glm::vec3 b{0.0f};
    glm::vec3 upA{0.0f, 0.0f, 1.0f};
    glm::vec3 upB{0.0f, 0.0f, 1.0f};
    float aWidth = 0.0f;
    float aThickness = 0.0f;
    float bWidth = 0.0f;
    float bThickness = 0.0f;
};

struct RawPrimitive {
    uint32_t kind = 0u;
    uint32_t style = 0u;
    uint32_t layer = 0u;
    uint32_t region = 0u;
    uint32_t surfaceGroup = 0u;
    uint32_t surfaceSubId = 0u;
    glm::vec3 center{0.0f};
    glm::quat rotation{1.0f, 0.0f, 0.0f, 0.0f};
    glm::vec3 radii{0.1f, 0.1f, 0.1f};
    float blendRadius = 0.0f;
    float bevel = 0.0f;
    float profilePower = 2.0f;
    float sweepCapScale = 1.0f;
    glm::vec2 curvature{0.0f, 0.0f};
    uint32_t sweepOffset = 0u;
    uint32_t sweepCount = 0u;
    glm::vec3 boundsMin{0.0f};
    glm::vec3 boundsMax{0.0f};
    float cullSlope = 1.0f;
    float minValue = -0.01f;
    float boundRadius = 0.1f;
    uint32_t originalIndex = 0u;
    bool subtractive = false;
};

// Task 02: the packed group metadata stores the cut count in 8 bits and the
// PRIMITIVE index range (cutStart < 65536) leaves ample room. Raise the static
// per-domain cap from 8 to 32 so the continuous craniofacial domain can carry
// orbits, nasal cavity, foramen magnum, foramina and temporal recesses without
// splitting the shared kSkullBone smooth shell. Existing domains with <= 8
// cuts keep the exact same evaluation cost (the shader loop breaks at nCuts).
constexpr uint32_t kMaxGpuCsgCutsPerDomain = 32u;

float smoothMaxDistance(float a, float b, float blendRadius) {
    return -smoothMinDistance(-a, -b, blendRadius);
}

float evaluateSweptSegmentsRaw(const RawSegment* segments, uint32_t count,
                               const glm::vec3& q, float profilePower,
                               float sweepCapScale) {
    if (count == 0u) return glm::length(q) - 0.001f;
    float best = kInf;
    for (uint32_t i = 0u; i < count; ++i) {
        const RawSegment& s = segments[i];
        const glm::vec3 ab = s.b - s.a;
        const float l2 = glm::dot(ab, ab);
        if (l2 < 1.0e-12f) {
            const float r = std::max(std::min(s.aWidth, s.aThickness),
                                     5.0e-6f);
            const float d = glm::length(q - s.a) - r;
            best = best >= 1.0e29f ? d
                                   : smoothMinDistance(best, d, 0.35f * r);
            continue;
        }
        const glm::vec3 tangent = ab * glm::inversesqrt(l2);
        const float t = std::clamp(glm::dot(q - s.a, ab) / l2, 0.0f, 1.0f);
        const glm::vec3 v = q - (s.a + ab * t);
        glm::vec3 up = glm::mix(s.upA, s.upB, t);
        const float ul2 = glm::dot(up, up);
        if (ul2 > 1.0e-12f) up *= glm::inversesqrt(ul2);
        else up = glm::vec3(0.0f, 0.0f, 1.0f);
        const glm::vec3 side = glm::cross(tangent, up);
        const float ra = std::max(glm::mix(std::max(s.aWidth, 5.0e-6f),
                                           std::max(s.bWidth, 5.0e-6f), t),
                                  5.0e-6f);
        const float rb = std::max(glm::mix(std::max(s.aThickness, 5.0e-6f),
                                           std::max(s.bThickness, 5.0e-6f), t),
                                  5.0e-6f);
        const float cap = std::min(ra, rb);
        const float x = glm::dot(v, side);
        const float y = glm::dot(v, up);
        const float z = glm::dot(v, tangent);
        const float ux = std::abs(x) / ra;
        const float uy = std::abs(y) / rb;
        float cross = std::sqrt(ux * ux + uy * uy);
        if (profilePower > 2.001f) {
            cross = std::pow(std::pow(ux, profilePower) +
                             std::pow(uy, profilePower),
                             1.0f / profilePower);
        }
        const float capZ = std::max(cap * sweepCapScale, 5.0e-6f);
        const float uz = z / capZ;
        const float k0 = std::sqrt(cross * cross + uz * uz);
        // Conservative 1-Lipschitz swept metric: clamp the distance scale to
        // the smallest semi-axis (cross-section or flattened cap) and apply
        // bounded taper-aware rational compression so the field never
        // overestimates distance for sphere tracing or culling while
        // preserving the superellipse/rounded-cap zero surface.
        const float radial = std::min(cap, capZ);
        const float dRaw = (k0 - 1.0f) * radial;
        const float taperSlope =
            std::max(std::abs(s.bWidth - s.aWidth),
                     std::abs(s.bThickness - s.aThickness)) *
            glm::inversesqrt(l2);
        const float taperK = taperSlope / std::max(radial, 1.0e-6f);
        const float d = dRaw /
            (1.0f + std::min(std::max(taperK * dRaw, 0.0f), 0.25f));
        best = best >= 1.0e29f ? d : std::min(best, d);
    }
    return best;
}

std::vector<RawSegment> bakeSweepSegments(
    const std::vector<CharacterSweepSample>& samples) {
    std::vector<RawSegment> out;
    if (samples.empty()) return out;
    if (samples.size() == 1u) {
        const CharacterSweepSample& s = samples[0];
        RawSegment seg;
        seg.a = seg.b = s.position;
        seg.aWidth = seg.bWidth = s.radii.x;
        seg.aThickness = seg.bThickness = s.radii.y;
        seg.upA = seg.upB = glm::vec3(0.0f, 0.0f, 1.0f);
        out.push_back(seg);
        return out;
    }
    out.reserve(samples.size() - 1u);
    for (size_t i = 0u; i + 1u < samples.size(); ++i) {
        const glm::vec3 a = samples[i].position;
        const glm::vec3 b = samples[i + 1u].position;
        RawSegment seg;
        seg.a = a;
        seg.b = b;
        seg.aWidth = samples[i].radii.x;
        seg.aThickness = samples[i].radii.y;
        seg.bWidth = samples[i + 1u].radii.x;
        seg.bThickness = samples[i + 1u].radii.y;
        const glm::vec3 ab = b - a;
        const float l2 = glm::dot(ab, ab);
        if (l2 < 1.0e-12f) {
            seg.upA = seg.upB = glm::vec3(0.0f, 0.0f, 1.0f);
            out.push_back(seg);
            continue;
        }
        const glm::vec3 tangent = ab / std::sqrt(l2);
        glm::vec3 t0 = tangent;
        glm::vec3 t1 = tangent;
        if (i > 0u) {
            const glm::vec3 combined = (a - samples[i - 1u].position) + ab;
            const float clen = glm::length(combined);
            if (clen > 1.0e-7f) t0 = combined / clen;
        }
        if (i + 2u < samples.size()) {
            const glm::vec3 combined = ab + (samples[i + 2u].position - b);
            const float clen = glm::length(combined);
            if (clen > 1.0e-7f) t1 = combined / clen;
        }
        const glm::vec3 rawA = sweepUpAt(samples[i].normal, t0);
        const glm::vec3 rawB = sweepUpAt(samples[i + 1u].normal, t1);
        auto projectNormalize = [&](const glm::vec3& raw) {
            glm::vec3 u = raw - tangent * glm::dot(raw, tangent);
            const float len = glm::length(u);
            if (len > 1.0e-6f) return u / len;
            return perpendicularAxis(tangent);
        };
        glm::vec3 upA = projectNormalize(rawA);
        glm::vec3 upB = projectNormalize(rawB);
        if (glm::dot(upA, upB) < -0.95f) upB = upA;
        seg.upA = upA;
        seg.upB = upB;
        out.push_back(seg);
    }
    return out;
}

// Mirrors CharacterGeometryTemplate::evaluateCurvedPlate and the GLSL
// rmCharSdCurvedPlate implementation exactly (CPU/GPU parity).
float evaluateCurvedPlateRaw(const RawPrimitive& p, const glm::vec3& q) {
    const float W = std::max(p.radii.x, 1.0e-4f);
    const float L = std::max(p.radii.y, 1.0e-4f);
    const float H = std::max(p.radii.z, 1.0e-5f);
    const float ct = std::clamp(p.curvature.x, 0.0f, 0.45f);
    const float cl = std::clamp(p.curvature.y, 0.0f, 0.35f);
    const float power = std::clamp(p.profilePower, 2.0f, 4.0f);
    const float taper = std::clamp(p.sweepCapScale, 0.45f, 1.10f);
    const float yn = q.y / L;
    const float taperT = std::clamp((yn + 0.10f) / 0.95f, 0.0f, 1.0f);
    const float taperBlend = taperT * taperT * (3.0f - 2.0f * taperT);
    const float halfWidthAtY = W * glm::mix(1.0f, taper, taperBlend);
    const float ux = std::abs(q.x) / std::max(halfWidthAtY, 1.0e-5f);
    const float uy = std::abs(q.y) / L;
    const float rp = std::pow(
        std::pow(ux, power) + std::pow(uy, power), 1.0f / power);
    const float planScale =
        std::min(W, L) * std::pow(2.0f, 0.5f - 1.0f / power) * 0.82f;
    const float dPlan = (rp - 1.0f) * planScale;
    const float zMid = -(ct / W) * q.x * q.x - (cl / L) * q.y * q.y;
    const float vn = std::clamp(yn, -1.5f, 1.5f);
    const float freeBlend = std::clamp((vn - 0.45f) / 0.55f, 0.0f, 1.0f);
    const float freeT = freeBlend * freeBlend * (3.0f - 2.0f * freeBlend);
    const float rootBlend = std::clamp((vn + 1.0f) / 0.8f, 0.0f, 1.0f);
    const float rootT = rootBlend * rootBlend * (3.0f - 2.0f * rootBlend);
    const float thickProfile = glm::mix(1.0f, 0.72f, freeT) *
                               glm::mix(0.92f, 1.04f, rootT);
    const float halfTh = H * thickProfile;
    const float slopeX = (2.0f * ct / W) * q.x;
    const float slopeY = (2.0f * cl / L) * q.y;
    const float zScale = 0.86f /
        std::sqrt(1.0f + slopeX * slopeX + slopeY * slopeY);
    const float dThick = (std::abs(q.z - zMid) - halfTh) * zScale;
    const float edgeR = std::clamp(p.bevel, 0.0f,
                                   std::min(std::min(W, L), H) * 0.85f);
    const float r = std::min(edgeR, H * 0.55f);
    const float a = dPlan + r;
    const float b = dThick + r;
    const float rounded =
        glm::length(glm::vec2(std::max(a, 0.0f), std::max(b, 0.0f))) +
        std::min(std::max(a, b), 0.0f) - r;
    return rounded * 0.90f;
}

float evaluatePrimitiveRaw(const RawPrimitive& p, const RawSegment* segments,
                           const glm::vec3& localPoint) {
    const glm::quat inv = glm::conjugate(glm::normalize(p.rotation));
    const glm::vec3 q = inv * (localPoint - p.center);
    if (p.kind == static_cast<uint32_t>(CharacterPrimitiveKind::Sphere))
        return glm::length(q) - p.radii.x;
    if (p.kind == static_cast<uint32_t>(CharacterPrimitiveKind::Ellipsoid)) {
        const glm::vec3 safe(std::max(p.radii.x, 1.0e-5f),
                             std::max(p.radii.y, 1.0e-5f),
                             std::max(p.radii.z, 1.0e-5f));
        const float minR = std::min(safe.x, std::min(safe.y, safe.z));
        const float k0 = glm::length(q / safe);
        const float k1 = glm::length(q / (safe * safe));
        const float s = k1 > 1.0e-9f ? k0 / k1 : minR;
        const float t = std::clamp((k0 - 0.35f) / 0.50f, 0.0f, 1.0f);
        const float w = t * t * (3.0f - 2.0f * t);
        return (k0 - 1.0f) * glm::mix(minR, s, w);
    }
    if (p.kind == static_cast<uint32_t>(CharacterPrimitiveKind::RoundedBox)) {
        const glm::vec3 half(std::max(p.radii.x, 1.0e-5f),
                             std::max(p.radii.y, 1.0e-5f),
                             std::max(p.radii.z, 1.0e-5f));
        const float bevel = clampBevel(p.bevel, half);
        const glm::vec3 inner = half - glm::vec3(bevel);
        const glm::vec3 d = glm::abs(q) - inner;
        return glm::length(glm::max(d, glm::vec3(0.0f))) +
               std::min(std::max(d.x, std::max(d.y, d.z)), 0.0f) - bevel;
    }
    if (p.kind == static_cast<uint32_t>(CharacterPrimitiveKind::SweptTube))
        return evaluateSweptSegmentsRaw(segments, p.sweepCount, q, p.profilePower, p.sweepCapScale);
    if (p.kind == static_cast<uint32_t>(CharacterPrimitiveKind::CurvedPlate))
        return evaluateCurvedPlateRaw(p, q);
    // TaperedCapsule / round cone (exact Inigo Quilez distance).
    const float halfLength = std::max(p.radii.z, 1.0e-4f);
    const float r1 = p.radii.x;
    const float r2 = p.radii.y;
    const glm::vec3 a(0.0f, -halfLength, 0.0f);
    const glm::vec3 b(0.0f, halfLength, 0.0f);
    const glm::vec3 pa = q - a;
    const glm::vec3 ba = b - a;
    const float l2 = glm::dot(ba, ba);
    const float rr = r1 - r2;
    const float a2 = l2 - rr * rr;
    const float il2 = 1.0f / l2;
    const float y = glm::dot(pa, ba);
    const float z = y - l2;
    const glm::vec3 xv = pa * l2 - ba * y;
    const float x2 = glm::dot(xv, xv);
    const float y2 = y * y * l2;
    const float z2 = z * z * l2;
    const float k = std::copysign(rr * rr * x2, rr);
    if (std::copysign(a2 * z2, z) > k)
        return std::sqrt(x2 + z2) * il2 - r2;
    if (std::copysign(a2 * y2, y) < k)
        return std::sqrt(x2 + y2) * il2 - r1;
    return (std::sqrt(std::max(0.0f, x2 * a2 * il2)) + y * rr) * il2 - r1;
}

float pointBoxDistance(const glm::vec3& p, const glm::vec3& mn,
                       const glm::vec3& mx) {
    const glm::vec3 d = glm::max(glm::max(mn - p, p - mx), glm::vec3(0.0f));
    return glm::length(d);
}

float cullSlopeFor(const CharacterPrimitive& p) {
    if (p.kind == CharacterPrimitiveKind::Ellipsoid) {
        const float lo = std::min(p.radii.x, std::min(p.radii.y, p.radii.z));
        const float hi = std::max(p.radii.x, std::max(p.radii.y, p.radii.z));
        // Minimum directional growth slope of the first-order ellipsoid
        // distance along a ray from the centre: min over axis pairs of
        // 2*r_i*r_j/(r_i^2+r_j^2), attained by the extreme pair.
        const float l2 = lo * lo;
        const float h2 = hi * hi;
        return std::max(2.0f * lo * hi / std::max(l2 + h2, 1.0e-10f),
                        1.0e-4f);
    }
    if (p.kind == CharacterPrimitiveKind::SweptTube && !p.sweep.empty()) {
        float slope = 1.0f;
        for (const CharacterSweepSample& s : p.sweep) {
            const float lo = std::min(s.radii.x, s.radii.y);
            const float hi = std::max(s.radii.x, s.radii.y);
            slope = std::min(slope, lo / std::max(hi, 1.0e-5f));
        }
        const float power = std::clamp(p.profilePower, 2.0f, 4.0f);
        if (power > 2.001f) {
            // ||z||_2 <= 2^(1/2 - 1/p) ||z||_p for 2D cross-sections.
            slope /= std::pow(2.0f, 0.5f - 1.0f / power);
        }
        slope *= std::min(1.0f, std::clamp(p.sweepCapScale, 0.05f, 1.5f));
        // Far-field taper-aware rational compression already divides the
        // swept metric by up to 1.25; include that in the BVH lower-bound
        // slope so anisotropic thin/tapered sweeps are never over-pruned.
        slope *= 0.80f;
        return std::max(slope, 1.0e-4f);
    }
    if (p.kind == CharacterPrimitiveKind::CurvedPlate) {
        // The curved-plate field is scaled by 0.90 and its plan-form metric
        // grows with the smaller plan dimension (or the shorter axis when
        // elongated); the thickness gradient is bounded by zScale <= 0.86.
        // Using a fixed 0.78 could overestimate the lower bound for
        // elongated/thin plates and let BVH pruning skip the nearest
        // primitive (returning kInf in sparse domains). Keep a conservative
        // min-bound covering both plan axes and the thickness axis.
        const float W = std::max(p.radii.x, 1.0e-4f);
        const float L = std::max(p.radii.y, 1.0e-4f);
        const float power = std::clamp(p.profilePower, 2.0f, 4.0f);
        const float planScale =
            std::min(W, L) * std::pow(2.0f, 0.5f - 1.0f / power) * 0.82f;
        const float planSlope =
            0.90f * planScale / std::max(W, L) * 0.75f;
        return std::clamp(std::min(planSlope, 0.70f), 0.05f, 0.70f);
    }
    return 1.0f;
}

float minFieldValueFor(const CharacterPrimitive& p) {
    if (p.kind == CharacterPrimitiveKind::Sphere) return -p.radii.x;
    if (p.kind == CharacterPrimitiveKind::TaperedCapsule)
        return -std::max(p.radii.x, p.radii.y);
    if (p.kind == CharacterPrimitiveKind::Ellipsoid)
        return -std::max(p.radii.x, std::max(p.radii.y, p.radii.z));
    if (p.kind == CharacterPrimitiveKind::RoundedBox)
        return -std::min(p.radii.x, std::min(p.radii.y, p.radii.z));
    if (p.kind == CharacterPrimitiveKind::SweptTube) {
        float rmax = 0.0f;
        for (const CharacterSweepSample& sample : p.sweep)
            rmax = std::max(rmax, std::max(sample.radii.x, sample.radii.y));
        return -std::max(rmax, 0.001f);
    }
    if (p.kind == CharacterPrimitiveKind::CurvedPlate)
        return -std::max(p.radii.z * 1.20f, std::max(p.bevel, 1.0e-4f));
    return -0.01f;
}

float boundRadiusFor(const CharacterPrimitive& p) {
    if (p.kind == CharacterPrimitiveKind::Sphere)
        return std::max(p.radii.x, 1.0e-4f);
    if (p.kind == CharacterPrimitiveKind::TaperedCapsule)
        return std::max(p.radii.z, 1.0e-4f) +
               std::max(std::max(p.radii.x, p.radii.y), 1.0e-4f);
    if (p.kind == CharacterPrimitiveKind::Ellipsoid)
        return std::max(p.radii.x, std::max(p.radii.y, p.radii.z));
    if (p.kind == CharacterPrimitiveKind::RoundedBox)
        return glm::length(glm::max(p.radii, glm::vec3(1.0e-4f)));
    if (p.kind == CharacterPrimitiveKind::SweptTube) {
        float maxDist = 0.0f;
        float maxRadius = 0.0f;
        for (const CharacterSweepSample& s : p.sweep) {
            maxDist = std::max(maxDist, glm::length(s.position));
            maxRadius = std::max(maxRadius,
                std::max(std::max(s.radii.x, s.radii.y), 1.0e-4f));
        }
        return maxDist + maxRadius;
    }
    if (p.kind == CharacterPrimitiveKind::CurvedPlate) {
        const float W = std::max(p.radii.x, 1.0e-4f);
        const float L = std::max(p.radii.y, 1.0e-4f);
        const float H = std::max(p.radii.z, 1.0e-5f);
        const float ct = std::clamp(p.curvature.x, 0.0f, 0.45f);
        const float cl = std::clamp(p.curvature.y, 0.0f, 0.35f);
        const float zMin = -(ct * W + cl * L) - H * 1.10f;
        return glm::length(glm::vec3(W, L, std::max(H * 1.10f, -zMin)));
    }
    return 0.1f;
}

}  // namespace

CharacterSdfGpuBvhNode makeNode(const glm::vec3& mn, const glm::vec3& mx,
                                uint32_t left, uint32_t right,
                                uint32_t start, uint32_t count, float maxBlend,
                                float minCull, float minValue) {
    CharacterSdfGpuBvhNode node;
    node.minStart = glm::vec4(mn, static_cast<float>(start));
    node.maxCount = glm::vec4(mx, static_cast<float>(count));
    node.childrenStats = glm::vec4(static_cast<float>(left),
                                   static_cast<float>(right), maxBlend,
                                   minCull);
    node.minValueReserved = glm::vec4(minValue, 0.0f, 0.0f, 0.0f);
    return node;
}

uint32_t buildPrimitiveTree(std::vector<RawPrimitive>& prims,
                            std::vector<CharacterSdfGpuBvhNode>& nodes,
                            uint32_t begin, uint32_t end,
                            uint32_t globalPrimStart) {
    const uint32_t nodeIndex = static_cast<uint32_t>(nodes.size());
    nodes.push_back(CharacterSdfGpuBvhNode{});
    glm::vec3 mn(kInf);
    glm::vec3 mx(-kInf);
    float maxBlend = 0.0f;
    float minCull = 1.0f;
    float minValue = 0.0f;
    for (uint32_t i = begin; i < end; ++i) {
        const RawPrimitive& p = prims[i];
        mn = glm::min(mn, p.boundsMin);
        mx = glm::max(mx, p.boundsMax);
        maxBlend = std::max(maxBlend, p.blendRadius);
        minCull = std::min(minCull, p.cullSlope);
        minValue = std::min(minValue, p.minValue);
    }
    const uint32_t count = end - begin;
    if (count <= 4u) {
        nodes[nodeIndex] = makeNode(mn, mx, 0u, 0u, globalPrimStart + begin,
                                    count, maxBlend, minCull, minValue);
        return nodeIndex;
    }
    const glm::vec3 extent = mx - mn;
    const uint32_t axis = (extent.x >= extent.y && extent.x >= extent.z)
        ? 0u : (extent.y >= extent.z ? 1u : 2u);
    std::stable_sort(prims.begin() + static_cast<std::ptrdiff_t>(begin),
                     prims.begin() + static_cast<std::ptrdiff_t>(end),
                     [axis](const RawPrimitive& a, const RawPrimitive& b) {
                         const float ca = (a.boundsMin[axis] + a.boundsMax[axis]) * 0.5f;
                         const float cb = (b.boundsMin[axis] + b.boundsMax[axis]) * 0.5f;
                         if (ca != cb) return ca < cb;
                         return a.originalIndex < b.originalIndex;
                     });
    const uint32_t mid = begin + count / 2u;
    const uint32_t left = buildPrimitiveTree(prims, nodes, begin, mid,
                                             globalPrimStart);
    const uint32_t right = buildPrimitiveTree(prims, nodes, mid, end,
                                              globalPrimStart);
    nodes[nodeIndex] = makeNode(mn, mx, left, right, 0u, 0u, maxBlend,
                                minCull, minValue);
    return nodeIndex;
}

uint32_t buildGroupTree(const std::vector<CharacterSdfGpuGroup>& groups,
                        std::vector<uint32_t>& order,
                        std::vector<CharacterSdfGpuBvhNode>& nodes,
                        uint32_t begin, uint32_t end) {
    const uint32_t nodeIndex = static_cast<uint32_t>(nodes.size());
    nodes.push_back(CharacterSdfGpuBvhNode{});
    glm::vec3 mn(kInf);
    glm::vec3 mx(-kInf);
    float maxBlend = 0.0f;
    float minCull = 1.0f;
    float minValue = 0.0f;
    for (uint32_t i = begin; i < end; ++i) {
        const CharacterSdfGpuGroup& g = groups[order[i]];
        mn = glm::min(mn, glm::vec3(g.minRoot));
        mx = glm::max(mx, glm::vec3(g.maxRegion));
        maxBlend = std::max(maxBlend, g.stats.x);
        minCull = std::min(minCull, g.stats.y);
        minValue = std::min(minValue, g.maxRegion.w);
    }
    const uint32_t count = end - begin;
    if (count == 1u) {
        nodes[nodeIndex] = makeNode(mn, mx, 0u, 0u, order[begin], 1u,
                                    maxBlend, minCull, minValue);
        return nodeIndex;
    }
    const glm::vec3 extent = mx - mn;
    const uint32_t axis = (extent.x >= extent.y && extent.x >= extent.z)
        ? 0u : (extent.y >= extent.z ? 1u : 2u);
    std::stable_sort(order.begin() + static_cast<std::ptrdiff_t>(begin),
                     order.begin() + static_cast<std::ptrdiff_t>(end),
                     [&](uint32_t a, uint32_t b) {
                         const float ca = (groups[a].minRoot[axis] +
                                           groups[a].maxRegion[axis]) * 0.5f;
                         const float cb = (groups[b].minRoot[axis] +
                                           groups[b].maxRegion[axis]) * 0.5f;
                         if (ca != cb) return ca < cb;
                         return a < b;
                     });
    const uint32_t mid = begin + count / 2u;
    const uint32_t left = buildGroupTree(groups, order, nodes, begin, mid);
    const uint32_t right = buildGroupTree(groups, order, nodes, mid, end);
    nodes[nodeIndex] = makeNode(mn, mx, left, right, 0u, 0u, maxBlend,
                                minCull, minValue);
    return nodeIndex;
}

struct EvalResult {
    float distance = kInf;
    uint32_t layer = 0u;
    uint32_t style = 0u;
    uint32_t surfaceGroup = 0u;
};

struct CharacterSdfModel::Impl {
    std::vector<RawPrimitive> primitives;
    std::vector<RawSegment> segments;
    std::vector<CharacterSdfGpuBvhNode> primitiveNodes;
    std::vector<CharacterSdfGpuGroup> groups;
    std::vector<CharacterSdfGpuBvhNode> groupNodes;
    uint32_t primitiveRoot = 0u;
    uint32_t groupRoot = 0u;
    uint32_t surfaceGroupCount = 0u;
    uint32_t truncatedCsgCutCount = 0u;
    float maxBlend = 0.0f;
    glm::vec3 boundsMin{0.0f};
    glm::vec3 boundsMax{0.0f};
    bool valid = false;

    float evaluateGroup(const CharacterSdfGpuGroup& group,
                        const glm::vec3& point,
                        CharacterSdfQueryStats* stats) const {
        const float groupMaxBlend = group.stats.x;
        const auto primitiveLowerBound = [&](const RawPrimitive& p,
                                             float& outLb) {
            const float distC = glm::length(point - p.center);
            float lb = p.minValue;
            if (p.kind == static_cast<uint32_t>(CharacterPrimitiveKind::Ellipsoid) ||
                p.kind == static_cast<uint32_t>(CharacterPrimitiveKind::SweptTube) ||
                p.kind == static_cast<uint32_t>(CharacterPrimitiveKind::CurvedPlate)) {
                const float x = distC - p.boundRadius;
                if (x > 0.0f) lb = p.cullSlope * x;
            } else {
                const float x = distC - p.boundRadius;
                lb = std::max(p.minValue, p.cullSlope * x);
            }
            outLb = lb;
            return lb;
        };
        const auto nodeLowerBound = [&](const CharacterSdfGpuBvhNode& node,
                                        float& outLb) {
            const glm::vec3 mn = glm::vec3(node.minStart);
            const glm::vec3 mx = glm::vec3(node.maxCount);
            const float dbox = pointBoxDistance(point, mn, mx);
            outLb = dbox > 1.0e-7f
                ? node.childrenStats.w * dbox : node.minValueReserved.x;
            return outLb;
        };
        const auto primitiveSegments = [&](const RawPrimitive& p) {
            return (p.sweepCount > 0u &&
                    static_cast<size_t>(p.sweepOffset) + p.sweepCount <=
                        segments.size())
                ? &segments[p.sweepOffset] : nullptr;
        };
        // Pass 1: nearest-first hard-min search for the smallest primitive
        // distance. This is cheap (the same pruning as a hard-min BVH query)
        // and gives an exact reference for the fixed-order smooth-union pass.
        float minDistance = kInf;
        {
            int stack[kTraversalStack];
            int sp = 0;
            stack[sp++] = static_cast<int>(group.minRoot.w + 0.5f);
            while (sp > 0) {
                const int ni = stack[--sp];
                if (ni < 0 || static_cast<size_t>(ni) >= primitiveNodes.size())
                    continue;
                const CharacterSdfGpuBvhNode& node =
                    primitiveNodes[static_cast<size_t>(ni)];
                if (stats) ++stats->primitiveNodesVisited;
                float nodeLb = 0.0f;
                nodeLowerBound(node, nodeLb);
                if (minDistance < 1.0e29f && nodeLb >= minDistance) continue;
                const uint32_t count =
                    static_cast<uint32_t>(node.maxCount.w + 0.5f);
                if (count > 0u) {
                    const uint32_t first =
                        static_cast<uint32_t>(node.minStart.w + 0.5f);
                    for (uint32_t i = 0u; i < count; ++i) {
                        const uint32_t pi = first + i;
                        if (pi >= primitives.size()) break;
                        const RawPrimitive& p = primitives[pi];
                        float lb = 0.0f;
                        primitiveLowerBound(p, lb);
                        if (minDistance < 1.0e29f && lb >= minDistance) continue;
                        if (stats) ++stats->primitivesEvaluated;
                        const float d = evaluatePrimitiveRaw(
                            p, primitiveSegments(p), point);
                        if (d < minDistance) minDistance = d;
                    }
                } else {
                    const int left =
                        static_cast<int>(node.childrenStats.x + 0.5f);
                    const int right =
                        static_cast<int>(node.childrenStats.y + 0.5f);
                    if (sp + 2 <= kTraversalStack) {
                        auto childBoxDistance = [&](int child) {
                            if (child < 0 ||
                                static_cast<size_t>(child) >= primitiveNodes.size())
                                return kInf;
                            const CharacterSdfGpuBvhNode& c =
                                primitiveNodes[static_cast<size_t>(child)];
                            return pointBoxDistance(point,
                                                    glm::vec3(c.minStart),
                                                    glm::vec3(c.maxCount));
                        };
                        const float dl = childBoxDistance(left);
                        const float dr = childBoxDistance(right);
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
        }
        if (minDistance >= 1.0e29f) return kInf;
        // Pass 2: fixed left-then-right traversal reproducing the exact
        // ordered smooth union. Pruning is exact: a subtree is skipped when
        // it lies beyond current + nodeMaxBlend (no-op at this fixed order) or
        // beyond minDistance + groupMaxBlend (cannot affect any order).
        float current = kInf;
        int stack[kTraversalStack];
        int sp = 0;
        stack[sp++] = static_cast<int>(group.minRoot.w + 0.5f);
        while (sp > 0) {
            const int ni = stack[--sp];
            if (ni < 0 || static_cast<size_t>(ni) >= primitiveNodes.size())
                continue;
            const CharacterSdfGpuBvhNode& node =
                primitiveNodes[static_cast<size_t>(ni)];
            if (stats) ++stats->primitiveNodesVisited;
            float lb = 0.0f;
            nodeLowerBound(node, lb);
            if (lb >= minDistance + groupMaxBlend) continue;
            if (current < 1.0e29f &&
                lb >= current + node.childrenStats.z) continue;
            const uint32_t count =
                static_cast<uint32_t>(node.maxCount.w + 0.5f);
            if (count > 0u) {
                const uint32_t first =
                    static_cast<uint32_t>(node.minStart.w + 0.5f);
                for (uint32_t i = 0u; i < count; ++i) {
                    const uint32_t pi = first + i;
                    if (pi >= primitives.size()) break;
                    const RawPrimitive& p = primitives[pi];
                    float primLb = 0.0f;
                    primitiveLowerBound(p, primLb);
                    if (primLb >= minDistance + groupMaxBlend) continue;
                    if (current < 1.0e29f &&
                        primLb >= current + p.blendRadius) continue;
                    if (stats) ++stats->primitivesEvaluated;
                    const float d = evaluatePrimitiveRaw(
                        p, primitiveSegments(p), point);
                    current = current >= 1.0e29f
                        ? d : smoothMinDistance(current, d, p.blendRadius);
                }
            } else {
                const int left =
                    static_cast<int>(node.childrenStats.x + 0.5f);
                const int right =
                    static_cast<int>(node.childrenStats.y + 0.5f);
                if (sp + 2 <= kTraversalStack) {
                    stack[sp++] = right;
                    stack[sp++] = left;
                }
            }
        }
        if (current < 1.0e29f) {
            const uint32_t packedCuts =
                static_cast<uint32_t>(group.meta.w + 0.5f);
            const uint32_t cutStart = packedCuts >> 8u;
            const uint32_t cutCount = packedCuts & 0xffu;
            for (uint32_t ci = 0u; ci < cutCount; ++ci) {
                const uint32_t pi = cutStart + ci;
                if (pi >= primitives.size()) break;
                const RawPrimitive& cut = primitives[pi];
                const float dCut = evaluatePrimitiveRaw(
                    cut, primitiveSegments(cut), point);
                current = smoothMaxDistance(current, -dCut,
                                            cut.blendRadius);
            }
        }
        return current;
    }

    EvalResult evaluateAll(const glm::vec3& point, uint64_t layerMask,
                           CharacterSdfQueryStats* stats) const {
        EvalResult result;
        if (!valid || groupNodes.empty()) return result;
        int stack[kTraversalStack];
        int sp = 0;
        stack[sp++] = static_cast<int>(groupRoot);
        while (sp > 0) {
            const int ni = stack[--sp];
            if (ni < 0 || static_cast<size_t>(ni) >= groupNodes.size())
                continue;
            const CharacterSdfGpuBvhNode& node =
                groupNodes[static_cast<size_t>(ni)];
            if (stats) ++stats->groupNodesVisited;
            const glm::vec3 mn = glm::vec3(node.minStart);
            const glm::vec3 mx = glm::vec3(node.maxCount);
            const float nodeMaxBlend = node.childrenStats.z;
            const float minCull = node.childrenStats.w;
            const float nodeMinValue = node.minValueReserved.x;
            if (result.distance < 1.0e29f) {
                const float dbox = pointBoxDistance(point, mn, mx);
                const float base = dbox > 1.0e-7f
                    ? minCull * dbox : nodeMinValue;
                const float lb = base - nodeMaxBlend;
                if (lb >= result.distance) continue;
            }
            const uint32_t count =
                static_cast<uint32_t>(node.maxCount.w + 0.5f);
            if (count > 0u) {
                const uint32_t start =
                    static_cast<uint32_t>(node.minStart.w + 0.5f);
                for (uint32_t i = 0u; i < count; ++i) {
                    const uint32_t gi = start + i;
                    if (gi >= groups.size()) break;
                    const CharacterSdfGpuGroup& g = groups[gi];
                    const uint32_t layerIndex =
                        static_cast<uint32_t>(g.meta.y + 0.5f);
                    if (layerIndex >= kAnatomicalLayerCount) continue;
                    if ((layerMask & (uint64_t{1} << layerIndex)) == 0u) continue;
                    if (stats) ++stats->groupsEvaluated;
                    const float d = evaluateGroup(g, point, stats);
                    if (d < result.distance) {
                        result.distance = d;
                        result.layer = layerIndex;
                        result.style =
                            static_cast<uint32_t>(g.meta.x + 0.5f);
                        result.surfaceGroup =
                            static_cast<uint32_t>(g.meta.z + 0.5f);
                    }
                }
            } else {
                const int left =
                    static_cast<int>(node.childrenStats.x + 0.5f);
                const int right =
                    static_cast<int>(node.childrenStats.y + 0.5f);
                if (sp + 2 <= kTraversalStack) {
                    auto childBoxDistance = [&](int child) {
                        if (child < 0 ||
                            static_cast<size_t>(child) >= groupNodes.size())
                            return kInf;
                        const CharacterSdfGpuBvhNode& c =
                            groupNodes[static_cast<size_t>(child)];
                        return pointBoxDistance(point,
                                                glm::vec3(c.minStart),
                                                glm::vec3(c.maxCount));
                    };
                    const float dl = childBoxDistance(left);
                    const float dr = childBoxDistance(right);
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
        return result;
    }
};

void CharacterSdfModel::clear() {
    impl_.reset();
}

void CharacterSdfModel::build(const std::vector<CharacterPrimitive>& primitives,
                              float blendScale) {
    auto impl = std::make_shared<Impl>();
    if (primitives.empty()) {
        impl_.reset();
        return;
    }
    if (!std::isfinite(blendScale) || blendScale < 0.0f) blendScale = 1.0f;

    // Build (layer, style, surfaceGroup) domains in deterministic key order.
    // Additive primitives form the domain BVH; subtractive CSG primitives are
    // appended after each domain's additive leaves and applied with smooth
    // max after the additive union.
    using DomainKey = std::tuple<uint32_t, uint32_t, uint32_t>;
    struct DomainPrimitives {
        std::vector<RawPrimitive> additive;
        std::vector<RawPrimitive> subtractive;
    };
    std::map<DomainKey, DomainPrimitives> domains;
    glm::vec3 sourceMin(kInf);
    glm::vec3 sourceMax(-kInf);
    for (size_t inputIndex = 0; inputIndex < primitives.size(); ++inputIndex) {
        CharacterPrimitive p = primitives[inputIndex];
        sanitizePrimitive(p, blendScale);
        glm::vec3 sourceMn(0.0f), sourceMx(0.0f);
        CharacterGeometryTemplate::computePrimitiveBounds(p, sourceMn, sourceMx);
        sourceMin = glm::min(sourceMin, sourceMn);
        sourceMax = glm::max(sourceMax, sourceMx);
        RawPrimitive raw;
        raw.kind = static_cast<uint32_t>(p.kind);
        raw.style = static_cast<uint32_t>(p.style);
        raw.layer = static_cast<uint32_t>(p.layer);
        raw.region = static_cast<uint32_t>(p.region);
        raw.surfaceGroup = p.surfaceGroup;
        raw.surfaceSubId = p.surfaceSubId;
        raw.center = p.center;
        raw.rotation = p.rotation;
        raw.radii = p.radii;
        raw.blendRadius = p.blendRadius;
        raw.bevel = p.bevel;
        raw.profilePower = p.profilePower;
        raw.sweepCapScale = p.sweepCapScale;
        raw.curvature = p.curvature;
        raw.originalIndex = static_cast<uint32_t>(inputIndex);
        if (p.kind == CharacterPrimitiveKind::SweptTube) {
            raw.sweepOffset = static_cast<uint32_t>(impl->segments.size());
            const std::vector<RawSegment> segments = bakeSweepSegments(p.sweep);
            raw.sweepCount = static_cast<uint32_t>(segments.size());
            impl->segments.insert(impl->segments.end(), segments.begin(),
                                  segments.end());
        }
        raw.boundsMin = sourceMn;
        raw.boundsMax = sourceMx;
        raw.cullSlope = cullSlopeFor(p);
        raw.minValue = minFieldValueFor(p);
        raw.boundRadius = boundRadiusFor(p);
        raw.subtractive = p.subtractive;
        DomainPrimitives& domain =
            domains[DomainKey(raw.layer, raw.style, raw.surfaceGroup)];
        if (p.subtractive) domain.subtractive.push_back(raw);
        else domain.additive.push_back(raw);
    }

    std::set<uint32_t> surfaceGroups;
    std::vector<uint32_t> order;
    for (auto& [key, domainContent] : domains) {
        auto& domainPrims = domainContent.additive;
        if (domainPrims.empty()) continue;
        CharacterSdfGpuGroup group;
        const uint32_t primStart = static_cast<uint32_t>(impl->primitives.size());
        const float maxBlend = [&]() {
            float v = 0.0f;
            for (const RawPrimitive& p : domainPrims)
                v = std::max(v, p.blendRadius);
            return v;
        }();
        float minCull = 1.0f;
        float groupMinValue = 0.0f;
        glm::vec3 gmn(kInf);
        glm::vec3 gmx(-kInf);
        for (const RawPrimitive& p : domainPrims) {
            minCull = std::min(minCull, p.cullSlope);
            groupMinValue = std::min(groupMinValue, p.minValue);
            gmn = glm::min(gmn, p.boundsMin);
            gmx = glm::max(gmx, p.boundsMax);
        }
        const uint32_t root = buildPrimitiveTree(domainPrims, impl->primitiveNodes,
                                                 0u,
                                                 static_cast<uint32_t>(domainPrims.size()),
                                                 primStart);
        impl->primitives.insert(impl->primitives.end(), domainPrims.begin(),
                                domainPrims.end());
        const uint32_t cutStart = static_cast<uint32_t>(impl->primitives.size());
        const size_t requestedCuts = domainContent.subtractive.size();
        uint32_t cutCount = static_cast<uint32_t>(
            std::min<size_t>(requestedCuts, kMaxGpuCsgCutsPerDomain));
        if (requestedCuts > kMaxGpuCsgCutsPerDomain)
            impl->truncatedCsgCutCount += static_cast<uint32_t>(
                requestedCuts - kMaxGpuCsgCutsPerDomain);
        // Packed metadata stores (cutStart << 8) | cutCount in a float word,
        // so primitive starts must stay below 2^16 and counts below 256
        // (current cap 32; authoritative for CPU and GPU).
        if (cutStart >= 65536u) {
            impl->truncatedCsgCutCount += cutCount;
            cutCount = 0u;
        }
        if (cutCount > 0u)
            impl->primitives.insert(impl->primitives.end(),
                                    domainContent.subtractive.begin(),
                                    domainContent.subtractive.begin() +
                                        static_cast<std::ptrdiff_t>(cutCount));
        const uint32_t layer = std::get<0>(key);
        const uint32_t style = std::get<1>(key);
        const uint32_t surfaceGroup = std::get<2>(key);
        const float packedCuts = cutCount > 0u
            ? static_cast<float>((cutStart << 8u) | cutCount)
            : 0.0f;
        group.minRoot = glm::vec4(gmn, static_cast<float>(root));
        group.maxRegion = glm::vec4(gmx, groupMinValue);
        group.stats = glm::vec4(maxBlend, minCull,
                                static_cast<float>(primStart),
                                static_cast<float>(domainPrims.size()));
        group.meta = glm::vec4(static_cast<float>(style),
                               static_cast<float>(layer),
                               static_cast<float>(surfaceGroup),
                               packedCuts);
        const uint32_t groupIndex = static_cast<uint32_t>(impl->groups.size());
        impl->groups.push_back(group);
        order.push_back(groupIndex);
        surfaceGroups.insert(surfaceGroup);
        impl->maxBlend = std::max(impl->maxBlend, maxBlend);
    }
    impl->surfaceGroupCount = static_cast<uint32_t>(surfaceGroups.size());
    impl->primitiveRoot = impl->primitiveNodes.empty() ? 0u : 0u;
    impl->groupRoot = impl->groups.empty() ? 0u
        : buildGroupTree(impl->groups, order, impl->groupNodes, 0u,
                         static_cast<uint32_t>(order.size()));
    const float pad = impl->maxBlend + 0.002f;
    impl->boundsMin = sourceMin - glm::vec3(pad);
    impl->boundsMax = sourceMax + glm::vec3(pad);
    impl->valid = !impl->groups.empty();
    impl_ = std::move(impl);
}

bool CharacterSdfModel::valid() const {
    return impl_ && impl_->valid;
}

uint32_t CharacterSdfModel::primitiveCount() const {
    return impl_ ? static_cast<uint32_t>(impl_->primitives.size()) : 0u;
}

uint32_t CharacterSdfModel::csgCutCapacityPerDomain() const {
    return kMaxGpuCsgCutsPerDomain;
}

uint32_t CharacterSdfModel::truncatedCsgCutCount() const {
    return impl_ ? impl_->truncatedCsgCutCount : 0u;
}

uint32_t CharacterSdfModel::surfaceGroupCount() const {
    return impl_ ? impl_->surfaceGroupCount : 0u;
}

uint32_t CharacterSdfModel::domainCount() const {
    return impl_ ? static_cast<uint32_t>(impl_->groups.size()) : 0u;
}

uint32_t CharacterSdfModel::primitiveNodeCount() const {
    return impl_ ? static_cast<uint32_t>(impl_->primitiveNodes.size()) : 0u;
}

uint32_t CharacterSdfModel::groupNodeCount() const {
    return impl_ ? static_cast<uint32_t>(impl_->groupNodes.size()) : 0u;
}

uint32_t CharacterSdfModel::sweepStationCount() const {
    return impl_ ? static_cast<uint32_t>(impl_->segments.size()) : 0u;
}

float CharacterSdfModel::maxBlendRadius() const {
    return impl_ ? impl_->maxBlend : 0.0f;
}

glm::vec3 CharacterSdfModel::boundsMin() const {
    return impl_ ? impl_->boundsMin : glm::vec3(0.0f);
}

glm::vec3 CharacterSdfModel::boundsMax() const {
    return impl_ ? impl_->boundsMax : glm::vec3(0.0f);
}

float CharacterSdfModel::evaluate(const glm::vec3& point, uint64_t layerMask,
                                  CharacterSdfQueryStats* stats) const {
    if (!impl_) return kInf;
    return impl_->evaluateAll(point, layerMask, stats).distance;
}

float CharacterSdfModel::evaluateLayer(const glm::vec3& point,
                                       AnatomicalLayer layer,
                                       CharacterSdfQueryStats* stats) const {
    if (!impl_) return kInf;
    const uint32_t li = static_cast<uint32_t>(layer);
    if (li >= kAnatomicalLayerCount) return kInf;
    return impl_->evaluateAll(point, uint64_t{1} << li, stats).distance;
}

float CharacterSdfModel::evaluateWithLayerAndStyle(
    const glm::vec3& point, uint64_t layerMask, AnatomicalLayer& outLayer,
    CharacterMaterialStyle& outStyle, uint32_t& outSurfaceGroup,
    CharacterSdfQueryStats* stats) const {
    if (!impl_) {
        outLayer = AnatomicalLayer::SkinDermis;
        outStyle = CharacterMaterialStyle::Skin;
        outSurfaceGroup = 0u;
        return kInf;
    }
    const EvalResult result = impl_->evaluateAll(point, layerMask, stats);
    outLayer = static_cast<AnatomicalLayer>(std::min<uint32_t>(
        result.layer, kAnatomicalLayerCount - 1u));
    outStyle = static_cast<CharacterMaterialStyle>(std::min<uint32_t>(
        result.style, kCharacterMaterialStyleCount - 1u));
    outSurfaceGroup = result.surfaceGroup;
    return result.distance;
}

void CharacterSdfModel::evaluateLayerDistances(
    const glm::vec3& point,
    std::array<float, kAnatomicalLayerCount>& outDistances) const {
    outDistances.fill(kInf);
    if (!impl_) return;
    for (const CharacterSdfGpuGroup& g : impl_->groups) {
        const uint32_t li = static_cast<uint32_t>(g.meta.y + 0.5f);
        if (li >= kAnatomicalLayerCount) continue;
        const float d = impl_->evaluateGroup(g, point, nullptr);
        outDistances[li] = std::min(outDistances[li], d);
    }
}

bool CharacterSdfModel::evaluateNormal(const glm::vec3& point,
                                       glm::vec3& outNormal,
                                       uint64_t layerMask, float epsilon,
                                       CharacterSdfQueryStats* stats) const {
    if (!valid()) return false;
    const float eps = std::max(epsilon, 1.0e-5f);
    // Tetrahedral central-difference gradient (4 field queries, matching the
    // GPU shader): k1*(p + e*k1) + ... with the four tetrahedron axes.
    const glm::vec3 k1(1.0f, -1.0f, -1.0f);
    const glm::vec3 k2(-1.0f, -1.0f, 1.0f);
    const glm::vec3 k3(-1.0f, 1.0f, -1.0f);
    const glm::vec3 k4(1.0f, 1.0f, 1.0f);
    const glm::vec3 gradient =
        k1 * evaluate(point + k1 * eps, layerMask, stats) +
        k2 * evaluate(point + k2 * eps, layerMask, stats) +
        k3 * evaluate(point + k3 * eps, layerMask, stats) +
        k4 * evaluate(point + k4 * eps, layerMask, stats);
    const float len = glm::length(gradient);
    if (!(len > 1.0e-10f)) return false;
    outNormal = gradient / len;
    return true;
}

void CharacterSdfModel::packGpuWords(std::vector<glm::vec4>& outWords,
                                     CharacterSdfPackedField& outField) const {
    outField = CharacterSdfPackedField{};
    outWords.clear();
    if (!impl_ || !impl_->valid) return;
    const uint32_t primCount = static_cast<uint32_t>(impl_->primitives.size());
    const uint32_t sweepCount = static_cast<uint32_t>(impl_->segments.size());
    const uint32_t primNodeCount = static_cast<uint32_t>(impl_->primitiveNodes.size());
    const uint32_t groupCount = static_cast<uint32_t>(impl_->groups.size());
    const uint32_t groupNodeCount = static_cast<uint32_t>(impl_->groupNodes.size());
    outField.valid = true;
    outField.primitiveOffset = 0u;
    outField.primitiveCount = primCount;
    outField.sweepOffset = outField.primitiveOffset + primCount * 7u;
    outField.sweepCount = sweepCount;
    outField.primitiveNodeOffset = outField.sweepOffset + sweepCount * 4u;
    outField.primitiveNodeCount = primNodeCount;
    outField.groupOffset = outField.primitiveNodeOffset + primNodeCount * 4u;
    outField.groupCount = groupCount;
    outField.groupNodeOffset = outField.groupOffset + groupCount * 4u;
    outField.groupNodeCount = groupNodeCount;
    outField.primitiveRoot = impl_->primitiveRoot;
    outField.groupRoot = impl_->groupRoot;
    outField.maxBlend = impl_->maxBlend;
    outField.boundsMin = impl_->boundsMin;
    outField.boundsMax = impl_->boundsMax;
    const uint32_t totalWords = outField.groupNodeOffset + groupNodeCount * 4u;
    outWords.resize(totalWords, glm::vec4(0.0f));

    auto writeStruct = [&](uint32_t wordOffset, const void* data, size_t bytes) {
        if (wordOffset + bytes / sizeof(glm::vec4) > outWords.size()) return;
        std::memcpy(outWords.data() + wordOffset, data, bytes);
    };
    for (uint32_t i = 0u; i < primCount; ++i) {
        const RawPrimitive& p = impl_->primitives[i];
        CharacterSdfGpuPrimitive rec;
        rec.centerKind = glm::vec4(p.center, static_cast<float>(p.kind));
        rec.rotation = glm::vec4(p.rotation.x, p.rotation.y, p.rotation.z,
                                 p.rotation.w);
        rec.radiiBlend = glm::vec4(p.radii, p.blendRadius);
        // 64 style slots per anatomical layer: the material-style enum now
        // has 35 entries (>32), so the legacy 5-bit style field would wrap.
        const float packedStyleLayer = static_cast<float>(p.style + 64u * p.layer);
        if (p.kind == static_cast<uint32_t>(CharacterPrimitiveKind::CurvedPlate)) {
            rec.bevelMeta = glm::vec4(p.bevel, p.curvature.x, p.curvature.y,
                                      packedStyleLayer);
        } else {
            rec.bevelMeta = glm::vec4(p.bevel,
                                      static_cast<float>(p.sweepOffset),
                                      static_cast<float>(p.sweepCount),
                                      packedStyleLayer);
        }
        rec.boundsMinGroup = glm::vec4(
            p.sweepCapScale, p.profilePower,
            static_cast<float>(p.surfaceGroup),
            static_cast<float>(p.surfaceSubId));
        rec.boundsMaxRegion = glm::vec4(p.boundsMax,
                                        static_cast<float>(p.region));
        rec.meta = glm::vec4(static_cast<float>(p.originalIndex), p.cullSlope,
                             p.boundRadius, p.minValue);
        writeStruct(outField.primitiveOffset + i * 7u, &rec, sizeof(rec));
    }
    for (uint32_t i = 0u; i < sweepCount; ++i) {
        const RawSegment& s = impl_->segments[i];
        CharacterSdfGpuSweepSegment rec;
        rec.aWidth = glm::vec4(s.a, s.aWidth);
        rec.bWidth = glm::vec4(s.b, s.bWidth);
        rec.upAThick = glm::vec4(s.upA, s.aThickness);
        rec.upBThick = glm::vec4(s.upB, s.bThickness);
        writeStruct(outField.sweepOffset + i * 4u, &rec, sizeof(rec));
    }
    for (uint32_t i = 0u; i < primNodeCount; ++i)
        writeStruct(outField.primitiveNodeOffset + i * 4u,
                    &impl_->primitiveNodes[i],
                    sizeof(CharacterSdfGpuBvhNode));
    for (uint32_t i = 0u; i < groupCount; ++i) {
        // GPU group meta.x carries the compact 0..34 shader palette style so
        // the flat solid-shade SPIR-V and RADV cold-compile stay unchanged;
        // meta.y packs (layer + 64 * trueStyle), which evaluatePackedWords()
        // decodes back for exact CPU/GPU style attribution parity.
        CharacterSdfGpuGroup gpu = impl_->groups[i];
        const uint32_t trueStyle =
            static_cast<uint32_t>(gpu.meta.x + 0.5f);
        const uint32_t layer = static_cast<uint32_t>(gpu.meta.y + 0.5f);
        const CharacterMaterialStyle cpuStyle = static_cast<CharacterMaterialStyle>(
            std::min<uint32_t>(trueStyle, kCharacterMaterialStyleCount - 1u));
        gpu.meta.x = static_cast<float>(
            static_cast<uint32_t>(characterMaterialShaderStyle(cpuStyle)));
        gpu.meta.y = static_cast<float>(layer + 64u * trueStyle);
        writeStruct(outField.groupOffset + i * 4u, &gpu,
                    sizeof(CharacterSdfGpuGroup));
    }
    for (uint32_t i = 0u; i < groupNodeCount; ++i)
        writeStruct(outField.groupNodeOffset + i * 4u,
                    &impl_->groupNodes[i], sizeof(CharacterSdfGpuBvhNode));
}

float CharacterSdfModel::evaluatePackedWords(
    const std::vector<glm::vec4>& words, const CharacterSdfPackedField& field,
    const glm::vec3& point, uint64_t layerMask,
    CharacterMaterialStyle* outStyle, AnatomicalLayer* outLayer,
    uint32_t* outSurfaceGroup) {
    auto readStruct = [&](uint32_t wordOffset, void* out, size_t bytes) -> bool {
        if (wordOffset + bytes / sizeof(glm::vec4) > words.size()) return false;
        std::memcpy(out, words.data() + wordOffset, bytes);
        return true;
    };
    Impl impl;
    if (!field.valid) return kInf;
    impl.primitives.resize(field.primitiveCount);
    impl.segments.resize(field.sweepCount);
    impl.primitiveNodes.resize(field.primitiveNodeCount);
    impl.groups.resize(field.groupCount);
    impl.groupNodes.resize(field.groupNodeCount);
    for (uint32_t i = 0u; i < field.primitiveCount; ++i) {
        CharacterSdfGpuPrimitive rec;
        if (!readStruct(field.primitiveOffset + i * 7u, &rec, sizeof(rec)))
            return kInf;
        RawPrimitive p;
        p.kind = static_cast<uint32_t>(rec.centerKind.w + 0.5f);
        p.center = glm::vec3(rec.centerKind);
        p.rotation = glm::quat(rec.rotation.w, rec.rotation.x, rec.rotation.y,
                               rec.rotation.z);
        p.radii = glm::vec3(rec.radiiBlend);
        p.blendRadius = rec.radiiBlend.w;
        p.bevel = rec.bevelMeta.x;
        if (p.kind == static_cast<uint32_t>(CharacterPrimitiveKind::CurvedPlate)) {
            p.curvature = glm::vec2(rec.bevelMeta.y, rec.bevelMeta.z);
            p.sweepOffset = 0u;
            p.sweepCount = 0u;
        } else {
            p.sweepOffset = static_cast<uint32_t>(rec.bevelMeta.y + 0.5f);
            p.sweepCount = static_cast<uint32_t>(rec.bevelMeta.z + 0.5f);
        }
        const uint32_t packed = static_cast<uint32_t>(rec.bevelMeta.w + 0.5f);
        p.style = packed % 64u;
        p.layer = packed / 64u;
        p.surfaceGroup =
            static_cast<uint32_t>(rec.boundsMinGroup.z + 0.5f);
        p.surfaceSubId =
            static_cast<uint32_t>(rec.boundsMinGroup.w + 0.5f);
        p.sweepCapScale = rec.boundsMinGroup.x;
        p.profilePower = rec.boundsMinGroup.y;
        p.region = static_cast<uint32_t>(rec.boundsMaxRegion.w + 0.5f);
        p.boundsMin = glm::vec3(0.0f);
        p.boundsMax = glm::vec3(0.0f);
        p.originalIndex = static_cast<uint32_t>(rec.meta.x + 0.5f);
        p.cullSlope = rec.meta.y;
        p.boundRadius = rec.meta.z;
        p.minValue = rec.meta.w;
        impl.primitives[i] = p;
    }
    for (uint32_t i = 0u; i < field.sweepCount; ++i) {
        CharacterSdfGpuSweepSegment rec;
        if (!readStruct(field.sweepOffset + i * 4u, &rec, sizeof(rec)))
            return kInf;
        RawSegment s;
        s.a = glm::vec3(rec.aWidth);
        s.aWidth = rec.aWidth.w;
        s.b = glm::vec3(rec.bWidth);
        s.bWidth = rec.bWidth.w;
        s.upA = glm::vec3(rec.upAThick);
        s.aThickness = rec.upAThick.w;
        s.upB = glm::vec3(rec.upBThick);
        s.bThickness = rec.upBThick.w;
        impl.segments[i] = s;
    }
    for (uint32_t i = 0u; i < field.primitiveNodeCount; ++i) {
        if (!readStruct(field.primitiveNodeOffset + i * 4u,
                        &impl.primitiveNodes[i],
                        sizeof(CharacterSdfGpuBvhNode)))
            return kInf;
    }
    for (uint32_t i = 0u; i < field.groupCount; ++i) {
        if (!readStruct(field.groupOffset + i * 4u, &impl.groups[i],
                        sizeof(CharacterSdfGpuGroup)))
            return kInf;
        const uint32_t packed =
            static_cast<uint32_t>(impl.groups[i].meta.y + 0.5f);
        const uint32_t layer = packed & 63u;
        const uint32_t trueStyle = packed >> 6u;
        impl.groups[i].meta.x = static_cast<float>(trueStyle);
        impl.groups[i].meta.y = static_cast<float>(layer);
    }
    for (uint32_t i = 0u; i < field.groupNodeCount; ++i) {
        if (!readStruct(field.groupNodeOffset + i * 4u,
                        &impl.groupNodes[i], sizeof(CharacterSdfGpuBvhNode)))
            return kInf;
    }
    impl.primitiveRoot = field.primitiveRoot;
    impl.groupRoot = field.groupRoot;
    impl.valid = true;
    const EvalResult result = impl.evaluateAll(point, layerMask, nullptr);
    if (outStyle)
        *outStyle = static_cast<CharacterMaterialStyle>(std::min<uint32_t>(
            result.style, kCharacterMaterialStyleCount - 1u));
    if (outLayer)
        *outLayer = static_cast<AnatomicalLayer>(std::min<uint32_t>(
            result.layer, kAnatomicalLayerCount - 1u));
    if (outSurfaceGroup) *outSurfaceGroup = result.surfaceGroup;
    return result.distance;
}
