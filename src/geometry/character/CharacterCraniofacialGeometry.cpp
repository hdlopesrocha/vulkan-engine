#include "src/geometry/character/CharacterCraniofacialGeometry.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

#include <glm/gtc/constants.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtx/quaternion.hpp>

#include "src/core/character/CharacterBoneId.hpp"
#include "src/core/character/CharacterRegion.hpp"
#include "src/geometry/character/CharacterMaterialStyle.hpp"
#include "src/geometry/character/CharacterSkullFrame.hpp"
#include "src/geometry/character/CharacterSurfaceGroup.hpp"

namespace {

constexpr float kPi = glm::pi<float>();

glm::quat rotX(float a) { return glm::angleAxis(a, glm::vec3(1, 0, 0)); }
glm::quat rotY(float a) { return glm::angleAxis(a, glm::vec3(0, 1, 0)); }
glm::quat rotZ(float a) { return glm::angleAxis(a, glm::vec3(0, 0, 1)); }

glm::quat frameQuat(const glm::vec3& xAxis, const glm::vec3& yAxis,
                    const glm::vec3& zAxis) {
    return glm::normalize(glm::quat_cast(
        glm::mat3(glm::normalize(xAxis), glm::normalize(yAxis),
                  glm::normalize(zAxis))));
}

glm::quat plateQuat(const glm::vec3& normal, const glm::vec3& lengthAxis) {
    const glm::vec3 n = glm::length(normal) > 1.0e-7f
        ? glm::normalize(normal) : glm::vec3(0.0f, 0.0f, 1.0f);
    glm::vec3 y = lengthAxis - n * glm::dot(lengthAxis, n);
    if (glm::length(y) < 1.0e-6f) {
        y = std::abs(n.y) < 0.8f ? glm::vec3(0.0f, 1.0f, 0.0f)
                                 : glm::vec3(1.0f, 0.0f, 0.0f);
        y -= n * glm::dot(y, n);
    }
    y = glm::normalize(y);
    const glm::vec3 x = glm::normalize(glm::cross(y, n));
    return frameQuat(x, y, n);
}

CharacterPrimitive basePrimitive(CharacterPrimitiveKind kind,
                                 const glm::vec3& center,
                                 const glm::vec3& radii,
                                 const glm::quat& rotation,
                                 CharacterBoneId bone,
                                 CharacterMaterialStyle style,
                                 AnatomicalLayer layer, float blend,
                                 SkullPart part, uint32_t group,
                                 bool subtractive = false) {
    CharacterPrimitive p;
    p.kind = kind;
    p.center = center;
    p.radii = radii;
    p.rotation = rotation;
    p.style = style;
    p.layer = layer;
    p.bone = bone;
    p.region = characterRegionForBone(bone);
    p.blendRadius = std::max(0.00025f, blend);
    p.surfaceGroup = group;
    p.surfaceSubId = static_cast<uint32_t>(part);
    p.subtractive = subtractive;
    return p;
}

CharacterPrimitive skullEllipsoid(
    const glm::vec3& center, const glm::vec3& radii,
    const glm::quat& rotation, CharacterBoneId bone, SkullPart part,
    float blend, float scale = 1.0f, uint32_t group = 0u,
    bool subtractive = false) {
    if (group == 0u) group = CharacterSurfaceGroupId::kSkullBone;
    return basePrimitive(CharacterPrimitiveKind::Ellipsoid, center,
                         radii * scale, rotation, bone,
                         CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
                         blend, part, group, subtractive);
}

CharacterPrimitive skullCapsule(
    const glm::vec3& a, const glm::vec3& b, float ra, float rb,
    CharacterBoneId bone, SkullPart part, float blend,
    float scale = 1.0f, uint32_t group = 0u, bool subtractive = false) {
    if (group == 0u) group = CharacterSurfaceGroupId::kSkullBone;
    const glm::vec3 delta = b - a;
    const float len = glm::length(delta);
    const glm::vec3 axis = len > 1.0e-8f ? delta / len
                                         : glm::vec3(0.0f, 1.0f, 0.0f);
    const glm::quat rot = glm::normalize(
        glm::rotation(glm::vec3(0.0f, 1.0f, 0.0f), axis));
    return basePrimitive(
        CharacterPrimitiveKind::TaperedCapsule, 0.5f * (a + b),
        glm::vec3(std::max(ra * scale, 0.0004f),
                  std::max(rb * scale, 0.0004f),
                  std::max(0.5f * len, 0.0006f)),
        rot, bone, CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
        blend, part, group, subtractive);
}

CharacterPrimitive skullBox(
    const glm::vec3& center, const glm::vec3& halfExtents, float bevel,
    const glm::quat& rotation, CharacterBoneId bone, SkullPart part,
    float blend, float scale = 1.0f, uint32_t group = 0u,
    bool subtractive = false) {
    if (group == 0u) group = CharacterSurfaceGroupId::kSkullBone;
    CharacterPrimitive p = basePrimitive(
        CharacterPrimitiveKind::RoundedBox, center, halfExtents * scale,
        rotation, bone, CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
        blend, part, group, subtractive);
    p.bevel = std::max(0.0002f,
                       std::min(bevel * scale,
                                std::min(halfExtents.x * scale,
                                         std::min(halfExtents.y * scale,
                                                  halfExtents.z * scale)) *
                                    0.9f));
    return p;
}

CharacterPrimitive skullPlate(
    const glm::vec3& center, const glm::vec3& normal,
    const glm::vec3& lengthAxis, float halfWidth, float halfLength,
    float halfThickness, const glm::vec2& curvature, float profilePower,
    float taper, float bevel, CharacterBoneId bone, SkullPart part,
    float blend, float scale = 1.0f, uint32_t group = 0u,
    bool subtractive = false) {
    if (group == 0u) group = CharacterSurfaceGroupId::kSkullBone;
    CharacterPrimitive p = basePrimitive(
        CharacterPrimitiveKind::CurvedPlate, center,
        glm::vec3(halfWidth, halfLength, halfThickness) * scale,
        plateQuat(normal, lengthAxis), bone, CharacterMaterialStyle::Bone,
        AnatomicalLayer::Bone, blend, part, group, subtractive);
    p.curvature = glm::vec2(std::clamp(curvature.x, 0.0f, 0.45f),
                            std::clamp(curvature.y, 0.0f, 0.35f));
    p.profilePower = std::clamp(profilePower, 2.0f, 4.0f);
    p.sweepCapScale = std::clamp(taper, 0.45f, 1.10f);
    p.bevel = std::max(0.00015f,
                       std::min(bevel * scale,
                                std::min(halfWidth * scale,
                                         std::min(halfLength * scale,
                                                  halfThickness * scale)) *
                                    0.85f));
    return p;
}

CharacterPrimitive skullSweep(
    const std::vector<glm::vec3>& points,
    const std::vector<float>& widths,
    const std::vector<float>& thicknesses, const glm::vec3& normal,
    CharacterBoneId bone, SkullPart part, float blend, uint32_t group,
    float profilePower = 2.1f, float capScale = 0.72f,
    bool interpolate = false) {
    const size_t controlCount =
        std::min({points.size(), widths.size(), thicknesses.size()});
    if (controlCount < 2u) return skullEllipsoid(
        points.empty() ? glm::vec3(0.0f) : points[0], glm::vec3(0.004f),
        glm::quat(1, 0, 0, 0), bone, part, blend, 1.0f, group);
    std::vector<glm::vec3> pts;
    std::vector<float> ws, ts;
    if (interpolate && controlCount > 2u) {
        const int n = static_cast<int>(controlCount);
        const int count = std::max(9, 2 * n - 1);
        pts.reserve(static_cast<size_t>(count));
        ws.reserve(static_cast<size_t>(count));
        ts.reserve(static_cast<size_t>(count));
        const auto clip = [&](int i) {
            return std::clamp(i, 0, n - 1);
        };
        for (int i = 0; i < count; ++i) {
            const float u = static_cast<float>(i) /
                            static_cast<float>(count - 1);
            const float scaled = u * static_cast<float>(n - 1);
            const int seg = std::min(static_cast<int>(scaled), n - 2);
            const float f = scaled - static_cast<float>(seg);
            const float f2 = f * f;
            const float f3 = f2 * f;
            const glm::vec3 p0 = points[static_cast<size_t>(clip(seg - 1))];
            const glm::vec3 p1 = points[static_cast<size_t>(seg)];
            const glm::vec3 p2 = points[static_cast<size_t>(seg + 1)];
            const glm::vec3 p3 = points[static_cast<size_t>(clip(seg + 2))];
            pts.push_back(0.5f * (2.0f * p1 + (-p0 + p2) * f +
                (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * f2 +
                (-p0 + 3.0f * p1 - 3.0f * p2 + p3) * f3));
            ws.push_back(glm::mix(widths[static_cast<size_t>(seg)],
                                  widths[static_cast<size_t>(seg + 1)], f));
            ts.push_back(glm::mix(thicknesses[static_cast<size_t>(seg)],
                                  thicknesses[static_cast<size_t>(seg + 1)],
                                  f));
        }
    } else {
        pts.assign(points.begin(), points.begin() +
                      static_cast<std::ptrdiff_t>(controlCount));
        ws.assign(widths.begin(), widths.begin() +
                      static_cast<std::ptrdiff_t>(controlCount));
        ts.assign(thicknesses.begin(), thicknesses.begin() +
                      static_cast<std::ptrdiff_t>(controlCount));
    }
    glm::vec3 center(0.0f);
    for (const glm::vec3& q : pts) center += q;
    center /= static_cast<float>(pts.size());
    CharacterPrimitive p = basePrimitive(
        CharacterPrimitiveKind::SweptTube, center,
        glm::vec3(0.006f, 0.006f, 0.05f), glm::quat(1, 0, 0, 0), bone,
        CharacterMaterialStyle::Bone, AnatomicalLayer::Bone, blend, part,
        group);
    p.profilePower = std::clamp(profilePower, 2.0f, 4.0f);
    p.sweepCapScale = std::clamp(capScale, 0.05f, 1.5f);
    p.sweep.reserve(pts.size());
    float meanW = 0.0f, meanT = 0.0f, halfLen = 0.0f;
    for (size_t i = 0; i < pts.size(); ++i) {
        const glm::vec3 prev = pts[i > 0u ? i - 1u : i];
        const glm::vec3 next = pts[i + 1u < pts.size() ? i + 1u : i];
        const glm::vec3 tangent = next - prev;
        glm::vec3 nrm = normal;
        if (glm::length(nrm) < 1.0e-5f) {
            nrm = std::abs(tangent.y) < 0.8f ? glm::vec3(0.0f, 1.0f, 0.0f)
                                             : glm::vec3(1.0f, 0.0f, 0.0f);
        }
        CharacterSweepSample s;
        s.position = pts[i] - center;
        s.radii = glm::vec2(std::max(ws[i], 0.0004f),
                            std::max(ts[i], 0.0004f));
        s.normal = nrm;
        p.sweep.push_back(s);
        meanW += ws[i];
        meanT += ts[i];
        if (i > 0u)
            halfLen += 0.5f * glm::length(pts[i] - pts[i - 1u]);
    }
    const float inv = 1.0f / static_cast<float>(pts.size());
    p.radii = glm::vec3(std::max(meanW * inv, 0.0004f),
                        std::max(meanT * inv, 0.0004f),
                        std::max(halfLen, 0.004f));
    return p;
}

// Ellipsoid surface point along a direction (used to place vault plates and
// temporal/flat-bone primitives exactly on the cranial outer table).
glm::vec3 ellipsoidSurface(const glm::vec3& center, const glm::vec3& radii,
                           const glm::vec3& direction) {
    const glm::vec3 d = glm::length(direction) > 1.0e-7f
        ? glm::normalize(direction) : glm::vec3(0.0f, 0.0f, 1.0f);
    const float denom = std::sqrt(
        (d.x * d.x) / (radii.x * radii.x) +
        (d.y * d.y) / (radii.y * radii.y) +
        (d.z * d.z) / (radii.z * radii.z));
    return center + d / std::max(denom, 1.0e-5f);
}

glm::vec3 ellipsoidNormal(const glm::vec3& center, const glm::vec3& radii,
                          const glm::vec3& point) {
    const glm::vec3 q = point - center;
    const glm::vec3 n(q.x / (radii.x * radii.x),
                      q.y / (radii.y * radii.y),
                      q.z / (radii.z * radii.z));
    return glm::length(n) > 1.0e-8f ? glm::normalize(n)
                                    : glm::vec3(0.0f, 1.0f, 0.0f);
}

}  // namespace

std::vector<CharacterPrimitive>
CharacterCraniofacialGeometry::build(const CharacterSkeleton& skeleton,
                                     const CharacterAnatomyProfile& profile) {
    const CharacterSkullFrame frame =
        CharacterSkullFrame::derive(skeleton, profile);
    const SkeletalMorphology& morph = profile.skeletal;
    const float stature = std::clamp(profile.proportions.height, 1.35f, 2.15f);
    const float base = stature / 1.75f;
    const float robust = std::clamp(morph.robusticity, 0.80f, 1.20f);
    const float asym = std::clamp(morph.asymmetry, -1.0f, 1.0f);
    // Facial/lateral skeleton horizontal scale from the same frame-derived
    // width combination that positions the orbital anchors (0.96 cranial +
    // 0.04 facial width contribution); neutral equals 1.0.
    const float faceX = std::clamp(
        0.96f * morph.cranialWidthScale + 0.04f * morph.facialWidthScale,
        0.80f, 1.20f);
    const float fxBase = base * faceX;

    const glm::vec3 c = frame.center;
    const float W = frame.neurocranium.x;
    const float H = frame.neurocranium.y;
    const float L = frame.neurocranium.z;
    const glm::vec3 orbitL = frame.orbitCenterLeft;
    const glm::vec3 orbitR = frame.orbitCenterRight;
    const glm::vec3 nasal = frame.nasalApertureCenter;
    const glm::vec3 mandPivot = frame.mandiblePivot;
    const glm::vec3 chin = frame.chin;
    const float browSlope =
        glm::radians(std::clamp(morph.foreheadSlopeDeg, 4.0f, 26.0f));
    const float browScale = std::clamp(morph.browRidgeScale, 0.65f, 1.35f);
    const float chinScale = std::clamp(morph.chinProjectionScale, 0.75f, 1.25f);
    const uint32_t kMain = CharacterSurfaceGroupId::kSkullBone;
    const uint32_t kInternal = CharacterSurfaceGroupId::kSkullInternal;
    const uint32_t kMandible =
        CharacterSurfaceGroupId::bone(static_cast<uint32_t>(
            CharacterBoneId::Mandible));
    const uint32_t kHyoid =
        CharacterSurfaceGroupId::bone(static_cast<uint32_t>(
            CharacterBoneId::Hyoid));
    const auto ossicleGroup = [](CharacterBoneId bone) {
        return CharacterSurfaceGroupId::bone(static_cast<uint32_t>(bone));
    };
    const glm::quat identity(1.0f, 0.0f, 0.0f, 0.0f);
    const auto sideAsym = [&](int side) {
        return 1.0f + static_cast<float>(side) * asym * 0.018f;
    };
    const auto sideBone = [](bool left, CharacterBoneId leftBone,
                             CharacterBoneId rightBone) {
        return left ? leftBone : rightBone;
    };
    std::vector<CharacterPrimitive> out;
    out.reserve(250);

    // ── Cranial vault: coherent outer shell with regional curved plates,
    //    hollowed by a genuine inner cranial cavity subtractive ellipsoid. ──
    const float robustScale = 0.96f + 0.04f * robust;
    const glm::vec3 vaultC = c + glm::vec3(0.0f, 0.006f * base, -0.008f * base);
    const glm::vec3 vaultR(0.500f * W * robustScale, 0.455f * H,
                           0.500f * L * robustScale);
    const auto vaultSurface = [&](const glm::vec3& dir) {
        return ellipsoidSurface(vaultC, vaultR, dir);
    };
    const auto addSutureCut =
        [&](const std::vector<glm::vec3>& dirs, float radius) {
            std::vector<glm::vec3> pts;
            pts.reserve(dirs.size());
            for (const glm::vec3& d : dirs) {
                pts.push_back(vaultSurface(d));
            }
            // Segmented tapered-capsule groove (kind 0) so CPU and the compact
            // GPU cut evaluator share exact CSG semantics with no extra shader
            // inlining; 16 capsule segments across the five sutures keep the
            // continuous craniofacial domain at 31 cuts (<= 32 capacity).
            for (size_t i = 0u; i + 1u < pts.size(); ++i) {
                out.push_back(skullCapsule(
                    pts[i], pts[i + 1u], radius * base, radius * base,
                    CharacterBoneId::Skull, SkullPart::VaultPlate, 0.0008f,
                    1.0f, kMain, true));
            }
        };

    out.push_back(skullEllipsoid(vaultC, vaultR, identity,
                                 CharacterBoneId::Skull, SkullPart::VaultCore,
                                 0.0065f, 1.0f, kMain));
    // Broad basicranial floor closing the vault base around the foramen
    // magnum, sphenoid body and temporal roots (the cranial-cavity cut then
    // hollows its upper surface into a genuine inner skull floor).
    out.push_back(skullEllipsoid(
        c + glm::vec3(0.0f, -0.375f * H, -0.115f * L),
        {0.430f * W, 0.140f * H, 0.285f * L}, rotX(0.03f),
        CharacterBoneId::Skull, SkullPart::BasilarPart, 0.0045f, 1.0f, kMain));
    // Genuine inner cranial cavity (leaves ~5--11 mm cortical shell walls and
    // stays larger than the brain envelope on all axes). The main vault
    // cavity is paired with a frontal recess that keeps the anterior
    // cranial fossa above the orbital roofs while preserving the medial
    // orbital walls and nasal skeleton.
    // Sized to enclose the brain envelope (bounds x +-0.063, y
    // 1.5956..1.692, z -0.0848..0.068 at neutral) while leaving 3--8 mm
    // cortical shell under the vault. The orbital/sphenoid walls that lie
    // inside the ellipsoid are supplied by the hard-min kSkullInternal
    // orbital plates (medial wall and posterior sphenoid wall).
    const glm::vec3 cavityC = c + glm::vec3(0.0f, 0.002f * base,
                                            -0.010f * base);
    out.push_back(skullEllipsoid(
        cavityC, {0.460f * W, 0.430f * H, 0.455f * L}, identity,
        CharacterBoneId::Skull, SkullPart::CranialCavityCut, 0.0022f, 1.0f,
        kMain, true));

    // Regional outer-table curved plates: leave ~1.5--2.5 mm suture grooves
    // over the smooth core rather than detached ellipsoid lobes.
    {
        const glm::vec3 fDir = glm::normalize(glm::vec3(
            0.0f, 0.30f - 0.25f * (browSlope - glm::radians(14.0f)), 1.0f));
        const glm::vec3 fP = ellipsoidSurface(vaultC, vaultR, fDir);
        const glm::vec3 fN = ellipsoidNormal(vaultC, vaultR, fP);
        const glm::vec3 fY = glm::vec3(0.0f, fN.z, -fN.y);
        out.push_back(skullPlate(
            fP - fN * (0.0022f * base), fN, fY, 0.300f * W, 0.235f * H,
            0.0022f * base, {0.32f, 0.24f}, 2.50f, 0.78f, 0.0016f * base,
            CharacterBoneId::Frontal, SkullPart::FrontalSquama, 0.0030f,
            1.0f, kMain));
    }
    for (int s = -1; s <= 1; s += 2) {
        const float sx = static_cast<float>(s);
        const bool left = s > 0;
        const CharacterBoneId b = left ? CharacterBoneId::LeftParietal
                                       : CharacterBoneId::RightParietal;
        const glm::vec3 pDir = glm::normalize(glm::vec3(
            sx * 0.46f * sideAsym(s), 0.84f, -0.20f));
        const glm::vec3 pP = ellipsoidSurface(vaultC, vaultR, pDir);
        const glm::vec3 pN = ellipsoidNormal(vaultC, vaultR, pP);
        out.push_back(skullPlate(
            pP - pN * (0.0020f * base), pN, glm::vec3(0.0f, -0.10f, -1.0f),
            0.225f * W, 0.260f * H, 0.0022f * base, {0.30f, 0.24f}, 2.45f,
            0.82f, 0.0016f * base, b, SkullPart::VaultPlate, 0.0030f, 1.0f,
            kMain));
        const glm::vec3 tDir = glm::normalize(glm::vec3(
            sx * 1.0f, -0.42f, 0.10f));
        const glm::vec3 tP = ellipsoidSurface(vaultC, vaultR, tDir);
        const glm::vec3 tN = ellipsoidNormal(vaultC, vaultR, tP);
        out.push_back(skullPlate(
            tP - tN * (0.0018f * base), tN, glm::vec3(0.0f, 1.0f, -0.08f),
            0.180f * L, 0.180f * H, 0.0020f * base, {0.20f, 0.22f}, 2.45f,
            0.86f, 0.0014f * base,
            left ? CharacterBoneId::LeftTemporal
                 : CharacterBoneId::RightTemporal,
            SkullPart::TemporalSquama, 0.0028f, 1.0f, kMain));
    }
    {
        const glm::vec3 oDir = glm::normalize(glm::vec3(0.0f, -0.16f, -1.0f));
        const glm::vec3 oP = ellipsoidSurface(vaultC, vaultR, oDir);
        const glm::vec3 oN = ellipsoidNormal(vaultC, vaultR, oP);
        out.push_back(skullPlate(
            oP - oN * (0.0020f * base), oN, glm::vec3(0.0f, 1.0f, -0.12f),
            0.275f * W, 0.235f * H, 0.0022f * base, {0.24f, 0.19f}, 2.50f,
            0.86f, 0.0015f * base, CharacterBoneId::Occipital,
            SkullPart::OccipitalSquama, 0.0030f, 1.0f, kMain));
    }
    // Shallow sutural grooves: sagittal, bilateral coronal and lambdoid.
    addSutureCut({glm::vec3(0.0f, 0.78f, 0.61f),
                  glm::vec3(0.0f, 0.94f, 0.33f),
                  glm::vec3(0.0f, 1.0f, 0.0f),
                  glm::vec3(0.0f, 0.94f, -0.33f),
                  glm::vec3(0.0f, 0.78f, -0.61f)}, 0.0024f);
    for (int s = -1; s <= 1; s += 2) {
        const float sx = static_cast<float>(s);
        addSutureCut({glm::vec3(0.0f, 0.78f, 0.61f),
                      glm::vec3(sx * 0.34f, 0.77f, 0.53f),
                      glm::vec3(sx * 0.68f, 0.56f, 0.44f),
                      glm::vec3(sx * 0.90f, 0.24f, 0.31f)}, 0.0030f);
        addSutureCut({glm::vec3(0.0f, 0.78f, -0.61f),
                      glm::vec3(sx * 0.34f, 0.67f, -0.62f),
                      glm::vec3(sx * 0.67f, 0.40f, -0.57f),
                      glm::vec3(sx * 0.87f, 0.06f, -0.43f)}, 0.0034f);
    }

    // ── Frontal/glabellar/brow and orbital region ───────────────────────
    const float browY = orbitL.y + 0.0175f * H / 0.13f * browScale;
    const float browZ = orbitL.z + 0.004f * base;
    out.push_back(skullEllipsoid(
        glm::vec3(0.0f, browY + 0.0010f * base, browZ + 0.0015f * base),
        {0.095f * W, 0.052f * H * browScale, 0.032f * L}, identity,
        CharacterBoneId::Frontal, SkullPart::BrowRidge, 0.0030f, base,
        kMain));
    for (int s = -1; s <= 1; s += 2) {
        const float sx = static_cast<float>(s);
        const bool left = s > 0;
        const glm::vec3 oc = left ? orbitL : orbitR;
        const float asymF = sideAsym(s);
        // Supraorbital brow arch from glabella around the superior orbital rim.
        std::vector<glm::vec3> brow = {
            glm::vec3(sx * 0.0070f * fxBase, browY + 0.0015f * browScale * base,
                      browZ + 0.0030f * base),
            glm::vec3(sx * 0.0210f * asymF * fxBase,
                      browY + 0.0045f * browScale * base,
                      browZ + 0.0045f * base),
            glm::vec3(sx * 0.0370f * asymF * fxBase,
                      browY + 0.0040f * browScale * base,
                      browZ + 0.0010f * base),
            glm::vec3(sx * 0.0500f * asymF * fxBase,
                      browY - 0.0010f * base, browZ - 0.0045f * base)};
        out.push_back(skullSweep(
            brow, {0.0062f * base, 0.0060f * base * browScale,
                   0.0052f * base * browScale, 0.0044f * base},
            {0.0032f * base, 0.0032f * base * browScale,
             0.0028f * base * browScale, 0.0026f * base},
            glm::vec3(0.0f, 0.25f, 0.97f),
            CharacterBoneId::Frontal, SkullPart::OrbitRim, 0.0022f, kMain,
            2.35f, 0.78f, true));
        // Zygomatic frontal process / lateral orbital rim.
        std::vector<glm::vec3> lat = {
            glm::vec3(sx * 0.0505f * asymF * fxBase, browY - 0.0030f * base,
                      browZ - 0.0065f * base),
            glm::vec3(sx * 0.0525f * asymF * fxBase, oc.y + 0.010f * base,
                      oc.z + 0.0005f * base),
            glm::vec3(sx * 0.0500f * asymF * fxBase, oc.y - 0.009f * base,
                      oc.z + 0.0020f * base)};
        out.push_back(skullSweep(
            lat, {0.0034f * base, 0.0038f * base, 0.0035f * base},
            {0.0052f * base, 0.0055f * base, 0.0050f * base},
            glm::vec3(sx * 0.35f, 0.05f, 0.94f),
            sideBone(left, CharacterBoneId::LeftZygomatic,
                     CharacterBoneId::RightZygomatic),
            SkullPart::OrbitRim, 0.0020f, kMain, 2.2f, 0.78f, true));
        // Inferior orbital rim (maxilla medially, zygomatic laterally).
        std::vector<glm::vec3> inf = {
            glm::vec3(sx * 0.0135f * asymF * fxBase, oc.y - 0.0150f * base,
                      oc.z + 0.0010f * base),
            glm::vec3(sx * 0.0250f * asymF * fxBase, oc.y - 0.0165f * base,
                      oc.z + 0.0040f * base),
            glm::vec3(sx * 0.0380f * asymF * fxBase, oc.y - 0.0150f * base,
                      oc.z + 0.0040f * base),
            glm::vec3(sx * 0.0490f * asymF * fxBase, oc.y - 0.0110f * base,
                      oc.z + 0.0015f * base)};
        out.push_back(skullSweep(
            inf, {0.0058f * base, 0.0062f * base, 0.0060f * base,
                  0.0052f * base},
            {0.0030f * base, 0.0032f * base, 0.0030f * base, 0.0028f * base},
            glm::vec3(0.0f, 0.15f, 0.99f),
            sideBone(left, CharacterBoneId::LeftMaxilla,
                     CharacterBoneId::RightMaxilla),
            SkullPart::OrbitRim, 0.0020f, kMain, 2.35f, 0.78f, true));
        // Medial orbital rim / frontal process of maxilla.
        out.push_back(skullCapsule(
            glm::vec3(sx * 0.0120f * asymF * fxBase, oc.y - 0.0130f * base,
                      oc.z + 0.0020f * base),
            glm::vec3(sx * 0.0100f * asymF * fxBase, browY - 0.0020f * base,
                      browZ - 0.0020f * base),
            0.0028f * base, 0.0024f * base,
            sideBone(left, CharacterBoneId::LeftMaxilla,
                     CharacterBoneId::RightMaxilla),
            SkullPart::OrbitRim, 0.0020f, 1.0f, kMain));

        // Orbital roof mass (frontal bone) above the cavity.
        out.push_back(skullEllipsoid(
            glm::vec3(sx * 0.0310f * asymF * fxBase, oc.y + 0.0170f * base,
                      oc.z - 0.0110f * base),
            {0.0240f * W / 0.146f, 0.088f * H,
             0.115f * L},
            rotY(sx * -0.08f), CharacterBoneId::Frontal, SkullPart::OrbitRim,
            0.0030f, 1.0f, kMain));
        // Orbital lateral wall / malar prominence: a curved plate rather
        // than a spherical cheek mass, backed by a small flattened core.
        out.push_back(skullPlate(
            glm::vec3(sx * 0.0480f * asymF * fxBase, oc.y - 0.0100f * base,
                      oc.z - 0.0060f * base),
            glm::vec3(sx * 0.66f, 0.06f, 0.75f),
            glm::vec3(0.0f, 1.0f, -0.10f), 0.0115f * base,
            0.0135f * base, 0.0028f * base, {0.16f, 0.12f}, 3.00f, 0.88f,
            0.0012f * base,
            sideBone(left, CharacterBoneId::LeftZygomatic,
                     CharacterBoneId::RightZygomatic),
            SkullPart::ZygomaticBody, 0.0028f, 1.0f, kMain));
        out.push_back(skullEllipsoid(
            glm::vec3(sx * 0.0480f * asymF * fxBase, oc.y - 0.0115f * base,
                      oc.z - 0.0100f * base),
            {0.0045f * base, 0.0065f * base, 0.0075f * base},
            rotY(sx * -0.22f),
            sideBone(left, CharacterBoneId::LeftZygomatic,
                     CharacterBoneId::RightZygomatic),
            SkullPart::ZygomaticBody, 0.0022f, 1.0f, kMain));
        // Medial orbital wall (lacrimal anterior, ethmoid posterior) as a
        // thin hard-min plate so the cranial-cavity cut cannot erase it and
        // it does not bulge as a sphere into the socket.
        out.push_back(skullPlate(
            glm::vec3(sx * 0.0152f * asymF * fxBase, oc.y,
                      oc.z - 0.0120f * base),
            glm::vec3(sx * 1.0f, 0.0f, 0.0f),
            glm::vec3(0.0f, 1.0f, -0.05f), 0.0135f * base,
            0.0148f * base, 0.0016f * base, {0.08f, 0.06f}, 2.50f, 0.92f,
            0.0007f * base, CharacterBoneId::Ethmoid, SkullPart::OrbitRim,
            0.0018f, 1.0f, kInternal));
        out.push_back(skullPlate(
            glm::vec3(sx * 0.0138f * asymF * fxBase, oc.y + 0.0010f * base,
                      oc.z + 0.0020f * base),
            glm::vec3(sx * 1.0f, 0.0f, 0.05f),
            glm::vec3(0.0f, 1.0f, 0.0f), 0.0048f * base,
            0.0095f * base, 0.0020f * base, {0.10f, 0.08f}, 2.40f, 0.88f,
            0.0008f * base,
            sideBone(left, CharacterBoneId::LeftLacrimal,
                     CharacterBoneId::RightLacrimal),
            SkullPart::OrbitRim, 0.0016f, 1.0f, kMain));

        // Genuine subtractive orbital cavities: rounded quadrilateral opening
        // plus deeper conical apex. The box cut produces the bony rim shape;
        // the ellipsoid cut carries the socket posteriorly/laterally.
        const glm::vec3 cutC = oc + glm::vec3(
            sx * 0.0022f * fxBase, -0.0005f * base, -0.0045f * base);
        out.push_back(skullBox(
            cutC, {0.0158f * base, 0.0148f * base, 0.0270f * base},
            0.0065f * base, rotY(sx * -0.10f) * rotX(-0.04f),
            CharacterBoneId::Skull, SkullPart::OrbitCavityCut, 0.0018f, 1.0f,
            kMain, true));
        out.push_back(skullEllipsoid(
            oc + glm::vec3(sx * 0.0050f * fxBase, -0.0005f * base,
                           -0.0260f * base),
            {0.0125f * base, 0.0125f * base, 0.0200f * base},
            rotY(sx * -0.18f), CharacterBoneId::Skull,
            SkullPart::OrbitApexCut, 0.0018f, 1.0f, kMain, true));
        // Optic canal from the orbital apex toward the cranial cavity.
        out.push_back(skullCapsule(
            oc + glm::vec3(sx * 0.0050f * fxBase, 0.0005f * base,
                           -0.0300f * base),
            oc + glm::vec3(sx * 0.0065f * fxBase, 0.0020f * base,
                           -0.0440f * base),
            0.0025f * base, 0.0022f * base, CharacterBoneId::Skull,
            SkullPart::OpticCanalCut, 0.0012f, 1.0f, kMain, true));
        // Posterior orbital wall (greater/lesser wing of sphenoid) closing
        // the socket behind the apex. Authored in kSkullInternal so the
        // large cranial-cavity subtractive ellipsoid cannot erase the thin
        // sphenoid partition between orbit and middle cranial fossa.
        out.push_back(skullPlate(
            oc + glm::vec3(sx * 0.0070f * asymF * fxBase, -0.0015f * base,
                           -0.0480f * base),
            glm::vec3(0.0f, 0.08f, -1.0f), glm::vec3(0.0f, 1.0f, 0.0f),
            0.0195f * base, 0.0180f * base, 0.0030f * base,
            {0.16f, 0.12f}, 2.45f, 0.86f, 0.0012f * base,
            CharacterBoneId::Sphenoid, SkullPart::SphenoidWing, 0.0020f,
            1.0f, kInternal));
    }

    // ── Nasal bones, piriform aperture, nasal passages, septum and conchae ──
    for (int s = -1; s <= 1; s += 2) {
        const float sx = static_cast<float>(s);
        const bool left = s > 0;
        const float asymF = sideAsym(s);
        const glm::vec3 bridgeCenter(
            sx * 0.0050f * asymF * fxBase, nasal.y + 0.0370f * base,
            nasal.z - 0.0025f * base);
        const glm::vec3 bridgeNormal = glm::normalize(
            glm::vec3(sx * 0.05f, 0.42f, 0.90f));
        out.push_back(skullPlate(
            bridgeCenter, bridgeNormal, glm::vec3(0.0f, 1.0f, -0.34f),
            0.0052f * asymF * base, 0.0118f * base, 0.0012f * base,
            {0.05f, 0.05f}, 3.20f, 0.92f, 0.0005f * base,
            sideBone(left, CharacterBoneId::LeftNasal,
                     CharacterBoneId::RightNasal),
            SkullPart::NasalBone, 0.0012f, 1.0f, kMain));
        // Maxilla frontal process framing the lateral piriform margin as a
        // thin curved plate rather than a cylindrical rod.
        out.push_back(skullPlate(
            glm::vec3(sx * 0.0138f * asymF * fxBase, nasal.y + 0.0045f * base,
                      nasal.z - 0.0105f * base),
            glm::vec3(sx * 0.20f, 0.16f, 0.97f), glm::vec3(0.0f, 1.0f, -0.12f),
            0.0034f * asymF * base, 0.0125f * base, 0.0018f * base,
            {0.12f, 0.10f}, 2.65f, 0.86f, 0.0007f * base,
            sideBone(left, CharacterBoneId::LeftMaxilla,
                     CharacterBoneId::RightMaxilla),
            SkullPart::MaxillaProcess, 0.0020f, 1.0f, kMain));
        // Anterior nasal spine / maxillary crest support at the aperture floor.
        out.push_back(skullEllipsoid(
            glm::vec3(sx * 0.0028f * asymF * fxBase, nasal.y - 0.0140f * base,
                      nasal.z + 0.0010f * base),
            {0.0030f * base, 0.0020f * base, 0.0038f * base}, identity,
            sideBone(left, CharacterBoneId::LeftMaxilla,
                     CharacterBoneId::RightMaxilla),
            SkullPart::AlveolarProcess, 0.0016f, 1.0f, kMain));
    }
    // Piriform aperture cut (pear-shaped by ellipsoid taper and rounded box).
    out.push_back(skullEllipsoid(
        glm::vec3(0.0f, nasal.y + 0.0005f * base, nasal.z - 0.0075f * base),
        {0.0108f * base, 0.0158f * base, 0.0230f * base}, identity,
        CharacterBoneId::Skull, SkullPart::NasalApertureCut, 0.0018f, 1.0f,
        kMain, true));
    for (int s = -1; s <= 1; s += 2) {
        const float sx = static_cast<float>(s);
        // Left/right nasal passages leave a genuine midline septum strip.
        out.push_back(skullEllipsoid(
            glm::vec3(sx * 0.0066f * fxBase, nasal.y + 0.0035f * base,
                      nasal.z - 0.0340f * base),
            {0.0044f * base, 0.0175f * base, 0.0270f * base},
            rotY(sx * -0.05f), CharacterBoneId::Skull,
            SkullPart::NasalPassageCut, 0.0016f, 1.0f, kMain, true));
    }
    // Nasal septum: perpendicular plate of ethmoid (superior) and vomer
    // (inferior) in the surviving midline strip between the passage cuts.
    {
        out.push_back(skullPlate(
            glm::vec3(0.0f, nasal.y + 0.0140f * base,
                      nasal.z - 0.0390f * base),
            glm::vec3(1.0f, 0.0f, 0.0f), glm::vec3(0.0f, 1.0f, 0.0f),
            0.0150f * base, 0.0120f * base, 0.0012f * base,
            {0.04f, 0.04f}, 2.20f, 0.90f, 0.0008f * base,
            CharacterBoneId::Ethmoid, SkullPart::NasalSeptum, 0.0012f, 1.0f,
            kMain));
        out.push_back(skullPlate(
            glm::vec3(0.0f, nasal.y - 0.0060f * base,
                      nasal.z - 0.0360f * base),
            glm::vec3(1.0f, 0.0f, 0.0f), glm::vec3(0.0f, 1.0f, 0.0f),
            0.0160f * base, 0.0130f * base, 0.0012f * base,
            {0.04f, 0.04f}, 2.20f, 0.85f, 0.0008f * base,
            CharacterBoneId::Vomer, SkullPart::NasalSeptum, 0.0012f, 1.0f,
            kMain));
    }
    // Internal conchae/ethmoid cribriform in kSkullInternal (not removed by
    // the kSkullBone nasal passage cuts): inferior conchae have their own
    // stable bone IDs; middle/superior conchae belong to Ethmoid.
    for (int s = -1; s <= 1; s += 2) {
        const float sx = static_cast<float>(s);
        const bool left = s > 0;
        const float asymF = sideAsym(s);
        // Attachment strip in the main shell keeps InferiorNasalConcha in
        // kSkullBone for stable identity/filter contracts.
        out.push_back(skullEllipsoid(
            glm::vec3(sx * 0.0110f * asymF * fxBase, nasal.y - 0.0050f * base,
                      nasal.z - 0.0340f * base),
            {0.0024f * base, 0.0050f * base, 0.0160f * base},
            rotY(sx * -0.06f),
            sideBone(left, CharacterBoneId::LeftInferiorNasalConcha,
                     CharacterBoneId::RightInferiorNasalConcha),
            SkullPart::NasalConcha, 0.0014f, 1.0f, kMain));
        // Inferior concha scroll projecting medially into the passage.
        out.push_back(skullPlate(
            glm::vec3(sx * 0.0082f * asymF * fxBase, nasal.y - 0.0050f * base,
                      nasal.z - 0.0360f * base),
            glm::vec3(0.25f * sx, 0.96f, 0.05f),
            glm::vec3(0.0f, 0.0f, 1.0f), 0.0038f * base,
            0.0160f * base, 0.0018f * base, {0.24f, 0.10f}, 2.30f, 0.72f,
            0.0010f * base,
            sideBone(left, CharacterBoneId::LeftInferiorNasalConcha,
                     CharacterBoneId::RightInferiorNasalConcha),
            SkullPart::NasalConcha, 0.0012f, 1.0f, kInternal));
        // Middle and superior ethmoidal conchae.
        out.push_back(skullPlate(
            glm::vec3(sx * 0.0078f * asymF * fxBase, nasal.y + 0.0110f * base,
                      nasal.z - 0.0390f * base),
            glm::vec3(0.30f * sx, 0.94f, 0.05f),
            glm::vec3(0.0f, 0.0f, 1.0f), 0.0032f * base,
            0.0130f * base, 0.0015f * base, {0.22f, 0.10f}, 2.25f, 0.72f,
            0.0009f * base, CharacterBoneId::Ethmoid, SkullPart::NasalConcha,
            0.0011f, 1.0f, kInternal));
        out.push_back(skullPlate(
            glm::vec3(sx * 0.0072f * asymF * fxBase, nasal.y + 0.0230f * base,
                      nasal.z - 0.0410f * base),
            glm::vec3(0.32f * sx, 0.92f, 0.05f),
            glm::vec3(0.0f, 0.0f, 1.0f), 0.0028f * base,
            0.0105f * base, 0.0014f * base, {0.20f, 0.10f}, 2.20f, 0.74f,
            0.0008f * base, CharacterBoneId::Ethmoid, SkullPart::NasalConcha,
            0.0010f, 1.0f, kInternal));
    }
    // Ethmoid cribriform plate / crista galli in the internal domain near the
    // cranial floor.
    out.push_back(skullPlate(
        glm::vec3(0.0f, nasal.y - 0.0010f * base, nasal.z - 0.0420f * base),
        glm::vec3(0.0f, 1.0f, 0.0f), glm::vec3(0.0f, 0.0f, 1.0f),
        0.0120f * base, 0.0180f * base, 0.0018f * base, {0.06f, 0.06f},
        2.30f, 0.88f, 0.0008f * base, CharacterBoneId::Ethmoid,
        SkullPart::EthmoidCribriform, 0.0014f, 1.0f, kInternal));
    out.push_back(skullCapsule(
        glm::vec3(0.0f, nasal.y + 0.0060f * base, nasal.z - 0.0380f * base),
        glm::vec3(0.0f, nasal.y + 0.0290f * base, nasal.z - 0.0400f * base),
        0.0024f * base, 0.0014f * base, CharacterBoneId::Ethmoid,
        SkullPart::EthmoidCribriform, 0.0012f, 1.0f, kInternal));

    // ── Maxillae, hard palate, infraorbital foramina ─────────────────────
    for (int s = -1; s <= 1; s += 2) {
        const float sx = static_cast<float>(s);
        const bool left = s > 0;
        const float asymF = sideAsym(s);
        const CharacterBoneId maxilla =
            sideBone(left, CharacterBoneId::LeftMaxilla,
                     CharacterBoneId::RightMaxilla);
        const CharacterBoneId zygoma =
            sideBone(left, CharacterBoneId::LeftZygomatic,
                     CharacterBoneId::RightZygomatic);
        // Maxillary body: a tucked, flattened core behind the anterior
        // maxillary wall gives orbital-floor/cheek volume without a
        // spherical cheek mass protruding into the oral/nasal views.
        out.push_back(skullEllipsoid(
            glm::vec3(sx * 0.0320f * asymF * fxBase,
                      orbitL.y - 0.0230f * base, orbitL.z - 0.0080f * base),
            {0.0110f * base, 0.0125f * base, 0.0180f * base},
            rotY(sx * -0.16f), maxilla, SkullPart::MaxillaBody, 0.0024f, 1.0f,
            kMain));
        // Subtle canine eminence over the canine root.
        out.push_back(skullEllipsoid(
            glm::vec3(sx * 0.0190f * asymF * fxBase,
                      nasal.y - 0.0100f * base, nasal.z - 0.0150f * base),
            {0.0048f * base, 0.0080f * base, 0.0040f * base},
            rotY(sx * -0.18f), maxilla, SkullPart::MaxillaBody, 0.0018f, 1.0f,
            kMain));
        // Curved anterior maxillary wall (canine fossa panel) unifying the
        // orbital floor, piriform margin and zygomatic buttress.
        out.push_back(skullPlate(
            glm::vec3(sx * 0.0235f * asymF * fxBase,
                      orbitL.y - 0.0250f * base, orbitL.z + 0.0060f * base),
            glm::vec3(sx * 0.24f, 0.05f, 0.97f),
            glm::vec3(0.0f, 1.0f, -0.10f), 0.0185f * asymF * base,
            0.0165f * base, 0.0028f * base, {0.14f, 0.14f}, 2.60f, 0.84f,
            0.0014f * base, maxilla, SkullPart::MaxillaBody, 0.0030f, 1.0f,
            kMain));
        // Zygomatic process of maxilla joining the zygomatic body.
        out.push_back(skullCapsule(
            glm::vec3(sx * 0.0360f * asymF * fxBase,
                      orbitL.y - 0.0230f * base, orbitL.z - 0.0040f * base),
            glm::vec3(sx * 0.0460f * asymF * fxBase,
                      orbitL.y - 0.0140f * base, orbitL.z - 0.0050f * base),
            0.0042f * base, 0.0036f * base, maxilla,
            SkullPart::MaxillaProcess, 0.0020f, 1.0f, kMain));
        // Alveolar process following the maxillary dental arch; supports the
        // existing dentition without modifying teeth.
        out.push_back(skullSweep(
            {glm::vec3(sx * 0.0045f * asymF * fxBase,
                       nasal.y - 0.0260f * base, nasal.z - 0.0310f * base),
             glm::vec3(sx * 0.0150f * asymF * fxBase,
                       nasal.y - 0.0275f * base, nasal.z - 0.0370f * base),
             glm::vec3(sx * 0.0250f * asymF * fxBase,
                       nasal.y - 0.0250f * base, nasal.z - 0.0520f * base),
             glm::vec3(sx * 0.0330f * asymF * fxBase,
                       nasal.y - 0.0200f * base, nasal.z - 0.0690f * base)},
            {0.0046f * base, 0.0048f * base, 0.0050f * base, 0.0046f * base},
            {0.0050f * base, 0.0053f * base, 0.0056f * base, 0.0052f * base},
            glm::vec3(0.0f, 0.25f, 0.97f), maxilla,
            SkullPart::AlveolarProcess, 0.0022f, kMain, 2.25f, 0.80f, true));
        // Hard palate: maxillary palatine process anteriorly.
        const glm::vec3 plateN(0.0f, 1.0f, 0.0f);
        out.push_back(skullPlate(
            glm::vec3(sx * 0.0098f * asymF * fxBase,
                      nasal.y - 0.0145f * base, nasal.z - 0.0520f * base),
            plateN, glm::vec3(0.0f, 0.0f, -1.0f), 0.0115f * base,
            0.0170f * base, 0.0024f * base, {0.05f, 0.04f}, 2.50f, 0.94f,
            0.0010f * base, maxilla, SkullPart::HardPalate, 0.0020f, 1.0f,
            kMain));
        // Palatine horizontal plate completing the posterior hard palate.
        out.push_back(skullPlate(
            glm::vec3(sx * 0.0082f * asymF * fxBase,
                      nasal.y - 0.0155f * base, nasal.z - 0.0780f * base),
            plateN, glm::vec3(0.0f, 0.0f, -1.0f), 0.0098f * base,
            0.0100f * base, 0.0022f * base, {0.05f, 0.04f}, 2.50f, 0.88f,
            0.0009f * base,
            sideBone(left, CharacterBoneId::LeftPalatine,
                     CharacterBoneId::RightPalatine),
            SkullPart::HardPalate, 0.0020f, 1.0f, kMain));
        // Palatine perpendicular plate (posterior nasal wall).
        out.push_back(skullPlate(
            glm::vec3(sx * 0.0120f * asymF * fxBase,
                      nasal.y - 0.0090f * base, nasal.z - 0.0650f * base),
            glm::vec3(sx * 1.0f, 0.0f, 0.15f), glm::vec3(0.0f, 1.0f, 0.0f),
            0.0070f * base, 0.0100f * base, 0.0018f * base, {0.04f, 0.04f},
            2.40f, 0.88f, 0.0008f * base,
            sideBone(left, CharacterBoneId::LeftPalatine,
                     CharacterBoneId::RightPalatine),
            SkullPart::HardPalate, 0.0016f, 1.0f, kMain));
        // Infraorbital foramen: genuine small subtractive opening on the
        // anterior maxillary wall below the inferior orbital rim.
        out.push_back(skullEllipsoid(
            glm::vec3(sx * 0.0275f * asymF * fxBase,
                      orbitL.y - 0.0345f * base, orbitL.z + 0.0040f * base),
            {0.0032f * base, 0.0040f * base, 0.0060f * base},
            rotY(sx * -0.20f), maxilla, SkullPart::InfraorbitalForamenCut,
            0.0012f, 1.0f, kMain, true));
        // Zygomatic body core backing the malar curved plate (the plate is
        // authored in the orbital loop above with the same bone identity).
        out.push_back(skullEllipsoid(
            glm::vec3(sx * 0.0480f * asymF * fxBase,
                      orbitL.y - 0.0130f * base, orbitL.z - 0.0100f * base),
            {0.0045f * base, 0.0065f * base, 0.0075f * base},
            rotY(sx * -0.25f), zygoma, SkullPart::ZygomaticBody, 0.0022f,
            1.0f, kMain));
        // Zygomaticomaxillary buttress sweep.
        out.push_back(skullSweep(
            {glm::vec3(sx * 0.0190f * asymF * fxBase,
                       orbitL.y - 0.0240f * base, orbitL.z + 0.0020f * base),
             glm::vec3(sx * 0.0340f * asymF * fxBase,
                       orbitL.y - 0.0210f * base, orbitL.z - 0.0010f * base),
             glm::vec3(sx * 0.0460f * asymF * fxBase,
                       orbitL.y - 0.0150f * base, orbitL.z - 0.0050f * base)},
            {0.0054f * base, 0.0056f * base, 0.0052f * base},
            {0.0034f * base, 0.0035f * base, 0.0032f * base},
            glm::vec3(0.0f, 0.25f, 0.97f), maxilla,
            SkullPart::MaxillaProcess, 0.0020f, kMain, 2.35f, 0.78f, true));
        // Continuous zygomatic arch: anterior zygomatic sweep and posterior
        // temporal-root sweep overlap in the same smooth domain, with a
        // flattened-superelliptic section and a lateral bow into the temporal
        // fossa.
        const std::vector<glm::vec3> arch = {
            glm::vec3(sx * 0.0505f * asymF * fxBase,
                      orbitL.y - 0.0150f * base, orbitL.z - 0.0170f * base),
            glm::vec3(sx * 0.0585f * asymF * fxBase,
                      orbitL.y - 0.0135f * base, orbitL.z - 0.0350f * base),
            glm::vec3(sx * 0.0625f * asymF * fxBase,
                      orbitL.y - 0.0125f * base, orbitL.z - 0.0540f * base),
            glm::vec3(sx * 0.0610f * asymF * fxBase,
                      orbitL.y - 0.0115f * base, orbitL.z - 0.0720f * base),
            glm::vec3(sx * 0.0585f * asymF * fxBase,
                      orbitL.y - 0.0110f * base, orbitL.z - 0.0860f * base)};
        out.push_back(skullSweep(
            {arch[0], arch[1], arch[2]},
            {0.0026f * base, 0.0024f * base, 0.0022f * base},
            {0.0068f * base, 0.0062f * base, 0.0058f * base},
            glm::vec3(0.0f, 1.0f, 0.0f), zygoma,
            SkullPart::ZygomaticArch, 0.0026f, kMain, 3.20f, 0.88f, true));
        out.push_back(skullSweep(
            {arch[2], arch[3], arch[4]},
            {0.0022f * base, 0.0024f * base, 0.0026f * base},
            {0.0058f * base, 0.0060f * base, 0.0066f * base},
            glm::vec3(0.0f, 1.0f, 0.0f),
            sideBone(left, CharacterBoneId::LeftTemporal,
                     CharacterBoneId::RightTemporal),
            SkullPart::ZygomaticArch, 0.0026f, kMain, 3.20f, 0.88f, true));
    }

    // ── Temporal bones: mastoid/styloid/acoustic meatus/joint surfaces ────
    for (int s = -1; s <= 1; s += 2) {
        const float sx = static_cast<float>(s);
        const bool left = s > 0;
        const float asymF = sideAsym(s);
        const CharacterBoneId temporal =
            sideBone(left, CharacterBoneId::LeftTemporal,
                     CharacterBoneId::RightTemporal);
        // Broad temporal/mastoid/tympanic boss merging the vault side, arch
        // root, mandibular fossa and mastoid into one lateral surface and
        // enclosing the auditory ossicle chain. The acoustic meatus cut
        // carves its opening; the mesial chain remains visible in isolated
        // ossicle captures.
        out.push_back(skullEllipsoid(
            glm::vec3(sx * 0.0570f * asymF * fxBase, c.y - 0.0300f * base,
                      orbitL.z - 0.0830f * base),
            {0.0125f * base, 0.0190f * base, 0.0215f * base},
            rotY(sx * -0.10f), temporal, SkullPart::TemporalSquama,
            0.0042f, 1.0f, kMain));
        // Mastoid process with rounded tip.
        out.push_back(skullSweep(
            {glm::vec3(sx * 0.0560f * asymF * fxBase, c.y - 0.0250f * base,
                       orbitL.z - 0.0830f * base),
             glm::vec3(sx * 0.0535f * asymF * fxBase, c.y - 0.0490f * base,
                       orbitL.z - 0.0910f * base),
             glm::vec3(sx * 0.0515f * asymF * fxBase, c.y - 0.0630f * base,
                       orbitL.z - 0.0940f * base)},
            {0.0068f * base, 0.0058f * base, 0.0040f * base},
            {0.0068f * base, 0.0056f * base, 0.0038f * base},
            glm::vec3(sx * 0.45f, 0.0f, -0.89f), temporal,
            SkullPart::MastoidProcess, 0.0022f, kMain, 2.1f, 0.85f, true));
        // Zygomatic root / articular tubercle.
        out.push_back(skullCapsule(
            glm::vec3(sx * 0.0625f * asymF * fxBase, orbitL.y - 0.0125f * base,
                      orbitL.z - 0.0720f * base),
            glm::vec3(sx * 0.0600f * asymF * fxBase, orbitL.y - 0.0110f * base,
                      orbitL.z - 0.0850f * base),
            0.0034f * base, 0.0030f * base, temporal,
            SkullPart::ZygomaticArch, 0.0018f, 1.0f, kMain));
        // Glaserian (mandibular) fossa / TMJ articular surface plate above the
        // mandibular condyle at the existing pivot coordinate.
        const glm::vec3 tmj(sx * 0.0425f * fxBase, mandPivot.y + 0.0080f * base,
                            mandPivot.z + 0.0005f * base);
        out.push_back(skullEllipsoid(
            tmj, {0.0105f * base, 0.0036f * base, 0.0088f * base},
            rotY(sx * -0.18f), temporal, SkullPart::MandibularFossa, 0.0022f,
            1.0f, kMain));
        // Temporal root bridge tying the articular fossa to the petrous/
        // mastoid base so it reads as skull base rather than a floating disc.
        out.push_back(skullSweep(
            {tmj + glm::vec3(-sx * 0.0060f * fxBase, 0.0f, 0.0f),
             glm::vec3(sx * 0.0470f * asymF * fxBase,
                       mandPivot.y + 0.0100f * base,
                       mandPivot.z - 0.0040f * base),
             glm::vec3(sx * 0.0580f * asymF * fxBase,
                       mandPivot.y + 0.0140f * base,
                       mandPivot.z - 0.0140f * base)},
            {0.0060f * base, 0.0062f * base, 0.0066f * base},
            {0.0050f * base, 0.0052f * base, 0.0058f * base},
            glm::vec3(0.0f, 1.0f, 0.0f), temporal,
            SkullPart::MandibularFossa, 0.0026f, kMain, 2.40f, 0.80f, true));
        // Styloid process projecting inferiorly/anteriorly from the temporal
        // base.
        out.push_back(skullCapsule(
            glm::vec3(sx * 0.0570f * fxBase, c.y - 0.0450f * base,
                      orbitL.z - 0.0760f * base),
            glm::vec3(sx * 0.0545f * fxBase, c.y - 0.0620f * base,
                      orbitL.z - 0.0700f * base),
            0.0022f * base, 0.0010f * base, temporal,
            SkullPart::StyloidProcess, 0.0012f, 1.0f, kMain));
        // External acoustic meatus: genuine lateral canal subtraction through
        // the temporal bone, staying medial to the cranial cavity wall.
        out.push_back(skullEllipsoid(
            glm::vec3(sx * 0.0625f * asymF * fxBase, c.y - 0.0300f * base,
                      orbitL.z - 0.0760f * base),
            {0.0098f * base, 0.0048f * base, 0.0050f * base},
            rotY(sx * -0.10f), temporal,
            SkullPart::ExternalAcousticMeatusCut, 0.0012f, 1.0f, kMain,
            true));
    }

    // ── Sphenoid bone: body, wings, pterygoid processes ───────────────────
    {
        const CharacterBoneId sphenoid = CharacterBoneId::Sphenoid;
        // Basicranial level above the hard palate (does not bulge into the
        // oral cavity); pterygoid plates descend behind the maxilla.
        const float baseY = c.y - 0.0490f * base;
        out.push_back(skullEllipsoid(
            glm::vec3(0.0f, baseY, nasal.z - 0.0670f * base),
            {0.0115f * base, 0.0100f * base, 0.0170f * base}, identity,
            sphenoid, SkullPart::SphenoidBody, 0.0026f, 1.0f, kMain));
        for (int s = -1; s <= 1; s += 2) {
            const float sx = static_cast<float>(s);
            const float asymF = sideAsym(s);
            // Greater wing spreading to the temporal/sphenoid base.
            out.push_back(skullEllipsoid(
                glm::vec3(sx * 0.0255f * asymF * fxBase,
                          baseY + 0.0040f * base,
                          nasal.z - 0.0760f * base),
                {0.0145f * base, 0.0055f * base, 0.0140f * base},
                rotY(sx * -0.22f), sphenoid, SkullPart::SphenoidWing, 0.0024f,
                1.0f, kMain));
            // Posterior orbital/lateral wall contribution behind the orbit.
            out.push_back(skullEllipsoid(
                glm::vec3(sx * 0.0380f * asymF * fxBase,
                          orbitL.y - 0.0040f * base,
                          orbitL.z - 0.0340f * base),
                {0.0065f * base, 0.0105f * base, 0.0105f * base},
                rotY(sx * -0.20f), sphenoid, SkullPart::SphenoidWing,
                0.0020f, 1.0f, kMain));
            // Lesser wing ridge / optic strut region.
            out.push_back(skullCapsule(
                glm::vec3(sx * 0.0050f * asymF * fxBase,
                          baseY + 0.0070f * base,
                          nasal.z - 0.0660f * base),
                glm::vec3(sx * 0.0240f * asymF * fxBase,
                          baseY + 0.0050f * base,
                          nasal.z - 0.0780f * base),
                0.0042f * base, 0.0028f * base, sphenoid,
                SkullPart::SphenoidWing, 0.0020f, 1.0f, kMain));
            // Pterygoid processes: medial and lateral plates descending behind
            // the maxilla.
            out.push_back(skullPlate(
                glm::vec3(sx * 0.0145f * asymF * fxBase,
                          baseY - 0.0090f * base, nasal.z - 0.0690f * base),
                glm::vec3(sx * 1.0f, 0.0f, 0.12f),
                glm::vec3(0.0f, 1.0f, 0.0f), 0.0050f * base,
                0.0105f * base, 0.0015f * base, {0.05f, 0.05f}, 2.35f, 0.72f,
                0.0008f * base, sphenoid, SkullPart::PterygoidProcess,
                0.0018f, 1.0f, kMain));
            out.push_back(skullPlate(
                glm::vec3(sx * 0.0210f * asymF * fxBase,
                          baseY - 0.0080f * base, nasal.z - 0.0680f * base),
                glm::vec3(sx * 0.8f, 0.0f, -0.6f),
                glm::vec3(0.0f, 1.0f, 0.0f), 0.0058f * base,
                0.0095f * base, 0.0015f * base, {0.05f, 0.05f}, 2.35f, 0.72f,
                0.0008f * base, sphenoid, SkullPart::PterygoidProcess,
                0.0018f, 1.0f, kMain));
        }
    }

    // ── Occipital base, foramen magnum and occipital condyles ─────────────
    {
        const CharacterBoneId occ = CharacterBoneId::Occipital;
        // Basilar part / clivus joining sphenoid body to foramen magnum.
        out.push_back(skullSweep(
            {glm::vec3(0.0f, c.y - 0.0500f * base, nasal.z - 0.0720f * base),
             glm::vec3(0.0f, c.y - 0.0600f * base, nasal.z - 0.0790f * base),
             glm::vec3(0.0f, c.y - 0.0700f * base, nasal.z - 0.0860f * base)},
            {0.0080f * base, 0.0070f * base, 0.0060f * base},
            {0.0045f * base, 0.0040f * base, 0.0035f * base},
            glm::vec3(0.0f, 1.0f, 0.0f), occ, SkullPart::BasilarPart,
            0.0024f, kMain, 2.2f, 0.75f, true));
        // Genuine foramen magnum opening through the skull base.
        const glm::vec3 fmCenter(0.0f, c.y - 0.0690f * base,
                                 nasal.z - 0.0890f * base);
        out.push_back(skullEllipsoid(
            fmCenter, {0.0092f * base, 0.0235f * base, 0.0210f * base},
            rotX(0.06f), occ, SkullPart::ForamenMagnumCut, 0.0016f, 1.0f,
            kMain, true));
        for (int s = -1; s <= 1; s += 2) {
            const float sx = static_cast<float>(s);
            const float asymF = sideAsym(s);
            // Occipital condyles seated just above the C1 superior facets
            // (C1 facet top is ~y=1.5502 at default 1.75 m; leave a small
            // joint gap without penetration or detaching the condyle).
            const glm::vec3 condyle(sx * 0.0152f * asymF * base,
                                    c.y - 0.0895f * base,
                                    nasal.z - 0.0830f * base);
            out.push_back(skullEllipsoid(
                condyle, {0.0056f * base, 0.0066f * base, 0.0098f * base},
                rotX(0.18f) * rotZ(sx * -0.10f), occ,
                SkullPart::OccipitalCondyle, 0.0018f, 1.0f, kMain));
            // Condylar neck / jugular process connecting up to occipital base.
            out.push_back(skullCapsule(
                condyle + glm::vec3(0.0f, 0.0045f * base,
                                    0.0015f * base),
                glm::vec3(sx * 0.0200f * asymF * base,
                          c.y - 0.0680f * base, nasal.z - 0.0920f * base),
                0.0055f * base, 0.0068f * base, occ,
                SkullPart::OccipitalCondyle, 0.0022f, 1.0f, kMain));
            // Nuchal line ridge on posterior occipital squama.
            out.push_back(skullSweep(
                {glm::vec3(sx * 0.0060f * asymF * base,
                           c.y - 0.0060f * base, c.z - 0.1040f * base),
                 glm::vec3(sx * 0.0290f * asymF * base,
                           c.y - 0.0120f * base, c.z - 0.0860f * base),
                 glm::vec3(sx * 0.0470f * asymF * base,
                           c.y - 0.0240f * base, c.z - 0.0620f * base)},
                {0.0024f * base, 0.0022f * base, 0.0018f * base},
                {0.0020f * base, 0.0018f * base, 0.0015f * base},
                glm::vec3(sx * 0.25f, 0.15f, -0.95f), occ,
                SkullPart::OccipitalSquama, 0.0014f, kMain, 2.1f, 0.70f,
                true));
        }
        // External occipital protuberance (inion).
        out.push_back(skullEllipsoid(
            glm::vec3(0.0f, c.y - 0.0020f * base, c.z - 0.1060f * base),
            {0.0070f * base, 0.0090f * base, 0.0045f * base}, identity, occ,
            SkullPart::OccipitalSquama, 0.0018f, 1.0f, kMain));
    }

    // ── Mandible (separate smooth group for articulation) ─────────────────
    {
        const CharacterBoneId b = CharacterBoneId::Mandible;
        const float chinProj = 0.88f + 0.12f * chinScale;
        // Mental protuberance / chin (broad low eminence, not a sphere).
        out.push_back(skullEllipsoid(
            glm::vec3(0.0f, chin.y + 0.0055f * base,
                      chin.z - 0.0040f * base),
            {0.0155f * base * chinProj, 0.0060f * base, 0.0055f * base},
            identity, b, SkullPart::MandibleChin, 0.0018f, 1.0f, kMandible));
        // Symphyseal block fusing left/right mandibular bodies and the chin
        // protuberance across the midline.
        out.push_back(skullEllipsoid(
            glm::vec3(0.0f, chin.y + 0.0105f * base,
                      chin.z - 0.0060f * base),
            {0.0075f * base, 0.0105f * base, 0.0068f * base},
            identity, b, SkullPart::MandibleBody, 0.0022f, 1.0f, kMandible));
        // Mental ridge sweep across the symphysis.
        out.push_back(skullSweep(
            {glm::vec3(-0.0160f * base, chin.y + 0.0055f * base,
                       chin.z - 0.0080f * base),
             glm::vec3(0.0f, chin.y + 0.0075f * base,
                       chin.z - 0.0020f * base),
             glm::vec3(0.0160f * base, chin.y + 0.0055f * base,
                       chin.z - 0.0080f * base)},
            {0.0032f * base, 0.0036f * base, 0.0032f * base},
            {0.0038f * base, 0.0040f * base, 0.0038f * base},
            glm::vec3(0.0f, 0.25f, 0.97f), b, SkullPart::MandibleChin,
            0.0016f, kMandible, 2.15f, 0.85f, true));
        for (int s = -1; s <= 1; s += 2) {
            const float sx = static_cast<float>(s);
            const float asymF = sideAsym(s);
            // Mandibular body: robust curved sweep from symphysis to angle
            // with variable labiolingual width and vertical height.
            const std::vector<glm::vec3> bodyPts = {
                glm::vec3(sx * 0.0045f * fxBase, chin.y + 0.0080f * base,
                          chin.z - 0.0080f * base),
                glm::vec3(sx * 0.0170f * fxBase, chin.y + 0.0100f * base,
                          chin.z - 0.0170f * base),
                glm::vec3(sx * 0.0285f * fxBase, chin.y + 0.0145f * base,
                          chin.z - 0.0320f * base),
                glm::vec3(sx * 0.0365f * fxBase, chin.y + 0.0180f * base,
                          chin.z - 0.0530f * base),
                glm::vec3(sx * 0.0420f * asymF * fxBase,
                          chin.y + 0.0220f * base, chin.z - 0.0720f * base),
                glm::vec3(sx * 0.0450f * asymF * fxBase,
                          chin.y + 0.0270f * base, chin.z - 0.0860f * base)};
            out.push_back(skullSweep(
                bodyPts,
                {0.0046f * base, 0.0048f * base, 0.0052f * base,
                 0.0055f * base, 0.0055f * base, 0.0052f * base},
                {0.0068f * base, 0.0074f * base, 0.0080f * base,
                 0.0086f * base, 0.0090f * base, 0.0086f * base},
                glm::vec3(0.0f, 1.0f, 0.0f), b, SkullPart::MandibleBody,
                0.0022f, kMandible, 2.25f, 0.80f, true));
            // Gonial angle.
            const glm::vec3 angle(sx * 0.0445f * asymF * fxBase,
                                  chin.y + 0.0255f * base,
                                  chin.z - 0.0870f * base);
            out.push_back(skullEllipsoid(
                angle, {0.0060f * base, 0.0080f * base, 0.0080f * base},
                rotY(sx * 0.25f), b, SkullPart::MandibleBody, 0.0018f, 1.0f,
                kMandible));
            // Broad curved ramus plate: thin mediolaterally, broad in the
            // sagittal plane, with its upper border stopping below the
            // mandibular notch so the notch between coronoid and condyle is
            // genuinely open.
            const glm::vec3 ramusC(sx * 0.0455f * asymF * fxBase,
                                   chin.y + 0.0370f * base,
                                   chin.z - 0.0670f * base);
            out.push_back(skullPlate(
                ramusC, glm::vec3(sx, 0.0f, 0.0f),
                glm::vec3(0.0f, 1.0f, -0.06f), 0.0185f * base,
                0.0220f * base, 0.0029f * base, {0.14f, 0.10f}, 2.55f, 0.82f,
                0.0015f * base, b, SkullPart::MandibleRamus, 0.0020f, 1.0f,
                kMandible));
            // Masseteric tuberosity / lateral oblique ridge.
            out.push_back(skullCapsule(
                glm::vec3(sx * 0.0470f * asymF * fxBase,
                          chin.y + 0.0310f * base, chin.z - 0.0720f * base),
                glm::vec3(sx * 0.0470f * asymF * fxBase,
                          chin.y + 0.0460f * base, chin.z - 0.0690f * base),
                0.0032f * base, 0.0028f * base, b,
                SkullPart::MandibleRamus, 0.0018f, 1.0f, kMandible));
            // Coronoid process: triangular ascent of the anterior ramus.
            out.push_back(skullSweep(
                {glm::vec3(sx * 0.0430f * asymF * fxBase,
                           chin.y + 0.0390f * base, chin.z - 0.0460f * base),
                 glm::vec3(sx * 0.0420f * asymF * fxBase,
                           chin.y + 0.0580f * base, chin.z - 0.0360f * base),
                 glm::vec3(sx * 0.0405f * asymF * fxBase,
                           chin.y + 0.0770f * base, chin.z - 0.0300f * base)},
                {0.0068f * base, 0.0044f * base, 0.0018f * base},
                {0.0040f * base, 0.0028f * base, 0.0016f * base},
                glm::vec3(sx * 1.0f, 0.0f, 0.0f), b,
                SkullPart::MandibleCoronoid, 0.0018f, kMandible, 2.2f, 0.75f,
                true));
            // Condylar neck and articular condylar head aligned TMJ region.
            const glm::vec3 condyle(sx * 0.0430f * asymF * fxBase,
                                    mandPivot.y - 0.0040f * base,
                                    mandPivot.z + 0.0005f * base);
            out.push_back(skullCapsule(
                glm::vec3(sx * 0.0435f * asymF * fxBase,
                          chin.y + 0.0400f * base, chin.z - 0.0700f * base),
                condyle - glm::vec3(0.0f, 0.0030f * base, 0.0f),
                0.0048f * base, 0.0045f * base, b,
                SkullPart::MandibleCondyle, 0.0018f, 1.0f, kMandible));
            out.push_back(skullEllipsoid(
                condyle, {0.0076f * base, 0.0048f * base, 0.0054f * base},
                rotX(0.12f) * rotY(sx * 0.10f), b,
                SkullPart::MandibleCondyle, 0.0016f, 1.0f, kMandible));
            // Mandibular alveolar ridge supporting the lower dentition.
            out.push_back(skullSweep(
                {glm::vec3(sx * 0.0040f * fxBase, chin.y + 0.0180f * base,
                           chin.z - 0.0100f * base),
                 glm::vec3(sx * 0.0150f * fxBase, chin.y + 0.0180f * base,
                           chin.z - 0.0180f * base),
                 glm::vec3(sx * 0.0250f * fxBase, chin.y + 0.0190f * base,
                           chin.z - 0.0320f * base),
                 glm::vec3(sx * 0.0335f * fxBase, chin.y + 0.0210f * base,
                           chin.z - 0.0500f * base)},
                {0.0042f * base, 0.0046f * base, 0.0048f * base,
                 0.0044f * base},
                {0.0055f * base, 0.0058f * base, 0.0060f * base,
                 0.0055f * base},
                glm::vec3(0.0f, 0.25f, 0.97f), b,
                SkullPart::MandibleAlveolar, 0.0020f, kMandible, 2.25f, 0.78f,
                true));
            // Mental foramen on the buccal body (genuine subtraction).
            out.push_back(skullEllipsoid(
                glm::vec3(sx * 0.0240f * fxBase, chin.y + 0.0150f * base,
                          chin.z - 0.0260f * base),
                {0.0030f * base, 0.0032f * base, 0.0045f * base},
                rotY(sx * -0.25f), b, SkullPart::MentalForamenCut, 0.0012f,
                1.0f, kMandible, true));
            // Mandibular foramen on the medial ramus (genuine subtraction) and
            // lingula ridge guarding it.
            const glm::vec3 mf(sx * 0.0405f * asymF * fxBase,
                               chin.y + 0.0440f * base,
                               chin.z - 0.0780f * base);
            out.push_back(skullEllipsoid(
                mf, {0.0035f * base, 0.0048f * base, 0.0038f * base},
                rotY(sx * 0.12f), b, SkullPart::MandibularForamenCut,
                0.0012f, 1.0f, kMandible, true));
            out.push_back(skullCapsule(
                mf + glm::vec3(-sx * 0.0020f * fxBase, 0.0045f * base,
                               -0.0010f * base),
                mf + glm::vec3(-sx * 0.0015f * fxBase, -0.0030f * base,
                               0.0010f * base),
                0.0022f * base, 0.0018f * base, b,
                SkullPart::MandibleRamus, 0.0014f, 1.0f, kMandible));
        }
    }

    // ── Hyoid bone: body, greater and lesser horns ────────────────────────
    {
        const CharacterBoneId b = CharacterBoneId::Hyoid;
        const glm::vec3 hp =
            glm::vec3(skeleton.restWorld()[static_cast<size_t>(b)][3]);
        out.push_back(skullEllipsoid(
            hp, {0.0135f * base, 0.0042f * base, 0.0052f * base},
            rotX(-0.10f), b, SkullPart::HyoidBody, 0.0014f, 1.0f, kHyoid));
        for (int s = -1; s <= 1; s += 2) {
            const float sx = static_cast<float>(s);
            const float asymF = sideAsym(s);
            out.push_back(skullSweep(
                {hp + glm::vec3(sx * 0.0090f * asymF * fxBase,
                                -0.0008f * base, -0.0010f * base),
                 hp + glm::vec3(sx * 0.0290f * asymF * fxBase,
                                0.0060f * base, -0.0130f * base),
                 hp + glm::vec3(sx * 0.0360f * asymF * fxBase,
                                0.0110f * base, -0.0180f * base)},
                {0.0034f * base, 0.0024f * base, 0.0014f * base},
                {0.0032f * base, 0.0024f * base, 0.0014f * base},
                glm::vec3(0.0f, 0.2f, 0.98f), b, SkullPart::HyoidHorn,
                0.0012f, kHyoid, 2.1f, 0.72f, true));
            out.push_back(skullCapsule(
                hp + glm::vec3(sx * 0.0080f * asymF * fxBase,
                               0.0028f * base, 0.0010f * base),
                hp + glm::vec3(sx * 0.0095f * asymF * fxBase,
                               0.0110f * base, 0.0040f * base),
                0.0020f * base, 0.0012f * base, b,
                SkullPart::HyoidHorn, 0.0010f, 1.0f, kHyoid));
        }
    }

    // ── Auditory ossicles: differentiated malleus, incus and stapes ────────
    for (int side = 0; side < 2; ++side) {
        const bool left = side == 0;
        const float sx = left ? 1.0f : -1.0f;
        const CharacterBoneId malleus = sideBone(
            left, CharacterBoneId::LeftMalleus, CharacterBoneId::RightMalleus);
        const CharacterBoneId incus = sideBone(
            left, CharacterBoneId::LeftIncus, CharacterBoneId::RightIncus);
        const CharacterBoneId stapes = sideBone(
            left, CharacterBoneId::LeftStapes, CharacterBoneId::RightStapes);
        const glm::vec3 mp =
            glm::vec3(skeleton.restWorld()[static_cast<size_t>(malleus)][3]);
        const glm::vec3 ip =
            glm::vec3(skeleton.restWorld()[static_cast<size_t>(incus)][3]);
        const glm::vec3 sp =
            glm::vec3(skeleton.restWorld()[static_cast<size_t>(stapes)][3]);
        const uint32_t mg = ossicleGroup(malleus);
        const uint32_t ig = ossicleGroup(incus);
        const uint32_t sg = ossicleGroup(stapes);
        // Malleus: rounded head + neck and elongated manubrium (handle).
        out.push_back(skullEllipsoid(
            mp + glm::vec3(0.0f, 0.0020f * base, -0.0010f * base),
            {0.0028f * base, 0.0026f * base, 0.0022f * base}, identity,
            malleus, SkullPart::OssicleMalleus, 0.0004f, 1.0f, mg));
        out.push_back(skullCapsule(
            mp + glm::vec3(0.0f, 0.0010f * base, 0.0005f * base),
            mp + glm::vec3(sx * 0.0008f * base, -0.0045f * base,
                           0.0026f * base),
            0.0016f * base, 0.0010f * base, malleus,
            SkullPart::OssicleMalleus, 0.0004f, 1.0f, mg));
        out.push_back(skullEllipsoid(
            mp + glm::vec3(sx * 0.0008f * base, -0.0048f * base,
                           0.0028f * base),
            {0.0012f * base, 0.0016f * base, 0.0010f * base},
            rotX(0.25f), malleus, SkullPart::OssicleMalleus, 0.0003f, 1.0f,
            mg));
        // Incus: body, long crus and short crus.
        out.push_back(skullEllipsoid(
            ip, {0.0024f * base, 0.0022f * base, 0.0022f * base}, identity,
            incus, SkullPart::OssicleIncus, 0.0004f, 1.0f, ig));
        out.push_back(skullCapsule(
            ip + glm::vec3(0.0f, -0.0005f * base, 0.0010f * base),
            ip + glm::vec3(sx * 0.0010f * base, -0.0040f * base,
                           0.0020f * base),
            0.0016f * base, 0.0010f * base, incus,
            SkullPart::OssicleIncus, 0.0004f, 1.0f, ig));
        out.push_back(skullCapsule(
            ip + glm::vec3(0.0f, 0.0005f * base, -0.0005f * base),
            ip + glm::vec3(sx * -0.0015f * base, 0.0015f * base,
                           -0.0022f * base),
            0.0014f * base, 0.0010f * base, incus,
            SkullPart::OssicleIncus, 0.0004f, 1.0f, ig));
        // Stapes: head, anterior/posterior crura and oval footplate.
        const glm::vec3 foot = sp + glm::vec3(0.0f, 0.0010f * base,
                                              -0.0028f * base);
        const glm::vec3 head = sp + glm::vec3(0.0f, 0.0f, 0.0020f * base);
        out.push_back(skullEllipsoid(
            head, {0.0014f * base, 0.0014f * base, 0.0012f * base},
            identity, stapes, SkullPart::OssicleStapes, 0.0003f, 1.0f, sg));
        out.push_back(skullCapsule(
            head, foot + glm::vec3(sx * 0.0016f * base, 0.0f,
                                   -0.0005f * base),
            0.0008f * base, 0.0007f * base, stapes,
            SkullPart::OssicleStapes, 0.0003f, 1.0f, sg));
        out.push_back(skullCapsule(
            head, foot + glm::vec3(-sx * 0.0016f * base, 0.0f,
                                   -0.0005f * base),
            0.0008f * base, 0.0007f * base, stapes,
            SkullPart::OssicleStapes, 0.0003f, 1.0f, sg));
        out.push_back(skullEllipsoid(
            foot, {0.0024f * base, 0.0018f * base, 0.0008f * base},
            rotZ(sx * 0.15f), stapes, SkullPart::OssicleStapes, 0.0003f,
            1.0f, sg));
    }

    return out;
}

bool CharacterCraniofacialGeometry::isSkullPart(
    const CharacterPrimitive& primitive) {
    return primitive.layer == AnatomicalLayer::Bone &&
           (primitive.bone == CharacterBoneId::Skull ||
            primitive.bone == CharacterBoneId::Mandible ||
            (primitive.bone >= CharacterBoneId::Frontal &&
             primitive.bone <= CharacterBoneId::RightStapes) ||
            primitive.bone == CharacterBoneId::Hyoid);
}

bool CharacterCraniofacialGeometry::isCranialFacialPrimitive(
    const CharacterPrimitive& primitive) {
    return primitive.layer == AnatomicalLayer::Bone &&
           primitive.bone >= CharacterBoneId::Frontal &&
           primitive.bone <= CharacterBoneId::RightStapes &&
           primitive.bone != CharacterBoneId::Mandible &&
           primitive.bone != CharacterBoneId::Hyoid;
}

bool CharacterCraniofacialGeometry::isOrbitPart(
    const CharacterPrimitive& primitive) {
    const auto part = static_cast<SkullPart>(primitive.surfaceSubId);
    return part == SkullPart::OrbitRim ||
           part == SkullPart::OrbitCavityCut ||
           part == SkullPart::OrbitApexCut ||
           part == SkullPart::OpticCanalCut ||
           part == SkullPart::BrowRidge;
}

bool CharacterCraniofacialGeometry::isNasalPart(
    const CharacterPrimitive& primitive) {
    const auto part = static_cast<SkullPart>(primitive.surfaceSubId);
    return part == SkullPart::NasalBone ||
           part == SkullPart::NasalApertureCut ||
           part == SkullPart::NasalPassageCut ||
           part == SkullPart::NasalConcha ||
           part == SkullPart::NasalSeptum ||
           part == SkullPart::HardPalate;
}

bool CharacterCraniofacialGeometry::isBasicranialPart(
    const CharacterPrimitive& primitive) {
    const auto part = static_cast<SkullPart>(primitive.surfaceSubId);
    return part == SkullPart::SphenoidBody ||
           part == SkullPart::SphenoidWing ||
           part == SkullPart::PterygoidProcess ||
           part == SkullPart::OccipitalSquama ||
           part == SkullPart::OccipitalCondyle ||
           part == SkullPart::BasilarPart ||
           part == SkullPart::ForamenMagnumCut ||
           part == SkullPart::EthmoidCribriform ||
           part == SkullPart::TemporalSquama ||
           part == SkullPart::MastoidProcess ||
           part == SkullPart::StyloidProcess ||
           part == SkullPart::ExternalAcousticMeatusCut ||
           part == SkullPart::MandibularFossa;
}

bool CharacterCraniofacialGeometry::isMandiblePart(
    const CharacterPrimitive& primitive) {
    return primitive.bone == CharacterBoneId::Mandible;
}

bool CharacterCraniofacialGeometry::isHyoidOrOssiclePrimitive(
    const CharacterPrimitive& primitive) {
    return primitive.bone == CharacterBoneId::Hyoid ||
           (primitive.bone >= CharacterBoneId::LeftMalleus &&
            primitive.bone <= CharacterBoneId::RightStapes);
}
