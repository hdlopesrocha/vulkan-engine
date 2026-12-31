#include "src/geometry/character/CharacterVertebralColumnGeometry.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

#include <glm/gtc/constants.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtx/quaternion.hpp>
#include <glm/gtx/norm.hpp>

#include "src/core/character/CharacterBoneId.hpp"
#include "src/core/character/CharacterRegion.hpp"
#include "src/geometry/character/CharacterMaterialStyle.hpp"
#include "src/geometry/character/CharacterSurfaceGroup.hpp"

namespace {

constexpr float kPi = glm::pi<float>();

glm::quat rotationFromYTo(const glm::vec3& dir) {
    const float len = glm::length(dir);
    if (len < 1.0e-8f) return glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    return glm::normalize(glm::rotation(glm::vec3(0.0f, 1.0f, 0.0f), dir / len));
}

struct LevelFrame {
    glm::vec3 center{0.0f};
    glm::vec3 x{1.0f, 0.0f, 0.0f};  // anatomical left/lateral (+x)
    glm::vec3 y{0.0f, 1.0f, 0.0f};  // superior along the column
    glm::vec3 z{0.0f, 0.0f, 1.0f};  // anterior
    glm::quat q{1.0f, 0.0f, 0.0f, 0.0f};

    glm::vec3 local(float lx, float ly, float lz) const {
        return center + x * lx + y * ly + z * lz;
    }
};

LevelFrame makeFrame(const glm::vec3& center, const glm::vec3& upHint) {
    LevelFrame f;
    f.center = center;
    glm::vec3 y = upHint;
    if (glm::length(y) < 1.0e-6f) y = glm::vec3(0.0f, 1.0f, 0.0f);
    y = glm::normalize(y);
    glm::vec3 z(0.0f, 0.0f, 1.0f);
    z -= y * glm::dot(z, y);
    if (glm::length(z) < 1.0e-4f) {
        z = glm::vec3(1.0f, 0.0f, 0.0f);
        z -= y * glm::dot(z, y);
    }
    z = glm::normalize(z);
    glm::vec3 x = glm::normalize(glm::cross(y, z));
    f.x = x;
    f.y = y;
    f.z = z;
    f.q = glm::normalize(glm::quat_cast(glm::mat3(x, y, z)));
    return f;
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
    p.surfaceGroup = CharacterSurfaceGroupId::bone(static_cast<uint32_t>(bone));
    return p;
}

CharacterPrimitive vertebralEllipsoid(
    const glm::vec3& center, const glm::vec3& radii, const glm::quat& rot,
    CharacterBoneId bone, float blend = 0.0015f,
    CharacterMaterialStyle style = CharacterMaterialStyle::Bone,
    AnatomicalLayer layer = AnatomicalLayer::Bone, bool subtractive = false) {
    CharacterPrimitive p = basePrimitive(CharacterPrimitiveKind::Ellipsoid,
                                         center, radii, rot, bone, style,
                                         layer, blend);
    p.subtractive = subtractive;
    return p;
}

CharacterPrimitive vertebralBox(
    const glm::vec3& center, const glm::vec3& halfExtents, float bevel,
    const glm::quat& rot, CharacterBoneId bone, float blend = 0.0015f,
    CharacterMaterialStyle style = CharacterMaterialStyle::Bone,
    AnatomicalLayer layer = AnatomicalLayer::Bone, bool subtractive = false) {
    CharacterPrimitive p = basePrimitive(CharacterPrimitiveKind::RoundedBox,
                                         center, halfExtents, rot, bone, style,
                                         layer, blend);
    p.bevel = std::max(0.00015f,
                       std::min(bevel,
                                std::min(halfExtents.x,
                                         std::min(halfExtents.y,
                                                  halfExtents.z)) * 0.9f));
    p.subtractive = subtractive;
    return p;
}

CharacterPrimitive vertebralCapsule(
    const glm::vec3& a, const glm::vec3& b, float ra, float rb,
    CharacterBoneId bone, float blend = 0.0015f,
    CharacterMaterialStyle style = CharacterMaterialStyle::Bone,
    AnatomicalLayer layer = AnatomicalLayer::Bone, bool subtractive = false) {
    const glm::vec3 delta = b - a;
    const float len = glm::length(delta);
    CharacterPrimitive p = basePrimitive(
        CharacterPrimitiveKind::TaperedCapsule, 0.5f * (a + b),
        glm::vec3(std::max(ra, 0.00045f), std::max(rb, 0.00045f),
                  std::max(len * 0.5f, 0.0008f)),
        rotationFromYTo(delta), bone, style, layer, blend);
    p.subtractive = subtractive;
    return p;
}

}  // namespace

std::vector<CharacterPrimitive> CharacterVertebralColumnGeometry::build(
    const CharacterSkeleton& skeleton, const CharacterAnatomyProfile& profile) {
    const auto& restWorld = skeleton.restWorld();
    const auto rest = [&](CharacterBoneId bone) {
        return glm::vec3(restWorld[static_cast<size_t>(bone)][3]);
    };
    const float stature = std::clamp(profile.proportions.height, 1.35f, 2.15f);
    const float base = stature / 1.75f;
    const float robust = std::clamp(profile.skeletal.robusticity, 0.80f, 1.20f);
    const float s = base * std::pow(robust, 0.35f);
    const float sacrumWidth = profile.skeletal.sacrumWidthM(stature);
    const float sacrumLength = profile.skeletal.sacrumLengthM(stature);
    const float sacrumTilt = glm::radians(
        std::clamp(profile.skeletal.sacrumTiltDeg, 20.0f, 55.0f));
    const float detail = std::clamp(profile.anatomyDetail, 0.25f, 1.0f);
    const bool extraDetail = detail >= 0.75f;
    const bool mediumDetail = detail >= 0.50f;

    const std::array<CharacterBoneId, 7> cervical = {
        CharacterBoneId::Cervical1, CharacterBoneId::Cervical2,
        CharacterBoneId::Cervical3, CharacterBoneId::Cervical4,
        CharacterBoneId::Cervical5, CharacterBoneId::Cervical6,
        CharacterBoneId::Cervical7};
    const std::array<CharacterBoneId, 12> thoracic = {
        CharacterBoneId::Thoracic1, CharacterBoneId::Thoracic2,
        CharacterBoneId::Thoracic3, CharacterBoneId::Thoracic4,
        CharacterBoneId::Thoracic5, CharacterBoneId::Thoracic6,
        CharacterBoneId::Thoracic7, CharacterBoneId::Thoracic8,
        CharacterBoneId::Thoracic9, CharacterBoneId::Thoracic10,
        CharacterBoneId::Thoracic11, CharacterBoneId::Thoracic12};
    const std::array<CharacterBoneId, 5> lumbar = {
        CharacterBoneId::Lumbar1, CharacterBoneId::Lumbar2,
        CharacterBoneId::Lumbar3, CharacterBoneId::Lumbar4,
        CharacterBoneId::Lumbar5};

    // Mobile chain C1..L5 (C1 is the ring-only atlas; C2..L5 carry bodies).
    std::array<CharacterBoneId, 24> column{};
    std::array<glm::vec3, 24> centers{};
    std::array<LevelFrame, 24> frames{};
    size_t ci = 0;
    for (auto b : cervical) column[ci++] = b;
    for (auto b : thoracic) column[ci++] = b;
    for (auto b : lumbar) column[ci++] = b;
    for (size_t i = 0; i < column.size(); ++i) centers[i] = rest(column[i]);
    for (size_t i = 0; i < column.size(); ++i) {
        glm::vec3 up;
        if (i == 0)
            up = centers[0] - centers[1];
        else if (i + 1 == centers.size())
            up = centers[i - 1] - centers[i];
        else
            up = centers[i - 1] - centers[i + 1];
        frames[i] = makeFrame(centers[i], up);
    }

    // Anatomical transverse body footprints (full width/depth) in neutral
    // 1.75 m metres before the shared stature/robusticity scale `s`.
    std::array<float, 23> bodyW = {
        0.019f, 0.020f, 0.021f, 0.022f, 0.023f, 0.025f,  // C2..C7
        0.026f, 0.027f, 0.028f, 0.029f, 0.030f, 0.031f,  // T1..T6
        0.032f, 0.033f, 0.034f, 0.035f, 0.036f, 0.037f,  // T7..T12
        0.039f, 0.041f, 0.043f, 0.045f, 0.047f};         // L1..L5
    std::array<float, 23> bodyD = {
        0.014f, 0.014f, 0.015f, 0.015f, 0.016f, 0.017f,  // C2..C7
        0.018f, 0.019f, 0.020f, 0.021f, 0.022f, 0.023f,  // T1..T6
        0.024f, 0.025f, 0.026f, 0.027f, 0.028f, 0.029f,  // T7..T12
        0.030f, 0.031f, 0.032f, 0.034f, 0.036f};         // L1..L5
    // Body heights (neutral 1.75 m metres before `s`) fitted to the smooth
    // rest spine spacing so each disc fills its endplate gap without overlap.
    std::array<float, 23> bodyH = {
        0.0155f, 0.0160f, 0.0165f, 0.0165f, 0.0165f, 0.0160f,
        0.0210f, 0.0215f, 0.0220f, 0.0220f, 0.0225f, 0.0225f,
        0.0230f, 0.0230f, 0.0235f, 0.0235f, 0.0240f, 0.0240f,
        0.0215f, 0.0220f, 0.0225f, 0.0225f, 0.0230f};
    const std::array<float, 22> discTarget = {
        0.0050f, 0.0050f, 0.0050f, 0.0050f, 0.0050f, 0.0050f,
        0.0052f, 0.0054f, 0.0056f, 0.0058f, 0.0060f, 0.0060f,
        0.0062f, 0.0064f, 0.0065f, 0.0066f, 0.0068f, 0.0070f,
        0.0080f, 0.0085f, 0.0080f, 0.0080f};
    (void)discTarget;

    std::vector<CharacterPrimitive> out;
    out.reserve(680);

    const glm::quat identity(1.0f, 0.0f, 0.0f, 0.0f);

    // Per-level region metrics.
    struct ArchSpec {
        float canalRadius;
        float pedicleRadius;
        float laminaRadius;
        float facetWidth;
        float facetThick;
        float transLen;
    };
    const auto archSpec = [&](int region) -> ArchSpec {
        if (region == 0) return {0.0060f * s, 0.0031f * s, 0.0029f * s,
                                 0.0040f * s, 0.0026f * s, 0.016f * s};
        if (region == 1) return {0.0050f * s, 0.0030f * s, 0.0032f * s,
                                 0.0042f * s, 0.0028f * s, 0.021f * s};
        return {0.0068f * s, 0.0045f * s, 0.0048f * s, 0.0055f * s,
                0.0036f * s, 0.030f * s};
    };

    // C1 atlas (ring, no body, no disc).
    {
        const CharacterBoneId bone = CharacterBoneId::Cervical1;
        const LevelFrame f = frames[0];
        const float r = 0.0120f * s;
        // Anterior and posterior arches with tubercles.
        const glm::vec3 anteriorL = f.local(-0.0105f * s, 0.0f, 0.0150f * s);
        const glm::vec3 anteriorR = f.local(0.0105f * s, 0.0f, 0.0150f * s);
        out.push_back(vertebralCapsule(anteriorL, anteriorR, 0.0036f * s,
                                       0.0036f * s, bone, 0.0008f));
        out.push_back(vertebralEllipsoid(
            f.local(0.0f, 0.0f, 0.0205f * s),
            {0.0040f * s, 0.0038f * s, 0.0038f * s}, identity, bone, 0.0008f));
        const glm::vec3 postL = f.local(-0.0135f * s, 0.0f, -0.0140f * s);
        const glm::vec3 postMid = f.local(0.0f, 0.0f, -0.0205f * s);
        const glm::vec3 postR = f.local(0.0135f * s, 0.0f, -0.0140f * s);
        out.push_back(vertebralCapsule(postL, postMid, 0.0032f * s,
                                       0.0030f * s, bone, 0.0008f));
        out.push_back(vertebralCapsule(postMid, postR, 0.0030f * s,
                                       0.0032f * s, bone, 0.0008f));
        out.push_back(vertebralEllipsoid(
            f.local(0.0f, 0.0f, -0.0230f * s),
            {0.0037f * s, 0.0035f * s, 0.0035f * s}, identity, bone, 0.0008f));
        // Lateral masses, superior/inferior facets and fovea dentis.
        for (int side = -1; side <= 1; side += 2) {
            const float sx = static_cast<float>(side);
            const glm::vec3 lm = f.local(sx * 0.0120f * s, 0.0f, 0.0005f * s);
            out.push_back(vertebralEllipsoid(
                lm, {0.0058f * s, 0.0075f * s, 0.0082f * s},
                glm::angleAxis(sx * 0.10f, glm::vec3(0, 0, 1)), bone, 0.0008f));
            // Superior facet (concave to occipital condyle) and inferior facet
            // (to axis) as oblique facet plates on the lateral mass.
            out.push_back(vertebralEllipsoid(
                f.local(sx * 0.0120f * s, 0.0068f * s, 0.0035f * s),
                {0.0048f * s, 0.0024f * s, 0.0058f * s},
                glm::angleAxis(sx * -0.28f, glm::vec3(1, 0, 0)), bone, 0.0007f));
            out.push_back(vertebralEllipsoid(
                f.local(sx * 0.0115f * s, -0.0068f * s, 0.0020f * s),
                {0.0044f * s, 0.0024f * s, 0.0052f * s},
                glm::angleAxis(sx * 0.20f, glm::vec3(1, 0, 0)), bone, 0.0007f));
            // Transverse process with closed transverse foramen.
            const float tfR = 0.0026f * s;
            const float tipX = sx * (0.0120f + 0.0155f) * s;
            const glm::vec3 tip = f.local(tipX, 0.0f, 0.0f);
            const glm::vec3 antRoot = f.local(sx * 0.0105f * s, 0.0f,
                                              (0.0040f + tfR) * s);
            const glm::vec3 postRoot = f.local(sx * 0.0120f * s, 0.0f,
                                               -(0.0045f + tfR) * s);
            out.push_back(vertebralCapsule(
                antRoot, tip, 0.0022f * s, 0.0018f * s, bone, 0.0007f));
            out.push_back(vertebralCapsule(
                postRoot, tip, 0.0021f * s, 0.0018f * s, bone, 0.0007f));
            out.push_back(vertebralCapsule(
                f.local(sx * 0.0140f * s, 0.0f, -0.0040f * s),
                f.local(sx * 0.0200f * s, 0.0f, 0.0038f * s),
                0.0018f * s, 0.0015f * s, bone, 0.0007f));
            // Fovea dentis on the medial posterior aspect of anterior arch.
            if (extraDetail) {
                out.push_back(vertebralEllipsoid(
                    f.local(sx * 0.0020f * s, 0.0f, 0.0125f * s),
                    {0.0022f * s, 0.0022f * s, 0.0014f * s}, identity, bone,
                    0.0006f));
            }
            (void)lm;
        }
        (void)r;
    }

    // Emit C2..L5 vertebrae. Index 1..23 in column, body index 0..22.
    for (size_t vi = 1; vi < column.size(); ++vi) {
        const CharacterBoneId bone = column[vi];
        const int region = vi <= 6 ? 0 : (vi <= 18 ? 1 : 2);
        const int levelInRegion = region == 0 ? static_cast<int>(vi) - 1
            : (region == 1 ? static_cast<int>(vi) - 7
                           : static_cast<int>(vi) - 19);
        const size_t bi = vi - 1;
        const LevelFrame f = frames[vi];
        const ArchSpec as = archSpec(region);
        const float w = bodyW[bi] * s;
        const float d = bodyD[bi] * s;
        const float h = bodyH[bi] * s;

        // ── Body ───────────────────────────────────────────────────────
        const float bodyBevel = 0.18f * std::min(w, d);
        const glm::vec3 bodyCenter = f.center;
        out.push_back(vertebralBox(bodyCenter, {0.5f * w, 0.5f * h, 0.5f * d},
                                   bodyBevel, f.q, bone, 0.0018f));
        // Concave posterior vertebral body notch / heart-shaped thoracic body
        // hint and lateral uncinate lips in the cervical region.
        if (region == 1 && mediumDetail) {
            out.push_back(vertebralBox(
                f.local(0.0f, 0.0f, -0.5f * d + 0.15f * d),
                {0.30f * w, 0.42f * h, 0.18f * d}, 0.0025f * s, f.q, bone,
                0.0015f));
        }
        if (region == 0 && vi >= 2 && mediumDetail) {
            for (int side = -1; side <= 1; side += 2) {
                const float sx = static_cast<float>(side);
                out.push_back(vertebralEllipsoid(
                    f.local(sx * 0.36f * w, 0.46f * h, 0.20f * d),
                    {0.0028f * s, 0.0024f * s, 0.0040f * s}, f.q, bone,
                    0.0008f));
            }
        }
        if (bone == CharacterBoneId::Lumbar5) {
            // L5 wedge: anterior body height slightly greater than posterior.
            out.push_back(vertebralBox(
                f.local(0.0f, 0.0f, 0.20f * d),
                {0.40f * w, 0.44f * h, 0.24f * d}, bodyBevel, f.q, bone,
                0.0018f));
        }

        // ── Axis dens and specialized C2 elements ──────────────────────
        if (bone == CharacterBoneId::Cervical2) {
            const glm::vec3 densBase =
                f.local(0.0f, 0.35f * h, 0.015f * d);
            const glm::vec3 densTip =
                f.local(0.0f, 0.5f * h + 0.0160f * s, 0.006f * d);
            out.push_back(vertebralCapsule(
                densBase, densTip, 0.0042f * s, 0.0032f * s, bone, 0.0010f));
            out.push_back(vertebralEllipsoid(
                densTip, {0.0034f * s, 0.0034f * s, 0.0034f * s}, f.q, bone,
                0.0009f));
            // Anterior articular facet of dens (fovea dentis contact).
            out.push_back(vertebralEllipsoid(
                f.local(0.0f, 0.56f * h + 0.0120f * s,
                        0.006f * d + 0.0030f * s),
                {0.0024f * s, 0.0035f * s, 0.0015f * s}, f.q, bone, 0.0007f));
            // Large sloping superior articular facets of C2.
            for (int side = -1; side <= 1; side += 2) {
                const float sx = static_cast<float>(side);
                out.push_back(vertebralEllipsoid(
                    f.local(sx * 0.30f * w, 0.46f * h + 0.0015f * s,
                            -0.12f * d),
                    {0.0044f * s, 0.0020f * s, 0.0062f * s},
                    f.q * glm::angleAxis(sx * -0.25f, glm::vec3(1, 0, 0)),
                    bone, 0.0008f));
            }
        }

        // ── Neural arch: pedicles, laminae, canal walls ────────────────
        const float canalR = as.canalRadius;
        const float canalZ = -(0.5f * d + canalR + 0.0012f * s);
        const float pillarX = canalR + as.pedicleRadius * 0.85f;
        for (int side = -1; side <= 1; side += 2) {
            const float sx = static_cast<float>(side);
            const glm::vec3 bodyRoot = f.local(
                sx * 0.34f * w, 0.10f * h, -0.40f * d);
            const glm::vec3 pillar = f.local(sx * pillarX, 0.0f,
                                             canalZ + 0.10f * canalR);
            out.push_back(vertebralCapsule(
                bodyRoot, pillar, 0.105f * w, as.pedicleRadius, bone,
                0.0014f));
            const glm::vec3 laminaInner = f.local(
                sx * (pillarX - as.pedicleRadius * 0.25f), 0.0f,
                canalZ - canalR * 0.78f);
            const glm::vec3 laminaMid = f.local(
                sx * 0.50f * pillarX, 0.0f,
                canalZ - canalR * 1.20f - as.laminaRadius * 0.75f);
            out.push_back(vertebralCapsule(
                pillar, laminaInner, as.pedicleRadius * 0.88f,
                as.laminaRadius, bone, 0.0013f));
            out.push_back(vertebralCapsule(
                laminaInner, laminaMid, as.laminaRadius,
                as.laminaRadius * 0.92f, bone, 0.0013f));

            // Transverse processes.
            const float transLen =
                as.transLen * (region == 0
                                   ? (0.82f + 0.055f * static_cast<float>(levelInRegion))
                                   : (region == 1
                                          ? (0.84f + 0.026f * static_cast<float>(levelInRegion))
                                          : (0.92f + 0.030f * static_cast<float>(levelInRegion))));
            glm::vec3 tip = f.local(sx * (pillarX + transLen), 0.0f,
                                    canalZ + (region == 2 ? 0.010f * s : 0.0f));
            if (region == 0) {
                // Cervical transverse process with anterior/posterior roots and
                // a closed transverse foramen (C1..C7; vertebral artery path).
                const float tfR = (bone == CharacterBoneId::Cervical7 ? 0.0030f
                                                                      : 0.0026f) * s;
                const float barR = 0.0018f * s;
                const glm::vec3 sideTip = f.local(
                    sx * (pillarX + transLen), 0.0f,
                    canalZ + 0.35f * d);
                const glm::vec3 antRoot = f.local(
                    sx * (0.44f * w), 0.0f, -0.05f * d + 0.05f * s);
                const glm::vec3 postRoot = f.local(
                    sx * (pillarX + as.pedicleRadius * 0.4f), 0.0f,
                    canalZ - 0.15f * d);
                const glm::vec3 antBar = f.local(
                    sx * (pillarX + 0.34f * transLen), 0.0f,
                    canalZ + 0.42f * d + tfR + barR);
                const glm::vec3 postBar = f.local(
                    sx * (pillarX + 0.34f * transLen), 0.0f,
                    canalZ + 0.42f * d - tfR - barR);
                out.push_back(vertebralCapsule(
                    antRoot, antBar, 0.0017f * s, barR, bone, 0.0007f));
                out.push_back(vertebralCapsule(
                    postRoot, postBar, 0.0019f * s, barR, bone, 0.0007f));
                out.push_back(vertebralCapsule(
                    antBar, sideTip, barR, 0.0015f * s, bone, 0.0007f));
                out.push_back(vertebralCapsule(
                    postBar, sideTip, barR, 0.0015f * s, bone, 0.0007f));
                tip = sideTip;
                } else {
                const float tpR = region == 1 ? 0.0032f * s : 0.0042f * s;
                out.push_back(vertebralCapsule(
                    f.local(sx * pillarX, 0.0f, canalZ + 0.05f * d),
                    tip, 0.9f * tpR, 0.65f * tpR, bone, 0.0012f));
                if (region == 1 && levelInRegion <= 9) {
                    // Costotransverse facet on the anterior-lateral tip.
                    out.push_back(vertebralEllipsoid(
                        tip + f.z * 0.0022f * s,
                        {0.0032f * s, 0.0028f * s, 0.0018f * s},
                        f.q * glm::angleAxis(sx * 0.30f, glm::vec3(0, 1, 0)),
                        bone, 0.0006f, CharacterMaterialStyle::Bone));
                }
                if (region == 2 && mediumDetail) {
                    // Accessory process at the posterior base of the transverse
                    // process and mammillary process on the superior facet.
                    out.push_back(vertebralEllipsoid(
                        f.local(sx * (pillarX + 0.006f * s), 0.10f * h,
                                canalZ - 0.003f * s),
                        {0.0025f * s, 0.0020f * s, 0.0027f * s}, f.q, bone,
                        0.0006f));
                }
            }

            // Articular pillars/processes and region-specific facet facets.
            const float facetYTop = 0.50f * h + 0.0026f * s;
            const float facetYBot = -0.50f * h - 0.0026f * s;
            const glm::vec3 sapCenter = f.local(
                sx * (pillarX + 0.0008f * s), facetYTop,
                canalZ - canalR * 0.30f);
            const glm::vec3 iapCenter = f.local(
                sx * (pillarX + 0.0008f * s), facetYBot,
                canalZ - canalR * 0.30f);
            const glm::vec3 facetRadii = region == 0
                ? glm::vec3(as.facetWidth, as.facetThick * 1.9f,
                            0.0032f * s)
                : (region == 1
                       ? glm::vec3(as.facetWidth * 1.15f, as.facetThick * 1.7f,
                                   0.0026f * s)
                       : glm::vec3(as.facetThick * 1.3f, as.facetThick * 1.8f,
                                   0.0048f * s));
            const glm::quat facetRot = region == 0
                ? f.q * glm::angleAxis(sx * -0.55f, glm::vec3(1, 0, 0))
                : (region == 1
                       ? f.q * glm::angleAxis(sx * -0.10f, glm::vec3(0, 1, 0))
                       : f.q * glm::angleAxis(sx * 0.50f, glm::vec3(0, 1, 0)));
            out.push_back(vertebralEllipsoid(
                sapCenter, facetRadii, facetRot, bone, 0.0010f));
            out.push_back(vertebralCapsule(
                f.local(sx * pillarX, 0.30f * h, canalZ - canalR * 0.25f),
                sapCenter, 0.0027f * s, 0.0020f * s, bone, 0.0011f));
            out.push_back(vertebralEllipsoid(
                iapCenter, facetRadii, facetRot, bone, 0.0010f));
            out.push_back(vertebralCapsule(
                f.local(sx * pillarX, -0.30f * h, canalZ - canalR * 0.25f),
                iapCenter, 0.0026f * s, 0.0020f * s, bone, 0.0011f));
            if (region == 2 && extraDetail) {
                // Mammillary process on the posterior border of the SAP.
                out.push_back(vertebralEllipsoid(
                    sapCenter + f.x * (sx * 0.0010f * s) +
                        f.y * 0.0012f * s - f.z * 0.0032f * s,
                    {0.0020f * s, 0.0026f * s, 0.0020f * s}, f.q, bone,
                    0.0006f));
            }
        }

        // Posterior lamina bridge at the spinous base, closed around the canal.
        const glm::vec3 spinBase = f.local(
            0.0f, 0.0f, canalZ - canalR - as.laminaRadius * 1.30f);
        const bool bifid = region == 0 && vi >= 1 && vi <= 5;
        const float spinLenBase = region == 0
            ? (bone == CharacterBoneId::Cervical7 ? 0.028f
                                                 : 0.017f + 0.0010f * static_cast<float>(levelInRegion))
            : (region == 1
                   ? 0.024f + 0.008f * std::sin(kPi * (static_cast<float>(levelInRegion) + 0.5f) / 12.0f)
                   : 0.021f + 0.003f * static_cast<float>(levelInRegion) / 4.0f);
        float spinLen = spinLenBase * s;
        float spinDrop = region == 0 ? (-0.0040f + 0.0005f * static_cast<float>(levelInRegion)) * s
            : (region == 1
                   ? (-0.004f - 0.016f * std::sin(kPi * (static_cast<float>(levelInRegion) + 0.6f) / 12.5f)) * s
                   : (-0.0030f - 0.0010f * static_cast<float>(levelInRegion)) * s);
        if (bone == CharacterBoneId::Cervical7) {
            spinLen = 0.029f * s;
            spinDrop = -0.010f * s;
        }
        if (bone == CharacterBoneId::Thoracic1) {
            spinLen = 0.027f * s;
            spinDrop = -0.005f * s;
        }
        if (bone == CharacterBoneId::Thoracic12 || bone == CharacterBoneId::Lumbar1) {
            spinDrop *= 0.55f;
            spinLen *= 0.86f;
        }
        const float spinR0 = region == 0 ? 0.0024f * s
            : (region == 1 ? 0.0027f * s : 0.0043f * s);
        const float spinR1 = region == 0 ? 0.0015f * s
            : (region == 1 ? 0.0016f * s : 0.0031f * s);
        const glm::vec3 spinTip = spinBase + f.y * spinDrop - f.z * spinLen;
        if (bifid) {
            for (int side = -1; side <= 1; side += 2) {
                const float sx = static_cast<float>(side);
                const glm::vec3 tip = spinTip +
                    f.x * (sx * (0.0018f + 0.0005f *
                                 static_cast<float>(levelInRegion)) * s) -
                    f.y * 0.0006f * s + f.z * 0.0015f * s;
                out.push_back(vertebralCapsule(
                    spinBase, tip, spinR0, spinR1, bone, 0.0010f));
            }
        } else {
            out.push_back(vertebralCapsule(
                spinBase, spinTip, spinR0, spinR1, bone, 0.0011f));
        }
        if (region == 2) {
            // Broad lumbar spinous process blade.
            out.push_back(vertebralBox(
                glm::mix(spinBase, spinTip, 0.58f) - f.z * 0.0010f * s,
                {0.0042f * s * (0.9f + 0.05f * static_cast<float>(levelInRegion)),
                 0.0046f * s, 0.0075f * s}, 0.0030f * s,
                f.q * glm::angleAxis(-0.35f, glm::vec3(1, 0, 0)), bone,
                0.0012f));
        }
        if (region == 1 && mediumDetail) {
            // Costal facets on the posterolateral thoracic body: T1/T2/T11/T12
            // carry full facets, T2-T10 demifacets at the superior/inferior
            // body margins.
            const bool fullFacet =
                levelInRegion <= 1 || levelInRegion >= 10;
            const int facetCount = fullFacet ? 1 : 2;
            for (int side = -1; side <= 1; side += 2) {
                const float sx = static_cast<float>(side);
                for (int fi = 0; fi < facetCount; ++fi) {
                    const float fy = fullFacet
                        ? (levelInRegion <= 1 ? 0.18f : -0.18f)
                        : (fi == 0 ? 0.36f : -0.36f);
                    out.push_back(vertebralEllipsoid(
                        f.local(sx * (0.46f * w), fy * h, -0.30f * d),
                        {0.0030f * s, 0.0026f * s, 0.0024f * s},
                        f.q * glm::angleAxis(sx * 0.35f, glm::vec3(0, 1, 0)),
                        bone, 0.0006f));
                }
            }
        }
    }

    // ── 23 intervertebral discs (C2-C3 .. L5-S1) ──────────────────────
    // The suprajacent vertebra owns the disc primitive identity, matching the
    // existing skeletal catalogue contract. Annulus fibrosus is a cartilaginous
    // box with a conservative subtractive cavity; nucleus pulposus fills it.
    struct DiscPlacement {
        size_t superiorVi;  // column index of superior vertebra
        glm::vec3 center;
        glm::quat rotation;
        float w, d, h;
        CharacterBoneId bone;
        int region;
    };
    std::vector<DiscPlacement> discPlacements;
    discPlacements.reserve(23);
    for (size_t b = 0; b < 22; ++b) {
        const size_t si = b + 1;
        const size_t ii = si + 1;
        const LevelFrame& fs = frames[si];
        const LevelFrame& fi = frames[ii];
        const float hs = bodyH[b] * s;
        const float hi = bodyH[b + 1] * s;
        const glm::vec3 delta = centers[ii] - centers[si];
        const float gap = std::max(0.0024f * s,
            glm::length(delta) - 0.5f * (hs + hi));
        const float discH = std::clamp(gap, 0.0022f * s, 0.0140f * s);
        const glm::vec3 mid = glm::mix(centers[si], centers[ii], 0.5f);
        const glm::vec3 up = normalize(fs.y + fi.y);
        const LevelFrame df = makeFrame(mid, up);
        const float w = 0.86f * 0.5f * (bodyW[b] + bodyW[b + 1]) * s;
        const float d = 0.86f * 0.5f * (bodyD[b] + bodyD[b + 1]) * s;
        discPlacements.push_back({si, mid, df.q, w, d, discH, column[si],
                                  si <= 6 ? 0 : (si <= 18 ? 1 : 2)});
    }
    // L5-S1 disc and sacrum base geometry shared with the sacral builder.
    const float l5H = bodyH[22] * s;
    const LevelFrame l5Frame = frames[23];
    const float discH5S = 0.0090f * s;
    const glm::vec3 sacrumTop = l5Frame.center -
        l5Frame.y * (0.5f * l5H + discH5S);
    {
        const glm::vec3 mid = glm::mix(
            l5Frame.center - l5Frame.y * (0.5f * l5H), sacrumTop, 0.5f);
        LevelFrame df = makeFrame(mid, l5Frame.y);
        const float w = 0.88f * bodyW[22] * s;
        const float d = 0.88f * bodyD[22] * s;
        discPlacements.push_back({23, mid, df.q, w, d, discH5S,
                                  CharacterBoneId::Lumbar5, 2});
    }
    for (const DiscPlacement& dp : discPlacements) {
        const float w = dp.w, d = dp.d, h = dp.h;
        const glm::vec3 center = dp.center;
        CharacterPrimitive annulus = vertebralBox(
            center, {0.5f * w, 0.5f * h, 0.5f * d},
            0.26f * std::min(w, d), dp.rotation, dp.bone, 0.0005f,
            CharacterMaterialStyle::Cartilage, AnatomicalLayer::Bone);
        out.push_back(std::move(annulus));
        // Conservative central cavity (annulus ring) followed by nucleus.
        CharacterPrimitive cut = vertebralEllipsoid(
            center, {0.31f * w, 0.34f * h, 0.30f * d}, dp.rotation, dp.bone,
            0.0004f, CharacterMaterialStyle::Cartilage, AnatomicalLayer::Bone,
            true);
        out.push_back(std::move(cut));
        CharacterPrimitive nucleus = vertebralEllipsoid(
            center, {0.27f * w, 0.29f * h, 0.26f * d}, dp.rotation, dp.bone,
            0.0004f, CharacterMaterialStyle::NucleusPulposus,
            AnatomicalLayer::Bone);
        out.push_back(std::move(nucleus));
    }

    // ── Sacrum: five fused segments, canal, alae, foramina, crests ────
    {
        const CharacterBoneId bone = CharacterBoneId::Sacrum;
        const float sw = sacrumWidth * 0.90f;  // relative to sacral alar span
        const float sl = sacrumLength;
        const glm::vec3 sacrumApex =
            sacrumTop + glm::vec3(0.0f, -sl * std::cos(sacrumTilt),
                                  -sl * std::sin(sacrumTilt));
        const glm::vec3 sacrumAxis = glm::normalize(sacrumTop - sacrumApex);
        LevelFrame sf = makeFrame(0.5f * (sacrumTop + sacrumApex), sacrumAxis);
        // S1-S5 fused centerline: base to apex with a gentle posterior curve.
        const auto sacrumPoint = [&](float t) {
            const glm::vec3 basePoint = glm::mix(sacrumTop, sacrumApex, t);
            const float bow = -0.004f * s * std::sin(kPi * t);
            return basePoint + sf.z * bow;
        };
        const float segH = sl / 5.0f;
        for (int seg = 0; seg < 5; ++seg) {
            const float t0 = static_cast<float>(seg) / 5.0f;
            const float t1 = static_cast<float>(seg + 1) / 5.0f;
            const float tm = 0.5f * (t0 + t1);
            const glm::vec3 c = sacrumPoint(tm);
            const float taper = 1.0f - 0.66f * tm;
            const float segW = sw * taper;
            const float segD = (0.034f - 0.011f * tm) * s;
            LevelFrame lf = makeFrame(c, sf.y);
            // Anterior body block (posterior face forms the anterior wall of
            // the sacral canal).
            const glm::vec3 bodyC = lf.local(0.0f, 0.0f, 0.018f * s);
            out.push_back(vertebralBox(
                bodyC, {0.5f * 0.56f * segW, 0.5f * segH * 0.95f,
                        0.5f * segD * 0.64f},
                0.0032f * s, lf.q, bone, 0.0018f));
            for (int side = -1; side <= 1; side += 2) {
                const float sx = static_cast<float>(side);
                // Lateral mass (sacral ala/body side) enclosing the canal.
                const glm::vec3 latC = lf.local(sx * 0.26f * segW, 0.0f,
                                                0.006f * s);
                out.push_back(vertebralBox(
                    latC, {0.5f * 0.30f * segW, 0.5f * segH * 0.96f,
                            0.5f * segD * 0.84f},
                    0.0030f * s, lf.q, bone, 0.0018f));
                // Posterior wall lamina (S5 omitted medially for hiatus).
                if (seg < 4 && side < 0) {
                    // Fused midline posterior sacral arch / median crest. The
                    // sacral canal is enclosed posteriorly by a continuous
                    // plate bridging both lateral masses; only S5 opens
                    // posteriorly at the sacral hiatus.
                    const glm::vec3 postC = lf.local(0.0f, 0.0f,
                                                     -0.020f * s);
                    out.push_back(vertebralBox(
                        postC, {0.22f * segW, 0.5f * segH * 0.95f,
                                0.5f * 0.014f * s},
                        0.0022f * s, lf.q, bone, 0.0016f));
                }
            }
        }
        // Promontory lip, alae and auricular surfaces.
        out.push_back(vertebralEllipsoid(
            sacrumTop + sf.y * 0.002f * s + sf.z * 0.0025f * s,
            {0.34f * sw, 0.012f * s, 0.015f * s}, sf.q, bone, 0.0018f));
        out.push_back(vertebralEllipsoid(
            sacrumTop - sf.y * 0.010f * s + sf.z * 0.0185f * s,
            {0.24f * sw, 0.011f * s, 0.011f * s}, sf.q, bone, 0.0015f));
        for (int side = -1; side <= 1; side += 2) {
            const float sx = static_cast<float>(side);
            const glm::vec3 alaC = sacrumTop + sf.x * (sx * 0.36f * sw) -
                                   sf.y * 0.010f * s + sf.z * 0.006f * s;
            out.push_back(vertebralEllipsoid(
                alaC, {0.28f * sw, 0.026f * s, 0.024f * s},
                sf.q * glm::angleAxis(sx * -0.22f, glm::vec3(0, 0, 1)), bone,
                0.0018f));
            // Auricular (sacroiliac) surface on the lateral ala.
            out.push_back(vertebralEllipsoid(
                sacrumTop + sf.x * (sx * 0.49f * sw) - sf.y * 0.022f * s -
                    sf.z * 0.004f * s,
                {0.010f * s, 0.032f * s, 0.021f * s},
                sf.q * glm::angleAxis(sx * 0.18f, glm::vec3(0, 1, 0)), bone,
                0.0014f));
            // Median/intermediate/lateral crests (posterior sacral elements).
            if (mediumDetail) {
                const float crestLen = sl * 0.72f;
                out.push_back(vertebralCapsule(
                    sacrumPoint(0.04f) + sf.x * (sx * 0.07f * sw) -
                        sf.z * 0.025f * s,
                    sacrumPoint(0.76f) + sf.x * (sx * 0.03f * sw) -
                        sf.z * 0.018f * s,
                    0.0048f * s, 0.0023f * s, bone, 0.0012f));
                out.push_back(vertebralCapsule(
                    sacrumPoint(0.08f) + sf.x * (sx * 0.24f * sw) -
                        sf.z * 0.024f * s,
                    sacrumPoint(0.82f) + sf.x * (sx * 0.11f * sw) -
                        sf.z * 0.016f * s,
                    0.0036f * s, 0.0016f * s, bone, 0.0011f));
                (void)crestLen;
            }
            // Sacral hiatus cornua at the apex.
            out.push_back(vertebralCapsule(
                sacrumPoint(0.90f) + sf.x * (sx * 0.11f * sw) -
                    sf.z * 0.013f * s,
                sacrumPoint(1.01f) + sf.x * (sx * 0.13f * sw) -
                    sf.z * 0.010f * s,
                0.0035f * s, 0.0019f * s, bone, 0.0011f));
        }
        // Four pairs of anterior/posterior sacral foramina cut through the
        // lateral masses (8 conservative subtractive primitives <= GPU budget).
        for (int seg = 0; seg < 4; ++seg) {
            const float tm = (static_cast<float>(seg) + 0.55f) / 5.0f;
            const float taper = 1.0f - 0.66f * tm;
            const float segW = sw * taper;
            const glm::vec3 c = sacrumPoint(tm);
            LevelFrame lf = makeFrame(c, sf.y);
            for (int side = -1; side <= 1; side += 2) {
                const float sx = static_cast<float>(side);
                CharacterPrimitive cut = vertebralEllipsoid(
                    lf.local(sx * 0.26f * segW, 0.0f, 0.006f * s),
                    {0.0038f * s, 0.0050f * s, 0.024f * s}, lf.q, bone,
                    0.0008f, CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
                    true);
                out.push_back(std::move(cut));
            }
        }
        // Sacrococcygeal joint contact surface at the apex.
        out.push_back(vertebralEllipsoid(
            sacrumApex, {0.18f * sw, 0.0050f * s, 0.012f * s}, sf.q, bone,
            0.0012f));

        // ── Coccyx: four fused segments with base/cornua/apex ─────────
        const CharacterBoneId cb = CharacterBoneId::Coccyx;
        const glm::vec3 coccyxRest = rest(cb);
        glm::vec3 coStart = sacrumApex - sf.y * 0.0030f * s;
        glm::vec3 coEnd = coccyxRest + glm::vec3(
            0.0f, -0.022f * s, -0.015f * s);
        if (glm::length(coEnd - coStart) < 0.020f * s)
            coEnd = coStart + glm::vec3(0.0f, -0.030f * s, -0.012f * s);
        const glm::vec3 coDir = glm::normalize(coStart - coEnd);
        LevelFrame coFrame = makeFrame(0.5f * (coStart + coEnd), coDir);
        for (int seg = 0; seg < 4; ++seg) {
            const float t = (static_cast<float>(seg) + 0.5f) / 4.0f;
            const glm::vec3 c = glm::mix(coStart, coEnd, t);
            const float taper = 1.0f - 0.32f * t;
            const float r = (0.0072f - 0.0013f * static_cast<float>(seg)) * s;
            LevelFrame lf = makeFrame(c, coDir);
            out.push_back(vertebralEllipsoid(
                c, {r * 1.05f * taper, (0.0065f + 0.0020f * std::sin(kPi * t)) * s * std::max(0.55f, taper),
                    r * (seg == 0 ? 1.20f : 0.95f)},
                lf.q * glm::angleAxis(-0.18f, glm::vec3(1, 0, 0)), cb, 0.0012f));
            if (seg == 0) {
                for (int side = -1; side <= 1; side += 2) {
                    const float sx = static_cast<float>(side);
                    out.push_back(vertebralCapsule(
                        c + lf.x * (sx * 0.0055f * s) + lf.y * 0.0040f * s,
                        c + lf.x * (sx * 0.0090f * s) + lf.y * 0.0085f * s,
                        0.0030f * s, 0.0018f * s, cb, 0.0009f));
                }
            }
        }
        (void)coFrame;
    }
    return out;
}
