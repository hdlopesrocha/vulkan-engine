#include "src/geometry/character/CharacterPelvicGirdleGeometry.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

#include <glm/gtc/constants.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtx/quaternion.hpp>

#include "src/core/character/CharacterBoneId.hpp"
#include "src/core/character/CharacterPelvicGirdleLandmarks.hpp"
#include "src/core/character/CharacterRegion.hpp"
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
                                 PelvicPart part) {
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
                             float blend, CharacterMaterialStyle style,
                             AnatomicalLayer layer, PelvicPart part,
                             bool subtractive = false) {
    CharacterPrimitive p = basePrimitive(
        CharacterPrimitiveKind::Ellipsoid, center, radii, rotation, bone,
        style, layer, blend, part);
    p.subtractive = subtractive;
    return p;
}

CharacterPrimitive capsule(const glm::vec3& a, const glm::vec3& b, float ra,
                           float rb, CharacterBoneId bone, float blend,
                           CharacterMaterialStyle style,
                           AnatomicalLayer layer, PelvicPart part) {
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

CharacterPrimitive roundedBox(const glm::vec3& center,
                              const glm::vec3& halfExtents, float bevel,
                              const glm::quat& rotation,
                              CharacterBoneId bone, float blend,
                              CharacterMaterialStyle style,
                              AnatomicalLayer layer, PelvicPart part) {
    CharacterPrimitive p = basePrimitive(
        CharacterPrimitiveKind::RoundedBox, center, halfExtents, rotation,
        bone, style, layer, blend, part);
    p.bevel = std::max(0.00015f,
                       std::min(bevel, std::min(halfExtents.x,
                                                std::min(halfExtents.y,
                                                         halfExtents.z)) * 0.85f));
    return p;
}

CharacterPrimitive sweptSegment(const glm::vec3& a, const glm::vec3& b,
                                float width, float thickness,
                                const glm::vec3& normal,
                                CharacterBoneId bone, float blend,
                                PelvicPart part, CharacterMaterialStyle style =
                                    CharacterMaterialStyle::Bone,
                                AnatomicalLayer layer = AnatomicalLayer::Bone,
                                float capScale = 0.88f) {
    CharacterPrimitive p = basePrimitive(
        CharacterPrimitiveKind::SweptTube, 0.5f * (a + b),
        glm::vec3(std::max(width, 0.0005f), std::max(thickness, 0.0005f),
                  std::max(0.5f * glm::length(b - a), 0.004f)),
        glm::quat(1.0f, 0.0f, 0.0f, 0.0f), bone, style, layer, blend, part);
    p.center = 0.5f * (a + b);
    CharacterSweepSample sa;
    sa.position = a - p.center;
    sa.radii = glm::vec2(std::max(width, 0.0005f),
                         std::max(thickness, 0.0005f));
    sa.normal = normal;
    CharacterSweepSample sb = sa;
    sb.position = b - p.center;
    p.sweep = {sa, sb};
    p.profilePower = 2.15f;
    p.sweepCapScale = capScale;
    return p;
}

CharacterPrimitive sweptTaperedSegment(const glm::vec3& a,
                                        const glm::vec3& b,
                                        float widthA, float widthB,
                                        float thickness,
                                        const glm::vec3& normal,
                                        CharacterBoneId bone, float blend,
                                        PelvicPart part) {
    CharacterPrimitive p = basePrimitive(
        CharacterPrimitiveKind::SweptTube, 0.5f * (a + b),
        glm::vec3(std::max(widthA, widthB), std::max(thickness, 0.0005f),
                  std::max(0.5f * glm::length(b - a), 0.004f)),
        glm::quat(1.0f, 0.0f, 0.0f, 0.0f), bone,
        CharacterMaterialStyle::Bone, AnatomicalLayer::Bone, blend, part);
    p.center = 0.5f * (a + b);
    CharacterSweepSample sa;
    sa.position = a - p.center;
    sa.radii = glm::vec2(std::max(widthA, 0.0005f),
                         std::max(thickness, 0.0005f));
    sa.normal = normal;
    CharacterSweepSample sb = sa;
    sb.position = b - p.center;
    sb.radii = glm::vec2(std::max(widthB, 0.0005f),
                         std::max(thickness, 0.0005f));
    p.sweep = {sa, sb};
    p.profilePower = 2.15f;
    p.sweepCapScale = 0.88f;
    return p;
}

CharacterPrimitive curvedPlate(const glm::vec3& center,
                               const glm::vec3& halfExtents,
                               const glm::quat& rotation,
                               const glm::vec2& curvature,
                               float profilePower, float distalTaper,
                               float bevel, CharacterBoneId bone, float blend,
                               CharacterMaterialStyle style,
                               AnatomicalLayer layer, PelvicPart part) {
    CharacterPrimitive p = basePrimitive(
        CharacterPrimitiveKind::CurvedPlate, center, halfExtents, rotation,
        bone, style, layer, blend, part);
    p.curvature = glm::vec2(std::clamp(curvature.x, 0.0f, 0.45f),
                            std::clamp(curvature.y, 0.0f, 0.40f));
    p.profilePower = std::clamp(profilePower, 2.0f, 4.0f);
    p.sweepCapScale = std::clamp(distalTaper, 0.45f, 1.10f);
    p.bevel = std::max(0.00015f,
                       std::min(bevel, std::min(halfExtents.x,
                                                std::min(halfExtents.y,
                                                         halfExtents.z)) * 0.85f));
    return p;
}

void addChain(std::vector<CharacterPrimitive>& out,
              const std::vector<glm::vec3>& points, float width, float thickness,
              const glm::vec3& normal, CharacterBoneId bone, float blend,
              PelvicPart part) {
    if (points.size() < 2u) return;
    for (size_t i = 0; i + 1u < points.size(); ++i) {
        out.push_back(sweptSegment(points[i], points[i + 1u], width,
                                   thickness, normal, bone, blend, part));
    }
}

void addIlium(std::vector<CharacterPrimitive>& out,
              const CharacterPelvicGirdleLandmarks::Layout& layout,
              const CharacterPelvicGirdleLandmarks::Side& side,
              bool extraDetail, bool mediumDetail) {
    const float base = layout.base;
    const float robust = layout.robust;
    const float radial = base * robust;
    const CharacterBoneId bone = side.ilium;

    // Broad curved flared iliac wing: three tapered conservative swept
    // panels (anterior ASIS-to-tubercle fan, posterior tubercle-to-PSIS fan,
    // and a central anterior-to-posterior fan). Each panel narrows toward the
    // iliac body and widens to a crest chord, so the wing follows the real
    // curved crest arc in both horizontal and coronal planes instead of
    // sitting as a flat plate or leaving the crest arch detached. The swept
    // panels remain differentiable with a thin posterolateral thickness.
    const glm::vec3 wingBase =
        side.wingCenter - side.wingUp * (0.017f * base);
    const float wingThick = 0.0075f * base * (0.85f + 0.15f * robust);
    const float wingBottomWidth = 0.011f * base;
    const auto addWingPanel = [&](const glm::vec3& bottom,
                                  const glm::vec3& edgeA,
                                  const glm::vec3& edgeB,
                                  float bottomWidth) {
        const glm::vec3 top = 0.5f * (edgeA + edgeB);
        const glm::vec3 chord = edgeB - edgeA;
        const float chordLen = glm::length(chord);
        glm::vec3 tangent = top - bottom;
        const float tangentLen = glm::length(tangent);
        if (chordLen < 1.0e-5f || tangentLen < 1.0e-5f) return;
        const glm::vec3 chordDir = chord / chordLen;
        tangent /= tangentLen;
        glm::vec3 normal = glm::cross(chordDir, tangent);
        const float normalLen = glm::length(normal);
        if (normalLen < 1.0e-5f) return;
        normal /= normalLen;
        const float topWidth = 0.5f * chordLen + 0.0025f * base;
        out.push_back(sweptTaperedSegment(
            bottom, top, bottomWidth, topWidth, wingThick, normal, bone,
            0.0020f * base, PelvicPart::IliumWing));
    };
    addWingPanel(wingBase + glm::vec3(0.0f, 0.0f, 0.010f * base),
                 side.asis, side.crestTubercle, wingBottomWidth);
    addWingPanel(wingBase + glm::vec3(0.0f, 0.0f, -0.010f * base),
                 side.crestTubercle, side.psis, wingBottomWidth);
    addWingPanel(wingBase, side.crestAnterior, side.crestPosterior,
                 wingBottomWidth * 0.92f);
    (void)curvedPlate;

    // Crest: sacroiliac-to-ASIS arch following the curved flared wing edge.
    std::vector<glm::vec3> crest;
    if (extraDetail) {
        crest = {side.asis, side.crestAnterior, side.crestTubercle,
                 side.crestPosterior, side.psis};
    } else if (mediumDetail) {
        crest = {side.asis, side.crestTubercle, side.psis};
    } else {
        crest = {side.asis, glm::mix(side.asis, side.psis, 0.55f), side.psis};
    }
    const float crestWidth = 0.0078f * radial;
    const float crestThick = 0.0058f * radial;
    addChain(out, crest, crestWidth, crestThick,
             glm::normalize(glm::vec3(0.0f, 1.0f, 0.0f) +
                            side.wingNormal * 0.20f),
             bone, 0.0018f * base, PelvicPart::IliumCrest);

    // Iliac spines and crest landmarks (always present at every LOD).
    out.push_back(ellipsoid(side.asis,
        {0.0082f * base, 0.0090f * base, 0.0074f * base},
        glm::quat(1, 0, 0, 0), bone, 0.0015f * base,
        CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
        PelvicPart::IliumSpine));
    out.push_back(ellipsoid(side.aiis,
        {0.0064f * base, 0.0074f * base, 0.0058f * base},
        glm::quat(1, 0, 0, 0), bone, 0.0014f * base,
        CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
        PelvicPart::IliumSpine));
    out.push_back(ellipsoid(side.psis,
        {0.0068f * base, 0.0078f * base, 0.0064f * base},
        glm::quat(1, 0, 0, 0), bone, 0.0014f * base,
        CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
        PelvicPart::IliumSpine));
    out.push_back(ellipsoid(side.piis,
        {0.0058f * base, 0.0065f * base, 0.0056f * base},
        glm::quat(1, 0, 0, 0), bone, 0.0013f * base,
        CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
        PelvicPart::IliumSpine));
    out.push_back(ellipsoid(side.iliacTubercle,
        {0.0070f * base, 0.0060f * base, 0.0060f * base},
        glm::quat(1, 0, 0, 0), bone, 0.0014f * base,
        CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
        PelvicPart::IliumCrest));
    // Short anterior/posterior border ridges keep the AIIS and PIIS
    // prominences continuous with the ASIS/PSIS and wing instead of
    // leaving them as isolated ellipsoids.
    out.push_back(capsule(
        side.aiis, side.asis, 0.0042f * base, 0.0048f * base, bone,
        0.0014f * base, CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
        PelvicPart::IliumSpine));
    out.push_back(capsule(
        side.piis, side.psis, 0.0040f * base, 0.0045f * base, bone,
        0.0014f * base, CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
        PelvicPart::IliumSpine));

    if (extraDetail) {
        const glm::vec3 ridgeA = side.wingCenter +
            side.wingNormal * (side.wingHalfExtents.z * 0.90f) -
            side.wingUp * (0.026f * base) + side.wingWidthAxis * (0.012f * base);
        const glm::vec3 ridgeB = side.wingCenter +
            side.wingNormal * (side.wingHalfExtents.z * 0.88f) +
            side.wingUp * (0.022f * base) - side.wingWidthAxis * (0.010f * base);
        out.push_back(sweptSegment(ridgeA, ridgeB, 0.0048f * base,
                                   0.0038f * base, side.wingNormal, bone,
                                   0.0012f * base, PelvicPart::IliumWing));
    }

    // Auricular surface for the sacroiliac joint and the iliac tuberosity.
    out.push_back(ellipsoid(side.auricularCenter, side.auricularRadii,
        side.auricularRotation, bone, 0.0017f * base,
        CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
        PelvicPart::IliumAuricular));
    out.push_back(ellipsoid(side.iliacTuberosity,
        {0.0135f * base, 0.0255f * base, 0.0120f * base},
        side.auricularRotation, bone, 0.0016f * base,
        CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
        PelvicPart::IliumAuricular));

    // Iliac body bridging the fan wing roots into the acetabular roof.
    out.push_back(capsule(
        wingBase,
        side.acetabulumOuterCenter +
            glm::vec3(0.0f, 0.009f * base, 0.0f),
        0.0155f * radial, 0.0200f * radial, bone, 0.0020f * base,
        CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
        PelvicPart::IliumBody));

    // Arcuate line / pelvic brim ridge on the medial ilium.
    out.push_back(sweptSegment(side.arcuateStart, side.arcuateMid,
                               0.0048f * base, 0.0038f * base,
                               -side.wingNormal, bone, 0.0012f * base,
                               PelvicPart::IliumBrim));
    out.push_back(sweptSegment(side.arcuateMid, side.arcuateEnd,
                               0.0045f * base, 0.0036f * base,
                               -side.wingNormal, bone, 0.0012f * base,
                               PelvicPart::IliumBrim));

    // Acetabular body and concave cup (two conservative subtractive cuts).
    out.push_back(ellipsoid(side.acetabulumOuterCenter,
        side.acetabulumOuterRadii, side.acetabulumRotation, bone,
        0.0020f * base, CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
        PelvicPart::IliumAcetabulum));
    out.push_back(ellipsoid(side.acetabulumCenter, side.acetabulumCutRadii,
        side.acetabulumRotation, bone, 0.0014f * base,
        CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
        PelvicPart::IliumAcetabulumCut, true));
    out.push_back(ellipsoid(side.acetabularNotch, side.acetabulumNotchCutRadii,
        side.acetabulumRotation, bone, 0.0012f * base,
        CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
        PelvicPart::IliumAcetabulumCut, true));
    // Superior acetabular rim contribution on the ilium.
    out.push_back(ellipsoid(side.acetabularSuperiorRim,
        {0.0072f * base, 0.0064f * base, 0.0072f * base},
        glm::quat(1, 0, 0, 0), bone, 0.0014f * base,
        CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
        PelvicPart::IliumAcetabulum));
    out.push_back(capsule(side.acetabularSuperiorRim,
        glm::mix(side.acetabularSuperiorRim, side.acetabularPosteriorRim, 0.5f),
        0.0060f * radial, 0.0052f * radial, bone, 0.0012f * base,
        CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
        PelvicPart::IliumAcetabulum));
}

void addIschium(std::vector<CharacterPrimitive>& out,
                const CharacterPelvicGirdleLandmarks::Layout& layout,
                const CharacterPelvicGirdleLandmarks::Side& side,
                bool extraDetail) {
    const float base = layout.base;
    const float robust = layout.robust;
    const float radial = base * robust;
    const CharacterBoneId bone = side.ischium;

    // Ischial body from the posteroinferior acetabulum down to the
    // tuberosity, forming the posterior/lateral boundary of the obturator
    // foramen and separating the greater and lesser sciatic notches.
    const glm::vec3 acetPost = side.acetabularPosteriorRim +
        glm::vec3(-side.sx * 0.004f * base, -0.008f * base, 0.0f);
    out.push_back(capsule(acetPost, side.ischialTuberosity,
        0.0138f * radial, 0.0158f * radial, bone, 0.0020f * base,
        CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
        PelvicPart::IschiumBody));
    out.push_back(ellipsoid(side.ischialTuberosity,
        {0.0168f * base * std::sqrt(std::max(0.8f, layout.pelW)),
         0.0150f * base, 0.0175f * layout.zD},
        glm::quat(1, 0, 0, 0), bone, 0.0018f * base,
        CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
        PelvicPart::IschiumTuberosity));
    if (extraDetail) {
        out.push_back(ellipsoid(side.ischialTuberosity +
            glm::vec3(side.sx * 0.004f * base, -0.005f * base,
                      -0.008f * layout.zD),
            {0.0105f * base, 0.0080f * base, 0.0100f * layout.zD},
            glm::quat(1, 0, 0, 0), bone, 0.0015f * base,
            CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
            PelvicPart::IschiumTuberosity));
    }

    // Ischial spine projecting posteromedially from the body; its tip is the
    // sacrospinous attachment and separates the two sciatic notches.
    const glm::vec3 spineBase = glm::mix(
        acetPost, side.ischialTuberosity, 0.66f) +
        glm::vec3(-side.sx * 0.002f * base, 0.008f * base,
                  -0.006f * layout.zD);
    out.push_back(capsule(spineBase, side.ischialSpine,
        0.0072f * radial, 0.0042f * radial, bone, 0.0014f * base,
        CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
        PelvicPart::IschiumSpine));
    out.push_back(ellipsoid(side.ischialSpine,
        {0.0046f * base, 0.0044f * base, 0.0044f * base},
        glm::quat(1, 0, 0, 0), bone, 0.0012f * base,
        CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
        PelvicPart::IschiumSpine));

    // Ischial ramus from the tuberosity to the inferior pubis; together with
    // the inferior pubic ramus this closes the inferior obturator border.
    out.push_back(capsule(
        side.ischialTuberosity +
            glm::vec3(-side.sx * 0.004f * base, 0.006f * base,
                      -0.006f * layout.zD),
        side.inferiorRamusJunction,
        0.0078f * radial, 0.0064f * radial, bone, 0.0018f * base,
        CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
        PelvicPart::IschiumRamus));

    // Posteroinferior acetabular wall/rim contribution.
    out.push_back(capsule(side.acetabularPosteriorRim,
        side.acetabularInferiorIschiumRim, 0.0062f * radial,
        0.0056f * radial, bone, 0.0014f * base,
        CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
        PelvicPart::IschiumAcetabulum));
    out.push_back(ellipsoid(side.acetabularPosteriorRim,
        {0.0062f * base, 0.0060f * base, 0.0060f * base},
        glm::quat(1, 0, 0, 0), bone, 0.0014f * base,
        CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
        PelvicPart::IschiumAcetabulum));
}

void addPubis(std::vector<CharacterPrimitive>& out,
              const CharacterPelvicGirdleLandmarks::Layout& layout,
              const CharacterPelvicGirdleLandmarks::Side& side) {
    const float base = layout.base;
    const float robust = layout.robust;
    const float radial = base * robust;
    const CharacterBoneId bone = side.pubis;

    // Pubic body and opposing symphyseal cartilage surface.
    out.push_back(ellipsoid(side.pubicBodyCenter,
        {0.0108f * layout.px, 0.0180f * base, 0.0130f * layout.zD},
        glm::quat(1, 0, 0, 0), bone, 0.0018f * base,
        CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
        PelvicPart::PubisBody));
    out.push_back(roundedBox(side.symphysisSurface,
        {0.0042f * layout.px, 0.0125f * base, 0.0095f * layout.zD},
        0.0032f * base, glm::quat(1, 0, 0, 0), bone, 0.0010f * base,
        CharacterMaterialStyle::Cartilage, AnatomicalLayer::Bone,
        PelvicPart::PubisSymphysisSurface));

    // Superior pubic ramus: pubic body -> iliopubic eminence -> anterior
    // acetabular wall. It forms the superior boundary of the obturator
    // foramen and the pecten/brim continuation.
    out.push_back(capsule(side.superiorRamusStart, side.superiorRamusMid,
        0.0098f * radial, 0.0088f * radial, bone, 0.0018f * base,
        CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
        PelvicPart::PubisSuperiorRamus));
    out.push_back(capsule(side.superiorRamusMid,
        side.iliopubicEminence, 0.0088f * radial, 0.0080f * radial, bone,
        0.0018f * base, CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
        PelvicPart::PubisSuperiorRamus));
    out.push_back(ellipsoid(side.iliopubicEminence,
        {0.0090f * base, 0.0090f * base, 0.0080f * base},
        glm::quat(1, 0, 0, 0), bone, 0.0015f * base,
        CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
        PelvicPart::PubisSuperiorRamus));

    // Pubic crest and tubercle.
    out.push_back(capsule(
        glm::mix(side.symphysisSurface, side.pubicCrest, 0.45f),
        side.pubicTubercle, 0.0044f * radial, 0.0038f * radial, bone,
        0.0012f * base, CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
        PelvicPart::PubisCrest));
    out.push_back(ellipsoid(side.pubicCrest,
        {0.0054f * base, 0.0052f * base, 0.0050f * base},
        glm::quat(1, 0, 0, 0), bone, 0.0012f * base,
        CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
        PelvicPart::PubisCrest));
    out.push_back(ellipsoid(side.pubicTubercle,
        {0.0052f * base, 0.0054f * base, 0.0050f * base},
        glm::quat(1, 0, 0, 0), bone, 0.0012f * base,
        CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
        PelvicPart::PubisTubercle));

    // Pecten pubis / pectineal line along the superior ramus.
    out.push_back(capsule(side.pubicTubercle, side.pectenMid,
        0.0034f * radial, 0.0032f * radial, bone, 0.0010f * base,
        CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
        PelvicPart::PubisPecten));
    out.push_back(capsule(side.pectenMid, side.iliopubicEminence,
        0.0032f * radial, 0.0030f * radial, bone, 0.0010f * base,
        CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
        PelvicPart::PubisPecten));

    // Inferior pubic ramus to the ischiopubic junction; closes the inferior
    // obturator boundary while leaving the foramen interior empty.
    out.push_back(capsule(
        side.inferiorPubis,
        side.inferiorRamusJunction, 0.0072f * radial, 0.0062f * radial, bone,
        0.0018f * base, CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
        PelvicPart::PubisInferiorRamus));

    // Anterior acetabular wall / rim contribution.
    out.push_back(capsule(side.iliopubicEminence,
        side.acetabularAnteriorRim, 0.0070f * radial, 0.0062f * radial, bone,
        0.0014f * base, CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
        PelvicPart::PubisAcetabulum));
    out.push_back(capsule(side.acetabularAnteriorRim,
        side.acetabularInferiorPubisRim, 0.0060f * radial,
        0.0054f * radial, bone, 0.0014f * base,
        CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
        PelvicPart::PubisAcetabulum));
    out.push_back(ellipsoid(side.acetabularAnteriorRim,
        {0.0060f * base, 0.0060f * base, 0.0060f * base},
        glm::quat(1, 0, 0, 0), bone, 0.0014f * base,
        CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
        PelvicPart::PubisAcetabulum));
}

}  // namespace

std::vector<CharacterPrimitive> CharacterPelvicGirdleGeometry::build(
    const CharacterSkeleton& skeleton,
    const CharacterAnatomyProfile& profile) {
    using Layout = CharacterPelvicGirdleLandmarks::Layout;
    const Layout layout = CharacterPelvicGirdleLandmarks::build(skeleton,
                                                                 profile);
    const float detail = std::clamp(profile.anatomyDetail, 0.25f, 1.0f);
    const bool extraDetail = detail >= 0.75f;
    const bool mediumDetail = detail >= 0.50f;
    const float base = layout.base;
    const float radial = base * layout.robust;

    std::vector<CharacterPrimitive> out;
    out.reserve(120);

    for (const auto& side : layout.sides) {
        addIlium(out, layout, side, extraDetail, mediumDetail);
        addIschium(out, layout, side, extraDetail);
        addPubis(out, layout, side);

        // Sacroiliac articular cartilage disc between the sacral auricular
        // surface and the iliac auricular surface (distinct Cartilage style
        // on the ilium bone; overlapping both bones to preserve contact).
        const glm::vec3 sacAur = side.sx > 0.0f
            ? layout.sacrumAuricularLeft
            : CharacterPelvicGirdleLandmarks::mirrorX(layout.sacrumAuricularLeft);
        out.push_back(ellipsoid(
            glm::mix(side.auricularCenter, sacAur, 0.45f),
            {0.0120f * base, 0.0300f * base, 0.0180f * base},
            side.auricularRotation, side.ilium, 0.0012f * base,
            CharacterMaterialStyle::Cartilage, AnatomicalLayer::Bone,
            PelvicPart::SacroiliacDisc));
    }

    // Pubic symphysis fibrocartilage disc on the existing Pelvis anchor.
    out.push_back(ellipsoid(
        layout.symphysisCenter,
        {0.0070f * layout.px,
         0.0190f * base * (0.92f + 0.08f * layout.pelD),
         0.0150f * layout.zD},
        glm::quat(1, 0, 0, 0), CharacterBoneId::Pelvis, 0.0012f * base,
        CharacterMaterialStyle::Cartilage, AnatomicalLayer::Bone,
        PelvicPart::SymphysisDisc));

    // A subtle ischiopubic ramus junction bridge ensures the inferior
    // boundary is continuous without filling the obturator opening.
    for (const auto& side : layout.sides) {
        out.push_back(ellipsoid(side.inferiorRamusJunction,
            {0.0075f * base * std::sqrt(std::max(0.8f, layout.pelW)),
             0.0070f * base, 0.0075f * layout.zD},
            glm::quat(1, 0, 0, 0), side.ischium, 0.0014f * base,
            CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
            PelvicPart::IschiumRamus));
    }
    (void)radial;
    return out;
}

bool CharacterPelvicGirdleGeometry::isPelvicGirdlePrimitive(
    const CharacterPrimitive& primitive) {
    return primitive.bone == CharacterBoneId::Pelvis ||
           characterBoneIsHipBone(primitive.bone);
}

bool CharacterPelvicGirdleGeometry::isAcetabularPart(
    const CharacterPrimitive& primitive) {
    switch (static_cast<PelvicPart>(primitive.surfaceSubId)) {
        case PelvicPart::IliumAcetabulum:
        case PelvicPart::IliumAcetabulumCut:
        case PelvicPart::IschiumAcetabulum:
        case PelvicPart::PubisAcetabulum:
            return true;
        default:
            return false;
    }
}

bool CharacterPelvicGirdleGeometry::isSymphysisPart(
    const CharacterPrimitive& primitive) {
    return primitive.surfaceSubId ==
               static_cast<uint32_t>(PelvicPart::SymphysisDisc) ||
           primitive.surfaceSubId ==
               static_cast<uint32_t>(PelvicPart::PubisSymphysisSurface);
}
