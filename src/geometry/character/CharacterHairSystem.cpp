#include "src/geometry/character/CharacterHairSystem.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

#include "src/core/character/DeterministicPrng.hpp"
#include "src/core/character/HairPigmentation.hpp"
#include "src/geometry/character/CharacterAnatomyBuilder.hpp"
#include "src/geometry/character/CharacterSdfModel.hpp"
#include "src/geometry/character/CharacterHairGpuBuffer.hpp"

namespace {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kVellusDiameterUm = 20.0f;
constexpr float kVellusLengthMm = 2.4f;

float clamp01(float v) {
    return std::isfinite(v) ? std::clamp(v, 0.0f, 1.0f) : 0.0f;
}

float smoothstepf(float a, float b, float x) {
    if (std::abs(b - a) < 1.0e-6f) return x >= b ? 1.0f : 0.0f;
    const float t = clamp01((x - a) / (b - a));
    return t * t * (3.0f - 2.0f * t);
}

float band(float x, float a, float b, float soft) {
    return smoothstepf(a - soft, a + soft, x) *
           (1.0f - smoothstepf(b - soft, b + soft, x));
}

float hashUnit(uint64_t h) {
    h ^= h >> 33u;
    h *= 0xff51afd7ed558ccdull;
    h ^= h >> 33u;
    h *= 0xc4ceb9fe1a85ec53ull;
    h ^= h >> 33u;
    return static_cast<float>((h >> 40u) & 0xffffffull) / 16777215.0f;
}

float r2a() { return 0.7548776662466927f; }
float r2b() { return 0.5698402909980532f; }

uint64_t domainSalt(HairDomain domain) {
    return 0x9e3779b97f4a7c15ull *
           (static_cast<uint64_t>(domain) + 1ull);
}

constexpr uint32_t kBaseCapByDomain[] = {
    1700u, 1000u, 1300u, 1300u, 1600u, 300u, 0u, 0u, 240u, 440u,
    360u, 220u, 600u, 420u, 520u, 320u, 360u, 620u, 120u, 80u};

struct DomainWork {
    uint32_t cap = 0u;
    uint32_t accepted = 0u;
};

struct SurfaceSample {
    glm::vec3 p{0.0f};
    glm::vec3 n{0.0f, 1.0f, 0.0f};
};

float primitiveAreaEstimate(const CharacterPrimitive& prim) {
    if (prim.kind == CharacterPrimitiveKind::Ellipsoid ||
        prim.kind == CharacterPrimitiveKind::Sphere) {
        const glm::vec3 r = glm::max(glm::abs(prim.radii), glm::vec3(1.0e-4f));
        return 4.0f * kPi * (r.x * r.y + r.y * r.z + r.z * r.x) / 3.0f;
    }
    if (prim.kind == CharacterPrimitiveKind::SweptTube) {
        float area = 0.0f;
        const size_t n = prim.sweep.size();
        for (size_t i = 1; i < n; ++i) {
            const float len = glm::length(prim.sweep[i].position -
                                         prim.sweep[i - 1].position);
            const float rw = prim.sweep[i].radii.x;
            const float rt = prim.sweep[i].radii.y;
            area += kPi * (rw + rt) * len;
        }
        return std::max(area, 0.0005f);
    }
    if (prim.kind == CharacterPrimitiveKind::TaperedCapsule) {
        const float l = 2.0f * std::max(prim.radii.z, 1.0e-4f);
        const float r = std::max(prim.radii.x, prim.radii.y) * 0.5f;
        return 2.0f * kPi * r * l + 4.0f * kPi * r * r;
    }
    const glm::vec3 r = glm::max(glm::abs(prim.radii), glm::vec3(1.0e-4f));
    return 2.0f * (r.x * r.y + r.y * r.z + r.z * r.x);
}

bool sampleSurface(const CharacterPrimitive& prim,
                   const glm::vec3& center, const glm::quat& rot,
                   uint32_t index, SurfaceSample& out) {
    const float u = std::fmod(0.5f + r2a() * static_cast<float>(index + 1u),
                              1.0f);
    const float v = std::fmod(0.5f + r2b() * static_cast<float>(index + 1u),
                              1.0f);
    if (prim.kind == CharacterPrimitiveKind::Ellipsoid ||
        prim.kind == CharacterPrimitiveKind::Sphere) {
        const float z = 2.0f * u - 1.0f;
        const float radial = std::sqrt(std::max(0.0f, 1.0f - z * z));
        const float phi = 2.0f * kPi * v;
        const glm::vec3 dir(radial * std::cos(phi), z,
                            radial * std::sin(phi));
        const glm::vec3 radii =
            glm::max(glm::abs(prim.radii), glm::vec3(1.0e-4f));
        out.p = center + rot * (radii * dir);
        glm::vec3 n = rot * (dir / radii);
        if (glm::length(n) < 1.0e-6f) n = glm::vec3(0.0f, 1.0f, 0.0f);
        out.n = glm::normalize(n);
        return true;
    }
    if (prim.kind == CharacterPrimitiveKind::TaperedCapsule) {
        const float halfLength = std::max(prim.radii.z, 1.0e-4f);
        const float t = 2.0f * u - 1.0f;
        const float y = t * halfLength;
        const float r = glm::mix(prim.radii.x, prim.radii.y, 0.5f + 0.5f * t);
        const float phi = 2.0f * kPi * v;
        const glm::vec3 local(std::max(r, 1.0e-4f) * std::cos(phi), y,
                              std::max(r, 1.0e-4f) * std::sin(phi));
        out.p = center + rot * local;
        out.n = glm::normalize(rot * glm::vec3(std::cos(phi), 0.0f,
                                               std::sin(phi)));
        return true;
    }
    if (prim.kind == CharacterPrimitiveKind::SweptTube &&
        prim.sweep.size() >= 2u) {
        const size_t n = prim.sweep.size();
        const float segCoord = u * static_cast<float>(n - 1u);
        const size_t seg = std::min<size_t>(
            static_cast<size_t>(segCoord), n - 2u);
        const float lt = segCoord - static_cast<float>(seg);
        const CharacterSweepSample& a = prim.sweep[seg];
        const CharacterSweepSample& b = prim.sweep[seg + 1u];
        const glm::vec3 pos = glm::mix(a.position, b.position, lt);
        glm::vec3 tangent = b.position - a.position;
        if (glm::length(tangent) < 1.0e-6f)
            tangent = glm::vec3(0.0f, 1.0f, 0.0f);
        tangent = glm::normalize(tangent);
        glm::vec3 up = glm::mix(a.normal, b.normal, lt);
        if (glm::length(up) < 1.0e-5f) up = glm::vec3(0.0f, 0.0f, 1.0f);
        up -= tangent * glm::dot(up, tangent);
        if (glm::length(up) < 1.0e-5f) up = glm::vec3(0.0f, 0.0f, 1.0f);
        up = glm::normalize(up);
        glm::vec3 side = glm::cross(tangent, up);
        if (glm::length(side) < 1.0e-5f) side = glm::vec3(1.0f, 0.0f, 0.0f);
        side = glm::normalize(side);
        const float width = glm::mix(std::max(a.radii.x, 1.0e-4f),
                                     std::max(b.radii.x, 1.0e-4f), lt);
        const float thick = glm::mix(std::max(a.radii.y, 1.0e-4f),
                                     std::max(b.radii.y, 1.0e-4f), lt);
        const float theta = 2.0f * kPi * v;
        const glm::vec3 posLocal = pos + side * (std::cos(theta) * width) +
                                   up * (std::sin(theta) * thick);
        out.p = center + rot * posLocal;
        const glm::vec3 normalLocal =
            side * (std::cos(theta) / width) +
            up * (std::sin(theta) / thick);
        out.n = glm::normalize(rot * normalLocal);
        return true;
    }
    // Conservative fallback for other primitive kinds: ellipsoid envelope.
    CharacterPrimitive copy = prim;
    copy.kind = CharacterPrimitiveKind::Ellipsoid;
    return sampleSurface(copy, center, rot, index, out);
}

glm::quat safeQuat(const glm::quat& q) {
    const float len = glm::length(q);
    return len > 1.0e-8f ? q / len : glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
}

glm::vec3 orthoTangent(const glm::vec3& n) {
    const glm::vec3 ref = std::abs(n.y) < 0.9f ? glm::vec3(0.0f, 1.0f, 0.0f)
                                                : glm::vec3(1.0f, 0.0f, 0.0f);
    glm::vec3 t = glm::cross(n, ref);
    if (glm::length(t) < 1.0e-5f) t = glm::cross(n, glm::vec3(1.0f, 0.0f, 0.0f));
    if (glm::length(t) < 1.0e-5f) t = glm::vec3(1.0f, 0.0f, 0.0f);
    return glm::normalize(t);
}

float domainBaseLengthMm(const HairBiologyProfile& hair, HairDomain domain) {
    if (hairDomainIsScalp(domain))
        return hair.scalpLengthMm *
               hair.domainLengthScale(domain);
    if (domain == HairDomain::Sideburns)
        return hair.scalpLengthMm * 0.55f *
               hair.domainLengthScale(domain) *
               (0.45f + 0.9f * hair.sideburnLength);
    if (domain == HairDomain::Moustache)
        return hair.moustacheLengthMm * hair.domainLengthScale(domain);
    if (hairDomainIsFacial(domain))
        return hair.beardLengthMm * hair.domainLengthScale(domain);
    return hair.bodyHairLengthMm * hair.domainLengthScale(domain);
}

// Domain classification in canonical rest/anatomical space. Returns the
// dominant domain and a smooth acceptance weight (mask * density). `headCenter`
// and `headRadii` are taken from the actual cranium skin primitive.
bool classifyDomain(const HairBiologyProfile& hair,
                    const CharacterAnatomyProfile& profile,
                    CharacterRegion region, const glm::vec3& p,
                    const glm::vec3& n, const glm::vec3& headCenter,
                    const glm::vec3& headRadii, HairDomain& outDomain,
                    float& outWeight) {
    const glm::vec3 r = glm::max(headRadii, glm::vec3(0.01f));
    const glm::vec3 local((p.x - headCenter.x) / r.x,
                          (p.y - headCenter.y) / r.y,
                          (p.z - headCenter.z) / r.z);
    const glm::vec3 dn = glm::normalize(local);
    const float el = std::asin(std::clamp(dn.y, -1.0f, 1.0f));
    const float az = std::atan2(dn.x, dn.z);
    (void)profile;
    const float scalpMask = CharacterHairSystem::scalpCoverageMask(
        hair, local);

    struct Choice {
        HairDomain domain = HairDomain::ScalpVertex;
        float weight = 0.0f;
    };
    Choice best;
    auto consider = [&](HairDomain domain, float mask, float extra = 1.0f) {
        if (mask <= 0.0f) return;
        const float density = hair.domainDensity(domain) *
            (hairDomainIsScalp(domain) ? hair.scalpDensity : 1.0f);
        const float weight = clamp01(mask) * density * extra;
        if (weight > best.weight) {
            best.domain = domain;
            best.weight = weight;
        }
    };

    if (region == CharacterRegion::Head || region == CharacterRegion::Face) {
        if (scalpMask > 0.0f && region == CharacterRegion::Head) {
            HairDomain d = HairDomain::ScalpFrontal;
            const float absAz = std::abs(az);
            if (el > 0.95f)
                d = dn.z < -0.10f ? HairDomain::ScalpCrown
                                  : HairDomain::ScalpVertex;
            else if (dn.z < -0.18f)
                d = el < 0.42f ? HairDomain::ScalpOccipital
                               : HairDomain::ScalpCrown;
            else if (absAz > 0.78f)
                d = HairDomain::ScalpTemporal;
            consider(d, scalpMask);
        }
        // Sideburn region on the head/face side in front of the ear. Extends
        // lower with the sideburnLength control and fades smoothly.
        const float sideX = band(std::abs(local.x), 0.55f, 1.00f, 0.09f);
        const float sideZ = band(local.z, -0.05f, 0.56f, 0.05f);
        const float lowerY = -0.72f - 0.42f * clamp01(hair.sideburnLength);
        const float sideY = band(local.y, lowerY, -0.04f, 0.06f);
        const float sideMask = sideX * sideZ * sideY *
            smoothstepf(0.05f, 0.45f, std::abs(n.x));
        consider(HairDomain::Sideburns, sideMask,
                 0.45f + 1.0f * hair.sideburnLength);
    }

    if (region == CharacterRegion::Face ||
        region == CharacterRegion::Mouth) {
        const float frontN = smoothstepf(0.0f, 0.35f, n.z);
        const float moustache =
            band(local.y, -1.18f, -0.96f, 0.06f) *
            band(std::abs(local.x), 0.0f, 0.43f, 0.07f) *
            smoothstepf(0.42f, 0.70f, local.z) * frontN;
        const float chin =
            band(local.y, -1.82f, -1.56f, 0.07f) *
            band(std::abs(local.x), 0.0f, 0.50f, 0.08f) *
            smoothstepf(0.08f, 0.32f, local.z) * frontN;
        const float jaw =
            band(local.y, -1.82f, -1.06f, 0.07f) *
            band(std::abs(local.x), 0.28f, 0.98f, 0.08f) *
            smoothstepf(-0.06f, 0.18f, local.z) *
            smoothstepf(-0.15f, 0.30f, n.z);
        const float cheeks =
            band(local.y, -1.12f, -0.64f, 0.06f) *
            band(std::abs(local.x), 0.25f, 0.82f, 0.08f) *
            smoothstepf(0.25f, 0.52f, local.z) *
            smoothstepf(0.10f, 0.45f, n.z);
        consider(HairDomain::Moustache, moustache);
        consider(HairDomain::Chin, chin);
        consider(HairDomain::Jaw, jaw);
        consider(HairDomain::Cheeks, cheeks);
    }

    // Body regional classification; palms and plantar soles are explicitly
    // rejected by their normal masks (never accepted as hair domains).
    auto bodyConsider = [&](HairDomain d, float mask, float extra = 1.0f) {
        consider(d, mask, extra);
    };
    switch (region) {
        case CharacterRegion::Thorax: {
            const float frontSide = smoothstepf(-0.03f, 0.04f, p.z);
            const float chestMod =
                0.45f + 0.55f * band(std::abs(p.x), 0.02f, 0.115f, 0.035f);
            const float backMod =
                0.50f + 0.50f * smoothstepf(1.14f, 1.38f, p.y);
            bodyConsider(HairDomain::Chest, frontSide, chestMod);
            bodyConsider(HairDomain::Back, 1.0f - frontSide, backMod);
            break;
        }
        case CharacterRegion::Abdomen: {
            const float frontSide = smoothstepf(-0.03f, 0.04f, p.z);
            const float abdomenMod = 0.50f + 0.50f *
                std::exp(-(p.x * p.x) / (0.035f * 0.035f));
            const float backMod = 0.55f + 0.45f *
                smoothstepf(0.98f, 1.14f, p.y);
            bodyConsider(HairDomain::Abdomen, frontSide, abdomenMod);
            bodyConsider(HairDomain::Back, 1.0f - frontSide, backMod);
            break;
        }
        case CharacterRegion::LeftUpperArm:
        case CharacterRegion::RightUpperArm:
            bodyConsider(HairDomain::UpperArms, 1.0f,
                         0.55f + 0.45f * smoothstepf(1.38f, 1.16f, p.y));
            break;
        case CharacterRegion::LeftForearm:
        case CharacterRegion::RightForearm:
            bodyConsider(HairDomain::Forearms, 1.0f,
                         0.55f + 0.45f * smoothstepf(1.14f, 0.92f, p.y));
            break;
        case CharacterRegion::LeftThigh:
        case CharacterRegion::RightThigh:
        case CharacterRegion::LeftLowerLeg:
        case CharacterRegion::RightLowerLeg:
            bodyConsider(HairDomain::Legs, 1.0f,
                         0.50f + 0.50f * smoothstepf(0.78f, 0.30f, p.y));
            break;
        case CharacterRegion::LeftHand:
        case CharacterRegion::RightHand:
        case CharacterRegion::LeftThumb:
        case CharacterRegion::LeftIndexFinger:
        case CharacterRegion::LeftMiddleFinger:
        case CharacterRegion::LeftRingFinger:
        case CharacterRegion::LeftLittleFinger:
        case CharacterRegion::RightThumb:
        case CharacterRegion::RightIndexFinger:
        case CharacterRegion::RightMiddleFinger:
        case CharacterRegion::RightRingFinger:
        case CharacterRegion::RightLittleFinger: {
            // Palmar side faces +Z in rest space; reject it completely.
            const float dorsalMask = 1.0f - smoothstepf(-0.22f, -0.02f, n.z);
            bodyConsider(HairDomain::DorsalHands, dorsalMask);
            break;
        }
        case CharacterRegion::LeftFoot:
        case CharacterRegion::RightFoot:
        case CharacterRegion::LeftFootToes:
        case CharacterRegion::RightFootToes: {
            // Plantar sole faces -Y; require the dorsal/upper foot normal.
            const float dorsalMask = smoothstepf(0.02f, 0.32f, n.y);
            bodyConsider(HairDomain::DorsalFeet, dorsalMask);
            break;
        }
        default:
            break;
    }
    if (best.weight <= 1.0e-6f) return false;
    outDomain = best.domain;
    outWeight = clamp01(best.weight);
    return true;
}

}  // namespace

glm::vec3 CharacterHairSystem::headCenterRest(
    const CharacterAnatomyProfile& profile) {
    const float heightScale = std::clamp(profile.face.faceHeight, 0.88f, 1.15f);
    return glm::vec3(0.0f, 1.750f - 0.079f * heightScale, -0.008f);
}

float CharacterHairSystem::headYRadiusRest(
    const CharacterAnatomyProfile& profile) {
    const float heightScale = std::clamp(profile.face.faceHeight, 0.88f, 1.15f);
    return 0.079f * heightScale;
}

float CharacterHairSystem::scalpCoverageMask(
    const HairBiologyProfile& hair, const glm::vec3& localNormalized,
    float* outElevation, float* outAzimuth) {
    glm::vec3 local = localNormalized;
    if (glm::length(local) < 1.0e-6f) local = glm::vec3(0.0f, 1.0f, 0.0f);
    const glm::vec3 dn = glm::normalize(local);
    const float el = std::asin(std::clamp(dn.y, -1.0f, 1.0f));
    const float az = std::atan2(dn.x, dn.z);
    if (outElevation) *outElevation = el;
    if (outAzimuth) *outAzimuth = az;
    const float front = clamp01(0.5f + 0.5f * std::cos(az));
    const float frontEl = glm::mix(0.06f, 0.46f,
                                   clamp01(hair.hairlineHeight));
    float boundary = glm::mix(-0.72f, frontEl,
                              smoothstepf(0.15f, 0.95f, front));
    const float temporal = std::exp(-std::pow((std::abs(az) - 1.05f) /
                                             0.32f, 2.0f));
    boundary += clamp01(hair.temporalRecession) * 0.42f * temporal;
    const float shapeTemple = std::exp(-std::pow((std::abs(az) - 0.62f) /
                                                0.26f, 2.0f));
    const float shapeCentre = std::exp(-std::pow(az / 0.28f, 2.0f));
    boundary += clamp01(hair.hairlineShape) * 0.22f *
                (shapeTemple - 0.80f * shapeCentre);
    boundary += clamp01(hair.asymmetry) * 0.10f * std::sin(az);
    const float mask = smoothstepf(boundary - 0.09f, boundary + 0.09f, el);
    const float crownWeight = smoothstepf(0.75f, 1.35f, el);
    const float backWeight = smoothstepf(-0.05f, -0.65f, el) * (1.0f - front);
    const float coverage = glm::mix(
        1.0f, clamp01(hair.crownCoverage),
        clamp01(std::max(crownWeight, backWeight * 0.85f)));
    return clamp01(mask * coverage);
}

uint32_t CharacterHairSystem::lodLevelAtDistance(float cameraDistanceMetres) {
    if (!std::isfinite(cameraDistanceMetres) || cameraDistanceMetres < 0.0f)
        return 0u;
    if (cameraDistanceMetres < CharacterHairGpuBuffer::kNearLodDistanceM)
        return 0u;
    if (cameraDistanceMetres < CharacterHairGpuBuffer::kFarLodDistanceM)
        return 1u;
    return 2u;
}

const char* CharacterHairSystem::lodLabel(uint32_t level) {
    switch (level) {
        case 0u: return "near (detailed fibres)";
        case 1u: return "medium (clumped/reduced fibre detail)";
        case 2u: return "far (compact scalp cap)";
        default: return "near (detailed fibres)";
    }
}

HairSystemMetrics CharacterHairSystem::estimateMetrics(
    const CharacterAnatomyProfile& profile, uint32_t maxStrands) {
    HairSystemMetrics m;
    const HairBiologyProfile& hair = profile.hair;
    const uint32_t capLimit = std::min(
        maxStrands, CharacterHairGpuBuffer::kMaxStrands);
    const float countScale = 0.55f + 0.45f * clamp01(profile.anatomyDetail);
    std::array<float, kHairDomainCount> caps{};
    double capSum = 0.0;
    for (size_t i = 0; i < kHairDomainCount; ++i) {
        const HairDomain d = static_cast<HairDomain>(i);
        if (hairDomainUsesExistingGeometry(d)) {
            caps[i] = 0.0f;
            continue;
        }
        const float density = hair.domainDensity(d) *
            (hairDomainIsScalp(d) ? clamp01(hair.scalpDensity) : 1.0f);
        caps[i] = static_cast<float>(kBaseCapByDomain[i]) * countScale *
                  density;
        capSum += static_cast<double>(caps[i]);
    }
    if (capSum > static_cast<double>(capLimit) && capSum > 0.0) {
        const float scale = static_cast<float>(capLimit / capSum);
        for (float& c : caps) c *= scale;
    }
    double weightedE = 0.0, weightedP = 0.0, weightedG = 0.0, weightSum = 0.0;
    for (size_t i = 0; i < kHairDomainCount; ++i) {
        const HairDomain d = static_cast<HairDomain>(i);
        const uint32_t count = static_cast<uint32_t>(std::lround(
            std::max(0.0f, caps[i])));
        if (hairDomainUsesExistingGeometry(d)) {
            m.estimatedExistingGeometryStrands +=
                static_cast<uint32_t>(std::lround(
                    static_cast<float>(kBaseCapByDomain[i]) * countScale));
            continue;
        }
        if (hairDomainIsScalp(d)) m.estimatedScalpStrands += count;
        else if (hairDomainIsFacial(d)) m.estimatedFacialStrands += count;
        else m.estimatedBodyStrands += count;
        if (count > 0u) {
            weightedE += count * hair.pigmentation.eumelanin *
                         hair.domainEumelaninScale(d);
            weightedP += count * hair.pigmentation.pheomelanin *
                         hair.domainPheomelaninScale(d);
            weightedG += count * clamp01(hair.pigmentation.greyWhiteFraction *
                                         hair.domainGreyScale(d));
            weightSum += count;
        }
    }
    m.estimatedTotalStrands = m.estimatedScalpStrands +
        m.estimatedFacialStrands + m.estimatedBodyStrands;
    m.emittedStrandCount = std::min(m.estimatedTotalStrands, capLimit);
    m.gpuStrandRecords = m.emittedStrandCount;
    const uint32_t nodes = m.emittedStrandCount == 0u
        ? 0u : CharacterHairGpuBuffer::nodeCountForStrands(m.emittedStrandCount);
    // Use a realistic balanced-tree node count estimate (<=2N-1 bound).
    const uint32_t actualNodes = m.emittedStrandCount == 0u
        ? 0u
        : std::max(1u, std::min(nodes,
            (m.emittedStrandCount + 1u) / 2u * 2u));
    m.gpuBvhNodeCount = actualNodes;
    m.gpuWordCount = CharacterHairGpuBuffer::wordCountForStrands(
        m.emittedStrandCount, actualNodes);
    m.gpuBytes = m.gpuWordCount * static_cast<uint32_t>(sizeof(glm::vec4));
    m.gpuPeakCapacityStrands = CharacterHairGpuBuffer::kMaxStrands;
    m.gpuPeakCapacityBytes =
        CharacterHairGpuBuffer::kMaxWords * static_cast<uint32_t>(sizeof(glm::vec4));
    if (weightSum > 1.0) {
        m.effectiveEumelanin = static_cast<float>(weightedE / weightSum);
        m.effectivePheomelanin = static_cast<float>(weightedP / weightSum);
        m.effectiveGreyFraction = static_cast<float>(weightedG / weightSum);
    } else {
        m.effectiveEumelanin = hair.pigmentation.eumelanin;
        m.effectivePheomelanin = hair.pigmentation.pheomelanin;
        m.effectiveGreyFraction = hair.pigmentation.greyWhiteFraction;
    }
    m.linearRgb = HairPigmentation::linearColor(
        m.effectiveEumelanin, m.effectivePheomelanin,
        m.effectiveGreyFraction, 0.5f);
    const auto srgbEncode = [](float c) {
        const float l = std::clamp(c, 0.0f, 1.0f);
        return l <= 0.0031308f ? 12.92f * l
                               : 1.055f * std::pow(l, 1.0f / 2.4f) - 0.055f;
    };
    m.srgb = glm::vec3(srgbEncode(m.linearRgb.x),
                       srgbEncode(m.linearRgb.y),
                       srgbEncode(m.linearRgb.z));
    hair.estimateAverageFibre(m.averageDiameterMicrometres,
                              m.averageLengthMm);
    m.currentLodLevel = 0u;
    m.currentLodLabel = lodLabel(0u);
    return m;
}

std::vector<CharacterHairStrand> CharacterHairSystem::generate(
    const std::vector<CharacterPrimitive>& primitives,
    const CharacterAnatomyProfile& profile, const CharacterSkeleton& skeleton,
    const SkeletonPose& basePose, float timeSeconds, uint32_t maxStrands,
    uint32_t* outCandidateCount, uint32_t* outRejectedCount) {
    std::vector<CharacterHairStrand> strands;
    if (maxStrands == 0u) return strands;
    const uint32_t limit = std::min(maxStrands,
                                    CharacterHairGpuBuffer::kMaxStrands);
    const HairBiologyProfile& hair = profile.hair;

    const SkeletonPose effective =
        CharacterAnatomyBuilder::effectivePose(skeleton, profile, basePose,
                                               timeSeconds);
    const auto restWorld = skeleton.restWorld();
    const auto posedWorld = skeleton.evaluateWorld(effective);
    const auto restRot = skeleton.evaluateWorldRotations(SkeletonPose{});
    const auto posedRot = skeleton.evaluateWorldRotations(effective);
    std::vector<glm::mat4> inverseDelta(kCharacterBoneCount);
    std::vector<glm::quat> inverseDeltaRot(kCharacterBoneCount);
    std::vector<glm::mat4> delta(kCharacterBoneCount);
    std::vector<glm::quat> deltaRot(kCharacterBoneCount);
    for (size_t b = 0; b < kCharacterBoneCount; ++b) {
        const glm::mat4 d = posedWorld[b] * glm::inverse(restWorld[b]);
        delta[b] = d;
        inverseDelta[b] = glm::inverse(d);
        const glm::quat dr = safeQuat(posedRot[b] * glm::conjugate(restRot[b]));
        deltaRot[b] = dr;
        inverseDeltaRot[b] = glm::conjugate(dr);
    }

    // Discover the actual cranium skin ellipsoid from the posed primitives.
    glm::vec3 headCenter = headCenterRest(profile);
    glm::vec3 headRadii(0.074f, headYRadiusRest(profile), 0.084f);
    {
        float bestArea = 0.0f;
        for (const CharacterPrimitive& prim : primitives) {
            if (prim.subtractive ||
                prim.region != CharacterRegion::Head ||
                prim.style != CharacterMaterialStyle::SkinEpidermis ||
                prim.layer != AnatomicalLayer::SkinEpidermis) continue;
            if (prim.kind != CharacterPrimitiveKind::Ellipsoid &&
                prim.kind != CharacterPrimitiveKind::Sphere) continue;
            const float area = prim.radii.x * prim.radii.y +
                               prim.radii.y * prim.radii.z +
                               prim.radii.z * prim.radii.x;
            if (area > bestArea) {
                bestArea = area;
                const size_t bi = static_cast<size_t>(prim.bone);
                if (bi < static_cast<size_t>(kCharacterBoneCount)) {
                    headCenter = glm::vec3(
                        inverseDelta[bi] * glm::vec4(prim.center, 1.0f));
                    const glm::quat rq =
                        safeQuat(inverseDeltaRot[bi] * prim.rotation);
                    const glm::vec3 rotated =
                        rq * glm::vec3(prim.radii.x, 0.0f, 0.0f);
                    headRadii = glm::vec3(glm::length(rotated),
                                          std::abs(prim.radii.y),
                                          glm::length(rq * glm::vec3(0.0f, 0.0f,
                                                                     prim.radii.z)));
                    headRadii = glm::max(headRadii, glm::vec3(0.03f));
                }
            }
        }
    }

    // Outer epidermis + existing hair-cap union model used to project
    // accepted roots onto the visible merged scalp surface. Without the cap,
    // scalp roots sampled on the underlying cranium would sit buried inside
    // the far-LOD cap lobes and only fringe strands would be visible.
    const auto isOuterSurfacePrimitive = [](const CharacterPrimitive& prim) {
        if (prim.subtractive) return false;
        if (prim.layer == AnatomicalLayer::SkinEpidermis &&
            prim.style == CharacterMaterialStyle::SkinEpidermis)
            return true;
        return prim.layer == AnatomicalLayer::HairClothing &&
               prim.style == CharacterMaterialStyle::Hair;
    };
    std::vector<CharacterPrimitive> skinPrimitives;
    skinPrimitives.reserve(primitives.size());
    for (const CharacterPrimitive& prim : primitives) {
        if (!isOuterSurfacePrimitive(prim)) continue;
        const size_t bi = static_cast<size_t>(prim.bone);
        CharacterPrimitive restPrim = prim;
        if (bi < kCharacterBoneCount) {
            restPrim.center = glm::vec3(
                inverseDelta[bi] * glm::vec4(prim.center, 1.0f));
            restPrim.rotation = safeQuat(inverseDeltaRot[bi] * prim.rotation);
        }
        skinPrimitives.push_back(restPrim);
    }
    CharacterSdfModel skinModel;
    if (!skinPrimitives.empty())
        skinModel.build(skinPrimitives,
                        profile.morphology.effectiveSurfaceBlendScale());
    std::vector<CharacterPrimitive> posedSkinPrimitives;
    posedSkinPrimitives.reserve(primitives.size());
    for (const CharacterPrimitive& prim : primitives) {
        if (!isOuterSurfacePrimitive(prim)) continue;
        posedSkinPrimitives.push_back(prim);
    }
    CharacterSdfModel posedSkinModel;
    if (!posedSkinPrimitives.empty())
        posedSkinModel.build(posedSkinPrimitives,
                             profile.morphology.effectiveSurfaceBlendScale());
    const uint64_t skinLayerMask =
        anatomicalLayerBit(AnatomicalLayer::SkinEpidermis) |
        anatomicalLayerBit(AnatomicalLayer::HairClothing);

    // Deterministic per-domain PRNG streams (existing SplitMix64/xoshiro256**).
    std::vector<DeterministicPrng> prngs;
    prngs.reserve(kHairDomainCount);
    for (size_t i = 0; i < kHairDomainCount; ++i) {
        prngs.emplace_back(DeterministicPrng::mixSeed(
            hair.seed, domainSalt(static_cast<HairDomain>(i))));
    }
    // Per-domain bounded target caps, scaled to the global strand bound.
    const float countScale = 0.55f + 0.45f * clamp01(profile.anatomyDetail);
    std::array<DomainWork, kHairDomainCount> work{};
    double capSum = 0.0;
    for (size_t i = 0; i < kHairDomainCount; ++i) {
        const HairDomain d = static_cast<HairDomain>(i);
        double cap = hairDomainUsesExistingGeometry(d)
            ? 0.0
            : static_cast<double>(kBaseCapByDomain[i]) * countScale;
        work[i].cap = static_cast<uint32_t>(std::lround(cap));
        capSum += cap;
    }
    if (capSum > static_cast<double>(limit) && capSum > 0.0) {
        const double scale = static_cast<double>(limit) / capSum;
        for (size_t i = 0; i < kHairDomainCount; ++i)
            work[i].cap = static_cast<uint32_t>(
                std::lround(static_cast<double>(work[i].cap) * scale));
    }
    std::array<bool, kHairDomainCount> emittedDomain{};
    for (size_t i = 0; i < kHairDomainCount; ++i)
        emittedDomain[i] = !hairDomainUsesExistingGeometry(
            static_cast<HairDomain>(i)) && work[i].cap > 0u;

    // Fair per-region allocation inside domains spanning multiple anatomical
    // regions (notably Legs = thigh + lower leg, Forearms L/R, DorsalHands
    // fingers). Without it primitive-order caps exhaust on the first thigh
    // before lower-leg primitives are sampled. Quotas are proportional to the
    // actual sampleable skin surface area per region and remain deterministic.
    std::array<double, static_cast<size_t>(CharacterRegion::Count)>
        regionArea{};
    const auto isSampleableSkin = [](const CharacterPrimitive& prim) {
        if (prim.subtractive ||
            prim.layer != AnatomicalLayer::SkinEpidermis ||
            prim.style != CharacterMaterialStyle::SkinEpidermis)
            return false;
        switch (prim.region) {
            case CharacterRegion::Head:
            case CharacterRegion::Face:
            case CharacterRegion::Mouth:
            case CharacterRegion::Thorax:
            case CharacterRegion::Abdomen:
            case CharacterRegion::LeftUpperArm:
            case CharacterRegion::RightUpperArm:
            case CharacterRegion::LeftForearm:
            case CharacterRegion::RightForearm:
            case CharacterRegion::LeftThigh:
            case CharacterRegion::RightThigh:
            case CharacterRegion::LeftLowerLeg:
            case CharacterRegion::RightLowerLeg:
            case CharacterRegion::LeftHand:
            case CharacterRegion::RightHand:
            case CharacterRegion::LeftThumb:
            case CharacterRegion::LeftIndexFinger:
            case CharacterRegion::LeftMiddleFinger:
            case CharacterRegion::LeftRingFinger:
            case CharacterRegion::LeftLittleFinger:
            case CharacterRegion::RightThumb:
            case CharacterRegion::RightIndexFinger:
            case CharacterRegion::RightMiddleFinger:
            case CharacterRegion::RightRingFinger:
            case CharacterRegion::RightLittleFinger:
            case CharacterRegion::LeftFoot:
            case CharacterRegion::RightFoot:
            case CharacterRegion::LeftFootToes:
            case CharacterRegion::RightFootToes:
                return true;
            default:
                return false;
        }
    };
    for (const CharacterPrimitive& prim : primitives) {
        if (!isSampleableSkin(prim)) continue;
        regionArea[static_cast<size_t>(prim.region)] +=
            primitiveAreaEstimate(prim);
    }
    auto domainUsesRegion = [](HairDomain domain,
                               CharacterRegion region) {
        if (hairDomainIsScalp(domain))
            return region == CharacterRegion::Head;
        if (domain == HairDomain::Sideburns)
            return region == CharacterRegion::Head ||
                   region == CharacterRegion::Face;
        if (hairDomainIsFacial(domain))
            return region == CharacterRegion::Face ||
                   region == CharacterRegion::Mouth;
        if (domain == HairDomain::Chest)
            return region == CharacterRegion::Thorax;
        if (domain == HairDomain::Abdomen)
            return region == CharacterRegion::Abdomen;
        if (domain == HairDomain::Back)
            return region == CharacterRegion::Thorax ||
                   region == CharacterRegion::Abdomen;
        if (domain == HairDomain::UpperArms)
            return region == CharacterRegion::LeftUpperArm ||
                   region == CharacterRegion::RightUpperArm;
        if (domain == HairDomain::Forearms)
            return region == CharacterRegion::LeftForearm ||
                   region == CharacterRegion::RightForearm;
        if (domain == HairDomain::Legs)
            return region == CharacterRegion::LeftThigh ||
                   region == CharacterRegion::RightThigh ||
                   region == CharacterRegion::LeftLowerLeg ||
                   region == CharacterRegion::RightLowerLeg;
        if (domain == HairDomain::DorsalHands)
            return region == CharacterRegion::LeftHand ||
                   region == CharacterRegion::RightHand ||
                   characterRegionIsHandDigit(region);
        if (domain == HairDomain::DorsalFeet)
            return region == CharacterRegion::LeftFoot ||
                   region == CharacterRegion::RightFoot ||
                   characterRegionIsFootToes(region);
        return false;
    };
    std::array<double, kHairDomainCount> domainRegionTotal{};
    for (size_t d = 0; d < kHairDomainCount; ++d) {
        const HairDomain domain = static_cast<HairDomain>(d);
        double total = 0.0;
        for (size_t r = 0;
             r < static_cast<size_t>(CharacterRegion::Count); ++r) {
            if (domainUsesRegion(domain,
                                 static_cast<CharacterRegion>(r)))
                total += regionArea[r];
        }
        domainRegionTotal[d] = total;
    }
    std::array<std::array<uint32_t,
                          static_cast<size_t>(CharacterRegion::Count)>,
               kHairDomainCount>
        bucketAccepted{};
    auto withinRegionQuota = [&](HairDomain domain,
                                 CharacterRegion region) {
        const size_t di = static_cast<size_t>(domain);
        const size_t ri = static_cast<size_t>(region);
        const double total = domainRegionTotal[di];
        if (total <= 0.0 || regionArea[ri] <= 0.0) return true;
        const uint32_t quota = std::max<uint32_t>(
            1u, static_cast<uint32_t>(std::lround(
                    static_cast<double>(work[di].cap) *
                    regionArea[ri] / total)));
        return bucketAccepted[di][ri] < quota;
    };

    uint32_t candidateCount = 0u;
    uint32_t rejectedCount = 0u;
    strands.reserve(std::min<uint32_t>(limit, 4096u));

    for (size_t pIndex = 0; pIndex < primitives.size(); ++pIndex) {
        const CharacterPrimitive& prim = primitives[pIndex];
        if (prim.subtractive ||
            prim.layer != AnatomicalLayer::SkinEpidermis ||
            prim.style != CharacterMaterialStyle::SkinEpidermis)
            continue;
        const CharacterRegion region = prim.region;
        const bool scalpRegion = region == CharacterRegion::Head;
        const bool faceRegion = region == CharacterRegion::Face ||
                                region == CharacterRegion::Mouth;
        const bool bodyRegion = region == CharacterRegion::Thorax ||
                                region == CharacterRegion::Abdomen ||
                                region == CharacterRegion::LeftUpperArm ||
                                region == CharacterRegion::RightUpperArm ||
                                region == CharacterRegion::LeftForearm ||
                                region == CharacterRegion::RightForearm ||
                                region == CharacterRegion::LeftThigh ||
                                region == CharacterRegion::RightThigh ||
                                region == CharacterRegion::LeftLowerLeg ||
                                region == CharacterRegion::RightLowerLeg ||
                                region == CharacterRegion::LeftHand ||
                                region == CharacterRegion::RightHand ||
                                region == CharacterRegion::LeftThumb ||
                                region == CharacterRegion::LeftIndexFinger ||
                                region == CharacterRegion::LeftMiddleFinger ||
                                region == CharacterRegion::LeftRingFinger ||
                                region == CharacterRegion::LeftLittleFinger ||
                                region == CharacterRegion::RightThumb ||
                                region == CharacterRegion::RightIndexFinger ||
                                region == CharacterRegion::RightMiddleFinger ||
                                region == CharacterRegion::RightRingFinger ||
                                region == CharacterRegion::RightLittleFinger ||
                                region == CharacterRegion::LeftFoot ||
                                region == CharacterRegion::RightFoot ||
                                region == CharacterRegion::LeftFootToes ||
                                region == CharacterRegion::RightFootToes;
        if (!scalpRegion && !faceRegion && !bodyRegion) continue;
        const size_t bi = static_cast<size_t>(prim.bone);
        if (bi >= kCharacterBoneCount) continue;
        const glm::vec3 restCenter = glm::vec3(
            inverseDelta[bi] * glm::vec4(prim.center, 1.0f));
        const glm::quat restQuat =
            safeQuat(inverseDeltaRot[bi] * prim.rotation);
        // Skip face primitives above the beard/jaw region (forehead/eyes).
        if (faceRegion && restCenter.y > headCenter.y - 0.005f) continue;
        const float area = primitiveAreaEstimate(prim);
        const float cellArea = scalpRegion ? 7.0e-6f
            : (faceRegion ? 2.2e-5f : 4.0e-5f);
        const int sampleCount = std::clamp(
            static_cast<int>(std::lround(area / cellArea)), 6, 12000);
        const uint64_t phaseSeed = DeterministicPrng::mixSeed(
            hair.seed, 0x51ed270bull ^ (static_cast<uint64_t>(pIndex) *
                                        0x9e3779b97f4a7c15ull));
        const float phaseU = hashUnit(phaseSeed);
        const float phaseV = hashUnit(phaseSeed ^ 0xa5a5a5a5u);

        for (int sample = 0; sample < sampleCount; ++sample) {
            if (strands.size() >= limit) break;
            // All domains that can still accept work may be saturated.
            bool anyWork = false;
            for (size_t d = 0; d < kHairDomainCount; ++d)
                if (emittedDomain[d] && work[d].accepted < work[d].cap)
                    anyWork = true;
            if (!anyWork) break;
            ++candidateCount;
            // Low-discrepancy surface sample (R2 sequence shifted by a
            // deterministic per-primitive seed phase; no grid, no hash-only
            // placement).
            SurfaceSample samplePoint;
            const uint32_t shiftedIndex = static_cast<uint32_t>(
                sample + static_cast<int>(phaseU * 997.0f) +
                static_cast<int>(phaseV * 389.0f));
            if (!sampleSurface(prim, restCenter, restQuat, shiftedIndex,
                               samplePoint))
                continue;
            HairDomain domain = HairDomain::ScalpVertex;
            float weight = 0.0f;
            if (!classifyDomain(hair, profile, region, samplePoint.p,
                                samplePoint.n, headCenter, headRadii, domain,
                                weight)) {
                ++rejectedCount;
                continue;
            }
            const size_t di = static_cast<size_t>(domain);
            if (!emittedDomain[di] || work[di].accepted >= work[di].cap ||
                !withinRegionQuota(domain, region)) {
                ++rejectedCount;
                continue;
            }
            const double coin = prngs[di].nextUniform();
            if (coin >= static_cast<double>(weight)) {
                ++rejectedCount;
                continue;
            }
            // Project the accepted primitive-surface point onto the merged
            // outer skin union surface so overlapping torso/limb/facial
            // primitives never bury roots/fibres inside the skin.
            if (skinModel.valid()) {
                glm::vec3 projected = samplePoint.p;
                glm::vec3 projectedNormal = samplePoint.n;
                float d = skinModel.evaluate(projected, skinLayerMask);
                if (!std::isfinite(d)) {
                    ++rejectedCount;
                    continue;
                }
                if (std::abs(d) >= 8.0e-4f) {
                    // Push along the sampled primitive normal first; only use
                    // the full merged-skin gradient when the cheap projection
                    // leaves the root buried in an overlapping neighbour.
                    projected += projectedNormal * (-d);
                    d = skinModel.evaluate(projected, skinLayerMask);
                    if (d < -1.4e-3f) {
                        glm::vec3 grad;
                        if (skinModel.evaluateNormal(projected, grad,
                                                     skinLayerMask, 0.0007f)) {
                            projected -= grad * d;
                            projectedNormal = grad;
                            d = skinModel.evaluate(projected, skinLayerMask);
                        }
                    }
                }
                if (!std::isfinite(d) || std::abs(d) > 3.0e-3f ||
                    glm::length(projected - samplePoint.p) > 0.045f) {
                    ++rejectedCount;
                    continue;
                }
                samplePoint.p = projected;
                samplePoint.n = projectedNormal;
                // Re-evaluate the domain against the actual outer surface.
                HairDomain projectedDomain;
                float projectedWeight = 0.0f;
                if (!classifyDomain(hair, profile, region, samplePoint.p,
                                    samplePoint.n, headCenter, headRadii,
                                    projectedDomain, projectedWeight)) {
                    ++rejectedCount;
                    continue;
                }
                domain = projectedDomain;
                const size_t newDi = static_cast<size_t>(domain);
                if (!emittedDomain[newDi] ||
                    work[newDi].accepted >= work[newDi].cap ||
                    !withinRegionQuota(domain, region)) {
                    ++rejectedCount;
                    continue;
                }
            }
            const size_t adi = static_cast<size_t>(domain);
            // ── Accepted strand: build continuous fibre properties ────────
            DeterministicPrng& rng = prngs[adi];
            const float rLen = static_cast<float>(rng.nextUniform());
            const float rDia = static_cast<float>(rng.nextUniform());
            const float rCurl = static_cast<float>(rng.nextUniform());
            const float rWave = static_cast<float>(rng.nextUniform());
            const float rDir1 = static_cast<float>(rng.nextUniform());
            const float rDir2 = static_cast<float>(rng.nextUniform());
            const float rCol1 = static_cast<float>(rng.nextUniform());
            const float rCol2 = static_cast<float>(rng.nextUniform());
            const float rGrey = static_cast<float>(rng.nextUniform());
            const float rTone = static_cast<float>(rng.nextUniform());
            const float rClump = static_cast<float>(rng.nextUniform());
            const float rCurlAngle = static_cast<float>(rng.nextUniform());
            const float rWavePhase = static_cast<float>(rng.nextUniform());

            const float var = clamp01(hair.perStrandVariation) *
                              clamp01(hair.variationIntensity + 0.35f);
            const float terminal = hair.terminalisationFor(domain);
            const glm::vec3 N = glm::normalize(samplePoint.n);
            const glm::vec3 P = samplePoint.p;

            float lengthMm = domainBaseLengthMm(hair, domain) *
                glm::mix(1.0f, 0.30f, 1.0f - terminal);
            lengthMm *= 1.0f + var * (2.0f * rLen - 1.0f) * 0.45f;
            float diameterUm =
                glm::mix(kVellusDiameterUm, hair.fibreDiameterMicrometres,
                         terminal) *
                hair.domainDiameterScale(domain);
            diameterUm *= 1.0f + var * (2.0f * rDia - 1.0f) * 0.35f;
            if (hairDomainIsFacial(domain)) {
                const float groom = clamp01(hair.beardGrooming);
                lengthMm *= glm::mix(1.0f, 0.85f, groom);
                lengthMm = glm::mix(lengthMm,
                                    std::min(lengthMm,
                                             domainBaseLengthMm(hair, domain)),
                                    groom * 0.75f);
            }
            lengthMm = glm::clamp(lengthMm, 0.6f, 400.0f);
            diameterUm = glm::clamp(diameterUm, 12.0f, 180.0f);
            float curlScale = hair.domainCurlScale(domain) *
                (1.0f + var * (2.0f * rCurl - 1.0f) * 0.55f);
            if (hairDomainIsFacial(domain))
                curlScale *= 1.0f - 0.65f * clamp01(hair.beardGrooming);
            float waveScale = 1.0f + var * (2.0f * rWave - 1.0f) * 0.55f;
            if (hairDomainIsFacial(domain))
                waveScale *= 1.0f - 0.60f * clamp01(hair.beardGrooming);
            const float sideSign = P.x >= 0.0f ? 1.0f : -1.0f;
            const float asym = clamp01(hair.asymmetry);
            curlScale *= 1.0f + asym * 0.18f * sideSign;
            float clump = clamp01(hair.clumping) *
                (1.0f + var * (2.0f * rClump - 1.0f) * 0.4f);
            if (hairDomainIsFacial(domain))
                clump *= 1.0f - 0.50f * clamp01(hair.beardGrooming);
            clump = clamp01(clump);

            const float rootRadius = std::max(6.0e-6f,
                diameterUm * 1.0e-6f * 0.5f);
            const float taper = glm::clamp(
                hair.taper * (1.0f + var * (rDia - 0.5f) * 0.25f),
                0.05f, 0.95f);
            const float tipRadius = std::max(5.0e-6f, rootRadius * taper);
            const float midRadius = std::max(
                tipRadius, rootRadius * (0.72f + 0.16f * taper));

            // Local growth frame: anatomical flow projected onto the surface
            // tangent, inclination relative to the outward normal, clump and
            // per-strand variation.
            glm::vec3 flowVector(0.0f, -1.0f, 0.0f);
            if (hairDomainIsScalp(domain)) {
                // Crown whorl stream: fibres flow away from the vertex/crown
                // and downward across frontal/temporal/occipital scalp instead
                // of degenerating to arbitrary tangents at the crown pole.
                const glm::vec3 crown =
                    headCenter + glm::vec3(0.0f, 0.94f * headRadii.y,
                                           -0.16f * headRadii.z);
                const float partSign = (hair.seed & 1ull) ? 1.0f : -1.0f;
                const float sideSweep = partSign *
                    (0.35f + 0.90f * asym) * headRadii.x;
                flowVector = (P - crown) +
                             glm::vec3(sideSweep, -0.85f * headRadii.y, 0.0f);
            } else if (domain == HairDomain::Sideburns) {
                flowVector = glm::vec3(P.x - headCenter.x,
                                       -0.35f * headRadii.y,
                                       P.z - headCenter.z);
            } else if (hairDomainIsFacial(domain)) {
                // Beard/moustache flows predominantly downward along the face
                // with only a slight lateral fan, so side views read as fibres
                // instead of foreshortened inward-pointing dots.
                flowVector = glm::vec3(P.x * 0.12f, -1.0f, 0.12f);
            } else {
                flowVector = glm::vec3(0.0f, -1.0f, 0.0f) + N * 0.15f;
            }
            glm::vec3 flowT = flowVector - N * glm::dot(flowVector, N);
            if (glm::length(flowT) < 1.0e-5f) flowT = orthoTangent(N);
            flowT = glm::normalize(flowT);
            glm::vec3 bitangent = glm::cross(N, flowT);
            if (glm::length(bitangent) < 1.0e-5f) bitangent = orthoTangent(N);
            bitangent = glm::normalize(bitangent);
            const float clumpFreq = 33.0f;
            const glm::vec3 clumpField(
                std::sin(P.y * clumpFreq + P.z * 19.0f + hair.seed * 0.001f),
                std::cos(P.z * clumpFreq + P.x * 17.0f),
                std::sin(P.x * clumpFreq + P.y * 23.0f));
            glm::vec3 clumpT = clumpField - N * glm::dot(clumpField, N);
            if (glm::length(clumpT) > 1.0e-5f)
                clumpT = glm::normalize(clumpT);
            const float inclDeg = std::clamp(
                hair.inclinationDegrees + (rDir1 - 0.5f) * 18.0f * var,
                0.0f, 88.0f);
            const float incl = glm::radians(inclDeg);
            const glm::vec3 tangentDir = glm::normalize(
                flowT +
                bitangent * (hair.growthDirectionBias * 0.45f +
                             (rDir2 - 0.5f) * 0.35f * var) +
                clumpT * (clump * 0.28f));
            glm::vec3 dir = glm::normalize(N * std::cos(incl) +
                                           tangentDir * std::sin(incl));
            if (glm::length(dir) < 1.0e-5f) dir = N;

            const float lengthM = lengthMm * 0.001f;
            const float curlRadiusM = std::max(hair.curlRadiusMm * 0.001f,
                                               0.003f);
            const float turn = std::clamp(
                hair.curlAmount * curlScale * lengthM / curlRadiusM,
                0.0f, 4.6f);
            // Choose a per-strand bend plane perpendicular to growth.
            glm::vec3 b1 = glm::cross(dir, N);
            if (glm::length(b1) < 1.0e-5f) b1 = glm::cross(dir, bitangent);
            if (glm::length(b1) < 1.0e-5f) b1 = orthoTangent(dir);
            b1 = glm::normalize(b1);
            glm::vec3 b2 = glm::normalize(glm::cross(dir, b1));
            const float curlAng = 2.0f * kPi * rCurlAngle;
            const glm::vec3 bend = glm::normalize(
                b1 * std::cos(curlAng) + b2 * std::sin(curlAng));
            glm::vec3 waveDir = glm::normalize(glm::cross(dir, bend));
            const float a = std::max(turn, 1.0e-4f);
            const glm::vec3 embeddedRoot =
                P - N * std::clamp(rootRadius * 3.0f, 0.00018f, 0.0016f);
            // Curved growth path: a short root-tangent exit then a gravity/
            // anatomical-flow bend so longer fibres drape along the surface
            // instead of shooting radially outward like spikes. The curl arc
            // contributes only its transverse deflection (the straight part is
            // already in the quadratic path).
            const bool scalpLike = hairDomainIsScalp(domain) ||
                                   domain == HairDomain::Sideburns;
            glm::vec3 endVector;
            if (scalpLike) {
                endVector = glm::vec3(0.0f, -0.80f, -0.10f) +
                            flowT * 0.30f + N * 0.08f;
            } else if (hairDomainIsFacial(domain)) {
                endVector = glm::vec3(0.0f, -1.0f, 0.06f) +
                            flowT * 0.12f + N * 0.10f;
            } else {
                endVector = glm::vec3(0.0f, -1.0f, 0.0f) +
                            flowT * 0.15f + N * 0.12f;
            }
            if (glm::length(endVector) < 1.0e-5f) endVector = flowT;
            const glm::vec3 endDir = glm::normalize(endVector);
            const float drape = smoothstepf(0.010f, 0.060f, lengthM);
            const glm::vec3 startDir = glm::normalize(
                glm::mix(dir, endDir, 0.30f * drape));
            const float liftFrac = glm::mix(0.35f, 0.20f,
                                            smoothstepf(0.03f, 0.12f,
                                                        lengthM));
            const glm::vec3 p0 = embeddedRoot;
            const glm::vec3 p1 = p0 + startDir * (liftFrac * lengthM);
            const glm::vec3 p2 = p1 + endDir * ((1.0f - liftFrac) * lengthM);
            auto pathPoint = [&](float t) {
                const float u = 1.0f - t;
                glm::vec3 point = u * u * p0 + 2.0f * u * t * p1 +
                                  t * t * p2;
                if (turn >= 1.0e-3f) {
                    const float at = a * t;
                    const glm::vec3 arc =
                        dir * (lengthM * (std::sin(at) / a)) +
                        bend * (lengthM * ((1.0f - std::cos(at)) / a));
                    point += arc - dir * (lengthM * t);
                }
                return point;
            };
            glm::vec3 midRest = pathPoint(0.5f);
            glm::vec3 tipRest = pathPoint(1.0f);
            const float waveAmp = clamp01(hair.waviness) * waveScale *
                lengthM * 0.14f * (0.55f + 0.9f * var);
            const float wavePhase = 2.0f * kPi * rWavePhase;
            midRest += waveDir * (waveAmp * std::sin(wavePhase + 1.1f));
            tipRest += waveDir * (waveAmp * std::sin(wavePhase + 2.6f));
            // Follicles always emerge on the outward side of the epidermis;
            // strong curl/wave bend planes may not cancel the normal exit.
            const float minMidOut = 0.08f * lengthM + 0.0005f;
            const float midOut = glm::dot(midRest - embeddedRoot, N);
            if (midOut < minMidOut)
                midRest += N * (minMidOut - midOut);
            // Keep the generated curve clear of the merged skin union (ears,
            // neck, temporalis concavities, digit overlaps) by following the
            // local field normal instead of a single root direction.
            auto clearPoint = [&](CharacterSdfModel& model, glm::vec3& point,
                                  const glm::vec3& fallbackNormal) {
                if (!model.valid()) return true;
                float d = model.evaluate(point, skinLayerMask);
                if (!std::isfinite(d)) return false;
                for (int iter = 0; iter < 3 && d < -0.0004f; ++iter) {
                    glm::vec3 grad;
                    if (model.evaluateNormal(point, grad, skinLayerMask,
                                             0.0007f) &&
                        glm::length(grad) > 1.0e-5f) {
                        point -= grad * (d - 0.0005f);
                    } else {
                        point += fallbackNormal * (-d + 0.0005f);
                    }
                    d = model.evaluate(point, skinLayerMask);
                }
                return std::isfinite(d) && d > -0.0035f;
            };
            if (skinModel.valid()) {
                bool clear = true;
                for (glm::vec3* point : {&midRest, &tipRest})
                    if (!clearPoint(skinModel, *point, N)) clear = false;
                if (!clear) {
                    ++rejectedCount;
                    continue;
                }
            }

            // Per-fibre pigmentation independent of skin: regional scales,
            // grey/white probability, bounded fibre variation and continuous
            // vellus dilution.
            const float regionalWave = 1.0f +
                clamp01(hair.pigmentation.regionalVariation) *
                (0.30f * std::sin(P.y * 41.0f + P.x * 37.0f) +
                 0.22f * std::cos(P.z * 47.0f));
            float eum = hair.pigmentation.eumelanin *
                hair.domainEumelaninScale(domain) * regionalWave *
                (1.0f + clamp01(hair.pigmentation.fibreVariation) *
                            (0.45f * (2.0f * rCol1 - 1.0f) -
                             0.25f * var));
            float pheo = hair.pigmentation.pheomelanin *
                hair.domainPheomelaninScale(domain) * regionalWave *
                (1.0f + clamp01(hair.pigmentation.fibreVariation) *
                            (0.45f * (2.0f * rCol2 - 1.0f)));
            eum *= glm::mix(0.35f, 1.0f, terminal);
            pheo *= glm::mix(0.30f, 1.0f, terminal);
            eum = clamp01(eum / HairPigmentation::kMaxMelanin) *
                  HairPigmentation::kMaxMelanin;
            pheo = clamp01(pheo / HairPigmentation::kMaxMelanin) *
                   HairPigmentation::kMaxMelanin;
            const float greyProb = clamp01(
                hair.pigmentation.greyWhiteFraction *
                hair.domainGreyScale(domain) * regionalWave);
            float grey = rGrey < greyProb ? 1.0f : 0.0f;
            grey = std::max(grey, (1.0f - terminal) * 0.35f);
            const float tone = clamp01(0.5f +
                clamp01(hair.pigmentation.fibreVariation) *
                    (2.0f * rTone - 1.0f) * 0.55f);

            CharacterHairStrand strand;
            strand.root = glm::vec3(delta[bi] *
                                    glm::vec4(embeddedRoot, 1.0f));
            strand.mid = glm::vec3(delta[bi] * glm::vec4(midRest, 1.0f));
            strand.tip = glm::vec3(delta[bi] * glm::vec4(tipRest, 1.0f));
            if (posedSkinModel.valid()) {
                bool clear = true;
                const glm::vec3 posedNormal =
                    glm::normalize(deltaRot[bi] * N);
                for (glm::vec3* point : {&strand.mid, &strand.tip})
                    if (!clearPoint(posedSkinModel, *point, posedNormal))
                        clear = false;
                if (!clear) {
                    ++rejectedCount;
                    continue;
                }
            }
            strand.rootRadius = rootRadius;
            strand.midRadius = midRadius;
            strand.tipRadius = tipRadius;
            strand.rootNormal = glm::normalize(deltaRot[bi] * N);
            strand.curlRadiusMm = hair.curlRadiusMm;
            strand.waviness = clamp01(hair.waviness * waveScale);
            strand.roughness = clamp01(hair.roughness);
            strand.specularStrength = clamp01(hair.specularStrength);
            strand.clumping = clump;
            strand.asymmetry = asym;
            strand.eumelanin = eum;
            strand.pheomelanin = pheo;
            strand.greyWhite = clamp01(grey);
            strand.tone = tone;
            strand.domain = domain;
            strand.region = region;
            strand.material = CharacterMaterialStyle::Hair;
            strand.variantRank = static_cast<uint32_t>(
                (work[adi].accepted * 53u + di * 17u) % 128u);
            if (!strand.valid()) {
                ++rejectedCount;
                continue;
            }
            strands.push_back(strand);
            ++work[adi].accepted;
            ++bucketAccepted[adi][static_cast<size_t>(region)];
        }
        if (strands.size() >= limit) break;
    }
    if (outCandidateCount) *outCandidateCount = candidateCount;
    if (outRejectedCount) *outRejectedCount = rejectedCount;
    return strands;
}
