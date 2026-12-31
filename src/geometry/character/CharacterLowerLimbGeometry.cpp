#include "src/geometry/character/CharacterLowerLimbGeometry.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

#include <glm/gtc/constants.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtx/quaternion.hpp>

#include "src/core/character/CharacterBoneId.hpp"
#include "src/core/character/CharacterLowerLimbLandmarks.hpp"
#include "src/core/character/CharacterRegion.hpp"
#include "src/geometry/character/CharacterMaterialStyle.hpp"
#include "src/geometry/character/CharacterSurfaceGroup.hpp"

namespace {

CharacterPrimitive basePrimitive(CharacterPrimitiveKind kind,
                                 const glm::vec3& center,
                                 const glm::vec3& radii,
                                 const glm::quat& rotation,
                                 CharacterBoneId bone,
                                 CharacterMaterialStyle style,
                                 AnatomicalLayer layer, float blend,
                                 LowerLimbPart part) {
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
                             float blend, LowerLimbPart part,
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
                           LowerLimbPart part,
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
    if (glm::length(z) < 1.0e-6f ||
        std::abs(glm::dot(glm::normalize(z), y)) > 0.98f)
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
    float blend, LowerLimbPart part,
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
    float bevel, LowerLimbPart part,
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
    CharacterBoneId bone, float blend, float bevel, LowerLimbPart part,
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
    LowerLimbPart part,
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
        CharacterSweepSample sample;
        sample.position = points[i] - center;
        sample.radii = glm::vec2(std::max(widths[i], 0.00045f),
                                 std::max(thicknesses[i], 0.00045f));
        sample.normal = nrm;
        p.sweep.push_back(sample);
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

const CharacterMaterialStyle kBone = CharacterMaterialStyle::Bone;
const CharacterMaterialStyle kCartilage = CharacterMaterialStyle::Cartilage;

void addFemur(std::vector<CharacterPrimitive>& out,
              const CharacterLowerLimbLandmarks::Side& s, float base) {
    const CharacterBoneId bone = s.femur;
    const float b = base;
    const glm::vec3 femurAxis = glm::length(s.distalMetaphysis - s.femoralHeadCenter) > 1e-6f
        ? glm::normalize(s.distalMetaphysis - s.femoralHeadCenter)
        : glm::vec3(0.0f, -1.0f, 0.0f);
    const glm::vec3 up(0.0f, 0.0f, 1.0f);
    // One Task-07-authoritative humeral/femoral head sphere; no duplicate head.
    out.push_back(ellipsoid(s.femoralHeadCenter, glm::vec3(s.femoralHeadRadius),
                            glm::quat(1, 0, 0, 0), bone, 0.0018f * b,
                            LowerLimbPart::FemurHead));
    out.push_back(ellipsoidAligned(s.femoralHeadFovea, s.femoralNeckAxis,
                                   0.0024f * b, 0.0028f * b, 0.0028f * b,
                                   up, bone, 0.0006f * b, LowerLimbPart::FemurFovea,
                                   kBone, AnatomicalLayer::Bone, true));
    out.push_back(capsule(glm::mix(s.femoralHeadCenter, s.greaterTrochanter, 0.42f),
                          s.femoralNeckMid, 0.0105f * b, 0.0120f * b, bone,
                          0.0016f * b, LowerLimbPart::FemurNeck));
    out.push_back(ellipsoid(s.greaterTrochanter,
                            {0.0145f * b, 0.0190f * b, 0.0150f * b},
                            axisAlignedFrame(glm::vec3(0.0f, 1.0f, -0.15f), up),
                            bone, 0.0015f * b, LowerLimbPart::FemurGreaterTrochanter));
    out.push_back(ellipsoid(s.greaterTrochanterTip,
                            {0.0110f * b, 0.0125f * b, 0.0110f * b},
                            glm::quat(1, 0, 0, 0), bone, 0.0012f * b,
                            LowerLimbPart::FemurGreaterTrochanter));
    out.push_back(ellipsoid(s.lesserTrochanter,
                            {0.0075f * b, 0.0105f * b, 0.0075f * b},
                            glm::quat(1, 0, 0, 0), bone, 0.0012f * b,
                            LowerLimbPart::FemurLesserTrochanter));
    out.push_back(capsule(s.intertrochantericLineStart,
                          s.intertrochantericLineEnd, 0.0035f * b,
                          0.0030f * b, bone, 0.0008f * b,
                          LowerLimbPart::FemurIntertrochantericLine));
    out.push_back(capsule(s.intertrochantericCrestStart,
                          s.intertrochantericCrestEnd, 0.0045f * b,
                          0.0038f * b, bone, 0.0008f * b,
                          LowerLimbPart::FemurIntertrochantericCrest));
    out.push_back(roundedBox(s.trochantericFossa,
                             {0.0045f * b, 0.0050f * b, 0.0075f * b},
                             glm::quat(1, 0, 0, 0), bone, 0.0008f * b,
                             0.0014f * b, LowerLimbPart::FemurTrochantericFossa,
                             kBone, AnatomicalLayer::Bone, true));
    out.push_back(capsule(s.lesserTrochanter,
                          s.pectinealLineMid, 0.0038f * b, 0.0034f * b,
                          bone, 0.0008f * b, LowerLimbPart::FemurPectinealLine));
    out.push_back(capsule(s.greaterTrochanterTip, s.glutealTuberosity,
                          0.0042f * b, 0.0036f * b, bone, 0.0008f * b,
                          LowerLimbPart::FemurGlutealTuberosity));
    const std::vector<glm::vec3> shaftPts(s.femoralShaft.begin(),
                                          s.femoralShaft.end());
    out.push_back(sweptChain(shaftPts,
                             {0.0135f * b, 0.0135f * b, 0.0140f * b,
                              0.0145f * b, 0.0155f * b},
                             {0.0130f * b, 0.0130f * b, 0.0135f * b,
                              0.0140f * b, 0.0150f * b},
                             up, bone, 0.0015f * b, LowerLimbPart::FemurShaft,
                             kBone, AnatomicalLayer::Bone, 2.05f, 0.62f));
    out.push_back(capsule(s.lineaAsperaTop, s.lineaAsperaBottom,
                          0.0045f * b, 0.0040f * b, bone, 0.0009f * b,
                          LowerLimbPart::FemurLineaAspera));
    out.push_back(capsule(s.lineaAsperaMid,
                          s.lineaAsperaMid - glm::vec3(0.0f, 0.050f * b, 0.0f),
                          0.0036f * b, 0.0032f * b, bone, 0.0008f * b,
                          LowerLimbPart::FemurLineaAspera));
    out.push_back(roundedBoxAligned(s.anteriorShaftMid, femurAxis,
                                    0.034f * b, 0.0060f * b, 0.0035f * b,
                                    up, bone, 0.0008f * b, 0.0020f * b,
                                    LowerLimbPart::FemurShaftSurface));
    out.push_back(ellipsoid(s.distalMetaphysis,
                            {0.0170f * b, 0.0240f * b, 0.0200f * b},
                            glm::quat(1, 0, 0, 0), bone, 0.0014f * b,
                            LowerLimbPart::FemurDistalMetaphysis));
    out.push_back(ellipsoid(s.medialCondyle,
                            {0.0160f * b, 0.0160f * b, 0.0195f * b},
                            glm::quat(1, 0, 0, 0), bone, 0.0014f * b,
                            LowerLimbPart::FemurMedialCondyle));
    out.push_back(ellipsoid(s.lateralCondyle,
                            {0.0155f * b, 0.0155f * b, 0.0185f * b},
                            glm::quat(1, 0, 0, 0), bone, 0.0014f * b,
                            LowerLimbPart::FemurLateralCondyle));
    out.push_back(ellipsoid(s.medialEpicondyle,
                            {0.0080f * b, 0.0100f * b, 0.0090f * b},
                            glm::quat(1, 0, 0, 0), bone, 0.0010f * b,
                            LowerLimbPart::FemurEpicondyle));
    out.push_back(ellipsoid(s.lateralEpicondyle,
                            {0.0075f * b, 0.0095f * b, 0.0085f * b},
                            glm::quat(1, 0, 0, 0), bone, 0.0010f * b,
                            LowerLimbPart::FemurEpicondyle));
    out.push_back(roundedBoxAligned(s.patellarSurface, femurAxis,
                                    0.0120f * b, 0.0150f * b, 0.0055f * b,
                                    up, bone, 0.0010f * b, 0.0024f * b,
                                    LowerLimbPart::FemurPatellarSurface));
    out.push_back(roundedBox(s.trochlearGroove,
                             {0.0035f * b, 0.0120f * b, 0.0035f * b},
                             glm::quat(1, 0, 0, 0), bone, 0.0008f * b,
                             0.0014f * b, LowerLimbPart::FemurPatellarSurface,
                             kBone, AnatomicalLayer::Bone, true));
    out.push_back(roundedBox(s.intercondylarFossa,
                             {0.0060f * b, 0.0100f * b, 0.0070f * b},
                             glm::quat(1, 0, 0, 0), bone, 0.0008f * b,
                             0.0014f * b, LowerLimbPart::FemurIntercondylarFossa,
                             kBone, AnatomicalLayer::Bone, true));
    out.push_back(ellipsoid(s.adductorTubercle,
                            {0.0040f * b, 0.0050f * b, 0.0035f * b},
                            glm::quat(1, 0, 0, 0), bone, 0.0008f * b,
                            LowerLimbPart::FemurEpicondyle));
}

void addPatella(std::vector<CharacterPrimitive>& out,
                const CharacterLowerLimbLandmarks::Side& s, float base) {
    const CharacterBoneId bone = s.patella;
    const float b = base;
    const glm::vec3 axis = glm::normalize(s.patellaBase - s.patellaApex);
    out.push_back(roundedBoxAligned(s.patellaCenter, axis, 0.0210f * b,
                                    0.0170f * b, 0.0080f * b,
                                    glm::vec3(0.0f, 0.0f, 1.0f), bone,
                                    0.0012f * b, 0.0016f * b,
                                    LowerLimbPart::PatellaBody));
    out.push_back(roundedBoxAligned(s.patellaBase, axis,
                                    0.0045f * b, 0.0140f * b, 0.0055f * b,
                                    glm::vec3(0.0f, 0.0f, 1.0f), bone,
                                    0.0010f * b, 0.0012f * b,
                                    LowerLimbPart::PatellaBase));
    out.push_back(capsule(s.patellaApex, s.patellaCenter -
                          glm::vec3(0.0f, 0.010f * b, 0.0f),
                          0.0055f * b, 0.0080f * b, bone, 0.0010f * b,
                          LowerLimbPart::PatellaApex));
    out.push_back(roundedBoxAligned(s.patellaAnterior, axis,
                                    0.0160f * b, 0.0130f * b, 0.0045f * b,
                                    glm::vec3(0.0f, 0.0f, 1.0f), bone,
                                    0.0009f * b, 0.0012f * b,
                                    LowerLimbPart::PatellaAnterior));
    out.push_back(roundedBoxAligned(s.patellaMedialFacet, axis,
                                    0.0120f * b, 0.0070f * b, 0.0045f * b,
                                    glm::vec3(0.0f, 0.0f, 1.0f), bone,
                                    0.0008f * b, 0.0010f * b,
                                    LowerLimbPart::PatellaFacet, kCartilage,
                                    AnatomicalLayer::Bone));
    out.push_back(roundedBoxAligned(s.patellaLateralFacet, axis,
                                    0.0130f * b, 0.0075f * b, 0.0045f * b,
                                    glm::vec3(0.0f, 0.0f, 1.0f), bone,
                                    0.0008f * b, 0.0010f * b,
                                    LowerLimbPart::PatellaFacet, kCartilage,
                                    AnatomicalLayer::Bone));
    out.push_back(roundedBox(s.patellaCartilage,
                             {0.0105f * b, 0.0150f * b, 0.0030f * b},
                             glm::quat(1, 0, 0, 0), bone, 0.0008f * b,
                             0.0009f * b, LowerLimbPart::PatellaCartilage,
                             kCartilage, AnatomicalLayer::Bone));
}

void addKneeSoft(std::vector<CharacterPrimitive>& out,
                 const CharacterLowerLimbLandmarks::Side& s, float base) {
    const float b = base;
    const glm::vec3 up(0.0f, 0.0f, 1.0f);
    out.push_back(roundedBox(s.medialMeniscusCenter,
                             {0.0100f * b, 0.0028f * b, 0.0130f * b},
                             glm::quat(1, 0, 0, 0), s.femur, 0.0008f * b,
                             0.0014f * b, LowerLimbPart::MeniscusMedial,
                             kCartilage, AnatomicalLayer::Bone));
    out.push_back(roundedBox(s.lateralMeniscusCenter,
                             {0.0095f * b, 0.0028f * b, 0.0125f * b},
                             glm::quat(1, 0, 0, 0), s.tibia, 0.0008f * b,
                             0.0014f * b, LowerLimbPart::MeniscusLateral,
                             kCartilage, AnatomicalLayer::Bone));
    out.push_back(roundedBox(s.tibiofemoralCenter,
                             {0.0230f * b, 0.0018f * b, 0.0180f * b},
                             glm::quat(1, 0, 0, 0), s.tibia, 0.0008f * b,
                             0.0012f * b, LowerLimbPart::KneeJointSoft,
                             kCartilage, AnatomicalLayer::Bone));
    out.push_back(roundedBox(s.patellofemoralCenter,
                             {0.0090f * b, 0.0120f * b, 0.0018f * b},
                             glm::quat(1, 0, 0, 0), s.femur, 0.0008f * b,
                             0.0012f * b, LowerLimbPart::KneeJointSoft,
                             kCartilage, AnatomicalLayer::Bone));
    out.push_back(roundedBoxAligned(s.medialCompartmentCenter, up,
                                    0.0140f * b, 0.0095f * b, 0.0020f * b,
                                    glm::vec3(0.0f, 1.0f, 0.0f), s.tibia,
                                    0.0007f * b, 0.0013f * b,
                                    LowerLimbPart::KneeJointSoft, kCartilage,
                                    AnatomicalLayer::Bone));
    out.push_back(roundedBoxAligned(s.lateralCompartmentCenter, up,
                                    0.0135f * b, 0.0090f * b, 0.0020f * b,
                                    glm::vec3(0.0f, 1.0f, 0.0f), s.femur,
                                    0.0007f * b, 0.0013f * b,
                                    LowerLimbPart::KneeJointSoft, kCartilage,
                                    AnatomicalLayer::Bone));
}

void addTibia(std::vector<CharacterPrimitive>& out,
              const CharacterLowerLimbLandmarks::Side& s, float base) {
    const CharacterBoneId bone = s.tibia;
    const float b = base;
    const glm::vec3 up(0.0f, 0.0f, 1.0f);
    const glm::vec3 axis = glm::length(s.tibialShaft[4] - s.tibialShaft[0]) > 1e-6f
        ? glm::normalize(s.tibialShaft[4] - s.tibialShaft[0])
        : glm::vec3(0.0f, -1.0f, 0.0f);
    out.push_back(ellipsoid(s.medialTibialCondyle,
                            {0.0190f * b, 0.0105f * b, 0.0195f * b},
                            glm::quat(1, 0, 0, 0), bone, 0.0013f * b,
                            LowerLimbPart::TibiaCondyle));
    out.push_back(ellipsoid(s.lateralTibialCondyle,
                            {0.0080f * b, 0.0080f * b, 0.0180f * b},
                            glm::quat(1, 0, 0, 0), bone, 0.0013f * b,
                            LowerLimbPart::TibiaCondyle));
    out.push_back(roundedBoxAligned(s.tibialPlateauCenter, axis,
                                    0.0065f * b, 0.0300f * b, 0.0220f * b,
                                    up, bone, 0.0012f * b, 0.0028f * b,
                                    LowerLimbPart::TibiaPlateau));
    out.push_back(ellipsoid(s.medialIntercondylarTubercle,
                            {0.0040f * b, 0.0055f * b, 0.0050f * b},
                            glm::quat(1, 0, 0, 0), bone, 0.0008f * b,
                            LowerLimbPart::TibiaEminence));
    out.push_back(ellipsoid(s.lateralIntercondylarTubercle,
                            {0.0038f * b, 0.0050f * b, 0.0048f * b},
                            glm::quat(1, 0, 0, 0), bone, 0.0008f * b,
                            LowerLimbPart::TibiaEminence));
    out.push_back(roundedBox(s.intercondylarEminence,
                             {0.0030f * b, 0.0045f * b, 0.0080f * b},
                             glm::quat(1, 0, 0, 0), bone, 0.0006f * b,
                             0.0012f * b, LowerLimbPart::TibiaEminence,
                             kBone, AnatomicalLayer::Bone, true));
    out.push_back(ellipsoidAligned(s.tibialTuberosity,
                                   glm::vec3(0.0f, 1.0f, 0.0f), 0.0100f * b,
                                   0.0080f * b, 0.0065f * b, up, bone,
                                   0.0010f * b, LowerLimbPart::TibiaTuberosity));
    out.push_back(capsule(s.anteriorCrestTop, s.anteriorCrestBottom,
                          0.0055f * b, 0.0042f * b, bone, 0.0010f * b,
                          LowerLimbPart::TibiaAnteriorCrest));
    out.push_back(roundedBoxAligned(s.medialTibialSurface, axis,
                                    0.0600f * b, 0.0060f * b, 0.0030f * b,
                                    up, bone, 0.0008f * b, 0.0020f * b,
                                    LowerLimbPart::TibiaShaft));
    out.push_back(capsule(s.solealLineStart, s.solealLineEnd,
                          0.0048f * b, 0.0038f * b, bone, 0.0008f * b,
                          LowerLimbPart::TibiaSolealLine));
    const std::vector<glm::vec3> pts(s.tibialShaft.begin(),
                                     s.tibialShaft.end());
    out.push_back(sweptChain(pts,
                             {0.0138f * b, 0.0128f * b, 0.0120f * b,
                              0.0120f * b, 0.0130f * b},
                             {0.0133f * b, 0.0123f * b, 0.0116f * b,
                              0.0116f * b, 0.0126f * b},
                             up, bone, 0.0014f * b, LowerLimbPart::TibiaShaft,
                             kBone, AnatomicalLayer::Bone, 2.05f, 0.62f));
    out.push_back(ellipsoid(s.distalTibialMetaphysis,
                            {0.0160f * b, 0.0210f * b, 0.0170f * b},
                            glm::quat(1, 0, 0, 0), bone, 0.0013f * b,
                            LowerLimbPart::TibiaDistalMetaphysis));
    out.push_back(ellipsoid(s.medialMalleolus,
                            {0.0095f * b, 0.0150f * b, 0.0110f * b},
                            glm::quat(1, 0, 0, 0), bone, 0.0012f * b,
                            LowerLimbPart::TibiaMedialMalleolus));
    out.push_back(capsule(s.medialMalleolus, s.medialMalleolusTip,
                          0.0075f * b, 0.0055f * b, bone, 0.0010f * b,
                          LowerLimbPart::TibiaMedialMalleolus));
    out.push_back(roundedBox(s.tibialPlafond,
                             {0.0180f * b, 0.0035f * b, 0.0150f * b},
                             glm::quat(1, 0, 0, 0), bone, 0.0010f * b,
                             0.0024f * b, LowerLimbPart::TibiaPlafond));
    out.push_back(roundedBox(s.tibialDistalArticular,
                             {0.0165f * b, 0.0014f * b, 0.0135f * b},
                             glm::quat(1, 0, 0, 0), bone, 0.0008f * b,
                             0.0014f * b, LowerLimbPart::TibiaPlafond,
                             kCartilage, AnatomicalLayer::Bone));
}

void addFibula(std::vector<CharacterPrimitive>& out,
               const CharacterLowerLimbLandmarks::Side& s, float base) {
    const CharacterBoneId bone = s.fibula;
    const float b = base;
    const glm::vec3 up(0.0f, 0.0f, 1.0f);
    out.push_back(ellipsoid(s.fibularHead,
                            {0.0055f * b, 0.0065f * b, 0.0065f * b},
                            glm::quat(1, 0, 0, 0), bone, 0.0011f * b,
                            LowerLimbPart::FibulaHead));
    out.push_back(capsule(s.fibularHead, s.fibularApex,
                          0.0050f * b, 0.0035f * b, bone, 0.0010f * b,
                          LowerLimbPart::FibulaApex));
    out.push_back(capsule(s.fibularHead, s.fibularNeck,
                          0.0055f * b, 0.0055f * b, bone, 0.0010f * b,
                          LowerLimbPart::FibulaHead));
    out.push_back(roundedBox(s.proximalTibiofibularJoint,
                             {0.0040f * b, 0.0065f * b, 0.0050f * b},
                             glm::quat(1, 0, 0, 0), bone, 0.0008f * b,
                             0.0014f * b, LowerLimbPart::FibulaHead,
                             kCartilage, AnatomicalLayer::Bone));
    const std::vector<glm::vec3> pts(s.fibularShaft.begin(),
                                     s.fibularShaft.end());
    out.push_back(sweptChain(pts,
                             {0.0085f * b, 0.0082f * b, 0.0080f * b,
                              0.0082f * b, 0.0090f * b},
                             {0.0082f * b, 0.0080f * b, 0.0078f * b,
                              0.0080f * b, 0.0086f * b},
                             up, bone, 0.0011f * b, LowerLimbPart::FibulaShaft,
                             kBone, AnatomicalLayer::Bone, 2.05f, 0.62f));
    out.push_back(capsule(s.fibularShaft[1], s.fibularShaft[3],
                          0.0030f * b, 0.0030f * b, bone, 0.0007f * b,
                          LowerLimbPart::FibulaInterosseousBorder));
    out.push_back(ellipsoid(s.distalFibula,
                            {0.0090f * b, 0.0140f * b, 0.0100f * b},
                            glm::quat(1, 0, 0, 0), bone, 0.0011f * b,
                            LowerLimbPart::FibulaLateralMalleolus));
    out.push_back(ellipsoid(s.lateralMalleolus,
                            {0.0085f * b, 0.0160f * b, 0.0095f * b},
                            glm::quat(1, 0, 0, 0), bone, 0.0011f * b,
                            LowerLimbPart::FibulaLateralMalleolus));
    out.push_back(capsule(s.lateralMalleolus, s.lateralMalleolusTip,
                          0.0068f * b, 0.0052f * b, bone, 0.0010f * b,
                          LowerLimbPart::FibulaLateralMalleolus));
    out.push_back(roundedBox(s.distalTibiofibularSyndesmosis,
                             {0.0045f * b, 0.0045f * b, 0.0030f * b},
                             glm::quat(1, 0, 0, 0), bone, 0.0008f * b,
                             0.0013f * b, LowerLimbPart::AnkleJointSoft,
                             kCartilage, AnatomicalLayer::Bone));
}

void addAnkleSoft(std::vector<CharacterPrimitive>& out,
                  const CharacterLowerLimbLandmarks::Side& s, float base) {
    const float b = base;
    out.push_back(roundedBox(
        s.talocruralCenter,
        {0.0170f * b, 0.0018f * b, 0.0140f * b},
        glm::quat(1, 0, 0, 0),
        s.left ? CharacterBoneId::LeftTarsals : CharacterBoneId::RightTarsals,
        0.0008f * b, 0.0012f * b, LowerLimbPart::AnkleJointSoft,
        kCartilage, AnatomicalLayer::Bone));
    out.push_back(roundedBox(s.talocruralCenter,
                             {0.0160f * b, 0.0020f * b, 0.0130f * b},
                             glm::quat(1, 0, 0, 0), s.tibia, 0.0008f * b,
                             0.0012f * b, LowerLimbPart::AnkleJointSoft,
                             kCartilage, AnatomicalLayer::Bone));
    out.push_back(roundedBox(s.subtalarCenter,
                             {0.0140f * b, 0.0022f * b, 0.0120f * b},
                             glm::quat(1, 0, 0, 0), s.tarsals[0], 0.0008f * b,
                             0.0012f * b, LowerLimbPart::TarsalJointSoft,
                             kCartilage, AnatomicalLayer::Bone));
    out.push_back(roundedBox(s.talonavicularCenter,
                             {0.0105f * b, 0.0018f * b, 0.0030f * b},
                             glm::quat(1, 0, 0, 0), s.tarsals[0], 0.0007f * b,
                             0.0010f * b, LowerLimbPart::TarsalJointSoft,
                             kCartilage, AnatomicalLayer::Bone));
    out.push_back(roundedBox(s.calcaneocuboidCenter,
                             {0.0115f * b, 0.0018f * b, 0.0030f * b},
                             glm::quat(1, 0, 0, 0), s.tarsals[1], 0.0007f * b,
                             0.0010f * b, LowerLimbPart::TarsalJointSoft,
                             kCartilage, AnatomicalLayer::Bone));
    out.push_back(roundedBox(s.lisfrancJointCenter,
                             {0.0200f * b, 0.0018f * b, 0.0035f * b},
                             glm::quat(1, 0, 0, 0), s.tarsals[3], 0.0007f * b,
                             0.0010f * b, LowerLimbPart::TarsalJointSoft,
                             kCartilage, AnatomicalLayer::Bone));
}

void addTarsals(std::vector<CharacterPrimitive>& out,
                const CharacterLowerLimbLandmarks::Side& s, float base) {
    const float b = base;
    const float sx = s.sx;
    // Talus.
    const CharacterBoneId talus = s.tarsals[0];
    out.push_back(roundedBoxAligned(s.talusBody,
                                    glm::vec3(0.0f, 0.0f, 1.0f),
                                    0.0060f * b, 0.0135f * b, 0.0100f * b,
                                    glm::vec3(0.0f, 1.0f, 0.0f), talus,
                                    0.0010f * b, 0.0030f * b,
                                    LowerLimbPart::TalusBody));
    out.push_back(ellipsoid(s.talusHead,
                            {0.0090f * b, 0.0090f * b, 0.0050f * b},
                            glm::quat(1, 0, 0, 0), talus, 0.0010f * b,
                            LowerLimbPart::TalusHead));
    out.push_back(capsule(s.talusNeck, s.talusHead,
                          0.0060f * b, 0.0060f * b, talus, 0.0010f * b,
                          LowerLimbPart::TalusNeck));
    out.push_back(roundedBox(s.talusTrochlea,
                             {0.0115f * b, 0.0035f * b, 0.0155f * b},
                             glm::quat(1, 0, 0, 0), talus, 0.0009f * b,
                             0.0022f * b, LowerLimbPart::TalusTrochlea,
                             kCartilage, AnatomicalLayer::Bone));
    out.push_back(roundedBox(s.talusCalcanealFacet,
                             {0.0110f * b, 0.0025f * b, 0.0125f * b},
                             glm::quat(1, 0, 0, 0), talus, 0.0008f * b,
                             0.0018f * b, LowerLimbPart::TalusFacet,
                             kCartilage, AnatomicalLayer::Bone));
    // Calcaneus.
    const CharacterBoneId calc = s.tarsals[1];
    out.push_back(roundedBoxAligned(s.calcaneusBody,
                                    glm::vec3(0.0f, 0.0f, 1.0f),
                                    0.0260f * b, 0.0145f * b, 0.0150f * b,
                                    glm::vec3(0.0f, 1.0f, 0.0f), calc,
                                    0.0010f * b, 0.0030f * b,
                                    LowerLimbPart::CalcaneusBody));
    out.push_back(ellipsoid(s.calcanealTuberosity,
                            {0.0135f * b, 0.0145f * b, 0.0170f * b},
                            glm::quat(1, 0, 0, 0), calc, 0.0010f * b,
                            LowerLimbPart::CalcaneusTuberosity));
    out.push_back(capsule(s.calcanealTuberosityMedial,
                          s.calcanealTuberosityLateral, 0.0055f * b,
                          0.0055f * b, calc, 0.0009f * b,
                          LowerLimbPart::CalcaneusTuberosity));
    out.push_back(roundedBoxAligned(s.sustentaculumTali,
                                    glm::vec3(sx, 0.0f, 0.0f), 0.0095f * b,
                                    0.0060f * b, 0.0070f * b,
                                    glm::vec3(0.0f, 0.0f, 1.0f), calc,
                                    0.0009f * b, 0.0020f * b,
                                    LowerLimbPart::SustentaculumTali));
    out.push_back(roundedBox(s.calcanealPosteriorFacet,
                             {0.0105f * b, 0.0022f * b, 0.0095f * b},
                             glm::quat(1, 0, 0, 0), calc, 0.0008f * b,
                             0.0015f * b, LowerLimbPart::CalcaneusFacet,
                             kCartilage, AnatomicalLayer::Bone));
    out.push_back(roundedBox(s.calcanealMiddleFacet,
                             {0.0070f * b, 0.0020f * b, 0.0065f * b},
                             glm::quat(1, 0, 0, 0), calc, 0.0007f * b,
                             0.0013f * b, LowerLimbPart::CalcaneusFacet,
                             kCartilage, AnatomicalLayer::Bone));
    out.push_back(roundedBox(s.calcanealCuboidFacet,
                             {0.0100f * b, 0.0060f * b, 0.0030f * b},
                             glm::quat(1, 0, 0, 0), calc, 0.0007f * b,
                             0.0013f * b, LowerLimbPart::CalcaneusFacet,
                             kCartilage, AnatomicalLayer::Bone));
    out.push_back(roundedBox(s.calcanealTuberosity,
                             {0.0070f * b, 0.0040f * b, 0.0080f * b},
                             glm::quat(1, 0, 0, 0), calc, 0.0007f * b,
                             0.0012f * b, LowerLimbPart::CalcaneusTuberosity,
                             kBone, AnatomicalLayer::Bone, true));
    // Navicular.
    const CharacterBoneId nav = s.tarsals[2];
    out.push_back(ellipsoid(s.navicularBody,
                            {0.0105f * b, 0.0080f * b, 0.0050f * b},
                            glm::quat(1, 0, 0, 0), nav, 0.0010f * b,
                            LowerLimbPart::NavicularBody));
    out.push_back(ellipsoid(s.navicularTuberosity,
                            {0.0060f * b, 0.0065f * b, 0.0065f * b},
                            glm::quat(1, 0, 0, 0), nav, 0.0009f * b,
                            LowerLimbPart::NavicularTuberosity));
    out.push_back(roundedBox(s.navicularDistalFacet,
                             {0.0105f * b, 0.0070f * b, 0.0020f * b},
                             glm::quat(1, 0, 0, 0), nav, 0.0007f * b,
                             0.0012f * b, LowerLimbPart::TarsalJointSoft,
                             kCartilage, AnatomicalLayer::Bone));
    // Cuboid.
    const CharacterBoneId cub = s.tarsals[3];
    out.push_back(roundedBoxAligned(s.cuboidBody,
                                    glm::vec3(0.0f, 0.0f, 1.0f),
                                    0.0045f * b, 0.0120f * b, 0.0125f * b,
                                    glm::vec3(0.0f, 1.0f, 0.0f), cub,
                                    0.0010f * b, 0.0028f * b,
                                    LowerLimbPart::CuboidBody));
    out.push_back(ellipsoid(s.cuboidTuberosity,
                            {0.0060f * b, 0.0060f * b, 0.0065f * b},
                            glm::quat(1, 0, 0, 0), cub, 0.0009f * b,
                            LowerLimbPart::CuboidTuberosity));
    out.push_back(capsule(s.cuboidPlantarRidge,
                          s.cuboidTuberosity, 0.0050f * b, 0.0040f * b,
                          cub, 0.0008f * b, LowerLimbPart::CuboidBody));
    out.push_back(roundedBox(s.cuboidMetatarsalFacet,
                             {0.0110f * b, 0.0070f * b, 0.0020f * b},
                             glm::quat(1, 0, 0, 0), cub, 0.0007f * b,
                             0.0012f * b, LowerLimbPart::TarsalJointSoft,
                             kCartilage, AnatomicalLayer::Bone));
    // Cuneiforms.
    const CharacterBoneId cunes[3] = {s.tarsals[4], s.tarsals[5], s.tarsals[6]};
    const glm::vec3 bodies[3] = {s.medialCuneiformBody,
                                 s.intermediateCuneiformBody,
                                 s.lateralCuneiformBody};
    const glm::vec3 facets[3] = {s.medialCuneiformDistalFacet,
                                 s.intermediateCuneiformDistalFacet,
                                 s.lateralCuneiformDistalFacet};
    for (int i = 0; i < 3; ++i) {
        out.push_back(roundedBoxAligned(bodies[i], glm::vec3(0.0f, 0.0f, 1.0f),
                                        0.0040f * b, 0.0070f * b,
                                        0.0075f * b, glm::vec3(0.0f, 1.0f, 0.0f),
                                        cunes[i], 0.0010f * b, 0.0024f * b,
                                        LowerLimbPart::CuneiformBody));
        out.push_back(roundedBox(facets[i] - glm::vec3(0.0f, 0.0f, 0.002f * b),
                                 {0.0060f * b, 0.0060f * b, 0.0012f * b},
                                 glm::quat(1, 0, 0, 0), cunes[i], 0.0007f * b,
                                 0.0011f * b, LowerLimbPart::CuneiformFacet,
                                 kCartilage, AnatomicalLayer::Bone));
    }
}

void addMetatarsalsAndDigits(std::vector<CharacterPrimitive>& out,
                             const CharacterLowerLimbLandmarks::Side& s,
                             float base) {
    const float b = base;
    const float sx = s.sx;
    for (int d = 0; d < 5; ++d) {
        const auto& dig = s.digits[static_cast<size_t>(d)];
        const CharacterBoneId mc = dig.metatarsal;
        const float r = (d == 0 ? 0.0090f : 0.0052f) * b;
        const float len = glm::length(dig.metatarsalHeadCenter -
                                      dig.metatarsalBaseCenter);
        const glm::vec3 axis = len > 1e-6f
            ? glm::normalize(dig.metatarsalHeadCenter - dig.metatarsalBaseCenter)
            : glm::vec3(0.0f, 0.0f, 1.0f);
        const glm::vec3 up(0.0f, 1.0f, 0.0f);
        out.push_back(roundedBoxAligned(dig.metatarsalBaseCenter, axis,
                                        0.0028f * b, r * 1.00f, r * 0.95f,
                                        up, mc, 0.0009f * b, 0.0022f * b,
                                        LowerLimbPart::MetatarsalBase));
        out.push_back(capsule(dig.metatarsalBaseCenter + axis * 0.008f * b,
                              dig.metatarsalHeadCenter - axis * 0.008f * b,
                              r * 0.90f, r * 0.72f, mc, 0.0010f * b,
                              LowerLimbPart::MetatarsalShaft));
        out.push_back(ellipsoid(dig.metatarsalHeadCenter,
                                {r * 1.00f, r * 0.82f, r * 0.95f},
                                glm::quat(1, 0, 0, 0), mc, 0.0008f * b,
                                LowerLimbPart::MetatarsalHead));
        out.push_back(roundedBox(dig.mtp,
                                 {r * 1.05f, r * 0.35f, 0.0020f * b},
                                 glm::quat(1, 0, 0, 0), mc, 0.0006f * b,
                                 0.0010f * b, LowerLimbPart::FootJointSoft,
                                 kCartilage, AnatomicalLayer::Bone));
        if (d == 4) {
            out.push_back(ellipsoid(s.fifthMetatarsalTuberosity,
                                    {0.0065f * b, 0.0070f * b, 0.0060f * b},
                                    glm::quat(1, 0, 0, 0), mc, 0.0009f * b,
                                    LowerLimbPart::FifthMetatarsalTuberosity));
        }
        if (d == 0) {
            out.push_back(ellipsoid(s.halluxSesamoidMedial,
                                    {0.0045f * b, 0.0035f * b, 0.0050f * b},
                                    glm::quat(1, 0, 0, 0), mc, 0.0006f * b,
                                    LowerLimbPart::Sesamoid));
            out.push_back(ellipsoid(s.halluxSesamoidLateral,
                                    {0.0045f * b, 0.0035f * b, 0.0050f * b},
                                    glm::quat(1, 0, 0, 0), mc, 0.0006f * b,
                                    LowerLimbPart::Sesamoid));
        }
        // Phalanges.
        const auto addPhalanx = [&](CharacterBoneId boneId,
                                    const glm::vec3& basePt,
                                    const glm::vec3& tipPt, float rad,
                                    LowerLimbPart basePart,
                                    LowerLimbPart shaftPart,
                                    LowerLimbPart headPart,
                                    bool distal) {
            const glm::vec3 dlt = tipPt - basePt;
            const float lenP = glm::length(dlt);
            const glm::vec3 ax = lenP > 1e-6f
                ? glm::normalize(dlt) : axis;
            const float half = std::max(0.0010f, lenP * 0.5f);
            const float prR = std::min(rad, std::max(0.0010f * b, lenP * 0.22f));
            out.push_back(roundedBoxAligned(basePt + ax * (lenP * 0.16f), ax,
                                            lenP * 0.12f + 0.0008f * b,
                                            prR * 1.05f, prR * 0.95f, up,
                                            boneId, 0.0007f * b,
                                            0.0010f * b, basePart));
            out.push_back(capsule(basePt + ax * (lenP * 0.22f),
                                  tipPt - ax * (lenP * (distal ? 0.10f : 0.18f)),
                                  prR * 0.90f, prR * (distal ? 0.56f : 0.68f),
                                  boneId, 0.0007f * b, shaftPart));
            if (!distal) {
                out.push_back(ellipsoid(tipPt,
                                        {prR * 0.92f, prR * 0.76f,
                                         prR * 0.92f},
                                        glm::quat(1, 0, 0, 0), boneId,
                                        0.0006f * b, headPart));
            } else {
                out.push_back(ellipsoid(tipPt,
                                        {prR * 0.62f, prR * 0.42f,
                                         prR * 0.72f},
                                        axisAlignedFrame(ax, up), boneId,
                                        0.0005f * b, headPart));
            }
            (void)half;
        };
        const float proxR = (d == 0 ? 0.0065f : 0.0036f) * b;
        addPhalanx(dig.proximal, dig.proximalBaseCenter,
                   dig.proximalHeadCenter, proxR,
                   LowerLimbPart::PhalanxBase, LowerLimbPart::PhalanxShaft,
                   LowerLimbPart::PhalanxHead, false);
        out.push_back(roundedBox(dig.pip,
                                 {proxR * 1.0f, proxR * 0.35f, 0.0016f * b},
                                 glm::quat(1, 0, 0, 0),
                                 dig.hallux ? dig.distal : dig.middle,
                                 0.0005f * b, 0.0010f * b,
                                 LowerLimbPart::FootJointSoft, kCartilage,
                                 AnatomicalLayer::Bone));
        if (dig.hallux) {
            addPhalanx(dig.distal, dig.distalBaseCenter, dig.toeTip,
                       proxR * 0.82f, LowerLimbPart::PhalanxBase,
                       LowerLimbPart::DistalPhalanx, LowerLimbPart::DistalPhalanx,
                       true);
            out.push_back(ellipsoid(dig.distalHeadCenter,
                                    {proxR * 0.85f, proxR * 0.45f,
                                     0.0040f * b},
                                    glm::quat(1, 0, 0, 0), dig.distal,
                                    0.0006f * b, LowerLimbPart::Hallux));
        } else {
            addPhalanx(dig.middle, dig.middleBaseCenter, dig.middleHeadCenter,
                       proxR * 0.78f, LowerLimbPart::PhalanxBase,
                       LowerLimbPart::PhalanxShaft, LowerLimbPart::PhalanxHead,
                       false);
            out.push_back(roundedBox(dig.dip,
                                     {proxR * 0.76f, proxR * 0.30f,
                                      0.0014f * b},
                                     glm::quat(1, 0, 0, 0), dig.distal,
                                     0.0005f * b, 0.0009f * b,
                                     LowerLimbPart::FootJointSoft, kCartilage,
                                     AnatomicalLayer::Bone));
            addPhalanx(dig.distal, dig.distalBaseCenter, dig.toeTip,
                       proxR * 0.62f, LowerLimbPart::PhalanxBase,
                       LowerLimbPart::DistalPhalanx, LowerLimbPart::DistalPhalanx,
                       true);
        }
        (void)sx;
    }
}

}  // namespace

std::vector<CharacterPrimitive> CharacterLowerLimbGeometry::build(
    const CharacterSkeleton& skeleton, const CharacterAnatomyProfile& profile) {
    const auto layout = CharacterLowerLimbLandmarks::build(skeleton, profile);
    const float base = layout.base;
    std::vector<CharacterPrimitive> out;
    out.reserve(360);
    for (int si = 0; si < 2; ++si) {
        const auto& s = layout.sides[static_cast<size_t>(si)];
        addFemur(out, s, base);
        addPatella(out, s, base);
        addKneeSoft(out, s, base);
        addTibia(out, s, base);
        addFibula(out, s, base);
        addAnkleSoft(out, s, base);
        addTarsals(out, s, base);
        addMetatarsalsAndDigits(out, s, base);
    }
    return out;
}

bool CharacterLowerLimbGeometry::isLowerLimbPrimitive(
    const CharacterPrimitive& p) {
    return characterBoneIsLowerLimbBone(p.bone);
}

bool CharacterLowerLimbGeometry::isFemurPrimitive(const CharacterPrimitive& p) {
    return characterBoneIsFemur(p.bone) && p.layer == AnatomicalLayer::Bone;
}
bool CharacterLowerLimbGeometry::isPatellaPrimitive(const CharacterPrimitive& p) {
    return characterBoneIsPatella(p.bone) && p.layer == AnatomicalLayer::Bone;
}
bool CharacterLowerLimbGeometry::isTibiaPrimitive(const CharacterPrimitive& p) {
    return characterBoneIsTibia(p.bone) && p.layer == AnatomicalLayer::Bone;
}
bool CharacterLowerLimbGeometry::isFibulaPrimitive(const CharacterPrimitive& p) {
    return characterBoneIsFibula(p.bone) && p.layer == AnatomicalLayer::Bone;
}
bool CharacterLowerLimbGeometry::isTarsalPrimitive(const CharacterPrimitive& p) {
    return characterBoneIsTarsal(p.bone) && p.layer == AnatomicalLayer::Bone;
}
bool CharacterLowerLimbGeometry::isMetatarsalPrimitive(const CharacterPrimitive& p) {
    return characterBoneIsMetatarsal(p.bone) && p.layer == AnatomicalLayer::Bone;
}
bool CharacterLowerLimbGeometry::isFootPhalanxPrimitive(const CharacterPrimitive& p) {
    return characterBoneIsFootPhalanx(p.bone) && p.layer == AnatomicalLayer::Bone;
}
bool CharacterLowerLimbGeometry::isHalluxPrimitive(const CharacterPrimitive& p) {
    return characterBoneIsHalluxBone(p.bone) && p.layer == AnatomicalLayer::Bone;
}
bool CharacterLowerLimbGeometry::isHipJointPart(const CharacterPrimitive& p) {
    return characterBoneIsLowerLimbBone(p.bone) &&
           (p.surfaceSubId == static_cast<uint32_t>(LowerLimbPart::FemurHead) ||
            p.surfaceSubId == static_cast<uint32_t>(LowerLimbPart::FemurFovea) ||
            p.surfaceSubId == static_cast<uint32_t>(LowerLimbPart::HipJointSoft));
}
bool CharacterLowerLimbGeometry::isKneeJointPart(const CharacterPrimitive& p) {
    const auto part = static_cast<LowerLimbPart>(p.surfaceSubId);
    return part == LowerLimbPart::KneeJointSoft ||
           part == LowerLimbPart::MeniscusMedial ||
           part == LowerLimbPart::MeniscusLateral ||
           part == LowerLimbPart::PatellaCartilage ||
           part == LowerLimbPart::PatellaFacet ||
           part == LowerLimbPart::FemurPatellarSurface ||
           part == LowerLimbPart::FemurMedialCondyle ||
           part == LowerLimbPart::FemurLateralCondyle ||
           part == LowerLimbPart::TibiaPlateau;
}
bool CharacterLowerLimbGeometry::isAnkleJointPart(const CharacterPrimitive& p) {
    const auto part = static_cast<LowerLimbPart>(p.surfaceSubId);
    return part == LowerLimbPart::AnkleJointSoft ||
           part == LowerLimbPart::TalusTrochlea ||
           part == LowerLimbPart::TibiaPlafond ||
           part == LowerLimbPart::FibulaLateralMalleolus ||
           part == LowerLimbPart::TibiaMedialMalleolus;
}
bool CharacterLowerLimbGeometry::isFootJointSoftTissuePart(
    const CharacterPrimitive& p) {
    const auto part = static_cast<LowerLimbPart>(p.surfaceSubId);
    return part == LowerLimbPart::TarsalJointSoft ||
           part == LowerLimbPart::FootJointSoft ||
           part == LowerLimbPart::PatellaCartilage;
}
bool CharacterLowerLimbGeometry::isLowerLimbJointSoftTissuePart(
    const CharacterPrimitive& p) {
    return isHipJointPart(p) || isKneeJointPart(p) || isAnkleJointPart(p) ||
           isFootJointSoftTissuePart(p);
}
