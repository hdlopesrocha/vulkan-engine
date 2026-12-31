#include "src/geometry/character/CharacterThoracicCageGeometry.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

#include <glm/gtc/constants.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtx/quaternion.hpp>

#include "src/core/character/CharacterBoneId.hpp"
#include "src/core/character/CharacterRegion.hpp"
#include "src/core/character/CharacterThoracicCageLandmarks.hpp"
#include "src/geometry/character/CharacterMaterialStyle.hpp"
#include "src/geometry/character/CharacterSurfaceGroup.hpp"

namespace {

constexpr float kPi = glm::pi<float>();

glm::quat rotationFromYTo(const glm::vec3& dir) {
    const float len = glm::length(dir);
    if (len < 1.0e-8f) return glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    return glm::normalize(glm::rotation(glm::vec3(0.0f, 1.0f, 0.0f), dir / len));
}

CharacterPrimitive basePrimitive(CharacterPrimitiveKind kind,
                                 const glm::vec3& center,
                                 const glm::vec3& radii,
                                 const glm::quat& rot, CharacterBoneId bone,
                                 CharacterMaterialStyle style,
                                 AnatomicalLayer layer, float blend) {
    CharacterPrimitive p;
    p.kind = kind;
    p.center = center;
    p.radii = radii;
    p.rotation = rot;
    p.style = style;
    p.layer = layer;
    p.bone = bone;
    p.region = characterRegionForBone(bone);
    p.blendRadius = blend;
    p.surfaceGroup = CharacterSurfaceGroupId::bone(
        static_cast<uint32_t>(bone));
    return p;
}

CharacterPrimitive ellipsoid(const glm::vec3& center, const glm::vec3& radii,
                             const glm::quat& rot, CharacterBoneId bone,
                             float blend = 0.0015f,
                             CharacterMaterialStyle style =
                                 CharacterMaterialStyle::Bone,
                             AnatomicalLayer layer = AnatomicalLayer::Bone,
                             bool subtractive = false) {
    CharacterPrimitive p = basePrimitive(
        CharacterPrimitiveKind::Ellipsoid, center, radii, rot, bone, style,
        layer, blend);
    p.subtractive = subtractive;
    return p;
}

CharacterPrimitive roundedBox(const glm::vec3& center,
                              const glm::vec3& halfExtents, float bevel,
                              const glm::quat& rot, CharacterBoneId bone,
                              float blend = 0.0015f,
                              CharacterMaterialStyle style =
                                  CharacterMaterialStyle::Bone,
                              AnatomicalLayer layer = AnatomicalLayer::Bone,
                              bool subtractive = false) {
    CharacterPrimitive p = basePrimitive(
        CharacterPrimitiveKind::RoundedBox, center, halfExtents, rot, bone,
        style, layer, blend);
    p.bevel = std::max(0.00015f,
                       std::min(bevel, std::min(halfExtents.x,
                                                std::min(halfExtents.y,
                                                         halfExtents.z)) *
                                                0.9f));
    p.subtractive = subtractive;
    return p;
}

CharacterPrimitive capsule(const glm::vec3& a, const glm::vec3& b, float ra,
                           float rb, CharacterBoneId bone,
                           float blend = 0.0010f,
                           CharacterMaterialStyle style =
                               CharacterMaterialStyle::Bone,
                           AnatomicalLayer layer = AnatomicalLayer::Bone) {
    const glm::vec3 d = b - a;
    const float len = glm::length(d);
    return basePrimitive(
        CharacterPrimitiveKind::TaperedCapsule, 0.5f * (a + b),
        glm::vec3(std::max(ra, 0.00045f), std::max(rb, 0.00045f),
                  std::max(len * 0.5f, 0.0008f)),
        rotationFromYTo(d), bone, style, layer, blend);
}

CharacterPrimitive sweptTube(
    const std::vector<glm::vec3>& points, const std::vector<float>& widths,
    const std::vector<float>& thicknesses,
    const std::vector<glm::vec3>& normals, CharacterBoneId bone,
    CharacterMaterialStyle style, float blend, float power, float capScale) {
    CharacterPrimitive p = basePrimitive(
        CharacterPrimitiveKind::SweptTube, glm::vec3(0.0f),
        glm::vec3(0.005f, 0.005f, 0.05f), glm::quat(1.0f, 0.0f, 0.0f, 0.0f),
        bone, style, AnatomicalLayer::Bone, blend);
    p.profilePower = power;
    p.sweepCapScale = capScale;
    const size_t n = points.size();
    glm::vec3 center(0.0f);
    for (const glm::vec3& q : points) center += q;
    if (n > 0u) center /= static_cast<float>(n);
    p.center = center;
    p.sweep.reserve(n);
    float meanW = 0.0f, meanT = 0.0f, halfLen = 0.0f;
    for (size_t i = 0; i < n; ++i) {
        const glm::vec3 prev = points[i > 0u ? i - 1u : i];
        const glm::vec3 next = points[i + 1u < n ? i + 1u : i];
        const glm::vec3 tangent = next - prev;
        glm::vec3 normal = normals[i];
        if (glm::length(normal) < 1.0e-5f) {
            normal = std::abs(tangent.y) < 0.8f ? glm::vec3(0.0f, 1.0f, 0.0f)
                                                 : glm::vec3(1.0f, 0.0f, 0.0f);
        }
        CharacterSweepSample sample;
        sample.position = points[i] - center;
        sample.radii = glm::vec2(std::max(widths[i], 0.0005f),
                                 std::max(thicknesses[i], 0.0005f));
        sample.normal = normal;
        p.sweep.push_back(sample);
        meanW += widths[i];
        meanT += thicknesses[i];
        if (i > 0u) halfLen += 0.5f * glm::length(points[i] - points[i - 1u]);
    }
    const float inv = n > 0u ? 1.0f / static_cast<float>(n) : 0.0f;
    p.radii = glm::vec3(std::max(meanW * inv, 0.0005f),
                        std::max(meanT * inv, 0.0005f),
                        std::max(halfLen, 0.004f));
    return p;
}

void addRib(std::vector<CharacterPrimitive>& out,
            const CharacterThoracicCageLandmarks::Layout& layout,
            const CharacterThoracicCageLandmarks::RibShape& rib,
            bool extraDetail, bool mediumDetail) {
    const float scale = layout.ribScale;
    const CharacterBoneId b = rib.bone;
    const int li = rib.level - 1;
    const auto& lev = layout.levels[static_cast<size_t>(li)];
    // Head bulb and articular facet contact at the Task 05 costal facet.
    out.push_back(ellipsoid(
        rib.headCenter, {0.0046f * scale, 0.0054f * scale, 0.0042f * scale},
        rotationFromYTo(rib.facetContact - rib.headCenter), b, 0.0010f));
    const glm::vec3 facetCenter =
        glm::mix(rib.facetContact, rib.headCenter, 0.12f);
    out.push_back(ellipsoid(
        facetCenter, {0.0031f * scale, 0.0037f * scale, 0.0023f * scale},
        lev.rotation, b, 0.0008f));
    // Neck from the head to the tubercle / posterior shaft root.
    out.push_back(capsule(
        rib.headCenter, rib.tubercle, 0.0036f * scale, 0.0040f * scale, b,
        0.0010f));
    // Tubercle, contacting the transverse process at T1-T10.
    const float tubercleScale = rib.level <= 10 ? 1.0f : 0.68f;
    out.push_back(ellipsoid(
        rib.tubercle,
        {0.0037f * scale * tubercleScale, 0.0032f * scale * tubercleScale,
         0.0040f * scale * tubercleScale},
        lev.rotation, b, 0.0009f));

    // Shaft: Catmull-Rom curve represented as a chain of short two-station
    // swept tubes. Each segment has constant cross-section radii and one
    // constant normal for both stations, so the conservative swept-tube
    // metric has no cross-section twist and stays 1-Lipschitz in the far
    // field while retaining the flattened rib cross-section orientation.
    const float chestZ = 0.0f;
    const int shaftStations = extraDetail ? 8 : (mediumDetail ? 6 : 4);
    std::array<glm::vec3, 8> shaftPts{};
    for (int k = 0; k < shaftStations; ++k) {
        const float t = shaftStations > 1
            ? static_cast<float>(k) / static_cast<float>(shaftStations - 1)
            : 0.0f;
        shaftPts[static_cast<size_t>(k)] =
            CharacterThoracicCageLandmarks::sampleShaft(rib, t);
    }
    for (int k = 0; k + 1 < shaftStations; ++k) {
        const glm::vec3 segA = shaftPts[static_cast<size_t>(k)];
        const glm::vec3 segB = shaftPts[static_cast<size_t>(k + 1)];
        const glm::vec3 mid = 0.5f * (segA + segB);
        glm::vec3 segNormal(0.0f, 1.0f, 0.0f);
        if (rib.level != 1) {
            glm::vec3 radial(mid.x, 0.0f, mid.z - chestZ);
            const float rl = glm::length(radial);
            segNormal = rl > 1.0e-5f ? radial / rl
                                     : glm::vec3(1.0f, 0.0f, 0.0f);
        }
        const std::vector<glm::vec3> pts = {segA, segB};
        const std::vector<float> widths = {
            std::max(rib.height, 0.0010f), std::max(rib.height, 0.0010f)};
        const std::vector<float> thickness = {
            std::max(rib.thickness, 0.0008f),
            std::max(rib.thickness, 0.0008f)};
        const std::vector<glm::vec3> normals = {segNormal, segNormal};
        out.push_back(sweptTube(pts, widths, thickness, normals, b,
                                CharacterMaterialStyle::Bone, 0.0010f, 2.0f,
                                1.0f));
    }
    // Anterior extremity cap / costochondral contact.
    const float endScale = rib.level <= 10 ? 1.0f : 0.78f;
    out.push_back(ellipsoid(
        rib.anteriorEnd,
        {0.0038f * scale * endScale, 0.0048f * scale * endScale,
         0.0036f * scale * endScale},
        lev.rotation, b, 0.0009f));
    // Costal groove inferior-internal crest on ribs 3-10.
    if (rib.hasCostalGroove && mediumDetail) {
        const glm::vec3 pa = CharacterThoracicCageLandmarks::sampleShaft(rib, 0.30f);
        const glm::vec3 pb = CharacterThoracicCageLandmarks::sampleShaft(rib, 0.68f);
        const glm::vec3 down(0.0f, -0.38f * rib.height, 0.0f);
        glm::vec3 inward = glm::normalize(glm::vec3(pa.x, 0.0f, pa.z - chestZ));
        const glm::vec3 offset =
            down - inward * (0.28f * rib.thickness);
        out.push_back(capsule(
            pa + offset, pb + offset, 0.0011f * scale, 0.00085f * scale, b,
            0.0006f));
    }
    // Costal cartilage (true ribs 1-7 to sternal notches; false ribs 8-10 to
    // the parent costal cartilage; none on floating ribs 11-12).
    if (rib.cartilageCount >= 4) {
        const int cStations = extraDetail ? 5 : (mediumDetail ? 4 : 3);
        const float cScale = layout.ribScale;
        const bool trueRib = rib.level <= 7;
        const float widthBase = (trueRib ? 0.0048f : 0.0043f) * cScale;
        const float thickBase = (trueRib ? 0.0037f : 0.0033f) * cScale;
        std::vector<glm::vec3> cpts;
        std::vector<float> cwidths;
        std::vector<float> cthick;
        std::vector<glm::vec3> cnormals;
        cpts.reserve(static_cast<size_t>(cStations));
        cwidths.reserve(static_cast<size_t>(cStations));
        cthick.reserve(static_cast<size_t>(cStations));
        cnormals.reserve(static_cast<size_t>(cStations));
        for (int k = 0; k < cStations; ++k) {
            const float t = cStations > 1
                ? static_cast<float>(k) / static_cast<float>(cStations - 1)
                : 0.0f;
            const glm::vec3 p = CharacterThoracicCageLandmarks::sampleCartilage(rib, t);
            cpts.push_back(p);
            cwidths.push_back(widthBase);
            cthick.push_back(thickBase);
            cnormals.push_back(glm::vec3(0.0f, 0.25f, 1.0f));
        }
        out.push_back(sweptTube(cpts, cwidths, cthick, cnormals, b,
                                CharacterMaterialStyle::Cartilage, 0.0012f,
                                2.0f, 0.86f));
    }
}

void addSternum(std::vector<CharacterPrimitive>& out,
                const CharacterThoracicCageLandmarks::Layout& layout,
                const CharacterSkeleton& skeleton,
                const CharacterAnatomyProfile& profile,
                bool extraDetail, bool mediumDetail) {
    (void)skeleton;
    (void)profile;
    const CharacterBoneId b = CharacterBoneId::Sternum;
    const float base = layout.base;
    const float length = layout.lengthScale;
    const float z = layout.sternumZ;
    const float halfZ = 0.0090f * base;
    const float robust = std::clamp(profile.skeletal.robusticity, 0.8f, 1.2f);

    // ── Manubrium: broad superior shield, jugular and clavicular notches ──
    const float mTop = layout.manubriumTop;
    const float mBottom = layout.manubriumBottom;
    const float mHalfH = 0.5f * (mTop - mBottom);
    const glm::vec3 mCenter(0.0f, 0.5f * (mTop + mBottom), z);
    const glm::quat mRot = glm::angleAxis(0.08f, glm::vec3(1, 0, 0));
    out.push_back(roundedBox(
        mCenter, {layout.manubriumHalfW, mHalfH, halfZ},
        0.0060f * base, mRot, b, 0.0020f));
    out.push_back(ellipsoid(
        glm::vec3(0.0f, mTop - 0.014f * length, z + 0.001f * base),
        {layout.manubriumHalfW * 0.88f, 0.017f * length, halfZ * 1.12f},
        mRot, b, 0.0018f));
    // Subclavian / first costal notch facets on the manubrium margins.
    for (int side = -1; side <= 1; side += 2) {
        const float sx = static_cast<float>(side);
        out.push_back(ellipsoid(
            {sx * (layout.manubriumHalfW + 0.0012f * base),
             layout.notchY[0] + 0.001f * base, z + 0.0030f * base},
            {0.0050f * base, 0.0062f * base, 0.0054f * base},
            glm::quat(1, 0, 0, 0), b, 0.0012f));
    }
    // Subtractive jugular notch (top centre) and bilateral clavicular
    // notches (superolateral corners), 3 cuts within the 8-cut domain budget.
    out.push_back(ellipsoid(
        {0.0f, mTop + 0.0030f * length, z},
        {0.0100f * base, 0.0062f * length, halfZ * 1.2f},
        glm::quat(1, 0, 0, 0), b, 0.0006f, CharacterMaterialStyle::Bone,
        AnatomicalLayer::Bone, true));
    for (int side = -1; side <= 1; side += 2) {
        const float sx = static_cast<float>(side);
        out.push_back(ellipsoid(
            {sx * (layout.manubriumHalfW - 0.0025f * base),
             mTop - 0.0035f * length, z - 0.0005f * base},
            {0.0056f * base, 0.0058f * length, halfZ * 1.15f},
            glm::quat(1, 0, 0, 0), b, 0.0006f, CharacterMaterialStyle::Bone,
            AnatomicalLayer::Bone, true));
    }

    // ── Manubriosternal junction: distinct fibrocartilage disc ───────────
    const float angleMid = layout.manubriumBottom - 0.0020f * length;
    out.push_back(ellipsoid(
        {0.0f, angleMid, z + 0.0008f * base},
        {layout.manubriumHalfW * 0.84f, 0.0035f * length,
         0.0066f * base},
        glm::quat(1, 0, 0, 0), b, 0.0010f, CharacterMaterialStyle::Cartilage));

    // ── Body: four fused sternebrae with subtle waist constrictions ──────
    const float bodyTopY = layout.bodyTop;
    const float bodyBottomY = layout.bodyBottom;
    const float bodySpan = bodyTopY - bodyBottomY;
    const std::array<float, 4> widthFr = {0.92f, 1.00f, 1.02f, 0.95f};
    const std::array<float, 4> depthFr = {0.94f, 1.00f, 1.02f, 0.95f};
    for (int seg = 0; seg < 4; ++seg) {
        const float segH = bodySpan / 4.0f;
        const float cy = bodyTopY -
            (static_cast<float>(seg) + 0.5f) * segH;
        const float cx = 0.0f;
        const float cz = z + (seg == 0 ? 0.0f : 0.0006f * base);
        const glm::quat rot = glm::angleAxis(0.045f, glm::vec3(1, 0, 0));
        out.push_back(roundedBox(
            {cx, cy, cz},
            {layout.bodyHalfW * widthFr[static_cast<size_t>(seg)],
             segH * 0.52f,
             halfZ * depthFr[static_cast<size_t>(seg)] * (0.96f + 0.04f * robust)},
            0.0040f * base, rot, b, 0.0018f));
        if (extraDetail && seg > 0) {
            // Subtle transverse fusion ridge between sternebrae.
            out.push_back(ellipsoid(
                {0.0f, bodyTopY - static_cast<float>(seg) * segH,
                 z + halfZ * 0.88f},
                {layout.bodyHalfW * 0.80f, 0.0016f * length,
                 0.0022f * base},
                rot, b, 0.0008f));
        }
    }
    // Lateral costal notch facets for ribs 2-7 (rib 1 is on manubrium).
    for (int i = 1; i <= 6; ++i) {
        for (int side = -1; side <= 1; side += 2) {
            const float sx = static_cast<float>(side);
            const float halfW = i == 1 ? layout.manubriumHalfW
                                       : layout.bodyHalfW;
            out.push_back(ellipsoid(
                {sx * (halfW + 0.0012f * base),
                 layout.notchY[static_cast<size_t>(i)],
                 z + 0.0036f * base},
                {0.0046f * base, 0.0058f * base, 0.0050f * base},
                glm::quat(1, 0, 0, 0), b, 0.0011f));
        }
    }

    // ── Xiphisternal junction disc ───────────────────────────────────────
    out.push_back(ellipsoid(
        {0.0f, bodyBottomY, z + 0.0005f * base},
        {layout.bodyHalfW * 0.62f, 0.0034f * length, 0.0058f * base},
        glm::quat(1, 0, 0, 0), b, 0.0010f, CharacterMaterialStyle::Cartilage));

    // ── Xiphoid process: tapered, flattened, variable length/tilt ────────
    const glm::vec3 xBase(layout.asymmetry * 0.0018f * base,
                          bodyBottomY - 0.0005f * length, z - 0.0005f * base);
    const glm::vec3 xTip = layout.xiphoidTipPoint;
    const glm::vec3 xMid = glm::mix(xBase, xTip, 0.5f) +
        glm::vec3(0.0f, 0.0f, 0.0015f * base);
    std::vector<glm::vec3> xp = {xBase, xMid, xTip};
    std::vector<float> xw = {
        0.0062f * base, 0.0054f * base, 0.0022f * base};
    std::vector<float> xt = {
        0.0027f * base, 0.0024f * base, 0.0014f * base};
    std::vector<glm::vec3> xn = {
        glm::vec3(0.0f, 0.0f, 1.0f), glm::vec3(0.0f, 0.0f, 1.0f),
        glm::vec3(0.0f, 0.0f, 1.0f)};
    if (!mediumDetail) {
        xp = {xBase, xTip};
        xw = {0.0062f * base, 0.0022f * base};
        xt = {0.0027f * base, 0.0014f * base};
        xn = {glm::vec3(0.0f, 0.0f, 1.0f), glm::vec3(0.0f, 0.0f, 1.0f)};
    }
    out.push_back(sweptTube(xp, xw, xt, xn, b, CharacterMaterialStyle::Bone,
                            0.0010f, 2.0f, 0.82f));
}

}  // namespace

std::vector<CharacterPrimitive> CharacterThoracicCageGeometry::build(
    const CharacterSkeleton& skeleton,
    const CharacterAnatomyProfile& profile) {
    using Layout = CharacterThoracicCageLandmarks::Layout;
    using RibShape = CharacterThoracicCageLandmarks::RibShape;
    const Layout layout = CharacterThoracicCageLandmarks::build(skeleton,
                                                                 profile);
    const float detail = std::clamp(profile.anatomyDetail, 0.25f, 1.0f);
    const bool extraDetail = detail >= 0.75f;
    const bool mediumDetail = detail >= 0.50f;
    std::vector<CharacterPrimitive> out;
    out.reserve(260);

    for (int side = 0; side < 2; ++side) {
        const bool left = side == 0;
        for (int level = 1; level <= 12; ++level) {
            const RibShape& rib = CharacterThoracicCageLandmarks::ribShape(
                layout, level, left);
            addRib(out, layout, rib, extraDetail, mediumDetail);
        }
    }
    addSternum(out, layout, skeleton, profile, extraDetail, mediumDetail);

    // Legacy upper/lower rib grouping anchors retain small interior cores at
    // their calibrated rest positions (bone-ID coverage compatibility).
    const auto& restWorld = skeleton.restWorld();
    for (CharacterBoneId b : {CharacterBoneId::LeftRibsUpper,
                              CharacterBoneId::LeftRibsLower,
                              CharacterBoneId::RightRibsUpper,
                              CharacterBoneId::RightRibsLower}) {
        const glm::vec3 p(restWorld[static_cast<size_t>(b)][3]);
        out.push_back(ellipsoid(
            p, {0.006f * layout.base, 0.006f * layout.base,
                0.008f * layout.base},
            glm::quat(1, 0, 0, 0), b, 0.0010f));
    }
    return out;
}

bool CharacterThoracicCageGeometry::isThoracicCagePrimitive(
    const CharacterPrimitive& primitive) {
    return primitive.layer == AnatomicalLayer::Bone &&
           (characterBoneIsRib(primitive.bone) ||
            primitive.bone == CharacterBoneId::Sternum);
}

// ── Deterministic respiratory deformation ────────────────────────────────
namespace {

struct RespIrState {
    glm::vec3 sternumPivot{0.0f};
    glm::quat sternumRot{1.0f, 0.0f, 0.0f, 0.0f};
    glm::vec3 sternumTrans{0.0f};
    float base = 1.0f;
    float lengthScale = 1.0f;
};

RespIrState respirationState(
    const CharacterThoracicCageLandmarks::Layout& layout, float excursion) {
    RespIrState s;
    s.base = layout.base;
    s.lengthScale = layout.lengthScale;
    s.sternumPivot = {0.0f, layout.manubriumBottom, layout.sternumZ};
    const float deg = 1.25f * excursion;
    s.sternumRot = glm::angleAxis(glm::radians(deg), glm::vec3(1, 0, 0));
    s.sternumTrans = {0.0f, 0.0012f * excursion * layout.base,
                      0.0028f * excursion * layout.depthScale};
    return s;
}

float ribPivotWeightPump(int level) {
    static const float w[13] = {0.0f, 1.0f, 1.0f, 0.95f, 0.90f, 0.85f,
                                0.80f, 0.70f, 0.55f, 0.45f, 0.35f, 0.22f,
                                0.15f};
    const int l = std::clamp(level, 1, 12);
    return w[l];
}

float ribPivotWeightBucket(int level) {
    static const float w[13] = {0.0f, 0.25f, 0.35f, 0.50f, 0.65f, 0.80f,
                                0.90f, 0.95f, 1.00f, 1.00f, 0.95f, 0.55f,
                                0.35f};
    const int l = std::clamp(level, 1, 12);
    return w[l];
}

glm::quat ribRotation(int level, int side, float excursion) {
    const float pumpDeg = 3.2f * ribPivotWeightPump(level) * excursion;
    const float bucketDeg = 2.4f * ribPivotWeightBucket(level) * excursion;
    const glm::quat qPump = glm::angleAxis(
        glm::radians(-pumpDeg), glm::vec3(1, 0, 0));
    const glm::quat qBucket = glm::angleAxis(
        glm::radians(static_cast<float>(side) * bucketDeg),
        glm::vec3(0, 0, 1));
    return glm::normalize(qBucket * qPump);
}

glm::vec3 deformRibPoint(const CharacterThoracicCageLandmarks::RibShape& rib,
                         const glm::vec3& point, float excursion) {
    const glm::quat q = ribRotation(rib.level, rib.side, excursion);
    return rib.pivot + q * (point - rib.pivot);
}

glm::vec3 deformSternumPoint(const RespIrState& state, const glm::vec3& point) {
    return state.sternumPivot +
           state.sternumRot * (point - state.sternumPivot) +
           state.sternumTrans;
}

glm::vec3 deformCartilagePoint(
    const CharacterThoracicCageLandmarks::Layout& layout,
    const CharacterThoracicCageLandmarks::RibShape& rib,
    const glm::vec3& point, float excursion, int depth = 0) {
    using RibShape = CharacterThoracicCageLandmarks::RibShape;
    const RespIrState state = respirationState(layout, excursion);
    const glm::vec3 ribP = deformRibPoint(rib, point, excursion);
    if (rib.level <= 7) {
        const glm::vec3 start = rib.cartilage[0];
        const glm::vec3 end = rib.cartilage[3];
        const glm::vec3 span = start - end;
        const float l2 = glm::dot(span, span);
        const float w = l2 > 1.0e-10f
            ? std::clamp(glm::dot(point - end, span) / l2, 0.0f, 1.0f)
            : 1.0f;
        const glm::vec3 sternP = deformSternumPoint(state, point);
        return glm::mix(sternP, ribP, w);
    }
    if (rib.level <= 10 && rib.parentLevel >= 1 && depth < 4) {
        const RibShape parent =
            CharacterThoracicCageLandmarks::ribShape(layout, rib.parentLevel,
                                                     rib.left);
        const glm::vec3 attach = rib.cartilageAttach;
        const glm::vec3 start = rib.cartilage[0];
        const glm::vec3 span = start - attach;
        const float l2 = glm::dot(span, span);
        const float w = l2 > 1.0e-10f
            ? std::clamp(glm::dot(point - attach, span) / l2, 0.0f, 1.0f)
            : 1.0f;
        const glm::vec3 parentDeformed = deformCartilagePoint(
            layout, parent, attach, excursion, depth + 1);
        const glm::vec3 attachDisplacement = parentDeformed - attach;
        const glm::vec3 p = point + w * (ribP - point) +
                            (1.0f - w) * attachDisplacement;
        return p;
    }
    return ribP;
}

glm::vec3 deformRibCagePoint(
    const CharacterThoracicCageLandmarks::Layout& layout,
    const CharacterThoracicCageLandmarks::RibShape& rib,
    bool cartilage, const glm::vec3& point, float excursion) {
    if (cartilage)
        return deformCartilagePoint(layout, rib, point, excursion);
    return deformRibPoint(rib, point, excursion);
}

}  // namespace

void CharacterThoracicCageGeometry::applyRespiration(
    CharacterPrimitive& p, const CharacterSkeleton& skeleton,
    const CharacterAnatomyProfile& profile, float excursion) {
    if (!std::isfinite(excursion)) return;
    const float r = std::clamp(excursion, -1.0f, 1.0f);
    if (std::abs(r) < 1.0e-7f) return;
    if (!isThoracicCagePrimitive(p)) return;

    const auto layout = CharacterThoracicCageLandmarks::build(skeleton,
                                                              profile);
    if (p.bone == CharacterBoneId::Sternum) {
        const RespIrState state = respirationState(layout, r);
        p.center = deformSternumPoint(state, p.center);
        p.rotation = glm::normalize(state.sternumRot * p.rotation);
        return;
    }
    const int level = characterRibNumber(p.bone);
    const bool left = characterRibSide(p.bone) > 0;
    if (level < 1) return;
    const auto rib = CharacterThoracicCageLandmarks::ribShape(layout, level,
                                                              left);
    const bool cartilage = p.style == CharacterMaterialStyle::Cartilage;
    if (p.kind == CharacterPrimitiveKind::SweptTube && !p.sweep.empty()) {
        if (!cartilage) {
            // Osseous rib primitives rotate rigidly around the
            // costovertebral pivot.
            const glm::quat q = ribRotation(rib.level, rib.side, r);
            p.center = rib.pivot + q * (p.center - rib.pivot);
            p.rotation = glm::normalize(q * p.rotation);
            return;
        }
        // Costal cartilage: each sample blends the rib-attached and
        // sternum/parent-costal-margin deformation endpoints.
        const glm::quat qR = ribRotation(rib.level, rib.side, r);
        glm::vec3 newCenter(0.0f);
        std::vector<glm::vec3> worldSamples;
        worldSamples.reserve(p.sweep.size());
        for (const CharacterSweepSample& s : p.sweep) {
            const glm::vec3 world = p.center + p.rotation * s.position;
            const glm::vec3 deformed =
                deformRibCagePoint(layout, rib, true, world, r);
            worldSamples.push_back(deformed);
            newCenter += deformed;
        }
        newCenter /= static_cast<float>(worldSamples.size());
        const glm::quat invRot = glm::conjugate(glm::normalize(p.rotation));
        float halfLen = 0.0f;
        for (size_t i = 0; i < worldSamples.size(); ++i) {
            p.sweep[i].position = invRot * (worldSamples[i] - newCenter);
            if (i > 0u)
                halfLen += 0.5f * glm::length(worldSamples[i] -
                                              worldSamples[i - 1u]);
            p.sweep[i].normal =
                glm::normalize(qR * p.sweep[i].normal);
        }
        p.center = newCenter;
        p.radii.z = std::max(halfLen, 0.004f);
        return;
    }
    // Non-swept rib primitives (head/neck/tubercle/cap/groove) rotate rigidly
    // with their rib.
    if (!cartilage) {
        const glm::quat q = ribRotation(rib.level, rib.side, r);
        p.center = rib.pivot + q * (p.center - rib.pivot);
        p.rotation = glm::normalize(q * p.rotation);
        return;
    }
    const glm::vec3 world = p.center;
    p.center = deformRibCagePoint(layout, rib, true, world, r);
}
