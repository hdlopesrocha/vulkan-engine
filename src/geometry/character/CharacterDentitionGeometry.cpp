#include "src/geometry/character/CharacterDentitionGeometry.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtx/quaternion.hpp>

#include "src/core/character/CharacterDentalProfile.hpp"
#include "src/geometry/character/CharacterSurfaceGroup.hpp"
#include "src/geometry/character/CharacterMaterialStyle.hpp"
#include "src/geometry/character/CharacterSkullFrame.hpp"

namespace {

constexpr float kPi = glm::pi<float>();

float clamp01(float v) {
    return std::isfinite(v) ? std::clamp(v, 0.0f, 1.0f) : 0.0f;
}

float toothHash(uint32_t seed, uint32_t index) {
    uint32_t x = seed + index * 0x9e3779b9u + 0x7f4a7c15u;
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return static_cast<float>(x & 0xFFFFFFu) /
           static_cast<float>(0x1000000u);
}

CharacterPrimitive ellipsoid(const glm::vec3& center, const glm::vec3& radii,
                             const glm::quat& rot, CharacterMaterialStyle style,
                             AnatomicalLayer layer, CharacterBoneId bone,
                             CharacterRegion region, float blend) {
    CharacterPrimitive p;
    p.kind = CharacterPrimitiveKind::Ellipsoid;
    p.center = center;
    p.rotation = rot;
    p.radii = radii;
    p.style = style;
    p.layer = layer;
    p.bone = bone;
    p.region = region;
    p.blendRadius = blend;
    return p;
}

CharacterPrimitive roundedBox(const glm::vec3& center,
                              const glm::vec3& halfExtents, float bevel,
                              const glm::quat& rot,
                              CharacterMaterialStyle style,
                              AnatomicalLayer layer, CharacterBoneId bone,
                              CharacterRegion region, float blend) {
    CharacterPrimitive p;
    p.kind = CharacterPrimitiveKind::RoundedBox;
    p.center = center;
    p.rotation = rot;
    p.radii = halfExtents;
    p.bevel = bevel;
    p.style = style;
    p.layer = layer;
    p.bone = bone;
    p.region = region;
    p.blendRadius = blend;
    return p;
}

glm::quat rotationFromYTo(const glm::vec3& direction) {
    const float len = glm::length(direction);
    if (len < 1.0e-8f) return glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    const glm::vec3 d = direction / len;
    return glm::normalize(glm::rotation(glm::vec3(0.0f, 1.0f, 0.0f), d));
}

CharacterPrimitive capsule(const glm::vec3& a, const glm::vec3& b, float ra,
                           float rb, CharacterMaterialStyle style,
                           AnatomicalLayer layer, CharacterBoneId bone,
                           CharacterRegion region, float blend) {
    CharacterPrimitive p;
    const glm::vec3 delta = b - a;
    const float len = glm::length(delta);
    p.kind = CharacterPrimitiveKind::TaperedCapsule;
    p.center = 0.5f * (a + b);
    p.rotation = rotationFromYTo(delta);
    p.radii = glm::vec3(ra, rb, std::max(len * 0.5f, 0.0004f));
    p.style = style;
    p.layer = layer;
    p.bone = bone;
    p.region = region;
    p.blendRadius = blend;
    return p;
}

CharacterSweepSample sample(const glm::vec3& pos, float width, float thick,
                            const glm::vec3& normal) {
    CharacterSweepSample s;
    s.position = pos;
    s.radii = glm::vec2(std::max(width, 0.0004f),
                        std::max(thick, 0.0004f));
    s.normal = normal;
    return s;
}

std::vector<CharacterToothPlacement> buildLayout(
    const CharacterSkeleton& skeleton, const CharacterAnatomyProfile& profile,
    bool primary) {
    const CharacterSkullFrame frame = CharacterSkullFrame::derive(skeleton,
                                                                  profile);
    const CharacterDentalProfile& dental = profile.dental;
    const SkeletalMorphology& sk = profile.skeletal;
    const float stature = std::clamp(profile.proportions.height, 1.35f, 2.15f);
    const float base = stature / 1.75f;
    const glm::vec3& n = frame.neurocranium;
    const float occY = frame.center.y - 0.583f * n.y;
    const float archFront = frame.center.z + 0.36f * n.z;
    const float overjet = dental.overjetMm * 0.001f;
    const float overbite = dental.overbiteMm * 0.001f;
    const float sizeScale = base * dental.toothSizeScale;
    const float archScale = dental.archWidthScale;
    const float spacing = dental.spacingScale;
    const float faceScale = std::clamp(profile.face.faceWidth, 0.80f, 1.25f);

    // Mesiodistal, buccolingual, crown height, root length (millimetres at
    // 1.75 m neutral stature). Permanent adult tables.
    const float upperMd[8] = {8.5f, 6.5f, 7.5f, 7.0f, 6.5f, 10.0f, 9.0f, 8.0f};
    const float upperBl[8] = {7.0f, 6.0f, 8.0f, 9.0f, 9.0f, 11.0f, 10.5f, 9.5f};
    const float upperCh[8] = {10.5f, 9.0f, 10.0f, 8.5f, 8.0f, 7.5f, 7.0f, 6.5f};
    const float upperRl[8] = {13.0f, 12.5f, 16.0f, 14.0f, 13.0f, 13.0f,
                              12.5f, 12.0f};
    const float lowerMd[8] = {5.3f, 5.8f, 6.8f, 7.0f, 6.8f, 10.5f, 10.0f, 9.5f};
    const float lowerBl[8] = {6.0f, 6.0f, 7.0f, 7.5f, 8.0f, 10.5f, 10.0f, 9.5f};
    const float lowerCh[8] = {9.0f, 9.0f, 10.0f, 8.5f, 8.0f, 7.5f, 7.0f, 6.5f};
    const float lowerRl[8] = {12.5f, 12.5f, 15.5f, 14.0f, 13.5f, 13.5f,
                              13.0f, 12.0f};
    // Deciduous dentition: 20 teeth (5 per quadrant), scaled crowns and roots.
    const float primaryMd[5] = {6.0f, 4.8f, 5.2f, 6.4f, 6.0f};
    const float primaryBl[5] = {5.2f, 4.6f, 5.6f, 7.0f, 6.8f};
    const float primaryCh[5] = {7.0f, 6.2f, 7.0f, 6.2f, 5.8f};
    const float primaryRl[5] = {9.0f, 8.5f, 11.0f, 9.0f, 9.0f};

    std::vector<CharacterToothPlacement> out;
    out.reserve(primary ? 20u : 32u);
    static const DentalToothType types[8] = {
        DentalToothType::CentralIncisor, DentalToothType::LateralIncisor,
        DentalToothType::Canine, DentalToothType::FirstPremolar,
        DentalToothType::SecondPremolar, DentalToothType::FirstMolar,
        DentalToothType::SecondMolar, DentalToothType::ThirdMolar};
    for (int q = 0; q < 4; ++q) {
        const bool upper = q < 2;
        const bool left = q == 1 || q == 2;
        const float sideSign = left ? 1.0f : -1.0f;
        const int count = primary ? 5 : 8;
        const float* md = upper ? upperMd : lowerMd;
        const float* bl = upper ? upperBl : lowerBl;
        const float* ch = upper ? upperCh : lowerCh;
        const float* rl = upper ? upperRl : lowerRl;
        if (primary) {
            md = primaryMd;
            bl = primaryBl;
            ch = primaryCh;
            rl = primaryRl;
        }
        float totalWidth = 0.0f;
        for (int i = 0; i < count; ++i)
            totalWidth += md[i] * 0.001f * sizeScale * spacing;
        totalWidth = std::max(totalWidth, 0.001f);
        const float archWidth = (upper ? 0.058f : 0.053f) * base *
                                archScale * (primary ? 0.86f : 1.0f) * faceScale;
        const float archDepth = (upper ? 0.046f : 0.043f) * base *
                                archScale * (primary ? 0.84f : 1.0f) * faceScale;
        const float centerZ = archFront - archDepth;
        const float thetaStart = 0.07f;
        const float thetaEnd = primary ? 1.15f : 1.30f;
        float cumulative = 0.0f;
        for (int i = 0; i < count; ++i) {
            const float mdM = md[i] * 0.001f * sizeScale * spacing;
            const float blM = bl[i] * 0.001f * sizeScale;
            const float chM = ch[i] * 0.001f * sizeScale;
            const float rlM = rl[i] * 0.001f * sizeScale;
            const float u = (cumulative + 0.5f * mdM) / totalWidth;
            cumulative += mdM;
            const float theta = thetaStart + u * (thetaEnd - thetaStart);
            const float x = sideSign * 0.5f * archWidth * std::sin(theta);
            const float z = archFront - archDepth * (1.0f - std::cos(theta));
            const glm::vec3 archPoint(x, 0.0f, z);
            // Buccal/outward normal from the arch ellipse center.
            glm::vec3 outward = glm::normalize(glm::vec3(
                archPoint.x, 0.0f, archPoint.z - centerZ + 1.0e-5f));
            if (outward.z < 0.0f && u > 0.86f)
                outward = glm::normalize(glm::vec3(
                    sideSign * 0.35f, 0.0f, -0.94f));
            const glm::vec3 occlusal = upper ? glm::vec3(0.0f, -1.0f, 0.0f)
                                             : glm::vec3(0.0f, 1.0f, 0.0f);
            glm::vec3 X = glm::normalize(glm::cross(occlusal, outward));
            glm::vec3 Z = glm::normalize(glm::cross(X, occlusal));
            glm::vec3 Y = occlusal;
            glm::mat3 basis(X, Y, Z);
            glm::quat rot = glm::normalize(glm::quat_cast(basis));
            // Morphological variation: slight individual axial inclination and
            // rotation around the tooth long axis.
            const float r1 = toothHash(dental.variationSeed ^ 0xA53u,
                                       static_cast<uint32_t>(q * 8 + i));
            const float r2 = toothHash(dental.variationSeed ^ 0x9E3u,
                                       static_cast<uint32_t>(q * 8 + i + 37));
            const float yaw = (r1 * 2.0f - 1.0f) *
                              glm::radians(dental.rotationVariationDeg);
            const float tilt = (r2 * 2.0f - 1.0f) *
                               glm::radians(2.5f + dental.rotationVariationDeg * 0.2f);
            rot = glm::normalize(rot * glm::angleAxis(yaw, glm::vec3(0.0f, 1.0f, 0.0f)));
            rot = glm::normalize(rot * glm::angleAxis(tilt, glm::vec3(1.0f, 0.0f, 0.0f)));
            const glm::vec3 relX(x, 0.0f, z);
            // Overjet advances the maxillary arch labially; overbite depresses
            // upper anterior incisal edges over the lower dentition.
            const float zAdvance = upper ? overjet : 0.0f;
            const float overbiteDrop = upper && i <= 2
                ? overbite * (i == 0 ? 1.0f : (i == 1 ? 0.85f : 0.55f))
                : (upper ? overbite * 0.18f : 0.0f);
            const glm::vec3 edge(relX.x, occY - overbiteDrop, relX.z + zAdvance);
            const glm::vec3 crownCenter = edge - occlusal * (chM * 0.5f);
            const glm::vec3 rootApex = edge -
                occlusal * (chM + rlM * (upper ? 1.0f : 0.96f));

            CharacterToothPlacement t;
            t.id = primary
                ? dentalToothAt(q, i)
                : dentalToothAt(q, i);
            t.upper = upper;
            t.left = left;
            t.type = primary && i >= 3
                ? (i == 3 ? DentalToothType::FirstMolar
                          : DentalToothType::SecondMolar)
                : types[i];
            t.primary = primary;
            t.crownCenter = crownCenter;
            t.edgeCenter = edge;
            t.rootApex = rootApex;
            t.occlusal = occlusal;
            t.outward = Z;
            t.tangent = X;
            t.rotation = rot;
            t.mesiodistalWidth = mdM;
            t.buccolingualWidth = blM;
            t.crownHeight = chM;
            t.rootLength = rlM;
            if (!(profile.dental.thirdMolarsPresent) &&
                t.type == DentalToothType::ThirdMolar)
                continue;
            const uint32_t bit = 1u << static_cast<uint32_t>(t.id);
            if ((dental.visibleTeethMask & bit) == 0u) continue;
            out.push_back(t);
        }
    }
    (void)sk;
    return out;
}

}  // namespace

std::vector<CharacterToothPlacement>
CharacterDentitionGeometry::layoutPermanent(
    const CharacterSkeleton& skeleton, const CharacterAnatomyProfile& profile) {
    return buildLayout(skeleton, profile, false);
}

std::vector<CharacterToothPlacement>
CharacterDentitionGeometry::layoutPrimary(
    const CharacterSkeleton& skeleton, const CharacterAnatomyProfile& profile) {
    return buildLayout(skeleton, profile, true);
}

std::vector<CharacterPrimitive> CharacterDentitionGeometry::build(
    const CharacterSkeleton& skeleton, const CharacterAnatomyProfile& profile) {
    const CharacterSkullFrame frame = CharacterSkullFrame::derive(skeleton,
                                                                  profile);
    const CharacterDentalProfile& dental = profile.dental;
    const bool primary = dental.primaryDentition && !dental.permanentDentition;
    const std::vector<CharacterToothPlacement> layout = primary
        ? layoutPrimary(skeleton, profile)
        : layoutPermanent(skeleton, profile);
    std::vector<CharacterPrimitive> out;
    out.reserve(layout.size() * 11u + 12u);
    const CharacterRegion region = CharacterRegion::Mouth;
    const CharacterMaterialStyle enamelStyle = CharacterMaterialStyle::Teeth;
    const CharacterMaterialStyle enamelDetailStyle =
        CharacterMaterialStyle::DentalEnamel;
    const CharacterMaterialStyle dentinStyle =
        CharacterMaterialStyle::DentalDentin;
    const CharacterMaterialStyle pulpStyle = CharacterMaterialStyle::DentalPulp;
    const CharacterMaterialStyle cementumStyle =
        CharacterMaterialStyle::DentalCementum;
    const CharacterMaterialStyle pdlStyle =
        CharacterMaterialStyle::PeriodontalLigament;
    const auto local = [](const CharacterToothPlacement& t,
                          const glm::vec3& p) {
        return t.crownCenter + t.rotation * p;
    };
    const uint32_t upperGroup = CharacterSurfaceGroupId::kUpperDentalArch;
    const uint32_t lowerGroup = CharacterSurfaceGroupId::kLowerDentalArch;

    for (const CharacterToothPlacement& t : layout) {
        const CharacterBoneId bone = t.upper ? CharacterBoneId::Skull
                                             : CharacterBoneId::Mandible;
        const uint32_t archGroup = t.upper ? upperGroup : lowerGroup;
        const float md = t.mesiodistalWidth;
        const float bl = t.buccolingualWidth;
        const float ch = t.crownHeight;
        const float rootL = t.rootLength;
        const bool incisor =
            t.type == DentalToothType::CentralIncisor ||
            t.type == DentalToothType::LateralIncisor;
        const bool canine = t.type == DentalToothType::Canine;
        const bool premolar =
            t.type == DentalToothType::FirstPremolar ||
            t.type == DentalToothType::SecondPremolar;
        const bool molar = !incisor && !canine && !premolar;
        const float crownHalfH = 0.5f * ch;

        // Outer enamel crown: one distinct main primitive per tooth in the
        // legacy-compatible Teeth layer/style, shaped per dental class.
        CharacterPrimitive crown;
        if (incisor) {
            const float thickness = bl * 0.48f;
            crown = roundedBox(t.crownCenter,
                               {md * 0.42f, crownHalfH, thickness},
                               std::min(0.0011f, thickness * 0.45f),
                               t.rotation, enamelStyle,
                               AnatomicalLayer::TeethGums, bone, region,
                               0.0002f);
            // Chisel incisal edge layer detail.
            CharacterPrimitive edge = roundedBox(
                local(t, {0.0f, crownHalfH - 0.00035f, 0.00015f}),
                {md * 0.43f, 0.00038f, thickness * 0.72f},
                0.00025f, t.rotation, enamelDetailStyle,
                AnatomicalLayer::DentalEnamel, bone, region, 0.0f);
            edge.surfaceGroup = archGroup;
            out.push_back(edge);
        } else if (canine) {
            crown = roundedBox(t.crownCenter,
                               {md * 0.40f, crownHalfH, bl * 0.50f},
                               std::min(0.0014f, md * 0.25f), t.rotation,
                               enamelStyle, AnatomicalLayer::TeethGums, bone,
                               region, 0.0002f);
            CharacterPrimitive cusp = ellipsoid(
                local(t, {0.0f, crownHalfH * 0.78f, 0.0f}),
                {md * 0.31f, ch * 0.30f, bl * 0.33f}, t.rotation,
                enamelDetailStyle, AnatomicalLayer::DentalEnamel, bone,
                region, 0.0f);
            cusp.surfaceGroup = archGroup;
            out.push_back(cusp);
        } else if (premolar) {
            crown = roundedBox(t.crownCenter,
                               {md * 0.41f, crownHalfH, bl * 0.46f},
                               std::min(0.0015f, md * 0.24f), t.rotation,
                               enamelStyle, AnatomicalLayer::TeethGums, bone,
                               region, 0.0002f);
            for (int side = -1; side <= 1; side += 2) {
                CharacterPrimitive cusp = ellipsoid(
                    local(t, {0.0f, crownHalfH * 0.72f,
                              side * bl * 0.24f}),
                    {md * 0.34f, ch * 0.30f, bl * 0.20f}, t.rotation,
                    enamelDetailStyle, AnatomicalLayer::DentalEnamel, bone,
                    region, 0.0f);
                cusp.surfaceGroup = archGroup;
                out.push_back(cusp);
            }
        } else {
            crown = roundedBox(t.crownCenter,
                               {md * 0.43f, crownHalfH, bl * 0.46f},
                               std::min(0.0016f, md * 0.20f), t.rotation,
                               enamelStyle, AnatomicalLayer::TeethGums, bone,
                               region, 0.0002f);
            const int cusps = (t.type == DentalToothType::FirstMolar) ? 4 : 2;
            for (int c = 0; c < cusps; ++c) {
                const bool buccal = (c % 2) == 0;
                const float zs = buccal ? 1.0f : -1.0f;
                const float xs = (cusps == 4 && c >= 2) ? -1.0f : 1.0f;
                CharacterPrimitive cusp = ellipsoid(
                    local(t, {xs * md * 0.19f, crownHalfH * 0.66f,
                              zs * bl * 0.22f}),
                    {md * 0.23f, ch * 0.28f, bl * 0.20f}, t.rotation,
                    enamelDetailStyle, AnatomicalLayer::DentalEnamel, bone,
                    region, 0.0f);
                cusp.surfaceGroup = archGroup;
                out.push_back(cusp);
            }
        }
        crown.surfaceGroup = archGroup;
        out.push_back(crown);

        // Dentin core (crown interior + cervical transition).
        CharacterPrimitive dentin = roundedBox(
            t.crownCenter,
            {md * (incisor ? 0.33f : 0.35f), crownHalfH * 0.86f,
             bl * (incisor ? 0.34f : 0.36f)},
            std::min(0.0010f, md * 0.15f), t.rotation, dentinStyle,
            AnatomicalLayer::DentalDentin, bone, region, 0.0f);
        dentin.surfaceGroup = archGroup;
        out.push_back(dentin);

        // Pulp chamber and root canal(s): merged tapered canal through the
        // root core plus a coronal chamber ellipsoid.
        const glm::vec3 pulpTop = local(t, {0.0f, crownHalfH * 0.25f, 0.0f});
        const glm::vec3 pulpApex = t.rootApex + t.occlusal * (rootL * 0.06f);
        CharacterPrimitive pulpCanal = capsule(
            pulpTop, pulpApex, md * 0.12f, md * 0.035f, pulpStyle,
            AnatomicalLayer::DentalPulp, bone, region, 0.0f);
        pulpCanal.surfaceGroup = archGroup;
        out.push_back(pulpCanal);
        CharacterPrimitive pulpChamber = ellipsoid(
            local(t, {0.0f, crownHalfH * 0.08f, 0.0f}),
            {md * 0.17f, ch * 0.18f, bl * 0.16f}, t.rotation, pulpStyle,
            AnatomicalLayer::DentalPulp, bone, region, 0.0f);
        pulpChamber.surfaceGroup = archGroup;
        out.push_back(pulpChamber);

        // Root(s) with cementum surface and surrounding periodontal ligament.
        struct RootSpec {
            float xOffset;
            float zOffset;
            float lengthScale;
            float radiusScale;
        };
        std::array<RootSpec, 3> roots{};
        int rootCount = 1;
        if (molar) {
            if (t.upper) {
                roots = {{{-md * 0.24f, bl * 0.17f, 0.95f, 0.42f},
                          {md * 0.24f, bl * 0.17f, 0.95f, 0.42f},
                          {0.0f, -bl * 0.24f, 1.05f, 0.48f}}};
                rootCount = 3;
            } else {
                roots = {{{-md * 0.22f, 0.0f, 1.0f, 0.48f},
                          {md * 0.22f, 0.0f, 1.0f, 0.48f},
                          {0.0f, 0.0f, 1.0f, 0.40f}}};
                rootCount = 2;
            }
        } else if (premolar && t.upper &&
                   t.type == DentalToothType::FirstPremolar) {
            roots = {{{md * 0.20f, bl * 0.10f, 0.96f, 0.42f},
                      {-md * 0.10f, -bl * 0.16f, 1.02f, 0.40f},
                      {0.0f, 0.0f, 1.0f, 0.35f}}};
            rootCount = 2;
        } else {
            const float scale = canine ? 1.0f : (incisor ? 0.72f : 0.75f);
            roots[0] = {0.0f, 0.0f, 1.0f, scale};
            rootCount = 1;
        }
        const float gumLine = ch;
        const float rootStartOffset = -(gumLine - 0.0012f);
        for (int r = 0; r < rootCount; ++r) {
            const RootSpec& rs = roots[static_cast<size_t>(r)];
            const glm::vec3 rootStart = local(
                t, {rs.xOffset * 0.6f,
                    rootStartOffset,
                    rs.zOffset * 0.6f});
            const glm::vec3 rootApexLocal = t.rootApex +
                t.rotation * glm::vec3(rs.xOffset, 0.0f, rs.zOffset);
            const glm::vec3 apex = glm::mix(
                t.rootApex, rootApexLocal,
                std::clamp(rs.lengthScale - 0.9f, 0.0f, 1.0f) * 2.0f);
            const float baseRadius = std::min(md, bl) * 0.20f *
                                     rs.radiusScale + 0.00045f;
            CharacterPrimitive root = capsule(
                rootStart, apex, baseRadius, baseRadius * 0.35f,
                cementumStyle, AnatomicalLayer::DentalCementum, bone, region,
                0.0f);
            root.surfaceGroup = archGroup;
            out.push_back(root);
            // Periodontal ligament thin shell around the root.
            CharacterPrimitive pdl = capsule(
                rootStart + t.occlusal * 0.0008f,
                apex - t.occlusal * 0.0012f,
                baseRadius + 0.00022f, baseRadius * 0.35f + 0.00020f,
                pdlStyle, AnatomicalLayer::DentalLigament, bone, region,
                0.0f);
            pdl.surfaceGroup = archGroup;
            out.push_back(pdl);
        }
    }

    // Gingiva sweeps along the cervical margins (upper and lower).
    const float stature = std::clamp(profile.proportions.height, 1.35f, 2.15f);
    const float base = stature / 1.75f;
    const float occY = frame.center.y - 0.583f * frame.neurocranium.y;
    const float archFront = frame.center.z + 0.36f * frame.neurocranium.z;
    const float overjet = dental.overjetMm * 0.001f;
    const float faceScale = std::clamp(profile.face.faceWidth, 0.80f, 1.25f);
    for (int upper = 1; upper >= 0; --upper) {
        const float archWidth = (upper ? 0.058f : 0.053f) * base *
                                dental.archWidthScale * faceScale;
        const float archDepth = (upper ? 0.046f : 0.043f) * base *
                                dental.archWidthScale * faceScale;
        const float gumY = occY + (upper ? 0.0074f : -0.0074f) * base *
                           dental.toothSizeScale;
        const float zAdvance = upper ? overjet : 0.0f;
        std::vector<CharacterSweepSample> gum;
        gum.reserve(11);
        for (int k = 0; k <= 10; ++k) {
            const float u = -1.0f + 2.0f * static_cast<float>(k) / 10.0f;
            const float theta = u * 1.28f;
            const float x = 0.5f * archWidth * std::sin(theta);
            const float z = archFront - archDepth * (1.0f - std::cos(theta)) +
                            zAdvance;
            const float taper = 0.55f + 0.45f * std::sqrt(
                std::max(0.0f, 1.0f - u * u));
            gum.push_back(sample(
                {x, gumY, z - 0.0015f},
                0.0034f * base * dental.toothSizeScale * taper,
                0.0038f * base * dental.toothSizeScale * taper,
                glm::vec3(0.0f, 1.0f, 0.0f)));
        }
        CharacterPrimitive p;
        p.kind = CharacterPrimitiveKind::SweptTube;
        p.center = glm::vec3(0.0f);
        for (CharacterSweepSample& s : gum) p.center += s.position;
        p.center /= static_cast<float>(gum.size());
        for (CharacterSweepSample& s : gum) s.position -= p.center;
        p.sweep = std::move(gum);
        p.radii = glm::vec3(0.003f, 0.003f, 0.02f);
        p.profilePower = 2.1f;
        p.sweepCapScale = 0.6f;
        p.style = CharacterMaterialStyle::Gums;
        p.layer = AnatomicalLayer::TeethGums;
        p.bone = upper ? CharacterBoneId::Skull : CharacterBoneId::Mandible;
        p.region = region;
        p.blendRadius = 0.0028f;
        p.surfaceGroup = upper ? CharacterSurfaceGroupId::kGumsUpper
                               : CharacterSurfaceGroupId::kGumsLower;
        out.push_back(std::move(p));
    }

    // Alveolar bone ridges (buccal/palatal arch body spanning the root level).
    for (int upper = 1; upper >= 0; --upper) {
        const float archWidth = (upper ? 0.060f : 0.055f) * base *
                                dental.archWidthScale * faceScale;
        const float archDepth = (upper ? 0.047f : 0.044f) * base *
                                dental.archWidthScale * faceScale;
        const float rootLevel = occY +
            (upper ? 0.0115f : -0.0115f) * base * dental.toothSizeScale;
        const float zAdvance = upper ? overjet : 0.0f;
        const float height = (upper ? 0.0075f : 0.0070f) * base;
        std::vector<CharacterSweepSample> ridge;
        for (int k = 0; k <= 10; ++k) {
            const float u = -1.0f + 2.0f * static_cast<float>(k) / 10.0f;
            const float theta = u * 1.30f;
            const float x = 0.5f * archWidth * std::sin(theta);
            const float z = archFront - archDepth * (1.0f - std::cos(theta)) +
                            zAdvance;
            const float taper = 0.62f + 0.38f *
                std::sqrt(std::max(0.0f, 1.0f - 0.85f * u * u));
            ridge.push_back(sample(
                {x, rootLevel, z},
                0.0026f * base * taper, height * taper,
                glm::vec3(0.0f, 1.0f, 0.0f)));
        }
        CharacterPrimitive bone;
        bone.kind = CharacterPrimitiveKind::SweptTube;
        bone.center = glm::vec3(0.0f);
        for (CharacterSweepSample& s : ridge) bone.center += s.position;
        bone.center /= static_cast<float>(ridge.size());
        for (CharacterSweepSample& s : ridge) s.position -= bone.center;
        bone.sweep = std::move(ridge);
        bone.radii = glm::vec3(0.0025f, height, 0.02f);
        bone.profilePower = 2.4f;
        bone.sweepCapScale = 0.72f;
        bone.style = CharacterMaterialStyle::AlveolarBone;
        bone.layer = AnatomicalLayer::Bone;
        bone.bone = upper ? CharacterBoneId::Skull : CharacterBoneId::Mandible;
        bone.region = region;
        bone.blendRadius = 0.0012f;
        bone.surfaceGroup = CharacterSurfaceGroupId::bone(
            static_cast<uint32_t>(bone.bone));
        out.push_back(std::move(bone));
    }
    (void)kPi;
    (void)clamp01;
    return out;
}
