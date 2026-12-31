#include "src/geometry/character/CharacterShoulderGirdleGeometry.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

#include <glm/gtc/constants.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtx/quaternion.hpp>

#include "src/core/character/CharacterBoneId.hpp"
#include "src/core/character/CharacterShoulderGirdleLandmarks.hpp"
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
                                 ShoulderPart part) {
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
                             AnatomicalLayer layer, ShoulderPart part,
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
                           AnatomicalLayer layer, ShoulderPart part) {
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

CharacterPrimitive sweptChain(
    const std::vector<glm::vec3>& points,
    const std::vector<float>& widths,
    const std::vector<float>& thicknesses,
    const glm::vec3& normal,
    CharacterBoneId bone, float blend, ShoulderPart part,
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
        s.radii = glm::vec2(std::max(widths[i], 0.0005f),
                            std::max(thicknesses[i], 0.0005f));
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

glm::quat frameQuat(const glm::vec3& xAxis, const glm::vec3& yAxis,
                    const glm::vec3& zAxis) {
    return glm::normalize(glm::quat_cast(
        glm::mat3(glm::normalize(xAxis), glm::normalize(yAxis),
                  glm::normalize(zAxis))));
}

glm::quat tangentFrame(const glm::vec3& tangent, const glm::vec3& upHint) {
    const glm::vec3 t = glm::normalize(tangent);
    glm::vec3 up = upHint - t * glm::dot(upHint, t);
    if (glm::length(up) < 1.0e-5f) {
        up = std::abs(t.y) < 0.8f ? glm::vec3(0.0f, 1.0f, 0.0f)
                                  : glm::vec3(0.0f, 0.0f, 1.0f);
        up -= t * glm::dot(up, t);
    }
    up = glm::normalize(up);
    const glm::vec3 side = glm::normalize(glm::cross(up, t));
    return frameQuat(t, side, up);
}

void addClavicle(std::vector<CharacterPrimitive>& out,
                 const CharacterShoulderGirdleLandmarks::Layout& layout,
                 const CharacterShoulderGirdleLandmarks::Side& side,
                 bool extraDetail) {
    const float base = layout.base;
    const CharacterBoneId bone = side.clavicle;
    const std::vector<glm::vec3> pts(side.clavicleShaft.begin(),
                                     side.clavicleShaft.end());
    const std::vector<float> ws(side.clavicleWidth.begin(),
                                side.clavicleWidth.end());
    const std::vector<float> ts(side.clavicleThickness.begin(),
                                side.clavicleThickness.end());
    out.push_back(sweptChain(
        pts, ws, ts, glm::vec3(0.0f, 1.0f, 0.0f), bone , 0.0016f * base,
        ShoulderPart::ClavicleShaft, CharacterMaterialStyle::Bone,
        AnatomicalLayer::Bone, 2.0f, 0.58f));

    // Expanded sternal extremity and flattened acromial extremity.
    out.push_back(ellipsoid(
        side.sternalEnd, {0.0118f * base, 0.0125f * base, 0.0108f * base},
        glm::quat(1, 0, 0, 0), bone, 0.0015f * base,
        CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
        ShoulderPart::ClavicleSternalEnd));
    const glm::vec3 acTangent =
        glm::normalize(side.acromialEnd - side.clavicleShaft[5]);
    const glm::quat acRot = tangentFrame(acTangent, glm::vec3(0, 1, 0));
    out.push_back(ellipsoid(
        side.acromialEnd, {0.0068f * base, 0.0062f * base, 0.0088f * base},
        acRot, bone, 0.0014f * base, CharacterMaterialStyle::Bone,
        AnatomicalLayer::Bone, ShoulderPart::ClavicleAcromialEnd));

    // Conoid tubercle and trapezoid line on the lateral third.
    out.push_back(ellipsoid(
        side.conoidTubercle,
        {0.0058f * base, 0.0046f * base, 0.0052f * base},
        glm::quat(1, 0, 0, 0), bone, 0.0014f * base,
        CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
        ShoulderPart::ClavicleConoid));
    if (extraDetail) {
        const std::vector<glm::vec3> trap = {
            side.trapezoidLineStart, side.trapezoidLineMid,
            side.trapezoidLineEnd};
        const std::vector<float> tw(3, 0.0034f * base);
        const std::vector<float> tt(3, 0.0026f * base);
        out.push_back(sweptChain(
            trap, tw, tt, glm::vec3(0.0f, 1.0f, 0.0f), bone,
            0.0011f * base, ShoulderPart::ClavicleTrapezoid,
            CharacterMaterialStyle::Bone, AnatomicalLayer::Bone, 2.0f, 0.7f));
    }

    // Subclavian groove (inferior middle third) and costoclavicular
    // impression (inferior medial end) as shallow conservative cuts.
    const glm::vec3 grooveT =
        glm::normalize(side.clavicleShaft[5] - side.clavicleShaft[1]);
    const glm::quat grooveRot =
        tangentFrame(grooveT, glm::vec3(0.0f, 1.0f, 0.0f));
    out.push_back(ellipsoid(
        side.subclavianGrooveCenter +
            glm::vec3(0.0f, 0.0008f * base, 0.0f),
        {0.0240f * base, 0.0040f * base, 0.0062f * base},
        grooveRot, bone, 0.0009f * base, CharacterMaterialStyle::Bone,
        AnatomicalLayer::Bone, ShoulderPart::ClavicleGrooveCut, true));
    const glm::vec3 medT =
        glm::normalize(side.clavicleShaft[2] - side.clavicleShaft[0]);
    const glm::quat medRot =
        tangentFrame(medT, glm::vec3(0.0f, 1.0f, 0.0f));
    out.push_back(ellipsoid(
        side.costoclavicularImpression +
            glm::vec3(0.0f, 0.0006f * base, 0.0f),
        {0.0125f * base, 0.0034f * base, 0.0055f * base},
        medRot, bone, 0.0008f * base, CharacterMaterialStyle::Bone,
        AnatomicalLayer::Bone, ShoulderPart::ClavicleCostoclavicularCut,
        true));
}

void addScapulaBody(std::vector<CharacterPrimitive>& out,
                    const CharacterShoulderGirdleLandmarks::Layout& layout,
                    const CharacterShoulderGirdleLandmarks::Side& side,
                    bool extraDetail) {
    const float base = layout.base;
    const CharacterBoneId bone = side.scapula;
    const float radial = base * layout.robust;

    // Curved triangular body fan (one smooth swept blade, 6 stations).
    {
        const std::vector<glm::vec3> pts(side.bodyStations.begin(),
                                         side.bodyStations.end());
        const std::vector<float> ws(side.bodyWidth.begin(),
                                    side.bodyWidth.end());
        const std::vector<float> ts(side.bodyThickness.begin(),
                                    side.bodyThickness.end());
        out.push_back(sweptChain(
            pts, ws, ts, glm::vec3(0.0f, 0.0f, -1.0f), bone,
            0.0020f * base, ShoulderPart::ScapularBody,
            CharacterMaterialStyle::Bone, AnatomicalLayer::Bone, 2.35f, 0.55f));
    }

    // Medial border ridge (superior angle through inferior angle).
    {
        const std::vector<glm::vec3> pts = {
            side.superiorAngle, side.medialBorderSuperior,
            side.medialBorderMid, side.medialBorderInferior,
            side.inferiorAngle};
        const std::vector<float> ws = {0.0048f * base, 0.0052f * base,
                                       0.0052f * base, 0.0050f * base,
                                       0.0046f * base};
        const std::vector<float> ts(5, 0.0058f * base * layout.robust);
        out.push_back(sweptChain(
            pts, ws, ts, glm::vec3(0.0f, 0.0f, -1.0f), bone,
            0.0017f * base, ShoulderPart::ScapularBorder,
            CharacterMaterialStyle::Bone, AnatomicalLayer::Bone, 2.1f, 0.7f));
    }

    // Lateral border pillar from glenoid neck to inferior angle.
    {
        const std::vector<glm::vec3> pts = {
            side.lateralBorderSuperior, side.lateralBorderMid,
            side.lateralBorderInferior, side.inferiorAngle};
        const std::vector<float> ws = {0.0088f * base, 0.0076f * base,
                                       0.0060f * base, 0.0048f * base};
        const std::vector<float> ts = {0.0080f * radial, 0.0070f * radial,
                                       0.0060f * radial, 0.0050f * radial};
        out.push_back(sweptChain(
            pts, ws, ts, glm::vec3(0.0f, 0.0f, -1.0f), bone,
            0.0017f * base, ShoulderPart::ScapularBorder,
            CharacterMaterialStyle::Bone, AnatomicalLayer::Bone, 2.1f, 0.7f));
    }

    // Superior border with suprascapular notch region.
    {
        const std::vector<glm::vec3> pts = {
            side.superiorAngle, side.superiorBorderMedial,
            side.superiorBorderMid, side.suprascapularNotch,
            side.superiorBorderLateral, side.coracoidBase};
        const std::vector<float> ws = {0.0052f * base, 0.0050f * base,
                                       0.0046f * base, 0.0038f * base,
                                       0.0044f * base, 0.0050f * base};
        const std::vector<float> ts(6, 0.0052f * base * layout.robust);
        out.push_back(sweptChain(
            pts, ws, ts, glm::vec3(0.0f, 0.0f, -1.0f), bone,
            0.0016f * base, ShoulderPart::ScapularBorder,
            CharacterMaterialStyle::Bone, AnatomicalLayer::Bone, 2.1f, 0.7f));
    }

    // Spine of scapula: posterior crest separating supraspinous and
    // infraspinous fossae.
    {
        const std::vector<glm::vec3> pts = {
            side.spineMedialRoot, side.spineMid, side.spineLateralRoot};
        const std::vector<float> ws = {0.0095f * base, 0.0105f * base,
                                       0.0080f * base};
        const std::vector<float> ts = {0.0070f * base, 0.0085f * base,
                                       0.0065f * base};
        out.push_back(sweptChain(
            pts, ws, ts, glm::vec3(0.0f, 0.0f, -1.0f), bone,
            0.0018f * base, ShoulderPart::ScapularSpine,
            CharacterMaterialStyle::Bone, AnatomicalLayer::Bone, 2.15f, 0.68f));
        if (extraDetail) {
            const glm::vec3 root = glm::mix(
                side.spineMedialRoot, side.spineMid, 0.45f) +
                glm::vec3(0.0f, 0.004f * base, -0.004f * base);
            out.push_back(ellipsoid(
                root, {0.0090f * base, 0.0105f * base, 0.0070f * base},
                glm::quat(1, 0, 0, 0), bone, 0.0014f * base,
                CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
                ShoulderPart::ScapularSpine));
        }
    }

    // Acromion process continuing from the spine.
    {
        const std::vector<glm::vec3> pts(side.acromionStations.begin(),
                                         side.acromionStations.end());
        const std::vector<float> ws(side.acromionWidth.begin(),
                                    side.acromionWidth.end());
        const std::vector<float> ts(side.acromionThickness.begin(),
                                    side.acromionThickness.end());
        out.push_back(sweptChain(
            pts, ws, ts, glm::vec3(0.0f, 1.0f, 0.0f), bone,
            0.0018f * base, ShoulderPart::Acromion,
            CharacterMaterialStyle::Bone, AnatomicalLayer::Bone, 2.25f, 0.7f));
        out.push_back(ellipsoid(
            side.acromialAngle,
            {0.0072f * base, 0.0058f * base, 0.0080f * base},
            glm::quat(1, 0, 0, 0), bone, 0.0014f * base,
            CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
            ShoulderPart::Acromion));
    }

    // Coracoid process: distinct curved 3D process with base and hook tip.
    {
        const std::vector<glm::vec3> pts = {
            side.coracoidBase, side.coracoidBend, side.coracoidTip};
        const std::vector<float> ws = {0.0088f * base, 0.0076f * base,
                                       0.0058f * base};
        const std::vector<float> ts = {0.0088f * base, 0.0076f * base,
                                       0.0058f * base};
        out.push_back(sweptChain(
            pts, ws, ts, glm::vec3(0.0f, 1.0f, 0.0f), bone,
            0.0016f * base, ShoulderPart::Coracoid,
            CharacterMaterialStyle::Bone, AnatomicalLayer::Bone, 2.1f, 0.7f));
        out.push_back(ellipsoid(
            side.coracoidBase,
            {0.0112f * base, 0.0100f * base, 0.0110f * base},
            glm::quat(1, 0, 0, 0), bone, 0.0016f * base,
            CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
            ShoulderPart::CoracoidBase));
        out.push_back(ellipsoid(
            side.coracoidTip,
            {0.0058f * base, 0.0055f * base, 0.0062f * base},
            glm::quat(1, 0, 0, 0), bone, 0.0014f * base,
            CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
            ShoulderPart::CoracoidTip));
    }

    // Concave glenoid block, neck, rims and tubercles; the humeral head
    // centre is the socket centre of curvature and is never moved.
    {
        out.push_back(ellipsoid(
            side.glenoidOuterCenter, side.glenoidOuterRadii,
            side.glenoidRotation, bone, 0.0018f * base,
            CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
            ShoulderPart::GlenoidOuter));
        out.push_back(capsule(
            side.glenoidOuterCenter, side.glenoidNeck,
            0.0130f * radial, 0.0115f * radial, bone, 0.0018f * base,
            CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
            ShoulderPart::GlenoidNeck));
        out.push_back(capsule(
            side.glenoidNeck, side.lateralBorderSuperior,
            0.0105f * radial, 0.0088f * radial, bone, 0.0018f * base,
            CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
            ShoulderPart::GlenoidNeck));

        // Glenoid rim ring contributions (four conservative capsules).
        const std::array<glm::vec3, 4> rim = {
            side.glenoidSuperiorRim, side.glenoidAnteriorRim,
            side.glenoidInferiorRim, side.glenoidPosteriorRim};
        for (size_t i = 0; i < rim.size(); ++i) {
            const glm::vec3& a = rim[i];
            const glm::vec3& b = rim[(i + 1u) % rim.size()];
            out.push_back(capsule(
                a, b, 0.0038f * base, 0.0034f * base, bone,
                0.0012f * base, CharacterMaterialStyle::Bone,
                AnatomicalLayer::Bone, ShoulderPart::GlenoidRim));
        }
        out.push_back(ellipsoid(
            side.supraglenoidTubercle,
            {0.0068f * base, 0.0062f * base, 0.0058f * base},
            glm::quat(1, 0, 0, 0), bone, 0.0014f * base,
            CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
            ShoulderPart::GlenoidTubercle));
        out.push_back(ellipsoid(
            side.infraglenoidTubercle,
            {0.0074f * base, 0.0084f * base, 0.0066f * base},
            glm::quat(1, 0, 0, 0), bone, 0.0014f * base,
            CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
            ShoulderPart::GlenoidTubercle));

        // Concave glenoid cavity: conservative subtractive ellipsoid centred
        // on the unchanged humeral head with a joint-space clearance.
        out.push_back(ellipsoid(
            side.glenoidSocketCenter, side.glenoidCutRadii,
            side.glenoidRotation, bone, 0.0010f * base,
            CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
            ShoulderPart::GlenoidCut, true));

        // Scapular surface cuts: suprascapular notch and shallow fossae.
        out.push_back(ellipsoid(
            side.suprascapularNotch +
                glm::vec3(0.0f, 0.0020f * base, 0.0f),
            {0.0044f * base, 0.0052f * base, 0.0072f * base},
            glm::quat(1, 0, 0, 0), bone, 0.0009f * base,
            CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
            ShoulderPart::SuprascapularNotchCut, true));
        out.push_back(ellipsoid(
            side.subscapularFossaCenter +
                glm::vec3(0.0f, 0.0f, 0.0025f * base),
            {0.0230f * base, 0.0310f * base, 0.0045f * base},
            glm::quat(1, 0, 0, 0), bone, 0.0010f * base,
            CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
            ShoulderPart::SubscapularFossaCut, true));
        out.push_back(ellipsoid(
            side.infraspinousFossaCenter -
                glm::vec3(0.0f, 0.0f, 0.0025f * base),
            {0.0220f * base, 0.0310f * base, 0.0045f * base},
            glm::quat(1, 0, 0, 0), bone, 0.0010f * base,
            CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
            ShoulderPart::InfraspinousFossaCut, true));
        out.push_back(ellipsoid(
            side.supraspinousFossaCenter -
                glm::vec3(0.0f, 0.0f, 0.0022f * base),
            {0.0200f * base, 0.0055f * base, 0.0040f * base},
            glm::quat(1, 0, 0, 0), bone, 0.0009f * base,
            CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
            ShoulderPart::SupraspinousFossaCut, true));
    }

    // Glenoid articular cartilage layer and distinct labrum ring.
    {
        const float cartThick = 0.0007f * base;
        const glm::vec3 cartCenter =
            side.glenoidCenter + side.glenoidNormal * cartThick;
        const std::vector<glm::vec3> cartPts = {
            cartCenter - side.glenoidUp * (0.0120f * base),
            cartCenter,
            cartCenter + side.glenoidUp * (0.0120f * base)};
        const std::vector<float> cartW = {
            0.0060f * base, 0.0100f * base, 0.0070f * base};
        const std::vector<float> cartT(3, cartThick);
        out.push_back(sweptChain(
            cartPts, cartW, cartT, side.glenoidNormal, bone,
            0.0008f * base, ShoulderPart::GlenoidCartilage,
            CharacterMaterialStyle::Cartilage, AnatomicalLayer::Bone,
            2.0f, 0.70f));
        const std::array<glm::vec3, 4> rim = {
            side.glenoidSuperiorRim, side.glenoidAnteriorRim,
            side.glenoidInferiorRim, side.glenoidPosteriorRim};
        for (size_t i = 0; i < rim.size(); ++i) {
            const glm::vec3& a = rim[i] + side.glenoidNormal * (0.0005f * base);
            const glm::vec3& b = rim[(i + 1u) % rim.size()] +
                                 side.glenoidNormal * (0.0005f * base);
            out.push_back(capsule(
                a, b, 0.0030f * base, 0.0028f * base, bone,
                0.0008f * base, CharacterMaterialStyle::Cartilage,
                AnatomicalLayer::Bone, ShoulderPart::GlenoidLabrum));
        }
    }
}

void addShoulderJointSoftTissue(
    std::vector<CharacterPrimitive>& out,
    const CharacterShoulderGirdleLandmarks::Layout& layout,
    const CharacterShoulderGirdleLandmarks::Side& side) {
    const float base = layout.base;
    const CharacterBoneId clav = side.clavicle;
    const CharacterBoneId scap = side.scapula;

    // Sternoclavicular disc and opposing cartilage pads (sternal side pad
    // and clavicular end pad are Scapula-free; Task 06 manubrium/rib geometry
    // remains untouched).
    out.push_back(ellipsoid(
        side.scDiscCenter,
        {0.0068f * base, 0.0105f * base, 0.0090f * base},
        glm::quat(1, 0, 0, 0), clav, 0.0010f * base,
        CharacterMaterialStyle::Cartilage, AnatomicalLayer::Bone,
        ShoulderPart::SternoclavicularDisc));
    const glm::vec3 scPadA = glm::mix(
        side.scManubriumFacet, side.scDiscCenter, 0.25f);
    out.push_back(ellipsoid(
        scPadA, {0.0032f * base, 0.0088f * base, 0.0076f * base},
        glm::quat(1, 0, 0, 0), clav, 0.0010f * base,
        CharacterMaterialStyle::Cartilage, AnatomicalLayer::Bone,
        ShoulderPart::SternoclavicularCartilage));
    out.push_back(ellipsoid(
        side.sternalFacet,
        {0.0032f * base, 0.0085f * base, 0.0072f * base},
        glm::quat(1, 0, 0, 0), clav, 0.0010f * base,
        CharacterMaterialStyle::Cartilage, AnatomicalLayer::Bone,
        ShoulderPart::SternoclavicularCartilage));

    // Acromioclavicular disc and small opposing cartilage caps.
    out.push_back(ellipsoid(
        side.acDiscCenter,
        {0.0042f * base, 0.0064f * base, 0.0072f * base},
        glm::quat(1, 0, 0, 0), clav, 0.0009f * base,
        CharacterMaterialStyle::Cartilage, AnatomicalLayer::Bone,
        ShoulderPart::AcromioclavicularDisc));
    out.push_back(ellipsoid(
        side.acromialFacet,
        {0.0028f * base, 0.0058f * base, 0.0068f * base},
        glm::quat(1, 0, 0, 0), clav, 0.0009f * base,
        CharacterMaterialStyle::Cartilage, AnatomicalLayer::Bone,
        ShoulderPart::AcromioclavicularCartilage));
    out.push_back(ellipsoid(
        side.acromionFacet,
        {0.0028f * base, 0.0060f * base, 0.0070f * base},
        glm::quat(1, 0, 0, 0), scap, 0.0009f * base,
        CharacterMaterialStyle::Cartilage, AnatomicalLayer::Bone,
        ShoulderPart::AcromioclavicularCartilage));
}

}  // namespace

std::vector<CharacterPrimitive> CharacterShoulderGirdleGeometry::build(
    const CharacterSkeleton& skeleton, const CharacterAnatomyProfile& profile) {
    using Layout = CharacterShoulderGirdleLandmarks::Layout;
    const Layout layout = CharacterShoulderGirdleLandmarks::build(skeleton,
                                                                  profile);
    const float detail = std::clamp(profile.anatomyDetail, 0.25f, 1.0f);
    const bool extraDetail = detail >= 0.75f;
    std::vector<CharacterPrimitive> out;
    out.reserve(160);
    for (const auto& side : layout.sides) {
        addClavicle(out, layout, side, extraDetail);
        addScapulaBody(out, layout, side, extraDetail);
        addShoulderJointSoftTissue(out, layout, side);
    }
    return out;
}

bool CharacterShoulderGirdleGeometry::isShoulderGirdlePrimitive(
    const CharacterPrimitive& primitive) {
    if (primitive.layer != AnatomicalLayer::Bone) return false;
    return primitive.bone == CharacterBoneId::LeftClavicle ||
           primitive.bone == CharacterBoneId::RightClavicle ||
           primitive.bone == CharacterBoneId::LeftScapula ||
           primitive.bone == CharacterBoneId::RightScapula;
}

bool CharacterShoulderGirdleGeometry::isClaviclePrimitive(
    const CharacterPrimitive& primitive) {
    return primitive.layer == AnatomicalLayer::Bone &&
           (primitive.bone == CharacterBoneId::LeftClavicle ||
            primitive.bone == CharacterBoneId::RightClavicle);
}

bool CharacterShoulderGirdleGeometry::isScapulaPrimitive(
    const CharacterPrimitive& primitive) {
    return primitive.layer == AnatomicalLayer::Bone &&
           (primitive.bone == CharacterBoneId::LeftScapula ||
            primitive.bone == CharacterBoneId::RightScapula);
}

bool CharacterShoulderGirdleGeometry::isAcromionPart(
    const CharacterPrimitive& primitive) {
    return primitive.surfaceSubId ==
           static_cast<uint32_t>(ShoulderPart::Acromion);
}

bool CharacterShoulderGirdleGeometry::isCoracoidPart(
    const CharacterPrimitive& primitive) {
    switch (static_cast<ShoulderPart>(primitive.surfaceSubId)) {
        case ShoulderPart::Coracoid:
        case ShoulderPart::CoracoidBase:
        case ShoulderPart::CoracoidTip:
            return true;
        default:
            return false;
    }
}

bool CharacterShoulderGirdleGeometry::isGlenoidPart(
    const CharacterPrimitive& primitive) {
    switch (static_cast<ShoulderPart>(primitive.surfaceSubId)) {
        case ShoulderPart::GlenoidOuter:
        case ShoulderPart::GlenoidCut:
        case ShoulderPart::GlenoidRim:
        case ShoulderPart::GlenoidTubercle:
        case ShoulderPart::GlenoidNeck:
        case ShoulderPart::GlenoidCartilage:
        case ShoulderPart::GlenoidLabrum:
            return true;
        default:
            return false;
    }
}

bool CharacterShoulderGirdleGeometry::isGlenoidSoftTissuePart(
    const CharacterPrimitive& primitive) {
    if (primitive.layer != AnatomicalLayer::Bone ||
        !characterBoneIsShoulderGirdleBone(primitive.bone))
        return false;
    return primitive.surfaceSubId ==
               static_cast<uint32_t>(ShoulderPart::GlenoidCartilage) ||
           primitive.surfaceSubId ==
               static_cast<uint32_t>(ShoulderPart::GlenoidLabrum);
}

bool CharacterShoulderGirdleGeometry::isJointSoftTissuePart(
    const CharacterPrimitive& primitive) {
    if (primitive.layer != AnatomicalLayer::Bone ||
        !characterBoneIsShoulderGirdleBone(primitive.bone))
        return false;
    switch (static_cast<ShoulderPart>(primitive.surfaceSubId)) {
        case ShoulderPart::SternoclavicularDisc:
        case ShoulderPart::SternoclavicularCartilage:
        case ShoulderPart::SternoclavicularCostal:
        case ShoulderPart::AcromioclavicularDisc:
        case ShoulderPart::AcromioclavicularCartilage:
        case ShoulderPart::GlenoidCartilage:
        case ShoulderPart::GlenoidLabrum:
            return true;
        default:
            return false;
    }
}
