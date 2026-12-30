#include "src/geometry/character/CharacterBrainGeometry.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

#include <glm/gtc/quaternion.hpp>
#include <glm/gtx/quaternion.hpp>

#include "src/geometry/character/CharacterSurfaceGroup.hpp"
#include "src/geometry/character/CharacterMaterialStyle.hpp"
#include "src/geometry/character/CharacterSkullFrame.hpp"

namespace {

constexpr float kPi = 3.14159265358979323846f;

CharacterPrimitive ellipsoid(const glm::vec3& center, const glm::vec3& radii,
                             const glm::quat& rot,
                             uint32_t surfaceGroup, float blend) {
    CharacterPrimitive p;
    p.kind = CharacterPrimitiveKind::Ellipsoid;
    p.center = center;
    p.rotation = rot;
    p.radii = radii;
    p.style = CharacterMaterialStyle::Brain;
    p.layer = AnatomicalLayer::Brain;
    p.bone = CharacterBoneId::Skull;
    p.region = CharacterRegion::Head;
    p.blendRadius = blend;
    p.surfaceGroup = surfaceGroup;
    return p;
}

CharacterPrimitive capsule(const glm::vec3& a, const glm::vec3& b, float ra,
                           float rb, uint32_t surfaceGroup, float blend) {
    CharacterPrimitive p;
    const glm::vec3 delta = b - a;
    const float len = glm::length(delta);
    p.kind = CharacterPrimitiveKind::TaperedCapsule;
    p.center = 0.5f * (a + b);
    p.rotation = len > 1.0e-6f
        ? glm::normalize(glm::rotation(glm::vec3(0.0f, 1.0f, 0.0f),
                                       delta / len))
        : glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    p.radii = glm::vec3(ra, rb, std::max(len * 0.5f, 0.0008f));
    p.style = CharacterMaterialStyle::Brain;
    p.layer = AnatomicalLayer::Brain;
    p.bone = CharacterBoneId::Skull;
    p.region = CharacterRegion::Head;
    p.blendRadius = blend;
    p.surfaceGroup = surfaceGroup;
    return p;
}

// Procedural cortical gyrus/folium ribbon: a tapered swept tube whose
// centerline is sampled on an analytic lobe/hemisphere surface and whose
// radial thickness is oriented along the local cortical normal. Adjacent
// ribbons keep explicit sulcal gaps and all belong to the hemisphere or
// cerebellum smooth-union domain, so the brain remains one continuous SDF
// surface rather than a set of independent bumps.
CharacterPrimitive corticalRibbon(const std::vector<glm::vec3>& path,
                                  const std::vector<glm::vec3>& normals,
                                  float width, float thickness,
                                  uint32_t surfaceGroup, float blend) {
    CharacterPrimitive p;
    if (path.size() < 2u) return p;
    p.kind = CharacterPrimitiveKind::SweptTube;
    p.style = CharacterMaterialStyle::Brain;
    p.layer = AnatomicalLayer::Brain;
    p.bone = CharacterBoneId::Skull;
    p.region = CharacterRegion::Head;
    p.blendRadius = blend;
    p.surfaceGroup = surfaceGroup;
    p.profilePower = 2.0f;
    p.sweepCapScale = 0.85f;
    glm::vec3 centroid(0.0f);
    for (const glm::vec3& q : path) centroid += q;
    centroid /= static_cast<float>(path.size());
    p.center = centroid;
    p.rotation = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    p.sweep.reserve(path.size());
    float widthSum = 0.0f, thickSum = 0.0f;
    for (size_t i = 0u; i < path.size(); ++i) {
        const float t = static_cast<float>(i) /
                        static_cast<float>(path.size() - 1u);
        // Taper both ends smoothly into the cortex, keeping the central
        // crown full so neighboring sulci remain visually open.
        const float taper = 0.35f + 0.65f * std::sin(kPi * t);
        CharacterSweepSample s;
        s.position = path[i] - centroid;
        s.radii = glm::vec2(std::max(width * taper, 0.0008f),
                            std::max(thickness * taper, 0.0008f));
        const glm::vec3 n = i < normals.size() ? normals[i]
                                                : glm::vec3(0.0f, 1.0f, 0.0f);
        const float nl = glm::length(n);
        s.normal = nl > 1.0e-6f ? n / nl : glm::vec3(0.0f, 1.0f, 0.0f);
        widthSum += s.radii.x;
        thickSum += s.radii.y;
        p.sweep.push_back(s);
    }
    const float inv = 1.0f / static_cast<float>(p.sweep.size());
    p.radii = glm::vec3(widthSum * inv, thickSum * inv,
                        std::max(glm::length(path.back() - path.front()) *
                                     0.5f,
                                 0.002f));
    return p;
}

std::vector<glm::vec3> sampleEllipsoidMeridian(
    const glm::vec3& center, const glm::vec3& radii,
    float lateralFraction, int count, float phase, bool lateralSurface,
    bool left) {
    const float s = left ? 1.0f : -1.0f;
    std::vector<glm::vec3> pts;
    pts.reserve(static_cast<size_t>(count));
    for (int i = 0; i < count; ++i) {
        const float t = static_cast<float>(i) /
                        static_cast<float>(count - 1);
        if (!lateralSurface) {
            const float theta = glm::mix(0.035f * kPi, 0.965f * kPi, t);
            const float wobble =
                0.035f * std::sin(3.0f * theta + phase * 2.1f);
            const float xf = std::clamp(lateralFraction + wobble,
                                        0.06f, 0.94f);
            const float rem = std::sqrt(std::max(0.0f, 1.0f - xf * xf));
            const float yWobble =
                1.0f + 0.025f * std::sin(4.0f * theta + phase);
            const glm::vec3 local(
                s * radii.x * xf,
                radii.y * rem * std::sin(theta) * yWobble,
                radii.z * rem * std::cos(theta));
            pts.push_back(center + local);
        } else {
            const float zf = glm::mix(0.88f, -0.92f, t);
            const float yf = lateralFraction +
                0.045f * std::sin(3.2f * t * kPi + phase);
            const float rem =
                std::sqrt(std::max(0.0f, 1.0f - yf * yf - zf * zf));
            const glm::vec3 local(
                s * radii.x * rem, radii.y * yf, radii.z * zf);
            pts.push_back(center + local);
        }
    }
    return pts;
}

std::vector<glm::vec3> outwardNormals(const std::vector<glm::vec3>& path,
                                      const glm::vec3& center) {
    std::vector<glm::vec3> out;
    out.reserve(path.size());
    for (const glm::vec3& q : path) {
        const glm::vec3 d = q - center;
        const float len = glm::length(d);
        out.push_back(len > 1.0e-6f ? d / len : glm::vec3(0.0f, 1.0f, 0.0f));
    }
    return out;
}

}  // namespace

std::vector<CharacterPrimitive> CharacterBrainGeometry::build(
    const CharacterSkeleton& skeleton, const CharacterAnatomyProfile& profile) {
    const CharacterSkullFrame frame = CharacterSkullFrame::derive(skeleton,
                                                                  profile);
    const glm::vec3 brain = frame.brain;
    const glm::vec3 half = 0.5f * brain;
    const glm::vec3 c = frame.center;
    const glm::quat id(1.0f, 0.0f, 0.0f, 0.0f);
    std::vector<CharacterPrimitive> out;
    out.reserve(42);

    // Cerebral hemispheres: left/right smooth-union groups containing nicely
    // proportioned frontal/parietal/temporal/occipital cores plus procedural
    // gyral ribbons. Cores are pulled in slightly so the ribbons define the
    // cortical relief without expanding the cranial envelope.
    for (int side = -1; side <= 1; side += 2) {
        const float s = static_cast<float>(side);
        const bool left = s > 0.0f;
        const uint32_t group = (left ? 0u : 1u) +
                               CharacterSurfaceGroupId::kBrainCerebrum;
        const glm::vec3 hemiCenter =
            c + glm::vec3(s * 0.30f * half.x, 0.10f * half.y,
                          0.02f * half.z);
        const glm::vec3 outerRadii(
            0.548f * half.x, 0.685f * half.y, 0.820f * half.z);
        // Recessed cortical core: leaves 5-8 mm of sulcal depth beneath the
        // gyral ribbons so adjacent convolutions remain visually distinct.
        const glm::vec3 coreRadii = outerRadii * 0.86f;
        out.push_back(ellipsoid(hemiCenter, coreRadii, id, group, 0.0035f));
        // Frontal lobe (anterior-superior).
        out.push_back(ellipsoid(
            c + glm::vec3(s * 0.26f * half.x, 0.24f * half.y,
                          0.52f * half.z),
            {0.360f * half.x, 0.365f * half.y, 0.295f * half.z}, id, group,
            0.0035f));
        // Parietal lobe (superior-posterior).
        out.push_back(ellipsoid(
            c + glm::vec3(s * 0.27f * half.x, 0.38f * half.y,
                          -0.16f * half.z),
            {0.348f * half.x, 0.317f * half.y, 0.348f * half.z}, id, group,
            0.0035f));
        // Temporal lobe (lateral-inferior).
        out.push_back(ellipsoid(
            c + glm::vec3(s * 0.36f * half.x, -0.22f * half.y,
                          0.20f * half.z),
            {0.343f * half.x, 0.277f * half.y, 0.374f * half.z}, id, group,
            0.0032f));
        // Occipital lobe (posterior-inferior).
        out.push_back(ellipsoid(
            c + glm::vec3(s * 0.24f * half.x, -0.02f * half.y,
                          -0.58f * half.z),
            {0.326f * half.x, 0.290f * half.y, 0.224f * half.z}, id, group,
            0.0034f));

        // Superior fronto-occipital gyri: longitudinal arcs running from
        // frontal pole to occipital pole with open inter-gyral sulci and
        // gentle pre/postcentral undulation.
        const float topFractions[4] = {0.16f, 0.42f, 0.68f, 0.90f};
        for (int k = 0; k < 4; ++k) {
            const auto path = sampleEllipsoidMeridian(
                hemiCenter,
                outerRadii * glm::vec3(0.965f, 0.965f, 0.965f),
                topFractions[k], 15, static_cast<float>(k),
                false, left);
            out.push_back(corticalRibbon(
                path, outwardNormals(path, hemiCenter),
                k == 3 ? 0.0030f : 0.0036f,
                k == 3 ? 0.0031f : 0.0036f, group, 0.0022f));
        }
        // Lateral fronto-parieto-temporal gyri wrapping the lateral convexity
        // from the superior frontal line to the inferior temporal surface.
        const float lateralLevels[5] = {0.56f, 0.32f, 0.06f, -0.24f, -0.54f};
        for (int k = 0; k < 5; ++k) {
            const auto path = sampleEllipsoidMeridian(
                hemiCenter,
                outerRadii * glm::vec3(0.965f, 0.965f, 0.965f),
                lateralLevels[k], 13, 2.0f + static_cast<float>(k),
                true, left);
            out.push_back(corticalRibbon(
                path, outwardNormals(path, hemiCenter),
                0.0034f, 0.0033f, group, 0.0022f));
        }
    }
    // Interhemispheric longitudinal fissure separation is preserved because
    // the two hemispheres and their gyri use distinct surface groups.

    // Cerebellum: bilateral hemispheres and midline vermis in posterior fossa,
    // with transverse folia ribbons layered over the rounded cores.
    const glm::vec3 cbCenter =
        c + glm::vec3(0.0f, -0.62f * half.y, -0.64f * half.z);
    const uint32_t cbGroup = CharacterSurfaceGroupId::kBrainCerebellum;
    for (int side = -1; side <= 1; side += 2) {
        const float s = static_cast<float>(side);
        const glm::vec3 cbHemiCenter =
            cbCenter + glm::vec3(s * 0.27f * half.x, 0.0f, 0.0f);
        const glm::vec3 cbRadii(
            0.300f * half.x, 0.265f * half.y, 0.265f * half.z);
        const glm::vec3 cbCore = cbRadii * 0.88f;
        out.push_back(ellipsoid(cbHemiCenter, cbCore, id, cbGroup,
                                0.0025f));
        for (int k = 0; k < 4; ++k) {
            const float level = -0.42f + 0.28f * static_cast<float>(k);
            const float yf = level * 0.55f;
            std::vector<glm::vec3> path;
            std::vector<glm::vec3> normals;
            for (int i = 0; i < 11; ++i) {
                const float t = static_cast<float>(i) / 10.0f;
                const float zf = glm::mix(0.68f, -0.68f, t);
                const float xf =
                    std::sqrt(std::max(0.08f,
                                       1.0f - yf * yf - zf * zf * 0.72f));
                const float wobble =
                    0.025f * std::sin(t * 2.0f * kPi + static_cast<float>(k));
                const glm::vec3 local(
                    s * cbRadii.x * (xf + wobble),
                    cbRadii.y * (yf + 0.06f * std::cos(t * kPi * 2.0f +
                                                      static_cast<float>(k))),
                    cbRadii.z * zf);
                path.push_back(cbHemiCenter + local);
                normals.push_back(glm::normalize(
                    path.back() - cbHemiCenter + glm::vec3(1.0e-5f)));
            }
            out.push_back(corticalRibbon(
                path, normals, 0.0024f, 0.0024f, cbGroup, 0.0018f));
        }
    }
    const glm::vec3 vermisRadii(
        0.150f * half.x, 0.250f * half.y, 0.245f * half.z);
    out.push_back(ellipsoid(
        cbCenter + glm::vec3(0.0f, 0.02f * half.y, 0.02f * half.z),
        vermisRadii * 0.88f, id, cbGroup, 0.0025f));
    // Vermis folia ribbons (midline), bounded inside the vermis envelope.
    for (int k = 0; k < 3; ++k) {
        std::vector<glm::vec3> path;
        std::vector<glm::vec3> normals;
        const float yOfs = -0.30f + 0.30f * static_cast<float>(k);
        for (int i = 0; i < 9; ++i) {
            const float t = static_cast<float>(i) / 8.0f;
            const float zf = glm::mix(0.62f, -0.62f, t);
            const float xf = 0.16f * std::sin(t * kPi) +
                             0.06f * std::sin(t * 2.0f * kPi +
                                              static_cast<float>(k));
            const glm::vec3 local(
                xf * vermisRadii.x,
                (yOfs + 0.10f * std::cos(t * kPi * 2.0f)) * vermisRadii.y,
                zf * vermisRadii.z);
            path.push_back(cbCenter + local);
            normals.push_back(glm::normalize(
                glm::vec3(local.x, local.y + 0.02f * half.y, local.z)));
        }
        out.push_back(corticalRibbon(
            path, normals, 0.0019f, 0.0021f, cbGroup, 0.0016f));
    }

    // Brainstem: midbrain, pons and medulla descending toward the foramen
    // magnum (posterior-inferior to the diencephalic center).
    const glm::vec3 midbrainTop =
        c + glm::vec3(0.0f, -0.12f * half.y, -0.10f * half.z);
    const glm::vec3 ponsTop =
        c + glm::vec3(0.0f, -0.32f * half.y, -0.20f * half.z);
    const glm::vec3 medullaEnd =
        c + glm::vec3(0.0f, -0.78f * half.y, -0.30f * half.z);
    out.push_back(capsule(
        midbrainTop, ponsTop, 0.14f * half.x, 0.16f * half.x,
        CharacterSurfaceGroupId::kBrainBrainstem, 0.0020f));
    out.push_back(capsule(
        ponsTop, medullaEnd, 0.16f * half.x, 0.11f * half.x,
        CharacterSurfaceGroupId::kBrainBrainstem, 0.0020f));
    out.push_back(ellipsoid(
        ponsTop + glm::vec3(0.0f, -0.035f * half.y, 0.055f * half.z),
        {0.175f * half.x, 0.115f * half.y, 0.105f * half.z}, id,
        CharacterSurfaceGroupId::kBrainBrainstem, 0.0020f));

    return out;
}
