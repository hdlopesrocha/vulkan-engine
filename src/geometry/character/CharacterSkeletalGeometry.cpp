#include "src/geometry/character/CharacterSkeletalGeometry.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

#include <glm/gtc/constants.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtx/quaternion.hpp>

#include "src/core/character/CharacterRegion.hpp"
#include "src/geometry/character/CharacterSurfaceGroup.hpp"
#include "src/geometry/character/CharacterMaterialStyle.hpp"
#include "src/geometry/character/CharacterSkullFrame.hpp"

namespace {

constexpr float kPi = glm::pi<float>();

float clamp01(float v) {
    return std::isfinite(v) ? std::clamp(v, 0.0f, 1.0f) : 0.0f;
}

glm::quat rotX(float a) { return glm::angleAxis(a, glm::vec3(1, 0, 0)); }
glm::quat rotY(float a) { return glm::angleAxis(a, glm::vec3(0, 1, 0)); }
glm::quat rotZ(float a) { return glm::angleAxis(a, glm::vec3(0, 0, 1)); }

glm::quat rotationFromYTo(const glm::vec3& dir) {
    const float len = glm::length(dir);
    if (len < 1.0e-8f) return glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    return glm::normalize(
        glm::rotation(glm::vec3(0.0f, 1.0f, 0.0f), dir / len));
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
                             AnatomicalLayer layer = AnatomicalLayer::Bone) {
    return basePrimitive(CharacterPrimitiveKind::Ellipsoid, center, radii,
                         rot, bone, style, layer, blend);
}

CharacterPrimitive sphere(const glm::vec3& center, float radius,
                          CharacterBoneId bone, float blend = 0.0015f,
                          CharacterMaterialStyle style =
                              CharacterMaterialStyle::Bone,
                          AnatomicalLayer layer = AnatomicalLayer::Bone) {
    return basePrimitive(CharacterPrimitiveKind::Sphere, center,
                         glm::vec3(radius), glm::quat(1, 0, 0, 0), bone,
                         style, layer, blend);
}

CharacterPrimitive roundedBox(const glm::vec3& center,
                              const glm::vec3& halfExtents, float bevel,
                              const glm::quat& rot, CharacterBoneId bone,
                              float blend = 0.0015f,
                              CharacterMaterialStyle style =
                                  CharacterMaterialStyle::Bone,
                              AnatomicalLayer layer = AnatomicalLayer::Bone) {
    CharacterPrimitive p = basePrimitive(
        CharacterPrimitiveKind::RoundedBox, center, halfExtents, rot, bone,
        style, layer, blend);
    p.bevel = std::max(0.0002f,
                       std::min(bevel,
                                std::min(halfExtents.x,
                                         std::min(halfExtents.y,
                                                  halfExtents.z)) * 0.9f));
    return p;
}

CharacterPrimitive capsule(const glm::vec3& a, const glm::vec3& b, float ra,
                           float rb, CharacterBoneId bone,
                           float blend = 0.0015f,
                           CharacterMaterialStyle style =
                               CharacterMaterialStyle::Bone,
                           AnatomicalLayer layer = AnatomicalLayer::Bone) {
    const glm::vec3 delta = b - a;
    const float len = glm::length(delta);
    CharacterPrimitive p = basePrimitive(
        CharacterPrimitiveKind::TaperedCapsule, 0.5f * (a + b),
        glm::vec3(ra, rb, std::max(len * 0.5f, 0.0005f)),
        rotationFromYTo(delta), bone, style, layer, blend);
    return p;
}

CharacterSweepSample sweepSample(const glm::vec3& pos, float width,
                                 float thick, const glm::vec3& normal) {
    CharacterSweepSample s;
    s.position = pos;
    s.radii = glm::vec2(std::max(width, 0.0005f),
                        std::max(thick, 0.0005f));
    s.normal = normal;
    return s;
}

CharacterPrimitive sweptPath(const std::vector<glm::vec3>& points,
                             const std::vector<float>& widths,
                             const std::vector<float>& thicknesses,
                             const std::vector<glm::vec3>& normals,
                             CharacterBoneId bone, float blend,
                             float power = 2.0f, float cap = 1.0f,
                             CharacterMaterialStyle style =
                                 CharacterMaterialStyle::Bone,
                             AnatomicalLayer layer = AnatomicalLayer::Bone) {
    CharacterPrimitive p = basePrimitive(
        CharacterPrimitiveKind::SweptTube, glm::vec3(0.0f),
        glm::vec3(0.005f, 0.005f, 0.05f), glm::quat(1, 0, 0, 0), bone, style,
        layer, blend);
    p.surfaceGroup = CharacterSurfaceGroupId::bone(
        static_cast<uint32_t>(bone));
    const size_t n = points.size();
    glm::vec3 center(0.0f);
    for (const glm::vec3& q : points) center += q;
    if (n > 0) center /= static_cast<float>(n);
    p.center = center;
    p.profilePower = power;
    p.sweepCapScale = cap;
    p.sweep.reserve(n);
    float meanW = 0.0f;
    float meanT = 0.0f;
    float halfLen = 0.0f;
    for (size_t i = 0; i < n; ++i) {
        const glm::vec3 prev = points[i > 0 ? i - 1 : i];
        const glm::vec3 next = points[i + 1 < n ? i + 1 : i];
        const glm::vec3 tangent = next - prev;
        glm::vec3 normal = normals[i];
        if (glm::length(normal) < 1.0e-5f) {
            normal = std::abs(tangent.y) < 0.8f
                ? glm::vec3(0.0f, 1.0f, 0.0f) : glm::vec3(1.0f, 0.0f, 0.0f);
        }
        p.sweep.push_back(sweepSample(points[i] - center, widths[i],
                                      thicknesses[i], normal));
        meanW += widths[i];
        meanT += thicknesses[i];
        if (i > 0) halfLen += 0.5f * glm::length(points[i] - points[i - 1]);
    }
    p.radii = glm::vec3(meanW / std::max<float>(1.0f, static_cast<float>(n)),
                        meanT / std::max<float>(1.0f, static_cast<float>(n)),
                        std::max(halfLen, 0.004f));
    return p;
}

}  // namespace

std::vector<CharacterPrimitive> CharacterSkeletalGeometry::build(
    const CharacterSkeleton& skeleton, const CharacterAnatomyProfile& profile) {
    const auto& restWorld = skeleton.restWorld();
    const auto rest = [&](CharacterBoneId bone) {
        return glm::vec3(restWorld[static_cast<size_t>(bone)][3]);
    };
    const SkeletalMorphology& morph = profile.skeletal;
    const CharacterDentalProfile& dental = profile.dental;
    const CharacterSkullFrame frame = CharacterSkullFrame::derive(skeleton,
                                                                  profile);
    const float stature = std::clamp(profile.proportions.height, 1.35f, 2.15f);
    const float base = stature / 1.75f;
    const float robust = std::clamp(morph.robusticity, 0.8f, 1.2f);
    const float shaftScale = base * std::pow(robust, 0.55f);
    const float boneRadial = base * robust;
    (void)dental;
    std::vector<CharacterPrimitive> out;
    out.reserve(820);
    const CharacterMaterialStyle cartilageStyle =
        CharacterMaterialStyle::Cartilage;
    const CharacterMaterialStyle alveolarStyle =
        CharacterMaterialStyle::AlveolarBone;
    const glm::quat identity(1.0f, 0.0f, 0.0f, 0.0f);

    // ── Legacy primary joint anchors (coverage + joint spheres) ─────────
    const auto addJointCore = [&](CharacterBoneId bone, float radius) {
        out.push_back(sphere(rest(bone), radius * base, bone, 0.0008f));
    };
    addJointCore(CharacterBoneId::Root, 0.002f);
    addJointCore(CharacterBoneId::Spine, 0.004f);
    addJointCore(CharacterBoneId::Chest, 0.004f);
    addJointCore(CharacterBoneId::Neck, 0.004f);
    addJointCore(CharacterBoneId::Head, 0.004f);
    addJointCore(CharacterBoneId::LeftShoulder, 0.006f);
    addJointCore(CharacterBoneId::RightShoulder, 0.006f);
    addJointCore(CharacterBoneId::LeftElbow, 0.005f);
    addJointCore(CharacterBoneId::RightElbow, 0.005f);
    addJointCore(CharacterBoneId::LeftWrist, 0.005f);
    addJointCore(CharacterBoneId::RightWrist, 0.005f);
    addJointCore(CharacterBoneId::LeftHip, 0.006f);
    addJointCore(CharacterBoneId::RightHip, 0.006f);
    addJointCore(CharacterBoneId::LeftKnee, 0.006f);
    addJointCore(CharacterBoneId::RightKnee, 0.006f);
    addJointCore(CharacterBoneId::LeftAnkle, 0.005f);
    addJointCore(CharacterBoneId::RightAnkle, 0.005f);

    // ── Skull and facial skeleton ───────────────────────────────────────
    // Adult craniofacial shell authored from thin, flattened plates and
    // swept arches around CharacterSkullFrame: continuous calvarial vault
    // (frontal/parietal/occipital squamae), a reinforced basicranium, thin
    // temporal/sphenoid/ethmoid plates, open orbital sockets framed by brow
    // and zygomatic rims, a nasal bridge over the piriform aperture, and a
    // U-shaped mandible with ramus/condyle/coronoid/angle/chin. All
    // craniofacial bones share the kSkullBone smooth-union domain so the
    // plates join into one continuous skull surface while keeping each bone's
    // stable identifier for filtering/tests; mandible, hyoid and auditory
    // ossicles stay in their own surface groups for articulation and identity.
    {
        const glm::vec3 c = frame.center;
        const float W = frame.neurocranium.x;
        const float H = frame.neurocranium.y;
        const float L = frame.neurocranium.z;
        const float brow = clamp01((morph.browRidgeScale - 0.65f) / 0.70f);
        const float browScale = 0.88f + 0.24f * brow;
        const float slope = glm::radians(morph.foreheadSlopeDeg);
        const uint32_t skullGroup = CharacterSurfaceGroupId::kSkullBone;
        const auto addSkull = [&](CharacterPrimitive p) {
            p.surfaceGroup = skullGroup;
            out.push_back(std::move(p));
        };
        const auto skullEllipsoid = [&](const glm::vec3& center,
                                        const glm::vec3& radii,
                                        const glm::quat& rot,
                                        CharacterBoneId bone,
                                        float blend = 0.0025f) {
            addSkull(ellipsoid(center, radii, rot, bone, blend));
        };
        const auto skullBox = [&](const glm::vec3& center,
                                  const glm::vec3& halfExtents, float bevel,
                                  const glm::quat& rot, CharacterBoneId bone,
                                  float blend = 0.0020f) {
            addSkull(roundedBox(center, halfExtents, bevel, rot, bone, blend));
        };
        const auto skullCapsule = [&](const glm::vec3& a, const glm::vec3& b,
                                      float ra, float rb,
                                      CharacterBoneId bone,
                                      float blend = 0.0022f) {
            addSkull(capsule(a, b, ra, rb, bone, blend));
        };
        const auto smoothSkullSweep =
            [&](const std::vector<glm::vec3>& ctrl,
                const std::vector<float>& ctrlW,
                const std::vector<float>& ctrlT,
                const std::vector<glm::vec3>& ctrlN,
                CharacterBoneId bone, float blend, float power, float cap,
                uint32_t group) {
            const int n = static_cast<int>(ctrl.size());
            const int count = n <= 1 ? n : std::max(9, 2 * n - 1);
            if (count < 2) return;
            const auto atP = [&](int i) {
                return ctrl[static_cast<size_t>(std::clamp(i, 0, n - 1))];
            };
            const auto atF = [&](const std::vector<float>& v, int i) {
                return v[static_cast<size_t>(std::clamp(i, 0, n - 1))];
            };
            const auto atN = [&](int i) {
                return ctrlN[static_cast<size_t>(std::clamp(i, 0, n - 1))];
            };
            std::vector<glm::vec3> pts;
            std::vector<float> ws, ts;
            std::vector<glm::vec3> ns;
            pts.reserve(static_cast<size_t>(count));
            ws.reserve(static_cast<size_t>(count));
            ts.reserve(static_cast<size_t>(count));
            ns.reserve(static_cast<size_t>(count));
            for (int i = 0; i < count; ++i) {
                const float u = static_cast<float>(i) /
                                static_cast<float>(count - 1);
                const float scaled = u * static_cast<float>(n - 1);
                const int seg = std::min(static_cast<int>(scaled), n - 2);
                const float f = scaled - static_cast<float>(seg);
                const float f2 = f * f;
                const float f3 = f2 * f;
                const glm::vec3 p0 = atP(seg - 1), p1 = atP(seg);
                const glm::vec3 p2 = atP(seg + 1), p3 = atP(seg + 2);
                pts.push_back(0.5f * (2.0f * p1 + (-p0 + p2) * f +
                    (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * f2 +
                    (-p0 + 3.0f * p1 - 3.0f * p2 + p3) * f3));
                ws.push_back(glm::mix(atF(ctrlW, seg + 1),
                                      atF(ctrlW, seg + 2), f));
                ts.push_back(glm::mix(atF(ctrlT, seg + 1),
                                      atF(ctrlT, seg + 2), f));
                glm::vec3 nn = glm::mix(atN(seg + 1), atN(seg + 2), f);
                ns.push_back(glm::length(nn) > 1.0e-5f ? nn : glm::vec3(0,0,1));
            }
            CharacterPrimitive p = sweptPath(pts, ws, ts, ns, bone, blend,
                                             power, cap);
            p.surfaceGroup = group;
            out.push_back(std::move(p));
        };
        const auto skullSweep = [&](const std::vector<glm::vec3>& pts,
                                    const std::vector<float>& widths,
                                    const std::vector<float>& thick,
                                    const std::vector<glm::vec3>& normals,
                                    CharacterBoneId bone, float blend = 0.0022f,
                                    float power = 2.0f, float cap = 0.85f) {
            smoothSkullSweep(pts, widths, thick, normals, bone, blend, power,
                             cap, skullGroup);
        };

        // Cranial base core / upper clivus tying the vault plates to the
        // facial skeleton and condyles.
        skullEllipsoid(c + glm::vec3(0.0f, -0.300f * H, 0.020f * L),
                       {0.220f * W, 0.070f * H, 0.245f * L}, rotX(0.05f),
                       CharacterBoneId::Skull, 0.0030f);
        // Unified neurocranium shell: a smooth ellipsoidal cranial vault that
        // joins the frontal/parietal/occipital/temporal plates into one egg-
        // shaped calvarium instead of a cluster of separate bony lobes. The
        // per-bone plates sit just proud of this surface to preserve bone
        // identity and regional landmarks (brow, temporal squama, occiput).
        skullEllipsoid(
            c + glm::vec3(0.0f, 0.200f * H, -0.070f * L),
            {0.500f * W, 0.400f * H, 0.490f * L}, glm::quat(1.0f,0.0f,0.0f,0.0f),
            CharacterBoneId::Skull, 0.0040f);

        // Frontal bone: shallow convex forehead squama, glabella, arching
        // supraorbital ridge and orbital roof shelves.
        {
            const CharacterBoneId b = CharacterBoneId::Frontal;
            skullEllipsoid(
                c + glm::vec3(0.0f, 0.200f * H, 0.255f * L),
                {0.365f * W, 0.220f * H, 0.130f * L},
                rotX(-0.20f - 0.20f * slope), b, 0.0030f);
            skullEllipsoid(
                c + glm::vec3(0.0f, 0.105f * H, 0.420f * L),
                {0.075f * W * browScale, 0.040f * H * browScale,
                 0.028f * L * browScale}, identity, b, 0.0020f);
            const std::vector<glm::vec3> browPts = {
                c + glm::vec3(-0.285f * W, 0.090f * H + 0.003f * browScale,
                              0.335f * L),
                c + glm::vec3(-0.175f * W, 0.108f * H + 0.005f * browScale,
                              0.400f * L),
                c + glm::vec3(0.0f, 0.108f * H + 0.004f * browScale,
                              0.428f * L),
                c + glm::vec3(0.175f * W, 0.108f * H + 0.005f * browScale,
                              0.400f * L),
                c + glm::vec3(0.285f * W, 0.090f * H + 0.003f * browScale,
                              0.335f * L)};
            const float br = 0.0040f * base * browScale;
            skullSweep(browPts, std::vector<float>(5, br),
                       std::vector<float>(5, br * 0.82f),
                       std::vector<glm::vec3>(5, glm::vec3(0.0f, 0.25f, 0.97f)),
                       b, 0.0024f, 2.1f, 0.8f);
            // Open orbital sockets are framed by the brow ridge above,
            // zygomatic frontal process laterally, maxilla/infraorbital rim
            // below and sphenoid/ethmoid plates recessed behind; no solid
            // roof plate crosses the socket opening.
        }

        // Parietal bones: two broad calvarial plates meeting at the sagittal
        // midline and sweeping back to the lambdoid region.
        for (int s = -1; s <= 1; s += 2) {
            const float sx = static_cast<float>(s);
            const CharacterBoneId b = s > 0 ? CharacterBoneId::LeftParietal
                                             : CharacterBoneId::RightParietal;
            skullEllipsoid(
                c + glm::vec3(sx * 0.205f * W, 0.250f * H, -0.090f * L),
                {0.250f * W, 0.270f * H, 0.300f * L},
                rotY(sx * -0.06f), b, 0.0030f);
        }

        // Occipital bone: posterior squama plate, basilar part and occipital
        // condyles framing the central foramen-magnum gap.
        {
            const CharacterBoneId b = CharacterBoneId::Occipital;
            skullEllipsoid(
                c + glm::vec3(0.0f, -0.085f * H, -0.400f * L),
                {0.330f * W, 0.320f * H, 0.070f * L}, rotX(0.10f), b,
                0.0028f);
            skullEllipsoid(
                c + glm::vec3(0.0f, -0.400f * H, -0.235f * L),
                {0.150f * W, 0.090f * H, 0.125f * L}, rotX(-0.04f), b,
                0.0028f);
            for (int s = -1; s <= 1; s += 2) {
                const float sx = static_cast<float>(s);
                skullEllipsoid(
                    c + glm::vec3(sx * 0.095f * W, -0.515f * H,
                                  -0.250f * L),
                    {0.062f * W, 0.046f * H, 0.066f * L},
                    rotY(sx * 0.12f), b, 0.0022f);
            }
        }

        // Temporal bones: thin squamous plates flush with the vault sides,
        // mastoid and styloid processes, zygomatic root and petrous ridge.
        for (int s = -1; s <= 1; s += 2) {
            const float sx = static_cast<float>(s);
            const CharacterBoneId b = s > 0 ? CharacterBoneId::LeftTemporal
                                             : CharacterBoneId::RightTemporal;
            skullEllipsoid(
                c + glm::vec3(sx * 0.440f * W, -0.045f * H, -0.010f * L),
                {0.045f * W, 0.200f * H, 0.220f * L},
                rotY(sx * 0.08f), b, 0.0022f);
            skullCapsule(
                c + glm::vec3(sx * 0.390f * W, -0.250f * H, -0.155f * L),
                c + glm::vec3(sx * 0.375f * W, -0.470f * H, -0.145f * L),
                0.0125f * W + 0.003f * base, 0.006f * W + 0.002f * base,
                b, 0.0022f);
            skullCapsule(
                c + glm::vec3(sx * 0.340f * W, -0.320f * H, -0.040f * L),
                c + glm::vec3(sx * 0.320f * W, -0.550f * H, 0.010f * L),
                0.0030f * base, 0.0015f * base, b, 0.0016f);
            skullCapsule(
                c + glm::vec3(sx * 0.485f * W, -0.050f * H, 0.150f * L),
                c + glm::vec3(sx * 0.495f * W, -0.025f * H, -0.030f * L),
                0.0052f * base, 0.0040f * base, b, 0.0020f);
            skullCapsule(
                c + glm::vec3(sx * 0.285f * W, -0.285f * H, -0.095f * L),
                c + glm::vec3(sx * 0.395f * W, -0.265f * H, 0.075f * L),
                0.0070f * base, 0.0055f * base, b, 0.0020f);
        }

        // Sphenoid bone: body, lesser/greater wings and pterygoid plates.
        {
            const CharacterBoneId b = CharacterBoneId::Sphenoid;
            skullEllipsoid(c + glm::vec3(0.0f, -0.185f * H, 0.250f * L),
                           {0.110f * W, 0.110f * H, 0.085f * L}, identity, b,
                           0.0025f);
            skullEllipsoid(c + glm::vec3(0.0f, -0.060f * H, 0.300f * L),
                           {0.095f * W, 0.028f * H, 0.040f * L}, identity, b,
                           0.0020f);
            for (int s = -1; s <= 1; s += 2) {
                const float sx = static_cast<float>(s);
                skullEllipsoid(
                    c + glm::vec3(sx * 0.275f * W, -0.120f * H, 0.215f * L),
                    {0.125f * W, 0.075f * H, 0.075f * L},
                    rotY(sx * -0.25f), b, 0.0022f);
                skullEllipsoid(
                    c + glm::vec3(sx * 0.140f * W, -0.010f * H, 0.330f * L),
                    {0.110f * W, 0.026f * H, 0.036f * L},
                    rotY(sx * -0.15f), b, 0.0018f);
                skullCapsule(
                    c + glm::vec3(sx * 0.135f * W, -0.230f * H, 0.270f * L),
                    c + glm::vec3(sx * 0.115f * W, -0.435f * H, 0.245f * L),
                    0.0035f * base, 0.0025f * base, b, 0.0018f);
            }
        }

        // Ethmoid bone: cribriform plate, perpendicular plate and thin medial
        // orbital laminae.
        {
            const CharacterBoneId b = CharacterBoneId::Ethmoid;
            skullBox(c + glm::vec3(0.0f, -0.050f * H, 0.265f * L),
                     {0.070f * W, 0.018f * H, 0.045f * L}, 0.0015f * base,
                     identity, b, 0.0018f);
            skullBox(c + glm::vec3(0.0f, -0.245f * H, 0.375f * L),
                     {0.012f * W, 0.165f * H, 0.035f * L}, 0.0012f * base,
                     identity, b, 0.0016f);
            for (int s = -1; s <= 1; s += 2) {
                const float sx = static_cast<float>(s);
                skullBox(
                    c + glm::vec3(sx * 0.115f * W, -0.130f * H, 0.315f * L),
                    {0.025f * W, 0.115f * H, 0.036f * L}, 0.0012f * base,
                    rotY(sx * -0.08f), b, 0.0018f);
            }
        }

        // Vomer: vertical posterior nasal septum.
        skullBox(c + glm::vec3(0.0f, -0.350f * H, 0.400f * L),
                 {0.012f * W, 0.165f * H, 0.026f * L}, 0.0012f * base,
                 identity, CharacterBoneId::Vomer, 0.0015f);

        // Zygomatic bones: malar body, frontal process, complete zygomatic
        // arch to the temporal root and infraorbital rim.
        for (int s = -1; s <= 1; s += 2) {
            const float sx = static_cast<float>(s);
            const CharacterBoneId b = s > 0 ? CharacterBoneId::LeftZygomatic
                                             : CharacterBoneId::RightZygomatic;
            skullEllipsoid(
                c + glm::vec3(sx * 0.400f * W, -0.190f * H, 0.340f * L),
                {0.070f * W, 0.062f * H, 0.038f * L},
                rotY(sx * -0.30f), b, 0.0018f);
            skullCapsule(
                c + glm::vec3(sx * 0.350f * W, -0.190f * H, 0.380f * L),
                c + glm::vec3(sx * 0.310f * W, -0.030f * H, 0.360f * L),
                0.0038f * base, 0.0028f * base, b, 0.0016f);
            const std::vector<glm::vec3> arch = {
                c + glm::vec3(sx * 0.425f * W, -0.165f * H, 0.315f * L),
                c + glm::vec3(sx * 0.465f * W, -0.135f * H, 0.160f * L),
                c + glm::vec3(sx * 0.482f * W, -0.100f * H, -0.010f * L),
                c + glm::vec3(sx * 0.490f * W, -0.070f * H, -0.120f * L)};
            const float ar = 0.0034f * base;
            skullSweep(arch, {ar, ar * 0.95f, ar * 0.88f, ar * 0.78f},
                       {ar * 0.82f, ar * 0.78f, ar * 0.72f, ar * 0.64f},
                       std::vector<glm::vec3>(4, glm::vec3(sx * 0.65f, 0.1f, 0.75f)),
                       b, 0.0020f, 2.1f, 0.9f);
            skullCapsule(
                c + glm::vec3(sx * 0.155f * W, -0.190f * H, 0.415f * L),
                c + glm::vec3(sx * 0.345f * W, -0.165f * H, 0.375f * L),
                0.0028f * base, 0.0025f * base, b, 0.0014f);
        }

        // Maxillae: body, frontal process, curved alveolar arch, canine
        // eminence and hard palate forming the lower orbital floor/upper jaw.
        for (int s = -1; s <= 1; s += 2) {
            const float sx = static_cast<float>(s);
            const CharacterBoneId b = s > 0 ? CharacterBoneId::LeftMaxilla
                                             : CharacterBoneId::RightMaxilla;
            // Flat-topped maxillary body plate: forms the anterior cheek
            // surface, the floor of the orbit and the lateral margin of the
            // piriform aperture in one continuous rounded slab.
            skullBox(
                c + glm::vec3(sx * 0.255f * W, -0.355f * H, 0.320f * L),
                {0.160f * W, 0.155f * H, 0.065f * L}, 0.0110f * base,
                rotY(sx * -0.08f), b, 0.0020f);
            // Medial orbital rim / frontal process.
            skullCapsule(
                c + glm::vec3(sx * 0.125f * W, -0.275f * H, 0.380f * L),
                c + glm::vec3(sx * 0.155f * W, -0.060f * H, 0.355f * L),
                0.0034f * base, 0.0026f * base, b, 0.0014f);
            const std::vector<glm::vec3> alveolar = {
                c + glm::vec3(sx * 0.030f * W, -0.470f * H, 0.420f * L),
                c + glm::vec3(sx * 0.095f * W, -0.482f * H, 0.402f * L),
                c + glm::vec3(sx * 0.165f * W, -0.472f * H, 0.320f * L),
                c + glm::vec3(sx * 0.185f * W, -0.442f * H, 0.210f * L)};
            const float aw = 0.0062f * base;
            skullSweep(alveolar, {aw * 0.95f, aw, aw * 1.02f, aw * 0.88f},
                       {aw * 0.84f, aw * 0.88f, aw * 0.90f, aw * 0.78f},
                       std::vector<glm::vec3>(4, glm::vec3(sx * 0.12f, -0.1f, 0.98f)),
                       b, 0.0022f, 2.15f, 0.95f);
            skullEllipsoid(
                c + glm::vec3(sx * 0.125f * W, -0.450f * H, 0.395f * L),
                {0.038f * W, 0.045f * H, 0.028f * L}, identity, b, 0.0018f);
            skullBox(
                c + glm::vec3(sx * 0.085f * W, -0.460f * H, 0.265f * L),
                {0.075f * W, 0.018f * H, 0.090f * L}, 0.0022f * base,
                identity, b, 0.0020f);
        }

        // Nasal bones, lacrimals, palatines and inferior nasal conchae.
        for (int s = -1; s <= 1; s += 2) {
            const float sx = static_cast<float>(s);
            const CharacterBoneId nasal =
                s > 0 ? CharacterBoneId::LeftNasal
                      : CharacterBoneId::RightNasal;
            skullCapsule(
                c + glm::vec3(sx * 0.030f * W, -0.015f * H, 0.430f * L),
                c + glm::vec3(sx * 0.062f * W, -0.180f * H, 0.465f * L),
                0.0030f * base, 0.0040f * base, nasal, 0.0014f);
            const CharacterBoneId lac =
                s > 0 ? CharacterBoneId::LeftLacrimal
                      : CharacterBoneId::RightLacrimal;
            skullBox(
                c + glm::vec3(sx * 0.155f * W, -0.065f * H, 0.365f * L),
                {0.020f * W, 0.050f * H, 0.024f * L}, 0.0012f * base,
                rotY(sx * -0.12f), lac, 0.0014f);
            const CharacterBoneId pal =
                s > 0 ? CharacterBoneId::LeftPalatine
                      : CharacterBoneId::RightPalatine;
            skullBox(
                c + glm::vec3(sx * 0.115f * W, -0.415f * H, 0.245f * L),
                {0.038f * W, 0.058f * H, 0.038f * L}, 0.0016f * base,
                rotY(sx * 0.12f), pal, 0.0016f);
            const CharacterBoneId concha =
                s > 0 ? CharacterBoneId::LeftInferiorNasalConcha
                      : CharacterBoneId::RightInferiorNasalConcha;
            skullCapsule(
                c + glm::vec3(sx * 0.055f * W, -0.320f * H, 0.390f * L),
                c + glm::vec3(sx * 0.115f * W, -0.335f * H, 0.355f * L),
                0.0024f * base, 0.0018f * base, concha, 0.0012f);
        }

        // Mandible: U-shaped body, angle, ramus, condyle, coronoid process,
        // mental protuberance/ridge and genial tubercles. Kept in its own
        // smooth-union group so the jaw articulates independently.
        {
            const CharacterBoneId b = CharacterBoneId::Mandible;
            const glm::vec3 chin = frame.chin;
            out.push_back(ellipsoid(
                chin + glm::vec3(0.0f, 0.002f * base, -0.004f * base),
                {0.020f * base * (0.88f + 0.12f * morph.chinProjectionScale),
                 0.010f * base, 0.009f * base}, identity, b, 0.0022f));
            smoothSkullSweep(
                {chin + glm::vec3(-0.018f * base, 0.006f * base,
                                  -0.005f * base),
                 chin + glm::vec3(0.0f, 0.008f * base, 0.002f * base),
                 chin + glm::vec3(0.018f * base, 0.006f * base,
                                  -0.005f * base)},
                {0.0048f * base, 0.0052f * base, 0.0048f * base},
                {0.0040f * base, 0.0044f * base, 0.0040f * base},
                std::vector<glm::vec3>(3, glm::vec3(0.0f, 0.2f, 0.98f)), b,
                0.0018f, 2.05f, 0.85f,
                CharacterSurfaceGroupId::bone(static_cast<uint32_t>(b)));
            for (int s = -1; s <= 1; s += 2) {
                const float sx = static_cast<float>(s);
                const float mw = 0.0070f * base * std::pow(robust, 0.35f);
                const glm::vec3 bodyFront =
                    chin + glm::vec3(sx * 0.005f * base, 0.004f * base,
                                     -0.005f * base);
                const glm::vec3 premolar(
                    sx * 0.014f * base, chin.y + 0.006f * base,
                    chin.z - 0.010f * base);
                const glm::vec3 molar(
                    sx * 0.026f * base, chin.y + 0.010f * base,
                    chin.z - 0.030f * base);
                const glm::vec3 angle(
                    sx * 0.041f * base, chin.y + 0.016f * base,
                    frame.mandiblePivot.z - 0.022f * base);
                const glm::vec3 ramusTop(
                    sx * 0.041f * base, frame.mandiblePivot.y,
                    frame.mandiblePivot.z);
                const glm::vec3 coronoid(
                    sx * 0.032f * base,
                    frame.mandiblePivot.y + 0.020f * base,
                    frame.mandiblePivot.z + 0.022f * base);
                smoothSkullSweep(
                    {bodyFront, premolar, molar, angle},
                    {mw * 0.86f, mw * 0.94f, mw * 0.98f, mw * 0.92f},
                    {mw * 0.82f, mw * 0.88f, mw * 0.90f, mw * 0.84f},
                    std::vector<glm::vec3>(4,
                                           glm::vec3(sx * 0.22f, -0.12f, 0.96f)),
                    b, 0.0022f, 2.1f, 0.9f,
                    CharacterSurfaceGroupId::bone(static_cast<uint32_t>(b)));
                out.push_back(capsule(angle, ramusTop, mw * 0.88f,
                                      mw * 0.52f, b, 0.0022f));
                out.push_back(capsule(
                    glm::mix(angle, ramusTop, 0.55f), coronoid,
                    mw * 0.62f, mw * 0.34f, b, 0.0018f));
                out.push_back(ellipsoid(
                    angle, {0.009f * base, 0.010f * base, 0.008f * base},
                    rotY(sx * 0.25f), b, 0.0020f));
                out.push_back(ellipsoid(
                    ramusTop,
                    {0.0085f * base * std::pow(robust, 0.35f),
                     0.0050f * base, 0.0090f * base * std::pow(robust, 0.35f)},
                    rotY(sx * -0.20f), b, 0.0016f));
            }
        }
        // Hyoid bone: body and greater/lesser horns.
        {
            const CharacterBoneId b = CharacterBoneId::Hyoid;
            const glm::vec3 hp = rest(CharacterBoneId::Hyoid);
            out.push_back(ellipsoid(
                hp, {0.013f * base, 0.005f * base, 0.006f * base},
                identity, b, 0.0010f));
            for (int s = -1; s <= 1; s += 2) {
                out.push_back(capsule(
                    hp + glm::vec3(static_cast<float>(s) * 0.010f * base,
                                   0.0f, -0.002f * base),
                    hp + glm::vec3(static_cast<float>(s) * 0.026f * base,
                                   0.008f * base, -0.014f * base),
                    0.0035f * base, 0.0022f * base, b, 0.0008f));
            }
        }
        // Auditory ossicles (malleus, incus, stapes) per side.
        for (int side = 0; side < 2; ++side) {
            const bool left = side == 0;
            const CharacterBoneId bones[3] = {
                left ? CharacterBoneId::LeftMalleus
                     : CharacterBoneId::RightMalleus,
                left ? CharacterBoneId::LeftIncus
                     : CharacterBoneId::RightIncus,
                left ? CharacterBoneId::LeftStapes
                     : CharacterBoneId::RightStapes};
            const glm::vec3 r[3] = {
                {0.0034f * base, 0.0045f * base, 0.0032f * base},
                {0.0030f * base, 0.0034f * base, 0.0030f * base},
                {0.0018f * base, 0.0013f * base, 0.0022f * base}};
            for (int i = 0; i < 3; ++i) {
                const glm::vec3 p = rest(bones[i]);
                out.push_back(ellipsoid(
                    p, r[i],
                    i == 2 ? rotZ(left ? 0.4f : -0.4f) : identity, bones[i],
                    0.0004f));
            }
        }
    }

    // ── Vertebral column, sacrum, coccyx, discs and ligaments ───────────
    struct VertebraSpec {
        CharacterBoneId bone;
        float bodyW, bodyD, bodyH;
        float spinousLen, spinousDrop;
        bool bifid;
        float transverseLen;
        bool thoracic;
        bool lumbar;
        bool cervical;
    };
    std::vector<VertebraSpec> specs;
    specs.reserve(24);
    const auto addVertebraSpine = [&](int regionKind) {
        // regionKind: 0 cervical, 1 thoracic, 2 lumbar
        for (int i = 0; i < 7; ++i) {
            const CharacterBoneId b = static_cast<CharacterBoneId>(
                (regionKind == 0)
                    ? static_cast<uint32_t>(CharacterBoneId::Cervical1) + i
                    : (regionKind == 1)
                        ? static_cast<uint32_t>(CharacterBoneId::Thoracic1) + i
                        : static_cast<uint32_t>(CharacterBoneId::Lumbar1) + i);
            if ((regionKind == 0 && i >= 3) || (regionKind == 1 && i >= 3) ||
                (regionKind == 2 && i >= 3))
                continue;
            specs.push_back({b, 0, 0, 0, 0, 0, false, 0, false, false, false});
        }
    };
    (void)addVertebraSpine;
    // Build ordered list of mobile vertebrae C1..L5 with level parameters.
    // Cervical bodies broaden toward C7; thoracic bodies heart-shaped and
    // gradually larger; lumbar bodies large and kidney-shaped increasing to L5.
    const std::array<CharacterBoneId, 7> cervicalBones = {
        CharacterBoneId::Cervical1, CharacterBoneId::Cervical2,
        CharacterBoneId::Cervical3, CharacterBoneId::Cervical4,
        CharacterBoneId::Cervical5, CharacterBoneId::Cervical6,
        CharacterBoneId::Cervical7};
    const std::array<CharacterBoneId, 12> thoracicBones = {
        CharacterBoneId::Thoracic1, CharacterBoneId::Thoracic2,
        CharacterBoneId::Thoracic3, CharacterBoneId::Thoracic4,
        CharacterBoneId::Thoracic5, CharacterBoneId::Thoracic6,
        CharacterBoneId::Thoracic7, CharacterBoneId::Thoracic8,
        CharacterBoneId::Thoracic9, CharacterBoneId::Thoracic10,
        CharacterBoneId::Thoracic11, CharacterBoneId::Thoracic12};
    const std::array<CharacterBoneId, 5> lumbarBones = {
        CharacterBoneId::Lumbar1, CharacterBoneId::Lumbar2,
        CharacterBoneId::Lumbar3, CharacterBoneId::Lumbar4,
        CharacterBoneId::Lumbar5};

    struct DiscEntry {
        glm::vec3 center;
        float w, d, h;
        int region;
        CharacterBoneId bone;
    };
    std::vector<DiscEntry> discs;
    discs.reserve(23);

    const auto emitVertebra = [&](CharacterBoneId bone, int kind, int level,
                                  float bw, float bd, float bh,
                                  float spinLen, float spinDrop,
                                  float transLen, bool bifid) {
        const glm::vec3 p = rest(bone);
        const float s = base * std::pow(robust, 0.35f);
        const float w = bw * s, d = bd * s, h = bh * s;
        const CharacterRegion reg = characterRegionForBone(bone);
        (void)reg;
        if (bone == CharacterBoneId::Cervical1) {
            // Atlas: anterior and posterior arches, lateral masses, transverse
            // processes, fovea dentis and no body/disc.
            out.push_back(capsule(
                p + glm::vec3(-0.012f * s, 0.0f, 0.010f * s),
                p + glm::vec3(0.012f * s, 0.0f, 0.010f * s),
                0.0038f * s, 0.0038f * s, bone, 0.0008f));
            out.push_back(capsule(
                p + glm::vec3(-0.014f * s, 0.0f, -0.010f * s),
                p + glm::vec3(0.014f * s, 0.0f, -0.010f * s),
                0.0032f * s, 0.0032f * s, bone, 0.0008f));
            for (int side = -1; side <= 1; side += 2) {
                const float sx = static_cast<float>(side);
                out.push_back(ellipsoid(
                    p + glm::vec3(sx * 0.0115f * s, 0.0f, 0.0f),
                    {0.0048f * s, 0.0072f * s, 0.0085f * s}, identity, bone,
                    0.0008f));
                out.push_back(capsule(
                    p + glm::vec3(sx * 0.014f * s, 0.0f, 0.0f),
                    p + glm::vec3(sx * (0.014f + transLen) * s, 0.0f,
                                  -0.004f * s),
                    0.0032f * s, 0.0024f * s, bone, 0.0008f));
            }
            out.push_back(ellipsoid(
                p + glm::vec3(0.0f, 0.0f, -0.010f * s),
                {0.0045f * s, 0.0045f * s, 0.0045f * s}, identity, bone,
                0.0008f));
            return;
        }
        // Body.
        const glm::quat bodyRot = kind == 1
            ? rotX(0.0f)
            : identity;
        out.push_back(roundedBox(
            p, {0.5f * w, 0.5f * h, 0.5f * d}, 0.18f * std::min(w, d),
            bodyRot, bone, 0.0016f));
        if (bone == CharacterBoneId::Cervical2) {
            // Odontoid process (dens) projects superiorly to atlas.
            out.push_back(capsule(
                p + glm::vec3(0.0f, 0.45f * h, 0.10f * d),
                p + glm::vec3(0.0f, 0.45f * h + 0.016f * s, 0.06f * d),
                0.42f * 0.5f * w, 0.30f * 0.5f * w, bone, 0.0010f));
        }
        // Pedicles + laminae forming the neural arch (two capsules); transverse
        // processes and spinous process; articular facets.
        for (int side = -1; side <= 1; side += 2) {
            const float sx = static_cast<float>(side);
            const glm::vec3 pedicle(
                p + glm::vec3(sx * 0.34f * w, 0.05f * h,
                              -0.32f * d));
            const glm::vec3 lamina(
                p + glm::vec3(sx * 0.16f * w, 0.02f * h,
                              -0.70f * d));
            out.push_back(capsule(
                pedicle, lamina, 0.10f * w, 0.085f * w, bone, 0.0014f));
            out.push_back(capsule(
                p + glm::vec3(sx * 0.34f * w, 0.06f * h, -0.20f * d),
                p + glm::vec3(sx * (0.34f * w + transLen * s),
                              0.08f * h,
                              kind == 1 ? -0.15f * d : -0.22f * d),
                0.075f * w, 0.050f * w, bone, 0.0014f));
            // Superior and inferior articular processes.
            if (kind != 0 || bone != CharacterBoneId::Cervical2) {
                out.push_back(ellipsoid(
                    p + glm::vec3(sx * 0.26f * w, 0.52f * h + 0.003f * s,
                                  -0.42f * d),
                    {0.075f * w, 0.16f * h + 0.002f * s, 0.055f * d},
                    rotX(kind == 1 ? -0.25f : 0.15f), bone, 0.0010f));
                out.push_back(ellipsoid(
                    p + glm::vec3(sx * 0.25f * w, -0.52f * h - 0.003f * s,
                                  -0.46f * d),
                    {0.070f * w, 0.14f * h + 0.002f * s, 0.050f * d},
                    rotX(kind == 1 ? -0.25f : 0.15f), bone, 0.0010f));
            }
            // Thoracic costal articulations are carried by the transverse
            // process and posterolateral body contact surface; the previous
            // 48 tiny facet ellipsoids were redundant with those features
            // and consumed primitive budget without affecting the silhouette.
        }
        // Spinous process: bifid C2-C6, long non-bifid C7; progressively
        // slender/downward thoracic; broad hatchet lumbar.
        const glm::vec3 spinStart =
            p + glm::vec3(0.0f, 0.02f * h, -0.72f * d);
        const glm::vec3 spinEnd =
            p + glm::vec3(0.0f, spinDrop * s, -(0.72f * d + spinLen * s));
        if (bifid) {
            for (int side = -1; side <= 1; side += 2) {
                out.push_back(capsule(
                    spinStart,
                    spinEnd + glm::vec3(static_cast<float>(side) * 0.22f * w,
                                        0.0f, 0.0f),
                    0.070f * w, 0.038f * w, bone, 0.0009f));
            }
        } else {
            out.push_back(capsule(spinStart, spinEnd, 0.080f * w,
                                  kind == 2 ? 0.070f * w : 0.045f * w, bone,
                                  0.0010f));
        }
        (void)level;
    };

    // Emit cervical C1-C7.
    {
        const float bw[7] = {0.028f, 0.022f, 0.022f, 0.023f, 0.024f, 0.025f,
                             0.026f};
        const float bd[7] = {0.020f, 0.017f, 0.017f, 0.018f, 0.019f, 0.020f,
                             0.021f};
        const float bh[7] = {0.012f, 0.014f, 0.012f, 0.012f, 0.012f, 0.013f,
                             0.014f};
        for (int i = 0; i < 7; ++i) {
            const bool bifid = i >= 1 && i <= 5;
            emitVertebra(cervicalBones[i], 0, i, bw[i], bd[i], bh[i],
                         i == 0 ? 0.018f : (i == 6 ? 0.036f : 0.018f),
                         i == 0 ? -0.004f : -0.010f, 0.016f, bifid);
        }
        // Discs C2-C3 through C7-T1 handled below with thoracic chain.
    }
    // Emit thoracic T1-T12.
    {
        for (int i = 0; i < 12; ++i) {
            const float t = static_cast<float>(i) / 11.0f;
            const float bw = 0.026f + 0.012f * t;
            const float bd = 0.020f + 0.010f * t;
            const float bh = 0.016f + 0.006f * t;
            emitVertebra(thoracicBones[i], 1, i, bw, bd, bh,
                         0.028f + 0.020f * t, -0.016f - 0.014f * t,
                         0.020f + 0.006f * t, false);
        }
    }
    // Emit lumbar L1-L5.
    {
        for (int i = 0; i < 5; ++i) {
            const float t = static_cast<float>(i) / 4.0f;
            const float bw = 0.036f + 0.012f * t;
            const float bd = 0.028f + 0.008f * t;
            const float bh = 0.023f + 0.005f * t;
            emitVertebra(lumbarBones[i], 2, i, bw, bd, bh,
                         0.024f + 0.006f * t, -0.004f, 0.030f + 0.006f * t,
                         false);
        }
    }
    // Intervertebral discs: C2-C3 ... C7-T1, T1-T2 ... T12-L1, L1-L2 ... L5-S1.
    // No disc at occipito-atlantal or atlanto-axial joints.
    {
        std::vector<CharacterBoneId> chain;
        chain.insert(chain.end(), cervicalBones.begin() + 1,
                     cervicalBones.end());  // C2..C7
        chain.insert(chain.end(), thoracicBones.begin(), thoracicBones.end());
        chain.insert(chain.end(), lumbarBones.begin(), lumbarBones.end());
        const auto discHeightFor = [&](size_t index) {
            if (index < 6) return 0.0048f;       // cervical
            if (index < 18) return 0.0055f;      // thoracic
            return 0.0090f;                      // lumbar
        };
        std::vector<CharacterBoneId> discChain = chain;
        discChain.push_back(CharacterBoneId::Sacrum);
        for (size_t i = 0; i + 1 < discChain.size(); ++i) {
            const glm::vec3 a = rest(discChain[i]);
            const glm::vec3 b = rest(discChain[i + 1]);
            const int kind = i < 6 ? 0 : (i < 18 ? 1 : 2);
            const float h = discHeightFor(i) * base;
            const glm::vec3 center = glm::mix(a, b, 0.50f);
            float w = (kind == 0 ? 0.024f : (kind == 1 ? 0.031f : 0.044f)) *
                      base;
            float d = (kind == 0 ? 0.018f : (kind == 1 ? 0.024f : 0.034f)) *
                      base;
            // Annulus fibrosus and nucleus pulposus (distinct material
            // styles) in the Bone/Spine visualization layer.
            CharacterPrimitive annulus = roundedBox(
                center, {0.44f * w, 0.5f * h, 0.44f * d},
                0.22f * std::min(w, d), identity, discChain[i],
                0.0004f, CharacterMaterialStyle::Cartilage,
                AnatomicalLayer::Bone);
            annulus.surfaceGroup = CharacterSurfaceGroupId::bone(
                static_cast<uint32_t>(discChain[i]));
            out.push_back(annulus);
            CharacterPrimitive nucleus = ellipsoid(
                center, {0.22f * w, 0.26f * h, 0.22f * d}, identity,
                discChain[i], 0.0004f, CharacterMaterialStyle::NucleusPulposus,
                AnatomicalLayer::Bone);
            nucleus.surfaceGroup = annulus.surfaceGroup;
            out.push_back(nucleus);
        }
        // Sacrum (5 fused segments), promontory, alae, foramina, canal.
        {
            const glm::vec3 sp = rest(CharacterBoneId::Sacrum);
            const float sw = morph.sacrumWidthM(stature);
            const float sl = morph.sacrumLengthM(stature);
            const float tilt = glm::radians(morph.sacrumTiltDeg);
            const float s = base * std::pow(robust, 0.35f);
            const glm::vec3 top = sp + glm::vec3(0.0f, 0.52f * sl,
                                                 -0.02f * sl);
            const glm::vec3 apex = sp + glm::vec3(0.0f, -0.52f * sl,
                                                  -0.34f * sl);
            for (int seg = 0; seg < 5; ++seg) {
                const float t0 = static_cast<float>(seg) / 5.0f;
                const float t1 = static_cast<float>(seg + 1) / 5.0f;
                const glm::vec3 center =
                    glm::mix(top, apex, 0.5f * (t0 + t1));
                const float segW = sw * (1.0f - 0.62f * t0);
                const float segD = 0.032f * s * (1.0f - 0.35f * t0);
                const float segH = (sl / 5.0f) * 0.92f;
                const glm::quat rot = rotX(-tilt * 0.25f);
                out.push_back(roundedBox(
                    center, {0.5f * segW, 0.5f * segH, 0.5f * segD},
                    0.15f * std::min(segW, segD), rot,
                    CharacterBoneId::Sacrum, 0.0018f));
            }
            // Promontory (anterior-superior lip) and sacral alae/wings.
            out.push_back(ellipsoid(
                top + glm::vec3(0.0f, -0.004f * s, -0.020f * s),
                {0.28f * sw, 0.022f * s, 0.022f * s}, identity,
                CharacterBoneId::Sacrum, 0.0018f));
            for (int side = -1; side <= 1; side += 2) {
                const float sx = static_cast<float>(side);
                out.push_back(ellipsoid(
                    top + glm::vec3(sx * 0.42f * sw, -0.008f * s,
                                    -0.010f * s),
                    {0.26f * sw, 0.060f * s, 0.026f * s},
                    rotZ(sx * -0.28f), CharacterBoneId::Sacrum, 0.0020f));
                // Auricular (sacroiliac) surface facet.
                out.push_back(ellipsoid(
                    sp + glm::vec3(sx * 0.46f * sw, 0.30f * sl,
                                   -0.04f * s),
                    {0.020f * s, 0.095f * sl, 0.030f * s},
                    rotY(sx * 0.12f), CharacterBoneId::Sacrum, 0.0016f));
                // Sacral hiatus cornua flanking the inferior opening.
                out.push_back(capsule(
                    apex + glm::vec3(sx * 0.10f * sw, 0.018f * s,
                                     -0.010f * s),
                    apex + glm::vec3(sx * 0.14f * sw, -0.010f * s,
                                     -0.006f * s),
                    0.020f * s, 0.008f * s, CharacterBoneId::Sacrum,
                    0.0012f));
            }
            // Coccyx: 4 fused rudimentary segments descending from sacral
            // apex.
            const glm::vec3 cp = rest(CharacterBoneId::Coccyx);
            for (int seg = 0; seg < 4; ++seg) {
                const float t = static_cast<float>(seg) / 3.0f;
                const glm::vec3 ctr = cp + glm::vec3(
                    0.0f, 0.018f * base * (1.0f - t) - 0.010f * seg * base,
                    -0.010f * base * t);
                const float r = (0.008f - 0.0014f * seg) * base;
                out.push_back(ellipsoid(
                    ctr, {r * 0.9f, r * 0.7f, r},
                    rotX(-0.25f), CharacterBoneId::Coccyx, 0.0012f));
            }
        }
        // Longitudinal spinal ligaments (anterior/posterior) and ligamentum
        // flavum along the mobile column.
        std::vector<glm::vec3> antPath;
        std::vector<glm::vec3> postPath;
        std::vector<glm::vec3> flavumPath;
        for (size_t i = 0; i < chain.size(); ++i) {
            const glm::vec3 p = rest(chain[i]);
            antPath.push_back(p + glm::vec3(0.0f, 0.0f, 0.020f * base));
            postPath.push_back(p + glm::vec3(0.0f, 0.0f, -0.020f * base));
            flavumPath.push_back(p + glm::vec3(0.0f, 0.004f * base,
                                               -0.040f * base));
        }
        const auto addLig = [&](const std::vector<glm::vec3>& pts, float w) {
            std::vector<float> ws(pts.size(), w);
            std::vector<float> ts(pts.size(), w * 0.6f);
            std::vector<glm::vec3> ns(pts.size(), glm::vec3(0, 0, 1));
            CharacterPrimitive p = sweptPath(
                pts, ws, ts, ns, CharacterBoneId::Spine, 0.0012f, 2.0f,
                0.75f, CharacterMaterialStyle::Ligament,
                AnatomicalLayer::LigamentCapsule);
            p.surfaceGroup = 2400u;
            out.push_back(std::move(p));
        };
        addLig(antPath, 0.0045f * base);
        addLig(postPath, 0.0035f * base);
        addLig(flavumPath, 0.0030f * base);
        (void)discs;
    }

    // ── Rib cage, costal cartilages and sternum ──────────────────────────
    {
        const glm::vec3 sternumRest = rest(CharacterBoneId::Sternum);
        const float sternumZ = sternumRest.z;
        const float thorW = morph.thoracicWidthM(stature);
        const float thorD = morph.thoracicDepthM(stature);
        const float ribScale = base * std::pow(robust, 0.35f);
        const float manubriumTop = sternumRest.y + 0.056f * base;
        const float manubriumBottom = sternumRest.y + 0.012f * base;
        const float bodyTop = manubriumBottom - 0.004f * base;
        const float bodyBottom = sternumRest.y - 0.102f * base;
        const float xiphoidTip = sternumRest.y - 0.160f * base;
        // Sternum: manubrium, sternal angle, body, xiphoid process.
        {
            const CharacterBoneId b = CharacterBoneId::Sternum;
            out.push_back(roundedBox(
                {0.0f, 0.5f * (manubriumTop + manubriumBottom), sternumZ},
                {0.026f * base, 0.5f * (manubriumTop - manubriumBottom),
                 0.010f * base}, 0.007f * base, rotX(0.10f), b, 0.0020f));
            out.push_back(ellipsoid(
                {0.0f, manubriumBottom - 0.001f * base, sternumZ + 0.002f * base},
                {0.024f * base, 0.005f * base, 0.008f * base}, identity, b,
                0.0015f));
            out.push_back(roundedBox(
                {0.0f, 0.5f * (bodyTop + bodyBottom), sternumZ},
                {0.021f * base, 0.5f * (bodyTop - bodyBottom), 0.0085f * base},
                0.006f * base, rotX(0.05f), b, 0.0020f));
            out.push_back(capsule(
                {0.0f, bodyBottom + 0.004f * base, sternumZ - 0.001f * base},
                {0.0f, xiphoidTip, sternumZ - 0.010f * base},
                0.010f * base, 0.0035f * base, b, 0.0015f));
        }
        // Rib pairs 1..12.
        const float lateralProfile[12] = {
            0.56f, 0.67f, 0.76f, 0.83f, 0.89f, 0.93f,
            0.95f, 0.94f, 0.90f, 0.84f, 0.70f, 0.54f};
        const float dropProfile[12] = {
            0.010f, 0.014f, 0.020f, 0.026f, 0.032f, 0.038f,
            0.044f, 0.048f, 0.046f, 0.040f, 0.030f, 0.022f};
        const float sternumNotchY[7] = {
            manubriumTop - 0.010f * base,
            manubriumBottom + 0.006f * base,
            bodyTop - 0.014f * base,
            bodyTop - 0.040f * base,
            bodyTop - 0.064f * base,
            bodyTop - 0.088f * base,
            bodyTop - 0.108f * base};
        for (int side = 0; side < 2; ++side) {
            const bool left = side == 0;
            const float sx = left ? 1.0f : -1.0f;
            for (int i = 0; i < 12; ++i) {
                const CharacterBoneId b = static_cast<CharacterBoneId>(
                    (left ? static_cast<uint32_t>(CharacterBoneId::LeftRib1)
                          : static_cast<uint32_t>(CharacterBoneId::RightRib1)) +
                    static_cast<uint32_t>(i));
                const CharacterBoneId vert =
                    i < 7 ? static_cast<CharacterBoneId>(
                                static_cast<uint32_t>(CharacterBoneId::Cervical1) + i)
                          : static_cast<CharacterBoneId>(
                                static_cast<uint32_t>(CharacterBoneId::Thoracic1) +
                                (i < 7 ? 0 : i - 7));
                (void)vert;
                const glm::vec3 head = rest(b);
                const glm::vec3 thoraxCenter(0.0f,
                    rest(CharacterBoneId::Chest).y,
                    rest(CharacterBoneId::Chest).z);
                const float yStart = head.y;
                const float lat = 0.5f * thorW * lateralProfile[i] *
                                  (0.96f + 0.04f * ribScale);
                const float drop = dropProfile[i] * base;
                const float yEnd = yStart - drop;
                const float backZ = head.z - 0.010f * base;
                const float angZ = backZ - 0.018f * base;
                const float frontZ = (i < 7)
                    ? sternumZ - 0.004f * base
                    : (i < 10 ? 0.086f * base * (0.88f + 0.12f * thorD / 0.21f)
                              : 0.040f * base);
                const float antX = (i < 7)
                    ? (0.020f * base)
                    : (i < 10 ? 0.5f * thorW * (0.34f - 0.025f * (i - 7))
                              : 0.5f * thorW * (i == 10 ? 0.46f : 0.34f));
                const glm::vec3 p0 = head;
                const glm::vec3 p1 = p0 + glm::vec3(sx * 0.014f * base,
                                                    0.002f * base,
                                                    -0.008f * base);
                const glm::vec3 p2 = p0 + glm::vec3(sx * 0.030f * base,
                                                    0.004f * base,
                                                    -0.014f * base);
                const glm::vec3 p3(sx * 0.42f * lat,
                                   yStart - 0.12f * drop,
                                   angZ);
                const glm::vec3 p4(sx * 0.80f * lat,
                                   yStart - 0.34f * drop,
                                   backZ + 0.030f * base);
                const glm::vec3 p5(sx * lat,
                                   yStart - 0.58f * drop,
                                   thoraxCenter.z + 0.020f * base);
                const glm::vec3 p6(sx * (0.82f * lat + 0.18f * antX),
                                   yStart - 0.80f * drop,
                                   frontZ - 0.022f * base);
                const glm::vec3 p7(sx * antX,
                                   yEnd,
                                   frontZ);
                const std::vector<glm::vec3> pts = {p0, p1, p2, p3, p4,
                                                    p5, p6, p7};
                const float ribW[8] = {0.0055f, 0.0058f, 0.0062f, 0.0066f,
                                       0.0068f, 0.0065f, 0.0060f, 0.0048f};
                const float ribT[8] = {0.0050f, 0.0052f, 0.0050f, 0.0048f,
                                       0.0046f, 0.0045f, 0.0045f, 0.0038f};
                std::vector<float> widths(8);
                std::vector<float> thick(8);
                std::vector<glm::vec3> normals(8);
                for (int k = 0; k < 8; ++k) {
                    const float kk = i < 7 ? 1.0f : 0.78f;
                    widths[k] = ribW[k] * ribScale * kk;
                    thick[k] = ribT[k] * ribScale * kk;
                    const glm::vec3 prev = pts[k > 0 ? k - 1 : k];
                    const glm::vec3 next = pts[k + 1 < 8 ? k + 1 : k];
                    glm::vec3 up = glm::cross(next - prev, glm::vec3(0, 0, 1));
                    if (glm::length(up) < 1.0e-4f)
                        up = glm::cross(next - prev, glm::vec3(1, 0, 0));
                    normals[k] = glm::length(up) > 1.0e-5f
                        ? glm::normalize(up) : glm::vec3(0, 1, 0);
                }
                out.push_back(sweptPath(pts, widths, thick, normals, b,
                                        0.0012f, 2.55f, 0.85f));
                // Costal groove inferior lip on ribs 3-10.
                if (i >= 2 && i <= 9) {
                    out.push_back(capsule(
                        p4 + glm::vec3(0.0f, -0.0035f * ribScale, 0.0f),
                        p6 + glm::vec3(0.0f, -0.0030f * ribScale, 0.0f),
                        0.0018f * ribScale, 0.0012f * ribScale, b, 0.0008f));
                }
                // Costal cartilage (ribs 1-10): true ribs 1-7 reach the
                // sternum; false ribs 8-10 join the costal margin; ribs 11-12
                // are floating with free cartilage tips.
                if (i < 10) {
                    glm::vec3 end;
                    if (i < 7) {
                        end = glm::vec3(sx * 0.017f * base,
                                        sternumNotchY[i],
                                        sternumZ - 0.002f * base);
                    } else {
                        const int step = i - 7;
                        end = glm::vec3(
                            sx * (i == 7 ? 0.050f : (i == 8 ? 0.043f : 0.035f)) * base,
                            yEnd - (0.012f + 0.018f * step) * base,
                            frontZ - 0.004f * base);
                    }
                    const glm::vec3 mid = glm::mix(p7, end, 0.5f) +
                        glm::vec3(0.0f, -0.004f * base,
                                  0.004f * base);
                    out.push_back(capsule(
                        p7, mid, 0.0048f * ribScale, 0.0042f * ribScale, b,
                        0.0012f, cartilageStyle, AnatomicalLayer::Bone));
                    out.push_back(capsule(
                        mid, end, 0.0042f * ribScale,
                        (i < 7 ? 0.0036f : 0.0032f) * ribScale, b, 0.0012f,
                        cartilageStyle, AnatomicalLayer::Bone));
                }
            }
        }
        // Legacy rib grouping anchor coverage (small interior cores at their
        // original rest positions).
        for (CharacterBoneId b : {CharacterBoneId::LeftRibsUpper,
                                  CharacterBoneId::LeftRibsLower,
                                  CharacterBoneId::RightRibsUpper,
                                  CharacterBoneId::RightRibsLower}) {
            out.push_back(ellipsoid(
                rest(b), {0.006f * base, 0.006f * base, 0.008f * base},
                identity, b, 0.0010f));
        }
    }

    // ── Shoulder girdle ────────────────────────────────────────────────
    for (int side = 0; side < 2; ++side) {
        const bool left = side == 0;
        const float sx = left ? 1.0f : -1.0f;
        const CharacterBoneId clav =
            left ? CharacterBoneId::LeftClavicle
                 : CharacterBoneId::RightClavicle;
        const CharacterBoneId scap =
            left ? CharacterBoneId::LeftScapula
                 : CharacterBoneId::RightScapula;
        const CharacterBoneId shoulder =
            left ? CharacterBoneId::LeftShoulder
                 : CharacterBoneId::RightShoulder;
        const glm::vec3 sj = rest(shoulder);
        const glm::vec3 sternumRest = rest(CharacterBoneId::Sternum);
        const glm::vec3 clavRest = rest(clav);
        (void)clavRest;
        const float shoulderScale = base * morph.shoulderBreadthScale;
        const float clavLen = 0.155f * base * morph.clavicleLengthScale *
                              (0.92f + 0.08f * morph.shoulderBreadthScale);
        const glm::vec3 scEnd(
            sx * 0.022f * base,
            sternumRest.y + 0.075f * base,
            sternumRest.z - 0.006f * base);
        const glm::vec3 acEnd(
            sx * (0.5f * std::abs(sj.x) * 2.0f - 0.020f * base),
            sj.y + 0.012f * base,
            sj.z - 0.024f * base);
        (void)clavLen;
        // Clavicle: double-curved S-shape with sternal and acromial ends.
        {
            const glm::vec3 c0 = scEnd;
            const glm::vec3 c1 = glm::mix(scEnd, acEnd, 0.25f) +
                                 glm::vec3(0.0f, 0.002f * base,
                                           0.012f * base);
            const glm::vec3 c2 = glm::mix(scEnd, acEnd, 0.52f) +
                                 glm::vec3(0.0f, 0.004f * base,
                                           -0.006f * base);
            const glm::vec3 c3 = glm::mix(scEnd, acEnd, 0.78f) +
                                 glm::vec3(0.0f, 0.004f * base,
                                           -0.014f * base);
            const glm::vec3 c4 = acEnd;
            const std::vector<glm::vec3> pts = {c0, c1, c2, c3, c4};
            const float r = 0.0082f * boneRadial;
            const std::vector<float> widths(5, r);
            const std::vector<float> thick(5, r * 0.85f);
            const std::vector<glm::vec3> normals(5,
                                                 glm::vec3(0, 1, 0));
            out.push_back(sweptPath(pts, widths, thick, normals, clav,
                                    0.0015f, 2.1f, 0.9f));
            out.push_back(ellipsoid(
                scEnd, {0.010f * boneRadial, 0.010f * boneRadial,
                        0.010f * boneRadial}, identity, clav, 0.0012f));
            out.push_back(ellipsoid(
                acEnd, {0.0085f * boneRadial, 0.0060f * boneRadial,
                        0.0085f * boneRadial}, identity, clav, 0.0012f));
        }
        // Scapula: curved body, spine, acromion, coracoid, glenoid, borders,
        // superior/inferior angles.
        {
            const glm::vec3 scapRest = rest(scap);
            const glm::vec3 bodyCenter =
                scapRest + glm::vec3(sx * 0.004f, -0.002f, -0.012f * base);
            const glm::quat bodyRot =
                rotY(sx * -0.30f) * rotX(0.16f);
            out.push_back(roundedBox(
                bodyCenter,
                {0.048f * base * (0.92f + 0.08f * morph.shoulderBreadthScale),
                 0.055f * base, 0.0075f * base}, 0.015f * base, bodyRot,
                scap, 0.0022f));
            // Supraspinous/infraspinous fossa plate (thinner curved dorsal).
            out.push_back(ellipsoid(
                bodyCenter + bodyRot * glm::vec3(0.0f, -0.008f * base,
                                                 -0.006f * base),
                {0.036f * base, 0.040f * base, 0.010f * base}, bodyRot, scap,
                0.0024f));
            // Spine of scapula running from medial border to acromion.
            const glm::vec3 spineMedial =
                scapRest + glm::vec3(-sx * 0.032f * base, 0.030f * base,
                                     -0.010f * base);
            const glm::vec3 spineLateral =
                scapRest + glm::vec3(sx * 0.030f * base, 0.036f * base,
                                     -0.004f * base);
            out.push_back(capsule(spineMedial, spineLateral,
                                  0.0070f * boneRadial, 0.0085f * boneRadial,
                                  scap, 0.0018f));
            // Acromion process to AC joint.
            const glm::vec3 acromion =
                acEnd + glm::vec3(sx * 0.002f, -0.002f * base,
                                  -0.010f * base);
            out.push_back(capsule(spineLateral, acromion,
                                  0.0085f * boneRadial, 0.0110f * boneRadial,
                                  scap, 0.0018f));
            out.push_back(ellipsoid(
                acromion, {0.012f * boneRadial, 0.007f * boneRadial,
                           0.010f * boneRadial}, identity, scap, 0.0014f));
            // Coracoid process curving anteriorly and laterally beneath
            // clavicle.
            const glm::vec3 coracoidBase =
                scapRest + glm::vec3(sx * 0.018f * base, 0.030f * base,
                                     0.006f * base);
            const glm::vec3 coracoidTip =
                scapRest + glm::vec3(sx * 0.036f * base, 0.020f * base,
                                     0.030f * base);
            out.push_back(capsule(coracoidBase, coracoidTip,
                                  0.0080f * boneRadial, 0.0055f * boneRadial,
                                  scap, 0.0016f));
            // Glenoid cavity (concave socket ellipsoid facing lateral) and
            // glenoid neck.
            const glm::vec3 glenoidCenter =
                sj + glm::vec3(-sx * 0.014f * base, -0.006f * base,
                               -0.001f * base);
            out.push_back(ellipsoid(
                glenoidCenter,
                {0.0095f * base, 0.018f * base, 0.016f * base},
                rotY(sx * 0.2f), scap, 0.0016f));
            out.push_back(capsule(
                spineLateral + glm::vec3(0.0f, -0.005f * base, 0.0f),
                glenoidCenter + glm::vec3(sx * 0.010f * base,
                                          0.010f * base, 0.0f),
                0.0080f * boneRadial, 0.0070f * boneRadial, scap, 0.0016f));
            // Medial (vertebral) border, lateral border, superior angle and
            // inferior angle.
            const glm::vec3 medialTop =
                scapRest + glm::vec3(-sx * 0.036f * base, 0.048f * base,
                                     -0.012f * base);
            const glm::vec3 medialBottom =
                scapRest + glm::vec3(-sx * 0.030f * base, -0.050f * base,
                                     -0.014f * base);
            out.push_back(capsule(medialTop, medialBottom,
                                  0.0055f * boneRadial, 0.0045f * boneRadial,
                                  scap, 0.0016f));
            out.push_back(capsule(
                glenoidCenter + glm::vec3(0.0f, -0.012f * base, 0.0f),
                medialBottom + glm::vec3(sx * 0.010f * base,
                                          -0.004f * base, -0.004f * base),
                0.0060f * boneRadial, 0.0040f * boneRadial, scap, 0.0016f));
            out.push_back(ellipsoid(
                medialTop, {0.008f * base, 0.008f * base, 0.007f * base},
                identity, scap, 0.0014f));
            out.push_back(ellipsoid(
                medialBottom,
                {0.009f * base, 0.010f * base, 0.007f * base},
                rotY(sx * 0.2f), scap, 0.0014f));
        }
        (void)shoulderScale;
    }

    // ── Pelvis (ilium, ischium, pubis, acetabulum, symphysis) ───────────
    {
        const glm::vec3 pelvisCenter = rest(CharacterBoneId::Pelvis);
        const float hipX = std::abs(rest(CharacterBoneId::LeftHip).x);
        const float hipY = rest(CharacterBoneId::LeftHip).y;
        const float symX = 0.010f * base;
        const float symY = pelvisCenter.y - 0.040f * base;
        const float symZ = 0.060f * base * morph.pelvicDepthScale;
        const float inletAp = morph.pelvicInletApM(stature);
        const float inletTrans = morph.pelvicInletTransverseM(stature);
        const float outletAp = morph.pelvicOutletApM(stature);
        const float outletTrans = morph.pelvicOutletTransverseM(stature);
        const float ischialHalf = 0.5f * morph.ischialTuberositySpacingM(stature);
        const float halfSubpubic = glm::radians(morph.subpubicAngleDeg * 0.5f);
        const float ramusDrop = ischialHalf /
            std::max(0.15f, std::tan(halfSubpubic));
        const float tuberY = symY - ramusDrop;
        const float tuberZ = symZ - 0.036f * base * morph.pelvicDepthScale;
        const float iliacFlare = glm::radians(morph.iliacFlareDeg);
        const float sacrumW = morph.sacrumWidthM(stature);
        const float sacrumL = morph.sacrumLengthM(stature);
        (void)inletAp;
        (void)inletTrans;
        (void)outletAp;
        (void)outletTrans;
        // Pelvis anchor: pubic symphysis fibrocartilage disc (layer Bone
        // style Cartilage) and interior ring core.
        out.push_back(ellipsoid(
            {0.0f, symY, symZ + 0.006f * base},
            {0.0065f * base, 0.020f * base * (0.9f + 0.1f * morph.pelvicDepthScale),
             0.016f * base}, identity, CharacterBoneId::Pelvis, 0.0012f,
            cartilageStyle, AnatomicalLayer::Bone));
        for (int side = 0; side < 2; ++side) {
            const bool left = side == 0;
            const float sx = left ? 1.0f : -1.0f;
            const CharacterBoneId ilium =
                left ? CharacterBoneId::LeftIlium
                     : CharacterBoneId::RightIlium;
            const CharacterBoneId ischium =
                left ? CharacterBoneId::LeftIschium
                     : CharacterBoneId::RightIschium;
            const CharacterBoneId pubis =
                left ? CharacterBoneId::LeftPubis
                     : CharacterBoneId::RightPubis;
            const float px = base * morph.pelvicWidthScale;
            const float pz = base * morph.pelvicDepthScale;
            // Ilium: flared wing, iliac crest with ASIS/AIIS/PSIS, auricular
            // surface and acetabular roof.
            const glm::quat wingRot =
                rotY(sx * 0.25f) * rotZ(sx * (0.10f + 0.3f * (iliacFlare -
                                                           glm::radians(16.0f))));
            const glm::vec3 wingCenter(
                sx * 0.070f * px, pelvisCenter.y + 0.050f * base,
                -0.008f * pz);
            out.push_back(roundedBox(
                wingCenter,
                {0.040f * px * (0.94f + 0.12f * std::sin(iliacFlare)),
                 0.052f * base, 0.009f * pz}, 0.016f * base, wingRot, ilium,
                0.0022f));
            // Iliac crest sweep from ASIS to PSIS with lateral flare.
            const glm::vec3 asis(
                sx * (0.058f * px + 0.016f * base * std::sin(iliacFlare) * 2.5f),
                pelvisCenter.y + 0.104f * base,
                0.038f * pz);
            const glm::vec3 crestLat(
                sx * (0.088f * px + 0.020f * base * std::sin(iliacFlare) * 2.0f),
                pelvisCenter.y + 0.116f * base,
                0.004f * pz);
            const glm::vec3 psis(
                sx * 0.070f * px, pelvisCenter.y + 0.088f * base,
                -0.062f * pz);
            const std::vector<glm::vec3> crestPts = {
                asis, glm::mix(asis, crestLat, 0.5f) +
                          glm::vec3(0.0f, 0.005f * base, 0.0f),
                crestLat, glm::mix(crestLat, psis, 0.5f), psis};
            const float crestR = 0.0075f * boneRadial;
            const std::vector<float> cw(5, crestR);
            const std::vector<float> ct(5, crestR * 0.75f);
            const std::vector<glm::vec3> cn(5, glm::vec3(0, 1, 0));
            out.push_back(sweptPath(crestPts, cw, ct, cn, ilium, 0.0020f,
                                    2.1f, 0.9f));
            // ASIS, AIIS, PSIS and iliac tubercle landmarks.
            out.push_back(ellipsoid(
                asis, {0.0085f * base, 0.009f * base, 0.0075f * base},
                identity, ilium, 0.0016f));
            out.push_back(ellipsoid(
                asis + glm::vec3(sx * 0.002f, -0.028f * base,
                                 0.002f * base),
                {0.0065f * base, 0.0075f * base, 0.0060f * base},
                identity, ilium, 0.0014f));
            out.push_back(ellipsoid(
                psis, {0.0070f * base, 0.0080f * base, 0.0065f * base},
                identity, ilium, 0.0014f));
            // Sacroiliac auricular surface.
            out.push_back(ellipsoid(
                {sx * (0.031f * px + 0.008f * base),
                 pelvisCenter.y + 0.012f * base,
                 -0.024f * pz},
                {0.012f * base, 0.5f * sacrumL * 0.72f, 0.018f * base},
                rotY(sx * -0.20f), ilium, 0.0016f));
            // Acetabulum: cup-shaped socket with anterior/posterior walls
            // and articular rim.
            const glm::vec3 acetCenter(
                sx * (hipX - 0.012f * px), hipY + 0.004f * base,
                -0.002f * pz);
            out.push_back(ellipsoid(
                acetCenter,
                {0.023f * px, 0.029f * base, 0.027f * base},
                rotY(sx * -0.25f), ilium, 0.0020f));
            out.push_back(capsule(
                acetCenter + glm::vec3(sx * 0.012f * px,
                                       0.018f * base, -0.006f * base),
                acetCenter + glm::vec3(sx * 0.010f * px,
                                       -0.018f * base, -0.004f * base),
                0.0080f * boneRadial, 0.0070f * boneRadial, ilium, 0.0016f));
            // Ischium: body, spine and tuberosity; obturator foramen remains
            // open between ischium and pubis.
            const glm::vec3 ischBody =
                acetCenter + glm::vec3(-sx * 0.002f, -0.032f * base,
                                       -0.010f * base);
            const glm::vec3 tuber(
                sx * (ischialHalf + 0.004f * base), tuberY, tuberZ);
            out.push_back(capsule(ischBody, tuber, 0.012f * boneRadial,
                                  0.014f * boneRadial, ischium, 0.0020f));
            out.push_back(ellipsoid(
                tuber,
                {0.016f * px, 0.015f * base, 0.018f * pz},
                rotY(sx * 0.25f), ischium, 0.0020f));
            out.push_back(capsule(
                ischBody + glm::vec3(-sx * 0.008f * base,
                                     -0.010f * base, -0.010f * base),
                ischBody + glm::vec3(-sx * 0.028f * base,
                                     -0.022f * base, -0.018f * base),
                0.0060f * boneRadial, 0.0030f * boneRadial, ischium,
                0.0014f));
            // Pubis: superior ramus, pubic body, inferior ramus toward the
            // ischial tuberosity, forming the subpubic arch.
            const glm::vec3 pubicBody(
                sx * symX, symY, symZ + 0.008f * base);
            out.push_back(capsule(
                acetCenter + glm::vec3(-sx * 0.006f * px,
                                       -0.018f * base, 0.012f * base),
                pubicBody, 0.010f * boneRadial, 0.009f * boneRadial, pubis,
                0.0020f));
            out.push_back(ellipsoid(
                pubicBody,
                {0.011f * px, 0.018f * base, 0.013f * pz},
                rotY(sx * -0.15f), pubis, 0.0018f));
            out.push_back(capsule(
                pubicBody + glm::vec3(0.0f, -0.010f * base,
                                      -0.004f * base),
                tuber + glm::vec3(-sx * 0.004f * base,
                                  0.006f * base, -0.010f * base),
                0.0075f * boneRadial, 0.0065f * boneRadial, pubis, 0.0018f));
            // Obturator membrane (ligament layer) bridging the foramen.
            out.push_back(ellipsoid(
                {sx * 0.048f * px, (hipY + tuberY) * 0.5f - 0.004f * base,
                 0.022f * pz},
                {0.022f * px, 0.030f * base, 0.018f * pz},
                rotY(sx * 0.4f), pubis, 0.0010f,
                CharacterMaterialStyle::Ligament,
                AnatomicalLayer::LigamentCapsule));
            (void)sacrumW;
        }
    }

    // Helper used above (kept file-local via macro-free expression): base
    // pelvic width ratio.
    // (Defined as a lambda below was not possible before use; replaced by the
    // constant expression function.)

    // ── Upper limbs and hands ───────────────────────────────────────────
    for (int side = 0; side < 2; ++side) {
        const bool left = side == 0;
        const float sx = left ? 1.0f : -1.0f;
        const glm::vec3 shoulder =
            rest(left ? CharacterBoneId::LeftShoulder
                      : CharacterBoneId::RightShoulder);
        const glm::vec3 elbow =
            rest(left ? CharacterBoneId::LeftElbow
                      : CharacterBoneId::RightElbow);
        const glm::vec3 wrist =
            rest(left ? CharacterBoneId::LeftWrist
                      : CharacterBoneId::RightWrist);
        const CharacterBoneId hum =
            left ? CharacterBoneId::LeftHumerus
                 : CharacterBoneId::RightHumerus;
        const CharacterBoneId rad =
            left ? CharacterBoneId::LeftRadius
                 : CharacterBoneId::RightRadius;
        const CharacterBoneId uln =
            left ? CharacterBoneId::LeftUlna
                 : CharacterBoneId::RightUlna;

        // Humerus.
        {
            const glm::vec3 headCenter =
                shoulder + glm::vec3(-sx * 0.004f * base,
                                     -0.008f * base, 0.0f);
            const float headR = 0.0215f * base * std::pow(robust, 0.45f);
            out.push_back(ellipsoid(
                headCenter, {headR, headR * 0.98f, headR},
                rotZ(sx * 0.15f), hum, 0.0022f));
            // Anatomical neck/surgical neck transition.
            out.push_back(capsule(
                headCenter + glm::vec3(sx * 0.004f, -0.020f * base, 0.0f),
                shoulder + glm::vec3(sx * 0.006f, -0.032f * base, 0.0f),
                0.015f * boneRadial, 0.017f * boneRadial, hum, 0.0020f));
            // Greater and lesser tubercles.
            out.push_back(ellipsoid(
                headCenter + glm::vec3(sx * 0.013f * base,
                                       0.004f * base, 0.006f * base),
                {0.010f * boneRadial, 0.013f * boneRadial,
                 0.010f * boneRadial}, identity, hum, 0.0016f));
            out.push_back(ellipsoid(
                headCenter + glm::vec3(-sx * 0.003f * base,
                                       -0.002f * base, 0.014f * base),
                {0.009f * boneRadial, 0.011f * boneRadial,
                 0.008f * boneRadial}, identity, hum, 0.0016f));
            // Shaft with deltoid tuberosity and taper.
            const glm::vec3 shaftTop =
                shoulder + glm::vec3(sx * 0.004f, -0.040f * base, 0.0f);
            const glm::vec3 shaftMid =
                glm::mix(shoulder, elbow, 0.55f) +
                glm::vec3(sx * 0.001f, 0.0f, -0.002f * base);
            const glm::vec3 shaftBottom =
                elbow + glm::vec3(-sx * 0.002f, 0.020f * base, 0.0f);
            out.push_back(capsule(shaftTop, shaftMid, 0.0125f * shaftScale,
                                  0.0110f * shaftScale, hum, 0.0022f));
            out.push_back(capsule(shaftMid, shaftBottom,
                                  0.0110f * shaftScale, 0.0140f * shaftScale,
                                  hum, 0.0022f));
            out.push_back(ellipsoid(
                shaftMid + glm::vec3(sx * 0.009f * base, 0.010f * base,
                                     0.004f * base),
                {0.007f * boneRadial, 0.020f * base, 0.006f * boneRadial},
                identity, hum, 0.0016f));
            // Distal condyles: capitulum (lateral), trochlea (medial),
            // medial/lateral epicondyles and olecranon fossa region.
            const glm::vec3 distal =
                elbow + glm::vec3(0.0f, -0.004f * base, 0.0f);
            out.push_back(ellipsoid(
                distal + glm::vec3(sx * 0.014f * base, 0.004f * base, 0.006f * base),
                {0.010f * boneRadial, 0.011f * base, 0.012f * base},
                identity, hum, 0.0018f));  // capitulum
            out.push_back(ellipsoid(
                distal + glm::vec3(-sx * 0.007f * base, 0.002f * base, 0.004f * base),
                {0.014f * boneRadial, 0.011f * base, 0.013f * base},
                rotY(sx * 0.2f), hum, 0.0018f));  // trochlea
            out.push_back(ellipsoid(
                distal + glm::vec3(sx * 0.028f * base, 0.010f * base, 0.0f),
                {0.0065f * boneRadial, 0.0085f * base, 0.008f * base},
                identity, hum, 0.0014f));  // lateral epicondyle
            out.push_back(ellipsoid(
                distal + glm::vec3(-sx * 0.023f * base, 0.006f * base, 0.0f),
                {0.0075f * boneRadial, 0.0090f * base, 0.008f * base},
                identity, hum, 0.0014f));  // medial epicondyle
        }
        // Radius and ulna.
        {
            const float rScale = base * std::pow(robust, 0.45f);
            const glm::vec3 rHead =
                elbow + glm::vec3(sx * 0.016f * base, 0.004f * base,
                                  0.002f * base);
            const glm::vec3 rDistal =
                wrist + glm::vec3(sx * 0.015f * base, 0.004f * base,
                                  0.002f * base);
            out.push_back(ellipsoid(
                rHead, {0.011f * rScale, 0.0075f * rScale,
                        0.0095f * rScale}, rotZ(sx * 0.2f), rad, 0.0016f));
            out.push_back(capsule(
                rHead + glm::vec3(0.0f, -0.006f * base, 0.0f),
                rHead + glm::vec3(0.0f, -0.026f * base, 0.0f),
                0.0075f * rScale, 0.0085f * rScale, rad, 0.0014f));
            out.push_back(ellipsoid(
                rHead + glm::vec3(-sx * 0.004f * base, -0.022f * base,
                                  0.004f * base),
                {0.0065f * rScale, 0.0085f * rScale, 0.0060f * rScale},
                identity, rad, 0.0012f));  // radial tuberosity
            const glm::vec3 rMid =
                glm::mix(rHead, rDistal, 0.5f) +
                glm::vec3(sx * 0.004f * base, 0.0f, 0.004f * base);
            out.push_back(capsule(
                rHead + glm::vec3(0.0f, -0.030f * base, 0.0f), rMid,
                0.0070f * rScale, 0.0085f * rScale, rad, 0.0016f));
            out.push_back(capsule(rMid, rDistal, 0.0085f * rScale,
                                  0.0120f * rScale, rad, 0.0016f));
            out.push_back(ellipsoid(
                rDistal, {0.0140f * rScale, 0.0085f * rScale,
                          0.0100f * rScale}, identity, rad, 0.0014f));
            out.push_back(capsule(
                rDistal + glm::vec3(sx * 0.010f * base, -0.004f * base, 0.0f),
                rDistal + glm::vec3(sx * 0.012f * base, -0.020f * base, 0.0f),
                0.0050f * rScale, 0.0030f * rScale, rad, 0.0012f));

            // Ulna: olecranon, trochlear notch, shaft, distal head/styloid.
            const glm::vec3 olecranon =
                elbow + glm::vec3(-sx * 0.004f * base, 0.014f * base,
                                  -0.012f * base);
            const glm::vec3 uProx =
                elbow + glm::vec3(-sx * 0.012f * base, 0.002f * base,
                                  -0.002f * base);
            const glm::vec3 uDistal =
                wrist + glm::vec3(-sx * 0.011f * base, 0.003f * base,
                                  -0.004f * base);
            out.push_back(ellipsoid(
                olecranon, {0.0090f * rScale, 0.0150f * rScale,
                            0.0100f * rScale}, rotX(-0.25f), uln, 0.0016f));
            out.push_back(capsule(olecranon, uProx, 0.0090f * rScale,
                                  0.0100f * rScale, uln, 0.0016f));
            const glm::vec3 uMid =
                glm::mix(uProx, uDistal, 0.52f) +
                glm::vec3(-sx * 0.002f * base, 0.0f, -0.002f * base);
            out.push_back(capsule(uProx, uMid, 0.0100f * rScale,
                                  0.0075f * rScale, uln, 0.0016f));
            out.push_back(capsule(uMid, uDistal, 0.0075f * rScale,
                                  0.0060f * rScale, uln, 0.0016f));
            out.push_back(ellipsoid(
                uDistal, {0.0100f * rScale, 0.0090f * rScale,
                          0.0085f * rScale}, identity, uln, 0.0014f));
            out.push_back(capsule(
                uDistal + glm::vec3(-sx * 0.006f * base, -0.004f * base, -0.004f * base),
                uDistal + glm::vec3(-sx * 0.007f * base, -0.020f * base,
                                    -0.006f * base),
                0.0042f * rScale, 0.0028f * rScale, uln, 0.0012f));
        }
        // Hand: individual carpals, metacarpals, phalanges and thumb saddle.
        {
            // Carpals: one or two primitives per bone with characteristic
            // shape; left/right mirrored positions from the skeleton rest
            // frame.
            const CharacterBoneId carpalIds[8] = {
                left ? CharacterBoneId::LeftScaphoid : CharacterBoneId::RightScaphoid,
                left ? CharacterBoneId::LeftLunate : CharacterBoneId::RightLunate,
                left ? CharacterBoneId::LeftTriquetrum : CharacterBoneId::RightTriquetrum,
                left ? CharacterBoneId::LeftPisiform : CharacterBoneId::RightPisiform,
                left ? CharacterBoneId::LeftTrapezium : CharacterBoneId::RightTrapezium,
                left ? CharacterBoneId::LeftTrapezoid : CharacterBoneId::RightTrapezoid,
                left ? CharacterBoneId::LeftCapitate : CharacterBoneId::RightCapitate,
                left ? CharacterBoneId::LeftHamate : CharacterBoneId::RightHamate};
            const glm::vec3 carpalRadii[8] = {
                {0.012f, 0.0085f, 0.0075f}, {0.0095f, 0.008f, 0.0075f},
                {0.0080f, 0.0085f, 0.0070f}, {0.0055f, 0.0060f, 0.0050f},
                {0.0090f, 0.0065f, 0.0075f}, {0.0075f, 0.0065f, 0.0070f},
                {0.010f, 0.010f, 0.0080f}, {0.010f, 0.0090f, 0.0075f}};
            const glm::quat carpalRot[8] = {
                rotZ(sx * 0.35f), rotX(0.2f), rotZ(-sx * 0.2f), identity,
                rotY(sx * 0.3f), rotY(sx * 0.15f), identity, identity};
            for (int ci = 0; ci < 8; ++ci) {
                out.push_back(ellipsoid(
                    rest(carpalIds[ci]), carpalRadii[ci] * base,
                    carpalRot[ci], carpalIds[ci], 0.0008f));
            }
            // Hamate hook (hamulus).
            out.push_back(capsule(
                rest(carpalIds[7]) + glm::vec3(-sx * 0.004f * base,
                                               -0.002f * base,
                                               0.006f * base),
                rest(carpalIds[7]) + glm::vec3(-sx * 0.007f * base,
                                               -0.006f * base,
                                               0.012f * base),
                0.0035f * base, 0.0028f * base, carpalIds[7], 0.0008f));
            // Legacy carpals anchors: radiocarpal articular surfaces.
            out.push_back(ellipsoid(
                wrist + glm::vec3(0.0f, -0.004f * base, 0.0f),
                {0.024f * base, 0.004f * base, 0.016f * base},
                identity,
                left ? CharacterBoneId::LeftCarpals
                     : CharacterBoneId::RightCarpals,
                0.0010f, cartilageStyle, AnatomicalLayer::Bone));

            // Metacarpals and phalanges using skeleton rest joints.
            const CharacterBoneId metacarpals[5] = {
                left ? CharacterBoneId::LeftMetacarpal1 : CharacterBoneId::RightMetacarpal1,
                left ? CharacterBoneId::LeftMetacarpal2 : CharacterBoneId::RightMetacarpal2,
                left ? CharacterBoneId::LeftMetacarpal3 : CharacterBoneId::RightMetacarpal3,
                left ? CharacterBoneId::LeftMetacarpal4 : CharacterBoneId::RightMetacarpal4,
                left ? CharacterBoneId::LeftMetacarpal5 : CharacterBoneId::RightMetacarpal5};
            const CharacterBoneId prox[5] = {
                left ? CharacterBoneId::LeftThumbProximal : CharacterBoneId::RightThumbProximal,
                left ? CharacterBoneId::LeftIndexProximal : CharacterBoneId::RightIndexProximal,
                left ? CharacterBoneId::LeftMiddleProximal : CharacterBoneId::RightMiddleProximal,
                left ? CharacterBoneId::LeftRingProximal : CharacterBoneId::RightRingProximal,
                left ? CharacterBoneId::LeftLittleProximal : CharacterBoneId::RightLittleProximal};
            const CharacterBoneId mid[5] = {
                left ? CharacterBoneId::LeftThumbDistal : CharacterBoneId::RightThumbDistal,
                left ? CharacterBoneId::LeftIndexMiddle : CharacterBoneId::RightIndexMiddle,
                left ? CharacterBoneId::LeftMiddleMiddle : CharacterBoneId::RightMiddleMiddle,
                left ? CharacterBoneId::LeftRingMiddle : CharacterBoneId::RightRingMiddle,
                left ? CharacterBoneId::LeftLittleMiddle : CharacterBoneId::RightLittleMiddle};
            const CharacterBoneId dist[5] = {
                left ? CharacterBoneId::LeftThumbDistal : CharacterBoneId::RightThumbDistal,
                left ? CharacterBoneId::LeftIndexDistal : CharacterBoneId::RightIndexDistal,
                left ? CharacterBoneId::LeftMiddleDistal : CharacterBoneId::RightMiddleDistal,
                left ? CharacterBoneId::LeftRingDistal : CharacterBoneId::RightRingDistal,
                left ? CharacterBoneId::LeftLittleDistal : CharacterBoneId::RightLittleDistal};
            const HandParameters& hand =
                left ? profile.leftHand : profile.rightHand;
            for (int d = 0; d < 5; ++d) {
                const glm::vec3 mBase = rest(metacarpals[d]);
                const glm::vec3 mHead = rest(prox[d]);
                const float mRadius = (d == 0 ? 0.0062f : 0.0044f) *
                                      base * (0.9f + 0.1f * robust);
                const bool thumb = d == 0;
                // Saddle base for the thumb, broader base for other
                // metacarpals, tapered shaft and rounded head.
                out.push_back(ellipsoid(
                    mBase,
                    thumb ? glm::vec3(0.0095f * base, 0.0070f * base,
                                      0.0080f * base)
                          : glm::vec3(0.0070f * base, 0.0060f * base,
                                      0.0060f * base),
                    thumb ? rotZ(-sx * 0.35f) : identity, metacarpals[d],
                    0.0010f));
                out.push_back(capsule(mBase, mHead, mRadius * 0.92f,
                                      mRadius * 0.72f, metacarpals[d],
                                      0.0010f));
                out.push_back(ellipsoid(
                    mHead,
                    {mRadius * 1.05f, mRadius * 0.85f, mRadius * 1.05f},
                    identity, metacarpals[d], 0.0008f));
                // Proximal phalanx.
                const glm::vec3 p0 = rest(prox[d]);
                const glm::vec3 p1 = thumb ? rest(dist[d]) : rest(mid[d]);
                const float phR = (thumb ? 0.0055f : 0.0038f) * base;
                const glm::vec3 tipDirA = glm::length(p1 - p0) > 1e-5f
                    ? glm::normalize(p1 - p0) : glm::vec3(0, -1, 0);
                const float lenA = glm::length(p1 - p0);
                const glm::vec3 pEndA = p0 + tipDirA * (lenA * 0.94f);
                out.push_back(capsule(p0, pEndA, phR, phR * 0.82f, prox[d],
                                      0.0008f));
                out.push_back(ellipsoid(
                    pEndA, {phR * 0.95f, phR * 0.75f, phR * 0.95f},
                    identity, prox[d], 0.0006f));
                if (!thumb) {
                    const glm::vec3 q0 = rest(mid[d]);
                    const glm::vec3 q1 = rest(dist[d]);
                    const float lenB = glm::length(q1 - q0);
                    const glm::vec3 dirB = lenB > 1e-5f
                        ? glm::normalize(q1 - q0) : glm::vec3(0, -1, 0);
                    const glm::vec3 qEnd = q0 + dirB * (lenB * 0.94f);
                    out.push_back(capsule(q0, qEnd, phR * 0.80f,
                                          phR * 0.65f, mid[d], 0.0007f));
                    out.push_back(ellipsoid(
                        qEnd, {phR * 0.78f, phR * 0.62f, phR * 0.78f},
                        identity, mid[d], 0.0005f));
                    const glm::vec3 r0 = rest(dist[d]);
                    const float tipLen =
                        0.015f * base * hand.fingers[static_cast<size_t>(d)]
                                                    .lengthScale;
                    const glm::vec3 rEnd = r0 + dirB * tipLen;
                    out.push_back(capsule(r0, rEnd, phR * 0.62f,
                                          phR * 0.44f, dist[d], 0.0006f));
                    out.push_back(ellipsoid(
                        rEnd, {phR * 0.60f, phR * 0.45f, phR * 0.55f},
                        rotZ(0.2f), dist[d], 0.0004f));
                } else {
                    const glm::vec3 r0 = rest(dist[d]);
                    const float tipLen =
                        0.021f * base * hand.fingers[static_cast<size_t>(d)]
                                                    .lengthScale;
                    const glm::vec3 rEnd = r0 + tipDirA * tipLen;
                    out.push_back(capsule(r0, rEnd, phR * 0.86f,
                                          phR * 0.58f, dist[d], 0.0006f));
                    out.push_back(ellipsoid(
                        rEnd, {phR * 0.84f, phR * 0.58f, phR * 0.72f},
                        rotZ(sx * 0.2f), dist[d], 0.0004f));
                }
            }
        }
    }

    // ── Lower limbs and feet ────────────────────────────────────────────
    for (int side = 0; side < 2; ++side) {
        const bool left = side == 0;
        const float sx = left ? 1.0f : -1.0f;
        const glm::vec3 hip =
            rest(left ? CharacterBoneId::LeftHip : CharacterBoneId::RightHip);
        const glm::vec3 knee =
            rest(left ? CharacterBoneId::LeftKnee : CharacterBoneId::RightKnee);
        const glm::vec3 ankle =
            rest(left ? CharacterBoneId::LeftAnkle
                      : CharacterBoneId::RightAnkle);
        const CharacterBoneId femur =
            left ? CharacterBoneId::LeftFemur : CharacterBoneId::RightFemur;
        const CharacterBoneId patella =
            left ? CharacterBoneId::LeftPatella
                 : CharacterBoneId::RightPatella;
        const CharacterBoneId tibia =
            left ? CharacterBoneId::LeftTibia : CharacterBoneId::RightTibia;
        const CharacterBoneId fibula =
            left ? CharacterBoneId::LeftFibula : CharacterBoneId::RightFibula;
        const float headR =
            0.5f * morph.femoralHeadDiameterM(stature) *
            std::pow(robust, 0.15f);
        const float neckAngle =
            glm::radians(morph.femoralNeckAngleDeg);
        // Femur.
        {
            const glm::vec3 headCenter =
                hip + glm::vec3(-sx * 0.004f * base, 0.004f * base,
                                0.0f);
            out.push_back(ellipsoid(
                headCenter, {headR, headR, headR},
                rotZ(sx * 0.2f), femur, 0.0024f));
            // Femoral neck angled relative to shaft by neck-shaft angle.
            const float neckLen = 0.030f * base;
            const glm::vec3 neckDir(
                sx * std::sin(neckAngle) * 0.85f,
                -std::cos(neckAngle) * 1.15f,
                -0.08f);
            const glm::vec3 troch =
                headCenter + glm::normalize(neckDir) * neckLen;
            out.push_back(capsule(headCenter, troch, headR * 0.80f,
                                  headR * 0.95f, femur, 0.0022f));
            // Greater trochanter (lateral-superior) and lesser trochanter
            // (posteromedial).
            out.push_back(ellipsoid(
                troch + glm::vec3(sx * 0.012f * base,
                                  0.012f * base, -0.006f * base),
                {0.017f * boneRadial, 0.024f * base, 0.017f * boneRadial},
                rotZ(sx * -0.25f), femur, 0.0020f));
            out.push_back(ellipsoid(
                troch + glm::vec3(-sx * 0.004f * base,
                                  -0.014f * base, -0.010f * base),
                {0.010f * boneRadial, 0.012f * base, 0.010f * boneRadial},
                identity, femur, 0.0018f));
            // Shaft with slight anterior bow, linea aspera ridge.
            const glm::vec3 shaftTop =
                troch + glm::vec3(-sx * 0.006f * base,
                                  -0.024f * base, 0.0f);
            const glm::vec3 shaftMid =
                glm::mix(hip, knee, 0.52f) +
                glm::vec3(sx * 0.004f * base, 0.0f, 0.006f * base);
            const glm::vec3 shaftBottom =
                knee + glm::vec3(0.0f, 0.030f * base, 0.0f);
            out.push_back(capsule(shaftTop, shaftMid, 0.0160f * shaftScale,
                                  0.0140f * shaftScale, femur, 0.0024f));
            out.push_back(capsule(shaftMid, shaftBottom,
                                  0.0140f * shaftScale, 0.0180f * shaftScale,
                                  femur, 0.0024f));
            out.push_back(capsule(
                shaftMid + glm::vec3(0.0f, -0.035f * base,
                                     -0.012f * base),
                shaftMid + glm::vec3(0.0f, 0.035f * base,
                                     -0.012f * base),
                0.0060f * boneRadial, 0.0055f * boneRadial, femur, 0.0016f));
            // Distal medial and lateral condyles, intercondylar notch and
            // epicondyles.
            const glm::vec3 distal =
                knee + glm::vec3(0.0f, 0.008f * base, 0.0f);
            out.push_back(ellipsoid(
                distal + glm::vec3(-sx * 0.017f * base, 0.002f * base,
                                   -0.004f * base),
                {0.015f * boneRadial, 0.021f * base, 0.027f * base},
                identity, femur, 0.0022f));
            out.push_back(ellipsoid(
                distal + glm::vec3(sx * 0.017f * base, 0.002f * base,
                                   -0.004f * base),
                {0.015f * boneRadial, 0.019f * base, 0.025f * base},
                identity, femur, 0.0022f));
            out.push_back(ellipsoid(
                distal + glm::vec3(0.0f, 0.004f * base, 0.014f * base),
                {0.020f * base, 0.015f * base, 0.008f * base},
                identity, femur, 0.0018f));  // patellar surface
        }
        // Patella.
        {
            out.push_back(ellipsoid(
                knee + glm::vec3(0.0f, 0.008f * base, 0.048f * base),
                {0.021f * base, 0.024f * base, 0.008f * base},
                rotX(0.12f), patella, 0.0016f));
        }
        // Tibia: plateau, intercondylar eminence, tibial tuberosity, shaft,
        // medial malleolus.
        {
            const glm::vec3 plateau =
                knee + glm::vec3(0.0f, 0.008f * base, 0.0f);
            out.push_back(ellipsoid(
                plateau, {0.030f * boneRadial, 0.011f * base,
                          0.024f * base}, identity, tibia, 0.0022f));
            out.push_back(ellipsoid(
                plateau + glm::vec3(0.0f, 0.004f * base, 0.0f),
                {0.010f * boneRadial, 0.009f * base, 0.014f * base},
                identity, tibia, 0.0016f));
            out.push_back(ellipsoid(
                plateau + glm::vec3(0.0f, -0.030f * base, 0.026f * base),
                {0.010f * boneRadial, 0.014f * base, 0.008f * base},
                identity, tibia, 0.0014f));
            const glm::vec3 shaftTop =
                plateau + glm::vec3(0.0f, -0.024f * base, -0.002f * base);
            const glm::vec3 shaftMid =
                glm::mix(knee, ankle, 0.52f) +
                glm::vec3(0.0f, 0.0f, 0.002f * base);
            const glm::vec3 shaftBottom =
                ankle + glm::vec3(0.0f, 0.026f * base, 0.0f);
            out.push_back(capsule(shaftTop, shaftMid, 0.0185f * shaftScale,
                                  0.0135f * shaftScale, tibia, 0.0024f));
            out.push_back(capsule(shaftMid, shaftBottom,
                                  0.0135f * shaftScale, 0.0115f * shaftScale,
                                  tibia, 0.0024f));
            out.push_back(ellipsoid(
                ankle + glm::vec3(-sx * 0.012f * base, 0.002f * base, 0.0f),
                {0.011f * boneRadial, 0.016f * base, 0.014f * base},
                identity, tibia, 0.0018f));  // medial malleolus
            out.push_back(ellipsoid(
                ankle + glm::vec3(0.0f, 0.004f * base, 0.0f),
                {0.018f * base, 0.010f * base, 0.020f * base},
                identity, tibia, 0.0016f));  // distal plafond
        }
        // Fibula: head, shaft, lateral malleolus.
        {
            const glm::vec3 fHead =
                knee + glm::vec3(sx * 0.030f * base, -0.006f * base,
                                 -0.012f * base);
            const glm::vec3 fAnkle =
                ankle + glm::vec3(sx * 0.024f * base, 0.002f * base,
                                  -0.010f * base);
            out.push_back(ellipsoid(
                fHead, {0.010f * boneRadial, 0.013f * base,
                        0.011f * base}, rotZ(sx * 0.2f), fibula, 0.0016f));
            out.push_back(capsule(
                fHead + glm::vec3(sx * 0.002f, -0.014f * base, 0.0f),
                fAnkle + glm::vec3(0.0f, 0.020f * base, 0.0f),
                0.0075f * shaftScale, 0.0080f * shaftScale, fibula, 0.0018f));
            out.push_back(ellipsoid(
                fAnkle, {0.0080f * boneRadial, 0.017f * base,
                         0.010f * base}, identity, fibula, 0.0016f));
        }
        // Foot: individual tarsals, metatarsals, toe phalanges and arches.
        {
            const auto tarsal = [&](CharacterBoneId b, const glm::vec3& radii,
                                    const glm::quat& rot) {
                out.push_back(ellipsoid(rest(b), radii, rot, b, 0.0010f));
            };
            const CharacterBoneId tarsals[7] = {
                left ? CharacterBoneId::LeftTalus : CharacterBoneId::RightTalus,
                left ? CharacterBoneId::LeftCalcaneus : CharacterBoneId::RightCalcaneus,
                left ? CharacterBoneId::LeftNavicular : CharacterBoneId::RightNavicular,
                left ? CharacterBoneId::LeftCuboid : CharacterBoneId::RightCuboid,
                left ? CharacterBoneId::LeftMedialCuneiform : CharacterBoneId::RightMedialCuneiform,
                left ? CharacterBoneId::LeftIntermediateCuneiform : CharacterBoneId::RightIntermediateCuneiform,
                left ? CharacterBoneId::LeftLateralCuneiform : CharacterBoneId::RightLateralCuneiform};
            tarsal(tarsals[0], {0.016f * base, 0.018f * base, 0.024f * base},
                   rotX(0.15f));
            tarsal(tarsals[1], {0.018f * base, 0.016f * base, 0.035f * base},
                   rotX(-0.18f));
            // Calcaneal tuberosity posterior projection.
            out.push_back(ellipsoid(
                rest(tarsals[1]) + glm::vec3(0.0f, 0.002f * base,
                                             -0.028f * base),
                {0.014f * base, 0.013f * base, 0.016f * base},
                identity, tarsals[1], 0.0012f));
            // Talar head/neck articulation with navicular.
            out.push_back(ellipsoid(
                rest(tarsals[0]) + glm::vec3(0.0f, -0.004f * base,
                                             0.018f * base),
                {0.011f * base, 0.011f * base, 0.014f * base},
                identity, tarsals[0], 0.0012f));
            tarsal(tarsals[2], {0.013f * base, 0.010f * base, 0.010f * base},
                   rotY(-sx * 0.25f));
            tarsal(tarsals[3], {0.014f * base, 0.013f * base, 0.015f * base},
                   rotY(sx * 0.15f));
            tarsal(tarsals[4], {0.008f * base, 0.012f * base, 0.012f * base},
                   rotY(-sx * 0.12f));
            tarsal(tarsals[5], {0.007f * base, 0.010f * base, 0.011f * base},
                   identity);
            tarsal(tarsals[6], {0.008f * base, 0.010f * base, 0.011f * base},
                   rotY(sx * 0.12f));
            // Legacy tarsals anchor: talocrural articular cartilage surface.
            out.push_back(ellipsoid(
                ankle + glm::vec3(0.0f, -0.004f * base, 0.0f),
                {0.020f * base, 0.004f * base, 0.018f * base},
                identity,
                left ? CharacterBoneId::LeftTarsals
                     : CharacterBoneId::RightTarsals,
                0.0010f, cartilageStyle, AnatomicalLayer::Bone));

            const CharacterBoneId metatarsals[5] = {
                left ? CharacterBoneId::LeftMetatarsal1 : CharacterBoneId::RightMetatarsal1,
                left ? CharacterBoneId::LeftMetatarsal2 : CharacterBoneId::RightMetatarsal2,
                left ? CharacterBoneId::LeftMetatarsal3 : CharacterBoneId::RightMetatarsal3,
                left ? CharacterBoneId::LeftMetatarsal4 : CharacterBoneId::RightMetatarsal4,
                left ? CharacterBoneId::LeftMetatarsal5 : CharacterBoneId::RightMetatarsal5};
            const CharacterBoneId tProx[5] = {
                left ? CharacterBoneId::LeftHalluxProximal : CharacterBoneId::RightHalluxProximal,
                left ? CharacterBoneId::LeftToe2Proximal : CharacterBoneId::RightToe2Proximal,
                left ? CharacterBoneId::LeftToe3Proximal : CharacterBoneId::RightToe3Proximal,
                left ? CharacterBoneId::LeftToe4Proximal : CharacterBoneId::RightToe4Proximal,
                left ? CharacterBoneId::LeftToe5Proximal : CharacterBoneId::RightToe5Proximal};
            const CharacterBoneId tMid[5] = {
                left ? CharacterBoneId::LeftHalluxDistal : CharacterBoneId::RightHalluxDistal,
                left ? CharacterBoneId::LeftToe2Middle : CharacterBoneId::RightToe2Middle,
                left ? CharacterBoneId::LeftToe3Middle : CharacterBoneId::RightToe3Middle,
                left ? CharacterBoneId::LeftToe4Middle : CharacterBoneId::RightToe4Middle,
                left ? CharacterBoneId::LeftToe5Middle : CharacterBoneId::RightToe5Middle};
            const CharacterBoneId tDist[5] = {
                left ? CharacterBoneId::LeftHalluxDistal : CharacterBoneId::RightHalluxDistal,
                left ? CharacterBoneId::LeftToe2Distal : CharacterBoneId::RightToe2Distal,
                left ? CharacterBoneId::LeftToe3Distal : CharacterBoneId::RightToe3Distal,
                left ? CharacterBoneId::LeftToe4Distal : CharacterBoneId::RightToe4Distal,
                left ? CharacterBoneId::LeftToe5Distal : CharacterBoneId::RightToe5Distal};
            const FootParameters& foot =
                left ? profile.leftFoot : profile.rightFoot;
            for (int t = 0; t < 5; ++t) {
                const glm::vec3 mBase = rest(metatarsals[t]);
                const glm::vec3 mHead = rest(tProx[t]);
                const float mR = (t == 0 ? 0.0090f : 0.0052f) *
                                 base * (0.9f + 0.1f * robust);
                out.push_back(ellipsoid(
                    mBase,
                    {mR * 1.15f, mR * 0.95f, mR * 1.25f},
                    identity, metatarsals[t], 0.0010f));
                out.push_back(capsule(mBase, mHead, mR, mR * 0.72f,
                                      metatarsals[t], 0.0011f));
                out.push_back(ellipsoid(
                    mHead, {mR * 1.05f, mR * 0.9f, mR * 1.05f},
                    identity, metatarsals[t], 0.0008f));
                // Hallux sesamoids (two small plantar sesamoid bones).
                if (t == 0) {
                    for (int s = -1; s <= 1; s += 2) {
                        out.push_back(ellipsoid(
                            mHead + glm::vec3(
                                static_cast<float>(s) * 0.008f * base,
                                -0.006f * base, -0.002f * base),
                            {0.0045f * base, 0.0035f * base,
                             0.0050f * base}, identity, metatarsals[t],
                            0.0006f));
                    }
                }
                const glm::vec3 p0 = rest(tProx[t]);
                const glm::vec3 p1 = (t == 0) ? rest(tDist[t]) : rest(tMid[t]);
                const float phR = (t == 0 ? 0.0068f : 0.0036f) * base;
                const float lenA = glm::length(p1 - p0);
                const glm::vec3 dirA = lenA > 1e-5f ? glm::normalize(p1 - p0)
                                                    : glm::vec3(0, 0, 1);
                const glm::vec3 pEndA = p0 + dirA * (lenA * 0.94f);
                out.push_back(capsule(p0, pEndA, phR, phR * 0.82f, tProx[t],
                                      0.0008f));
                out.push_back(ellipsoid(
                    pEndA, {phR * 0.95f, phR * 0.72f, phR * 0.95f},
                    identity, tProx[t], 0.0006f));
                if (t == 0) {
                    const glm::vec3 q0 = rest(tDist[t]);
                    const glm::vec3 tip = q0 + dirA *
                        (0.024f * base *
                         foot.toeLengthScale[static_cast<size_t>(t)]);
                    out.push_back(capsule(q0, tip, phR * 0.72f,
                                          phR * 0.48f, tDist[t], 0.0006f));
                    out.push_back(ellipsoid(
                        tip, {phR * 0.68f, phR * 0.45f, phR * 0.60f},
                        identity, tDist[t], 0.0004f));
                } else {
                    const glm::vec3 q0 = rest(tMid[t]);
                    const glm::vec3 q1 = rest(tDist[t]);
                    const float lenB = glm::length(q1 - q0);
                    const glm::vec3 dirB = lenB > 1e-5f
                        ? glm::normalize(q1 - q0) : dirA;
                    const glm::vec3 qEnd = q0 + dirB * (lenB * 0.92f);
                    out.push_back(capsule(q0, qEnd, phR * 0.78f,
                                          phR * 0.62f, tMid[t], 0.0007f));
                    out.push_back(ellipsoid(
                        qEnd, {phR * 0.76f, phR * 0.58f, phR * 0.76f},
                        identity, tMid[t], 0.0005f));
                    const glm::vec3 r0 = rest(tDist[t]);
                    const float tipLen = 0.018f * base *
                        foot.toeLengthScale[static_cast<size_t>(t)];
                    const glm::vec3 rEnd = r0 + dirB * tipLen;
                    out.push_back(capsule(r0, rEnd, phR * 0.58f,
                                          phR * 0.40f, tDist[t], 0.0006f));
                    out.push_back(ellipsoid(
                        rEnd, {phR * 0.56f, phR * 0.40f, phR * 0.52f},
                        identity, tDist[t], 0.0004f));
                }
            }
            // Longitudinal and transverse arch support ligaments (plantar
            // fascia/aponeurosis from calcaneus to metatarsal heads).
            out.push_back(capsule(
                rest(tarsals[1]) + glm::vec3(0.0f, -0.012f * base,
                                             -0.010f * base),
                rest(metatarsals[0]) + glm::vec3(0.0f, -0.008f * base,
                                                 0.004f * base),
                0.0040f * base, 0.0030f * base,
                left ? CharacterBoneId::LeftTarsals
                     : CharacterBoneId::RightTarsals,
                0.0010f, CharacterMaterialStyle::Ligament,
                AnatomicalLayer::LigamentCapsule));
            (void)alveolarStyle;
            (void)clamp01;
        }
    }
    // Remove any accidental duplicate primitives for bones outside the
    // skeletal layer domain? Coherence is validated by tests.
    for (CharacterPrimitive& p : out) {
        if (p.region == CharacterRegion::Count)
            p.region = CharacterRegion::Head;
    }
    return out;
}
