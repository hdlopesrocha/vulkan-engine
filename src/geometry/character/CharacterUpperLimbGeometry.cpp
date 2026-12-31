#include "src/geometry/character/CharacterUpperLimbGeometry.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

#include <glm/gtc/constants.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtx/quaternion.hpp>

#include "src/core/character/CharacterBoneId.hpp"
#include "src/core/character/CharacterRegion.hpp"
#include "src/core/character/CharacterUpperLimbLandmarks.hpp"
#include "src/geometry/character/CharacterMaterialStyle.hpp"
#include "src/geometry/character/CharacterSurfaceGroup.hpp"

namespace {

constexpr float kPi = glm::pi<float>();

CharacterPrimitive basePrimitive(CharacterPrimitiveKind kind,
                                 const glm::vec3& center,
                                 const glm::vec3& radii,
                                 const glm::quat& rotation,
                                 CharacterBoneId bone,
                                 CharacterMaterialStyle style,
                                 AnatomicalLayer layer, float blend,
                                 UpperLimbPart part) {
    CharacterPrimitive p;
    p.kind = kind;
    p.center = center;
    p.radii = radii;
    p.rotation = rotation;
    p.style = style;
    p.layer = layer;
    p.bone = bone;
    p.region = characterRegionForBone(bone);
    p.blendRadius = std::max(0.00035f, blend);
    p.surfaceGroup = CharacterSurfaceGroupId::bone(
        static_cast<uint32_t>(bone));
    p.surfaceSubId = static_cast<uint32_t>(part);
    return p;
}

CharacterPrimitive ellipsoid(const glm::vec3& center, const glm::vec3& radii,
                             const glm::quat& rotation, CharacterBoneId bone,
                             float blend, UpperLimbPart part,
                             CharacterMaterialStyle style = CharacterMaterialStyle::Bone,
                             AnatomicalLayer layer = AnatomicalLayer::Bone,
                             bool subtractive = false) {
    CharacterPrimitive p = basePrimitive(
        CharacterPrimitiveKind::Ellipsoid, center, radii, rotation, bone,
        style, layer, blend, part);
    p.subtractive = subtractive;
    return p;
}

CharacterPrimitive capsule(const glm::vec3& a, const glm::vec3& b, float ra,
                           float rb, CharacterBoneId bone, float blend,
                           UpperLimbPart part,
                           CharacterMaterialStyle style = CharacterMaterialStyle::Bone,
                           AnatomicalLayer layer = AnatomicalLayer::Bone) {
    const glm::vec3 delta = b - a;
    const float len = glm::length(delta);
    const glm::vec3 axis = len > 1.0e-8f
        ? glm::normalize(delta) : glm::vec3(0.0f, 1.0f, 0.0f);
    return basePrimitive(
        CharacterPrimitiveKind::TaperedCapsule, 0.5f * (a + b),
        glm::vec3(std::max(ra, 0.00045f), std::max(rb, 0.00045f),
                  std::max(len * 0.5f, 0.0008f)),
        glm::normalize(glm::rotation(glm::vec3(0.0f, 1.0f, 0.0f), axis)),
        bone, style, layer, blend, part);
}

glm::quat frameQuat(const glm::vec3& xAxis, const glm::vec3& yAxis,
                    const glm::vec3& zAxis) {
    return glm::normalize(glm::quat_cast(
        glm::mat3(glm::normalize(xAxis), glm::normalize(yAxis),
                  glm::normalize(zAxis))));
}

glm::quat axisAlignedFrame(const glm::vec3& axis, const glm::vec3& upHint) {
    const glm::vec3 y = glm::length(axis) > 1.0e-6f
        ? glm::normalize(axis) : glm::vec3(0.0f, -1.0f, 0.0f);
    glm::vec3 z = upHint;
    if (glm::length(z) < 1.0e-6f || std::abs(glm::dot(glm::normalize(z), y)) > 0.98f)
        z = std::abs(y.y) < 0.8f ? glm::vec3(0.0f, 1.0f, 0.0f)
                                 : glm::vec3(1.0f, 0.0f, 0.0f);
    z -= y * glm::dot(z, y);
    z = glm::normalize(z);
    const glm::vec3 x = glm::normalize(glm::cross(y, z));
    return frameQuat(x, y, glm::normalize(glm::cross(x, y)));
}

CharacterPrimitive ellipsoidAligned(
    const glm::vec3& center, const glm::vec3& axis, float halfLen,
    float width, float depth, const glm::vec3& upHint, CharacterBoneId bone,
    float blend, UpperLimbPart part,
    CharacterMaterialStyle style = CharacterMaterialStyle::Bone,
    AnatomicalLayer layer = AnatomicalLayer::Bone,
    bool subtractive = false) {
    return ellipsoid(center,
                     {std::max(width, 0.0006f),
                      std::max(halfLen, 0.0006f),
                      std::max(depth, 0.0006f)},
                     axisAlignedFrame(axis, upHint), bone, blend, part,
                     style, layer, subtractive);
}

CharacterPrimitive roundedBox(
    const glm::vec3& center, const glm::vec3& halfExtents,
    const glm::quat& rotation, CharacterBoneId bone, float blend,
    float bevel, UpperLimbPart part,
    CharacterMaterialStyle style = CharacterMaterialStyle::Bone,
    AnatomicalLayer layer = AnatomicalLayer::Bone,
    bool subtractive = false) {
    CharacterPrimitive p = basePrimitive(
        CharacterPrimitiveKind::RoundedBox, center, halfExtents, rotation,
        bone, style, layer, blend, part);
    p.bevel = std::max(0.0002f, bevel);
    p.subtractive = subtractive;
    return p;
}

CharacterPrimitive roundedBoxAligned(
    const glm::vec3& center, const glm::vec3& axis, float halfLen,
    float width, float depth, const glm::vec3& upHint,
    CharacterBoneId bone, float blend, float bevel, UpperLimbPart part,
    CharacterMaterialStyle style = CharacterMaterialStyle::Bone,
    AnatomicalLayer layer = AnatomicalLayer::Bone,
    bool subtractive = false) {
    return roundedBox(center,
                      {std::max(width, 0.0006f),
                       std::max(halfLen, 0.0006f),
                       std::max(depth, 0.0006f)},
                      axisAlignedFrame(axis, upHint), bone, blend, bevel,
                      part, style, layer, subtractive);
}

CharacterPrimitive sweptChain(
    const std::vector<glm::vec3>& points,
    const std::vector<float>& widths,
    const std::vector<float>& thicknesses,
    const glm::vec3& normal, CharacterBoneId bone, float blend,
    UpperLimbPart part,
    CharacterMaterialStyle style = CharacterMaterialStyle::Bone,
    AnatomicalLayer layer = AnatomicalLayer::Bone,
    float profilePower = 2.0f, float capScale = 0.65f) {
    CharacterPrimitive p = basePrimitive(
        CharacterPrimitiveKind::SweptTube, glm::vec3(0.0f),
        glm::vec3(0.006f, 0.006f, 0.05f), glm::quat(1, 0, 0, 0), bone, style,
        layer, blend, part);
    const size_t n = std::min({points.size(), widths.size(),
                               thicknesses.size()});
    glm::vec3 center(0.0f);
    for (size_t i = 0; i < n; ++i) center += points[i];
    if (n > 0) center /= static_cast<float>(n);
    p.center = center;
    p.profilePower = std::clamp(profilePower, 2.0f, 4.0f);
    p.sweepCapScale = std::clamp(capScale, 0.05f, 1.5f);
    p.sweep.reserve(n);
    float meanW = 0.0f, meanT = 0.0f, halfLen = 0.0f;
    for (size_t i = 0; i < n; ++i) {
        const glm::vec3 prev = points[i > 0 ? i - 1 : i];
        const glm::vec3 next = points[i + 1 < n ? i + 1 : i];
        const glm::vec3 tangent = next - prev;
        glm::vec3 nrm = normal;
        if (glm::length(nrm) < 1.0e-5f) {
            nrm = std::abs(tangent.y) < 0.8f
                ? glm::vec3(0.0f, 1.0f, 0.0f)
                : glm::vec3(1.0f, 0.0f, 0.0f);
        }
        CharacterSweepSample s;
        s.position = points[i] - center;
        s.radii = glm::vec2(std::max(widths[i], 0.00045f),
                            std::max(thicknesses[i], 0.00045f));
        s.normal = nrm;
        p.sweep.push_back(s);
        meanW += widths[i];
        meanT += thicknesses[i];
        if (i > 0) halfLen += 0.5f * glm::length(points[i] - points[i - 1]);
    }
    if (n > 0) {
        meanW /= static_cast<float>(n);
        meanT /= static_cast<float>(n);
    }
    p.radii = glm::vec3(std::max(meanW, 0.0005f),
                        std::max(meanT, 0.0005f),
                        std::max(halfLen, 0.004f));
    return p;
}

glm::quat rotZ(float angle) {
    return glm::angleAxis(angle, glm::vec3(0.0f, 0.0f, 1.0f));
}

const CharacterMaterialStyle kBone = CharacterMaterialStyle::Bone;
const CharacterMaterialStyle kCartilage = CharacterMaterialStyle::Cartilage;

void addHumerus(std::vector<CharacterPrimitive>& out,
                const CharacterUpperLimbLandmarks::Side& s, float base,
                float rs) {
    const float sx = s.sx;
    const CharacterBoneId bone = s.humerus;
    const float blend = 0.0018f * rs;
    out.push_back(ellipsoid(
        s.humeralHeadCenter,
        {s.humeralHeadRadius, s.humeralHeadRadius * 0.98f,
         s.humeralHeadRadius},
        rotZ(sx * 0.15f), bone, 0.0022f * rs, UpperLimbPart::HumerusHead));
    const glm::vec3 headToShaft = s.shaftTop - s.humeralHeadCenter;
    const glm::vec3 shaftDir = glm::length(headToShaft) > 1.0e-6f
        ? glm::normalize(headToShaft) : glm::vec3(0.0f, -1.0f, 0.0f);
    out.push_back(capsule(
        s.humeralHeadCenter + shaftDir * (s.humeralHeadRadius * 0.70f),
        s.surgicalNeck, 0.0170f * rs, 0.0140f * rs, bone, blend,
        UpperLimbPart::HumerusAnatomicalNeck));
    out.push_back(ellipsoid(
        s.greaterTubercle, {0.0100f * rs, 0.0130f * rs, 0.0100f * rs},
        glm::quat(1, 0, 0, 0), bone, 0.0016f * rs,
        UpperLimbPart::HumerusGreaterTubercle));
    out.push_back(ellipsoid(
        s.lesserTubercle, {0.0090f * rs, 0.0110f * rs, 0.0090f * rs},
        glm::quat(1, 0, 0, 0), bone, 0.0016f * rs,
        UpperLimbPart::HumerusLesserTubercle));
    out.push_back(roundedBox(
        s.intertubercularGroove,
        {0.0028f * rs, 0.0100f * rs, 0.0035f * rs},
        glm::quat(1, 0, 0, 0), bone, 0.0009f * rs, 0.0020f * rs,
        UpperLimbPart::HumerusIntertubercularGroove, kBone,
        AnatomicalLayer::Bone, true));
    const std::vector<glm::vec3> shaftPts = {
        s.shaftTop,
        glm::mix(s.shaftTop, s.shaftMid, 0.50f) +
            glm::vec3(sx * 0.0015f * base, 0.0f, 0.0f),
        s.shaftMid,
        glm::mix(s.shaftMid, s.shaftDistal, 0.55f),
        s.shaftDistal};
    out.push_back(sweptChain(
        shaftPts,
        {0.0110f * rs, 0.0104f * rs, 0.0097f * rs, 0.0105f * rs,
         0.0118f * rs},
        {0.0108f * rs, 0.0104f * rs, 0.0098f * rs, 0.0104f * rs,
         0.0115f * rs},
        glm::vec3(0.0f, 0.0f, 1.0f), bone, blend, UpperLimbPart::HumerusShaft,
        kBone, AnatomicalLayer::Bone, 2.1f, 0.62f));
    out.push_back(roundedBox(
        s.deltoidTuberosity,
        {0.0068f * rs, 0.0160f * rs, 0.0062f * rs},
        glm::quat(1, 0, 0, 0), bone, 0.0014f * rs, 0.0040f * rs,
        UpperLimbPart::HumerusDeltoidTuberosity));
    out.push_back(roundedBox(
        s.radialGroove,
        {0.0030f * rs, 0.0120f * rs, 0.0040f * rs},
        glm::quat(1, 0, 0, 0), bone, 0.0009f * rs, 0.0020f * rs,
        UpperLimbPart::HumerusRadialGroove, kBone,
        AnatomicalLayer::Bone, true));
    out.push_back(capsule(
        glm::mix(s.shaftMid, s.elbowCenter, 0.58f) +
            glm::vec3(sx * 0.0120f * rs, 0.0f, 0.0f),
        s.lateralSupracondylar +
            glm::vec3(sx * 0.0020f * rs, 0.0080f * base, 0.0010f * base),
        0.0048f * rs, 0.0042f * rs, bone, 0.0012f * rs,
        UpperLimbPart::HumerusSupracondylar));
    out.push_back(capsule(
        glm::mix(s.shaftMid, s.elbowCenter, 0.58f) -
            glm::vec3(sx * 0.0100f * rs, 0.0f, 0.0f),
        s.medialSupracondylar -
            glm::vec3(sx * 0.0010f * rs, -0.0070f * base, 0.0010f * base),
        0.0046f * rs, 0.0042f * rs, bone, 0.0012f * rs,
        UpperLimbPart::HumerusSupracondylar));
    out.push_back(ellipsoid(
        s.medialEpicondyle, {0.0075f * rs, 0.0090f * rs, 0.0080f * rs},
        glm::quat(1, 0, 0, 0), bone, 0.0014f * rs,
        UpperLimbPart::HumerusEpicondyle));
    out.push_back(ellipsoid(
        s.lateralEpicondyle, {0.0065f * rs, 0.0085f * rs, 0.0075f * rs},
        glm::quat(1, 0, 0, 0), bone, 0.0014f * rs,
        UpperLimbPart::HumerusEpicondyle));
    out.push_back(ellipsoid(
        s.capitulum, {0.0100f * rs, 0.0090f * rs, 0.0110f * rs},
        glm::quat(1, 0, 0, 0), bone, 0.0018f * rs,
        UpperLimbPart::HumerusCapitulum));
    out.push_back(ellipsoid(
        s.trochlea, {0.0120f * rs, 0.0090f * rs, 0.0110f * rs},
        glm::quat(1, 0, 0, 0), bone, 0.0018f * rs,
        UpperLimbPart::HumerusTrochlea));
    out.push_back(roundedBox(
        s.trochlearGroove, {0.0030f * rs, 0.0080f * rs, 0.0040f * rs},
        glm::quat(1, 0, 0, 0), bone, 0.0009f * rs, 0.0020f * rs,
        UpperLimbPart::HumerusTrochlea, kBone, AnatomicalLayer::Bone, true));
    out.push_back(roundedBox(
        s.coronoidFossa, {0.0045f * rs, 0.0050f * rs, 0.0040f * rs},
        glm::quat(1, 0, 0, 0), bone, 0.0009f * rs, 0.0020f * rs,
        UpperLimbPart::HumerusCoronoidFossa, kBone, AnatomicalLayer::Bone,
        true));
    out.push_back(roundedBox(
        s.radialFossa, {0.0040f * rs, 0.0045f * rs, 0.0035f * rs},
        glm::quat(1, 0, 0, 0), bone, 0.0009f * rs, 0.0020f * rs,
        UpperLimbPart::HumerusRadialFossa, kBone, AnatomicalLayer::Bone, true));
    out.push_back(roundedBox(
        s.olecranonFossa, {0.0050f * rs, 0.0080f * rs, 0.0050f * rs},
        glm::quat(1, 0, 0, 0), bone, 0.0009f * rs, 0.0024f * rs,
        UpperLimbPart::HumerusOlecranonFossa, kBone, AnatomicalLayer::Bone,
        true));
}

void addRadius(std::vector<CharacterPrimitive>& out,
               const CharacterUpperLimbLandmarks::Side& s, float base,
               float rs) {
    const float sx = s.sx;
    const CharacterBoneId bone = s.radius;
    const float blend = 0.0016f * rs;
    const glm::vec3 forearmAxis = glm::length(
        s.radialDistalExpansion - s.radialHead) > 1.0e-6f
        ? glm::normalize(s.radialDistalExpansion - s.radialHead)
        : glm::vec3(0.0f, -1.0f, 0.0f);
    const glm::vec3 up(0.0f, 0.0f, 1.0f);
    out.push_back(roundedBoxAligned(
        s.radialHead, forearmAxis, 0.0045f * rs, 0.0100f * rs,
        0.0095f * rs, up, bone, blend, 0.0035f * rs,
        UpperLimbPart::RadiusHead));
    out.push_back(roundedBoxAligned(
        s.radialFovea, forearmAxis, 0.0022f * rs, 0.0040f * rs,
        0.0040f * rs, up, bone, 0.0008f * rs, 0.0014f * rs,
        UpperLimbPart::RadiusHead, kBone, AnatomicalLayer::Bone, true));
    out.push_back(roundedBoxAligned(
        s.radialHead, forearmAxis, 0.0032f * rs, 0.0108f * rs,
        0.0102f * rs, up, bone, 0.0008f * rs, 0.0022f * rs,
        UpperLimbPart::RadiusHead, kCartilage, AnatomicalLayer::Bone));
    out.push_back(capsule(
        s.radialHead + forearmAxis * (0.0040f * rs), s.radialNeck,
        0.0066f * rs, 0.0070f * rs, bone, blend,
        UpperLimbPart::RadiusNeck));
    out.push_back(ellipsoid(
        s.radialTuberosity, {0.0060f * rs, 0.0075f * rs, 0.0058f * rs},
        glm::quat(1, 0, 0, 0), bone, 0.0014f * rs,
        UpperLimbPart::RadiusTuberosity));
    const std::vector<glm::vec3> pts(s.radialShaft.begin(),
                                     s.radialShaft.end());
    out.push_back(sweptChain(
        pts,
        {0.0060f * rs, 0.0062f * rs, 0.0068f * rs, 0.0082f * rs,
         0.0110f * rs},
        {0.0058f * rs, 0.0056f * rs, 0.0060f * rs, 0.0070f * rs,
         0.0090f * rs},
        up, bone, blend, UpperLimbPart::RadiusShaft, kBone,
        AnatomicalLayer::Bone, 2.1f, 0.62f));
    out.push_back(capsule(
        s.radialShaft[1] - glm::vec3(sx * 0.0045f * rs, 0.0f, 0.0f),
        s.radialShaft[3] - glm::vec3(sx * 0.0050f * rs, 0.0f, 0.0f),
        0.0024f * rs, 0.0030f * rs, bone, 0.0010f * rs,
        UpperLimbPart::RadiusInterosseousBorder));
    out.push_back(ellipsoidAligned(
        s.radialDistalExpansion, forearmAxis, 0.0085f * rs,
        0.0110f * rs, 0.0100f * rs, up, bone, blend,
        UpperLimbPart::RadiusDistalExpansion));
    out.push_back(roundedBox(
        s.radialUlnarNotch, {0.0040f * rs, 0.0060f * rs, 0.0040f * rs},
        glm::quat(1, 0, 0, 0), bone, 0.0008f * rs, 0.0020f * rs,
        UpperLimbPart::RadiusUlnarNotch, kBone, AnatomicalLayer::Bone, true));
    out.push_back(capsule(
        s.radialDistalExpansion +
            glm::vec3(sx * 0.0070f * rs, -0.0030f * rs, 0.0010f * rs),
        s.radialStyloid, 0.0045f * rs, 0.0028f * rs, bone, 0.0012f * rs,
        UpperLimbPart::RadiusStyloid));
    out.push_back(roundedBoxAligned(
        s.radiocarpalJointCenter, forearmAxis, 0.0030f * rs,
        0.0100f * rs, 0.0085f * rs, up, bone, 0.0010f * rs,
        0.0018f * rs, UpperLimbPart::RadiusRadiocarpalSurface, kCartilage,
        AnatomicalLayer::Bone));
}

void addUlna(std::vector<CharacterPrimitive>& out,
             const CharacterUpperLimbLandmarks::Side& s, float base,
             float rs) {
    const float sx = s.sx;
    const CharacterBoneId bone = s.ulna;
    const float blend = 0.0016f * rs;
    const glm::vec3 forearmAxis = glm::length(
        s.ulnarDistalHead - s.ulnarProximalBody) > 1.0e-6f
        ? glm::normalize(s.ulnarDistalHead - s.ulnarProximalBody)
        : glm::vec3(0.0f, -1.0f, 0.0f);
    const glm::vec3 up(0.0f, 0.0f, 1.0f);
    out.push_back(ellipsoid(
        s.ulnarOlecranon, {0.0075f * rs, 0.0110f * rs, 0.0085f * rs},
        glm::quat(1, 0, 0, 0), bone, blend, UpperLimbPart::UlnaOlecranon));
    out.push_back(ellipsoidAligned(
        s.ulnarProximalBody, forearmAxis, 0.0070f * rs, 0.0085f * rs,
        0.0095f * rs, up, bone, blend, UpperLimbPart::UlnaTrochlearNotch));
    out.push_back(roundedBox(
        s.ulnarTrochlearNotch, {0.0055f * rs, 0.0035f * rs, 0.0055f * rs},
        glm::quat(1, 0, 0, 0), bone, 0.0008f * rs, 0.0020f * rs,
        UpperLimbPart::UlnaTrochlearNotch, kBone, AnatomicalLayer::Bone, true));
    out.push_back(ellipsoid(
        s.ulnarCoronoid, {0.0060f * rs, 0.0065f * rs, 0.0060f * rs},
        glm::quat(1, 0, 0, 0), bone, 0.0012f * rs,
        UpperLimbPart::UlnaCoronoid));
    out.push_back(roundedBox(
        s.ulnarRadialNotch, {0.0035f * rs, 0.0045f * rs, 0.0040f * rs},
        glm::quat(1, 0, 0, 0), bone, 0.0008f * rs, 0.0018f * rs,
        UpperLimbPart::UlnaRadialNotch, kBone, AnatomicalLayer::Bone, true));
    out.push_back(ellipsoid(
        s.ulnarTuberosity, {0.0050f * rs, 0.0070f * rs, 0.0045f * rs},
        glm::quat(1, 0, 0, 0), bone, 0.0012f * rs,
        UpperLimbPart::UlnaTuberosity));
    const std::vector<glm::vec3> pts(s.ulnarShaft.begin(), s.ulnarShaft.end());
    out.push_back(sweptChain(
        pts,
        {0.0070f * rs, 0.0064f * rs, 0.0058f * rs, 0.0062f * rs,
         0.0075f * rs},
        {0.0068f * rs, 0.0062f * rs, 0.0055f * rs, 0.0058f * rs,
         0.0068f * rs},
        up, bone, blend, UpperLimbPart::UlnaShaft, kBone,
        AnatomicalLayer::Bone, 2.1f, 0.62f));
    out.push_back(capsule(
        s.ulnarShaft[1] + glm::vec3(sx * 0.0045f * rs, 0.0f, 0.0f),
        s.ulnarShaft[3] + glm::vec3(sx * 0.0040f * rs, 0.0f, 0.0f),
        0.0022f * rs, 0.0026f * rs, bone, 0.0010f * rs,
        UpperLimbPart::UlnaInterosseousBorder));
    out.push_back(ellipsoidAligned(
        s.ulnarDistalHead, forearmAxis, 0.0070f * rs, 0.0075f * rs,
        0.0070f * rs, up, bone, blend, UpperLimbPart::UlnaDistalHead));
    out.push_back(capsule(
        s.ulnarDistalHead + glm::vec3(-sx * 0.0030f * rs, -0.0040f * rs, 0.0f),
        s.ulnarStyloid, 0.0040f * rs, 0.0024f * rs, bone, 0.0012f * rs,
        UpperLimbPart::UlnaStyloid));
    out.push_back(roundedBox(
        s.distalRadioulnarCenter, {0.0070f * rs, 0.0025f * rs, 0.0060f * rs},
        glm::quat(1, 0, 0, 0), bone, 0.0008f * rs, 0.0016f * rs,
        UpperLimbPart::Tfcc, kCartilage, AnatomicalLayer::Bone));
}

void addElbowSoftTissue(std::vector<CharacterPrimitive>& out,
                        const CharacterUpperLimbLandmarks::Side& s,
                        float rs) {
    out.push_back(roundedBox(
        s.humeroradialCenter,
        {0.0070f * rs, 0.0018f * rs, 0.0070f * rs},
        glm::quat(1, 0, 0, 0), s.humerus, 0.0008f * rs, 0.0012f * rs,
        UpperLimbPart::ElbowJointSoft, kCartilage, AnatomicalLayer::Bone));
    out.push_back(roundedBox(
        s.humeroulnarCenter,
        {0.0080f * rs, 0.0020f * rs, 0.0080f * rs},
        glm::quat(1, 0, 0, 0), s.humerus, 0.0008f * rs, 0.0013f * rs,
        UpperLimbPart::ElbowJointSoft, kCartilage, AnatomicalLayer::Bone));
    out.push_back(roundedBox(
        s.proximalRadioulnarCenter,
        {0.0018f * rs, 0.0050f * rs, 0.0040f * rs},
        glm::quat(1, 0, 0, 0), s.radius, 0.0007f * rs, 0.0012f * rs,
        UpperLimbPart::RadioulnarJointSoft, kCartilage, AnatomicalLayer::Bone));
    out.push_back(roundedBox(
        s.distalRadioulnarCenter,
        {0.0018f * rs, 0.0045f * rs, 0.0038f * rs},
        glm::quat(1, 0, 0, 0), s.ulna, 0.0007f * rs, 0.0012f * rs,
        UpperLimbPart::RadioulnarJointSoft, kCartilage, AnatomicalLayer::Bone));
}

void addCarpals(std::vector<CharacterPrimitive>& out,
                const CharacterUpperLimbLandmarks::Side& s, float base,
                float rs) {
    const float sx = s.sx;
    const float blend = 0.0009f * rs;
    const auto& c = s.carpalCenters;
    // Scaphoid (boat-shaped lateral proximal row) and tubercle.
    out.push_back(ellipsoid(
        c[0], {0.0052f * rs, 0.0065f * rs, 0.0055f * rs},
        rotZ(sx * 0.20f), s.carpals[0], blend,
        UpperLimbPart::CarpalScaphoid));
    out.push_back(ellipsoid(
        s.scaphoidTubercle, {0.0032f * rs, 0.0030f * rs, 0.0032f * rs},
        glm::quat(1, 0, 0, 0), s.carpals[0], 0.0008f * rs,
        UpperLimbPart::CarpalTubercle));
    // Lunate and triquetrum (proximal row).
    out.push_back(ellipsoid(
        c[1], {0.0050f * rs, 0.0060f * rs, 0.0052f * rs},
        glm::quat(1, 0, 0, 0), s.carpals[1], blend,
        UpperLimbPart::CarpalLunate));
    out.push_back(ellipsoid(
        c[2], {0.0048f * rs, 0.0052f * rs, 0.0048f * rs},
        rotZ(-sx * 0.20f), s.carpals[2], blend,
        UpperLimbPart::CarpalTriquetrum));
    // Pisiform atop the triquetrum on the palmar/medial carpus.
    out.push_back(ellipsoid(
        c[3], {0.0035f * rs, 0.0038f * rs, 0.0032f * rs},
        glm::quat(1, 0, 0, 0), s.carpals[3], 0.0008f * rs,
        UpperLimbPart::CarpalPisiform));
    // Trapezium with saddle ridge for the first CMC articulation.
    out.push_back(ellipsoid(
        c[4], {0.0054f * rs, 0.0052f * rs, 0.0050f * rs},
        rotZ(-sx * 0.30f), s.carpals[4], blend,
        UpperLimbPart::CarpalTrapezium));
    out.push_back(ellipsoid(
        s.trapeziumRidge, {0.0028f * rs, 0.0025f * rs, 0.0030f * rs},
        glm::quat(1, 0, 0, 0), s.carpals[4], 0.0008f * rs,
        UpperLimbPart::CarpalTubercle));
    // Trapezoid wedge.
    out.push_back(ellipsoid(
        c[5], {0.0042f * rs, 0.0044f * rs, 0.0044f * rs},
        rotZ(sx * 0.12f), s.carpals[5], blend,
        UpperLimbPart::CarpalTrapezoid));
    // Capitate body and rounded head.
    out.push_back(ellipsoid(
        c[6], {0.0052f * rs, 0.0052f * rs, 0.0052f * rs},
        glm::quat(1, 0, 0, 0), s.carpals[6], blend,
        UpperLimbPart::CarpalCapitate));
    out.push_back(ellipsoid(
        s.capitateHead, {0.0038f * rs, 0.0045f * rs, 0.0038f * rs},
        glm::quat(1, 0, 0, 0), s.carpals[6], 0.0010f * rs,
        UpperLimbPart::CarpalCapitate));
    // Hamate body and hook (hamulus).
    out.push_back(ellipsoid(
        c[7], {0.0048f * rs, 0.0050f * rs, 0.0048f * rs},
        glm::quat(1, 0, 0, 0), s.carpals[7], blend,
        UpperLimbPart::CarpalHamate));
    out.push_back(capsule(
        s.hamateBody + glm::vec3(-sx * 0.0030f * base, 0.0010f * base,
                                 0.0030f * base),
        s.hamateHook, 0.0024f * rs, 0.0018f * rs, s.carpals[7],
        0.0008f * rs, UpperLimbPart::CarpalHook));
    // Legacy Carpal anchor soft-tissue pad preserving every stable bone ID
    // while the eight individual carpals remain distinct bones.
    out.push_back(roundedBox(
        s.radiocarpalJointCenter,
        {0.0060f * rs, 0.0022f * rs, 0.0050f * rs},
        glm::quat(1, 0, 0, 0),
        s.left ? CharacterBoneId::LeftCarpals : CharacterBoneId::RightCarpals,
        0.0008f * rs, 0.0014f * rs, UpperLimbPart::WristJointSoft,
        kCartilage, AnatomicalLayer::Bone));
    // Midcarpal cartilage pad (soft-tissue, layer Bone like other joints).
    out.push_back(roundedBox(
        s.midcarpalJointCenter,
        {0.0060f * rs, 0.0015f * rs, 0.0050f * rs},
        glm::quat(1, 0, 0, 0), s.carpals[6], 0.0008f * rs, 0.0010f * rs,
        UpperLimbPart::WristJointSoft, kCartilage, AnatomicalLayer::Bone));
}

void addMetacarpalsAndDigits(std::vector<CharacterPrimitive>& out,
                             const CharacterUpperLimbLandmarks::Side& s,
                             float base, float hs) {
    const float blend = 0.0008f * hs;
    const glm::vec3 up(0.0f, 0.0f, 1.0f);
    const float baseHalf[5] = {0.0068f, 0.0048f, 0.0048f, 0.0045f,
                               0.0042f};
    const float headHalf[5] = {0.0060f, 0.0040f, 0.0040f, 0.0038f,
                               0.0035f};
    const float phBaseHalf[5] = {0.0048f, 0.0034f, 0.0034f, 0.0032f,
                                 0.0030f};
    const float phHeadHalf[5] = {0.0042f, 0.0030f, 0.0030f, 0.0028f,
                                 0.0026f};
    const float mdBaseHalf[5] = {0.0f, 0.0032f, 0.0032f, 0.0030f,
                                 0.0028f};
    const float mdHeadHalf[5] = {0.0f, 0.0028f, 0.0028f, 0.0026f,
                                 0.0024f};
    for (size_t d = 0; d < 5; ++d) {
        const auto& dig = s.digits[d];
        const bool thumb = dig.thumb;
        const CharacterBoneId mc = dig.metacarpal;
        const glm::vec3 metaDir = glm::length(dig.metacarpalHeadCenter -
                                              dig.cmc) > 1.0e-6f
            ? glm::normalize(dig.metacarpalHeadCenter - dig.cmc)
            : dig.axis;
        const float baseW = thumb ? 0.0068f * hs : 0.0050f * hs;
        const float baseD = thumb ? 0.0062f * hs : 0.0042f * hs;
        // First CMC saddle: broader, rotated base with a cartilage pad.
        out.push_back(ellipsoidAligned(
            dig.metacarpalBaseCenter, metaDir, baseHalf[d] * hs, baseW,
            baseD, up, mc, blend, UpperLimbPart::MetacarpalBase));
        const glm::vec3 shaftStart = dig.metacarpalBaseCenter +
            metaDir * (baseHalf[d] * hs * 0.65f);
        const glm::vec3 shaftEnd = dig.metacarpalHeadCenter -
            metaDir * (headHalf[d] * hs * 0.65f);
        out.push_back(sweptChain(
            {shaftStart, dig.metacarpalShaftCenter, shaftEnd},
            {thumb ? 0.0060f * hs : 0.0040f * hs,
             thumb ? 0.0054f * hs : 0.0036f * hs,
             thumb ? 0.0052f * hs : 0.0036f * hs},
            {thumb ? 0.0052f * hs : 0.0034f * hs,
             thumb ? 0.0048f * hs : 0.0031f * hs,
             thumb ? 0.0046f * hs : 0.0030f * hs},
            up, mc, blend, UpperLimbPart::MetacarpalShaft, kBone,
            AnatomicalLayer::Bone, 2.15f, 0.60f));
        out.push_back(ellipsoidAligned(
            dig.metacarpalHeadCenter, metaDir, headHalf[d] * hs,
            thumb ? 0.0062f * hs : 0.0044f * hs,
            thumb ? 0.0058f * hs : 0.0040f * hs, up, mc, 0.0007f * hs,
            UpperLimbPart::MetacarpalHead));

        // Proximal phalanx.
        const glm::vec3 proxDir = glm::length(dig.proximalHeadCenter -
                                              dig.proximalBaseCenter) > 1.0e-6f
            ? glm::normalize(dig.proximalHeadCenter - dig.proximalBaseCenter)
            : dig.axis;
        out.push_back(ellipsoidAligned(
            dig.proximalBaseCenter, proxDir, phBaseHalf[d] * hs,
            thumb ? 0.0054f * hs : 0.0040f * hs,
            thumb ? 0.0044f * hs : 0.0032f * hs, up, dig.proximal,
            0.0007f * hs, UpperLimbPart::PhalanxBase));
        const glm::vec3 ps0 = dig.proximalBaseCenter +
            proxDir * (phBaseHalf[d] * hs * 0.55f);
        const glm::vec3 ps1 = dig.proximalHeadCenter -
            proxDir * (phHeadHalf[d] * hs * 0.55f);
        out.push_back(sweptChain(
            {ps0, glm::mix(ps0, ps1, 0.5f), ps1},
            {thumb ? 0.0049f * hs : 0.0036f * hs,
             thumb ? 0.0044f * hs : 0.0032f * hs,
             thumb ? 0.0042f * hs : 0.0030f * hs},
            {thumb ? 0.0039f * hs : 0.0028f * hs,
             thumb ? 0.0035f * hs : 0.0025f * hs,
             thumb ? 0.0034f * hs : 0.0024f * hs},
            up, dig.proximal, blend, UpperLimbPart::PhalanxShaft, kBone,
            AnatomicalLayer::Bone, 2.1f, 0.60f));
        out.push_back(ellipsoidAligned(
            dig.proximalHeadCenter, proxDir, phHeadHalf[d] * hs,
            thumb ? 0.0050f * hs : 0.0038f * hs,
            thumb ? 0.0040f * hs : 0.0031f * hs, up, dig.proximal,
            0.0007f * hs, UpperLimbPart::PhalanxHead));

        if (!thumb) {
            const glm::vec3 midDir = glm::length(dig.middleHeadCenter -
                                                 dig.middleBaseCenter) > 1.0e-6f
                ? glm::normalize(dig.middleHeadCenter - dig.middleBaseCenter)
                : proxDir;
            out.push_back(ellipsoidAligned(
                dig.middleBaseCenter, midDir, mdBaseHalf[d] * hs,
                0.0038f * hs, 0.0030f * hs, up, dig.middle,
                0.0007f * hs, UpperLimbPart::PhalanxBase));
            const glm::vec3 ms0 = dig.middleBaseCenter +
                midDir * (mdBaseHalf[d] * hs * 0.55f);
            const glm::vec3 ms1 = dig.middleHeadCenter -
                midDir * (mdHeadHalf[d] * hs * 0.55f);
            out.push_back(sweptChain(
                {ms0, glm::mix(ms0, ms1, 0.5f), ms1},
                {0.0033f * hs, 0.0030f * hs, 0.0028f * hs},
                {0.0026f * hs, 0.0024f * hs, 0.0022f * hs},
                up, dig.middle, blend, UpperLimbPart::PhalanxShaft, kBone,
                AnatomicalLayer::Bone, 2.1f, 0.60f));
            out.push_back(ellipsoidAligned(
                dig.middleHeadCenter, midDir, mdHeadHalf[d] * hs,
                0.0035f * hs, 0.0029f * hs, up, dig.middle,
                0.0007f * hs, UpperLimbPart::PhalanxHead));
        }

        // Distal phalanx: base, tapering shaft and ungual tuft.
        const glm::vec3 distDir = glm::length(dig.distalHeadCenter -
                                              dig.distalBaseCenter) > 1.0e-6f
            ? glm::normalize(dig.distalHeadCenter - dig.distalBaseCenter)
            : dig.axis;
        out.push_back(ellipsoidAligned(
            dig.distalBaseCenter, distDir, phBaseHalf[d] * hs,
            thumb ? 0.0045f * hs : 0.0034f * hs,
            thumb ? 0.0036f * hs : 0.0026f * hs, up, dig.distal,
            0.0007f * hs, UpperLimbPart::DistalPhalanx));
        const glm::vec3 ds0 = dig.distalBaseCenter +
            distDir * (phBaseHalf[d] * hs * 0.55f);
        const glm::vec3 ds1 = dig.fingertip -
            distDir * (0.0030f * base);
        out.push_back(sweptChain(
            {ds0, glm::mix(ds0, ds1, 0.55f), ds1},
            {thumb ? 0.0040f * hs : 0.0030f * hs,
             thumb ? 0.0035f * hs : 0.0025f * hs,
             thumb ? 0.0028f * hs : 0.0021f * hs},
            {thumb ? 0.0032f * hs : 0.0024f * hs,
             thumb ? 0.0028f * hs : 0.0021f * hs,
             thumb ? 0.0022f * hs : 0.0018f * hs},
            up, dig.distal, blend, UpperLimbPart::DistalPhalanx, kBone,
            AnatomicalLayer::Bone, 2.05f, 0.65f));
        out.push_back(ellipsoidAligned(
            dig.fingertip - distDir * (0.0018f * base), distDir,
            0.0032f * base, thumb ? 0.0034f * hs : 0.0027f * hs,
            thumb ? 0.0028f * hs : 0.0023f * hs, up, dig.distal,
            0.0006f * hs, UpperLimbPart::DistalPhalanx));

        // Joint cartilage pads (CMC/MCP/PIP/IP/DIP).
        out.push_back(roundedBoxAligned(
            dig.cmc, metaDir, 0.0018f * base,
            thumb ? 0.0040f * hs : 0.0032f * hs,
            thumb ? 0.0034f * hs : 0.0027f * hs, up, mc, 0.0006f * hs,
            0.0010f * hs, UpperLimbPart::HandJointSoft, kCartilage,
            AnatomicalLayer::Bone));
        out.push_back(roundedBoxAligned(
            dig.mcp, proxDir, 0.0016f * base,
            thumb ? 0.0042f * hs : 0.0034f * hs,
            thumb ? 0.0034f * hs : 0.0028f * hs, up, dig.proximal,
            0.0006f * hs, 0.0009f * hs, UpperLimbPart::HandJointSoft,
            kCartilage, AnatomicalLayer::Bone));
        const glm::vec3 pipDir = thumb ? proxDir
            : (glm::length(dig.middleHeadCenter - dig.middleBaseCenter) > 1.0e-6f
                   ? glm::normalize(dig.middleHeadCenter - dig.middleBaseCenter)
                   : proxDir);
        out.push_back(roundedBoxAligned(
            dig.pip, pipDir, 0.0013f * base,
            thumb ? 0.0036f * hs : 0.0030f * hs,
            thumb ? 0.0029f * hs : 0.0024f * hs, up,
            thumb ? dig.distal : dig.middle, 0.0005f * hs, 0.0008f * hs,
            UpperLimbPart::HandJointSoft, kCartilage, AnatomicalLayer::Bone));
        if (!thumb) {
            const glm::vec3 dipDir = glm::length(dig.fingertip - dig.dip) > 1.0e-6f
                ? glm::normalize(dig.fingertip - dig.dip) : pipDir;
            out.push_back(roundedBoxAligned(
                dig.dip, dipDir, 0.0011f * base, 0.0027f * hs,
                0.0022f * hs, up, dig.distal, 0.0005f * hs, 0.0007f * hs,
                UpperLimbPart::HandJointSoft, kCartilage,
                AnatomicalLayer::Bone));
        }
    }
}

void addUpperLimbDetail(std::vector<CharacterPrimitive>& out,
                          const CharacterUpperLimbLandmarks::Side& s,
                          float base, float rs, float detail) {
    const float sx = s.sx;
    if (detail >= 0.45f) {
        out.push_back(capsule(
            s.ulnarShaft[1] + glm::vec3(0.0f, 0.0f, -0.0050f * rs),
            s.ulnarShaft[3] + glm::vec3(0.0f, 0.0f, -0.0040f * rs),
            0.0022f * rs, 0.0020f * rs, s.ulna, 0.0010f * rs,
            UpperLimbPart::UlnaShaft));
        out.push_back(capsule(
            s.radialShaft[1] + glm::vec3(-sx * 0.0010f * rs, 0.0f, 0.0050f * rs),
            s.radialShaft[2] + glm::vec3(sx * 0.0010f * rs, 0.0f, 0.0050f * rs),
            0.0020f * rs, 0.0018f * rs, s.radius, 0.0010f * rs,
            UpperLimbPart::RadiusShaft));
    }
    if (detail >= 0.75f) {
        out.push_back(capsule(
            s.deltoidTuberosity +
                glm::vec3(sx * 0.0020f * base, -0.020f * base, 0.0020f * base),
            s.deltoidTuberosity +
                glm::vec3(sx * 0.0010f * base, 0.016f * base, 0.0010f * base),
            0.0032f * rs, 0.0026f * rs, s.humerus, 0.0012f * rs,
            UpperLimbPart::HumerusDeltoidTuberosity));
        out.push_back(roundedBox(
            s.radialDistalExpansion +
                glm::vec3(sx * 0.0010f * base, -0.0030f * base,
                          -0.0085f * rs),
            {0.0026f * rs, 0.0048f * rs, 0.0024f * rs},
            glm::quat(1, 0, 0, 0), s.radius, 0.0009f * rs, 0.0014f * rs,
            UpperLimbPart::RadiusDistalExpansion));
        out.push_back(capsule(
            s.ulnarProximalBody +
                glm::vec3(sx * 0.0040f * base, -0.0050f * base,
                          -0.0040f * base),
            s.ulnarProximalBody +
                glm::vec3(sx * 0.0040f * base, -0.0150f * base,
                          -0.0040f * base),
            0.0032f * rs, 0.0028f * rs, s.ulna, 0.0010f * rs,
            UpperLimbPart::UlnaShaft));
        out.push_back(ellipsoid(
            s.scaphoidWaist,
            {0.0028f * rs, 0.0024f * rs, 0.0026f * rs},
            glm::quat(1, 0, 0, 0), s.carpals[0], 0.0008f * rs,
            UpperLimbPart::CarpalScaphoid));
        out.push_back(ellipsoid(
            s.hamateBody + glm::vec3(0.0f, 0.0f, -0.0035f * base),
            {0.0030f * rs, 0.0030f * rs, 0.0024f * rs},
            glm::quat(1, 0, 0, 0), s.carpals[7], 0.0008f * rs,
            UpperLimbPart::CarpalHamate));
    }
}

}  // namespace

std::vector<CharacterPrimitive> CharacterUpperLimbGeometry::build(
    const CharacterSkeleton& skeleton, const CharacterAnatomyProfile& profile) {
    const auto layout = CharacterUpperLimbLandmarks::build(skeleton, profile);
    const float base = layout.base;
    const float rs = base * std::pow(layout.robust, 0.45f);
    const float hs = base * (0.90f + 0.10f * layout.robust);
    const float detail = std::clamp(profile.anatomyDetail, 0.25f, 1.0f);
    std::vector<CharacterPrimitive> out;
    out.reserve(300);
    for (const auto& side : layout.sides) {
        addHumerus(out, side, base, rs);
        addRadius(out, side, base, rs);
        addUlna(out, side, base, rs);
        addElbowSoftTissue(out, side, rs);
        addCarpals(out, side, base, rs);
        addMetacarpalsAndDigits(out, side, base, hs);
        addUpperLimbDetail(out, side, base, rs, detail);
    }
    return out;
}

bool CharacterUpperLimbGeometry::isUpperLimbPrimitive(
    const CharacterPrimitive& primitive) {
    if (primitive.layer != AnatomicalLayer::Bone) return false;
    return characterBoneIsUpperLimbBone(primitive.bone);
}

bool CharacterUpperLimbGeometry::isHumerusPrimitive(
    const CharacterPrimitive& primitive) {
    return primitive.layer == AnatomicalLayer::Bone &&
           (primitive.bone == CharacterBoneId::LeftHumerus ||
            primitive.bone == CharacterBoneId::RightHumerus);
}

bool CharacterUpperLimbGeometry::isRadiusPrimitive(
    const CharacterPrimitive& primitive) {
    return primitive.layer == AnatomicalLayer::Bone &&
           (primitive.bone == CharacterBoneId::LeftRadius ||
            primitive.bone == CharacterBoneId::RightRadius);
}

bool CharacterUpperLimbGeometry::isUlnaPrimitive(
    const CharacterPrimitive& primitive) {
    return primitive.layer == AnatomicalLayer::Bone &&
           (primitive.bone == CharacterBoneId::LeftUlna ||
            primitive.bone == CharacterBoneId::RightUlna);
}

bool CharacterUpperLimbGeometry::isCarpalPrimitive(
    const CharacterPrimitive& primitive) {
    return primitive.layer == AnatomicalLayer::Bone &&
           characterBoneIsCarpal(primitive.bone);
}

bool CharacterUpperLimbGeometry::isMetacarpalPrimitive(
    const CharacterPrimitive& primitive) {
    return primitive.layer == AnatomicalLayer::Bone &&
           characterBoneIsMetacarpal(primitive.bone);
}

bool CharacterUpperLimbGeometry::isPhalanxPrimitive(
    const CharacterPrimitive& primitive) {
    return primitive.layer == AnatomicalLayer::Bone &&
           characterBoneIsPhalanx(primitive.bone);
}

bool CharacterUpperLimbGeometry::isThumbPrimitive(
    const CharacterPrimitive& primitive) {
    return primitive.layer == AnatomicalLayer::Bone &&
           (primitive.bone == CharacterBoneId::LeftThumbProximal ||
            primitive.bone == CharacterBoneId::LeftThumbDistal ||
            primitive.bone == CharacterBoneId::LeftMetacarpal1 ||
            primitive.bone == CharacterBoneId::RightThumbProximal ||
            primitive.bone == CharacterBoneId::RightThumbDistal ||
            primitive.bone == CharacterBoneId::RightMetacarpal1);
}

bool CharacterUpperLimbGeometry::isElbowJointPart(
    const CharacterPrimitive& primitive) {
    if (primitive.layer != AnatomicalLayer::Bone) return false;
    const auto part = static_cast<UpperLimbPart>(primitive.surfaceSubId);
    return part == UpperLimbPart::ElbowJointSoft ||
           part == UpperLimbPart::HumerusCapitulum ||
           part == UpperLimbPart::HumerusTrochlea ||
           part == UpperLimbPart::RadiusHead ||
           part == UpperLimbPart::UlnaTrochlearNotch ||
           part == UpperLimbPart::UlnaOlecranon ||
           part == UpperLimbPart::UlnaCoronoid;
}

bool CharacterUpperLimbGeometry::isWristJointPart(
    const CharacterPrimitive& primitive) {
    if (primitive.layer != AnatomicalLayer::Bone) return false;
    const auto part = static_cast<UpperLimbPart>(primitive.surfaceSubId);
    return part == UpperLimbPart::WristJointSoft ||
           part == UpperLimbPart::Tfcc ||
           part == UpperLimbPart::RadiusRadiocarpalSurface ||
           part == UpperLimbPart::RadiusUlnarNotch ||
           part == UpperLimbPart::UlnaDistalHead ||
           part == UpperLimbPart::UlnaStyloid ||
           part == UpperLimbPart::CarpalScaphoid ||
           part == UpperLimbPart::CarpalLunate ||
           part == UpperLimbPart::CarpalTriquetrum ||
           part == UpperLimbPart::CarpalPisiform;
}

bool CharacterUpperLimbGeometry::isHandJointSoftTissuePart(
    const CharacterPrimitive& primitive) {
    if (primitive.layer != AnatomicalLayer::Bone) return false;
    return primitive.surfaceSubId ==
           static_cast<uint32_t>(UpperLimbPart::HandJointSoft);
}

bool CharacterUpperLimbGeometry::isUpperLimbJointSoftTissuePart(
    const CharacterPrimitive& primitive) {
    if (primitive.layer != AnatomicalLayer::Bone) return false;
    const auto part = static_cast<UpperLimbPart>(primitive.surfaceSubId);
    return part == UpperLimbPart::ElbowJointSoft ||
           part == UpperLimbPart::RadioulnarJointSoft ||
           part == UpperLimbPart::WristJointSoft ||
           part == UpperLimbPart::Tfcc ||
           part == UpperLimbPart::HandJointSoft;
}
