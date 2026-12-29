#include "src/geometry/character/CharacterBrainGeometry.hpp"

#include <algorithm>
#include <cmath>

#include <glm/gtc/quaternion.hpp>
#include <glm/gtx/quaternion.hpp>

#include "src/geometry/character/CharacterSurfaceGroup.hpp"
#include "src/geometry/character/CharacterMaterialStyle.hpp"
#include "src/geometry/character/CharacterSkullFrame.hpp"

namespace {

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

}  // namespace

std::vector<CharacterPrimitive> CharacterBrainGeometry::build(
    const CharacterSkeleton& skeleton, const CharacterAnatomyProfile& profile) {
    const CharacterSkullFrame frame = CharacterSkullFrame::derive(skeleton,
                                                                  profile);
    const glm::vec3 brain = frame.brain;
    const glm::vec3 half = 0.5f * brain;
    // Cavity clearance: keep the neural envelope inside the cavity envelope
    // with a small inferior shift for the posterior fossa.
    const glm::vec3 c = frame.center;
    const glm::quat id(1.0f, 0.0f, 0.0f, 0.0f);
    std::vector<CharacterPrimitive> out;
    out.reserve(18);

    // Cerebral hemispheres: left/right with frontal, parietal, temporal and
    // occipital lobe volumes. Every lobe stays inside +/- half extents.
    for (int side = -1; side <= 1; side += 2) {
        const float s = static_cast<float>(side);
        const uint32_t group = (s > 0.0f ? 0u : 1u) +
                               CharacterSurfaceGroupId::kBrainCerebrum;
        const glm::vec3 hemiCenter =
            c + glm::vec3(s * 0.30f * half.x, 0.10f * half.y,
                          0.02f * half.z);
        out.push_back(ellipsoid(
            hemiCenter,
            {0.58f * half.x, 0.72f * half.y, 0.86f * half.z}, id, group,
            0.0035f));
        // Frontal lobe (anterior-superior).
        out.push_back(ellipsoid(
            c + glm::vec3(s * 0.26f * half.x, 0.24f * half.y,
                          0.52f * half.z),
            {0.44f * half.x, 0.44f * half.y, 0.36f * half.z}, id, group,
            0.0040f));
        // Parietal lobe (superior-posterior).
        out.push_back(ellipsoid(
            c + glm::vec3(s * 0.27f * half.x, 0.38f * half.y,
                          -0.16f * half.z),
            {0.42f * half.x, 0.38f * half.y, 0.42f * half.z}, id, group,
            0.0040f));
        // Temporal lobe (lateral-inferior).
        out.push_back(ellipsoid(
            c + glm::vec3(s * 0.36f * half.x, -0.22f * half.y,
                          0.20f * half.z),
            {0.42f * half.x, 0.34f * half.y, 0.46f * half.z}, id, group,
            0.0035f));
        // Occipital lobe (posterior-inferior).
        out.push_back(ellipsoid(
            c + glm::vec3(s * 0.24f * half.x, -0.02f * half.y,
                          -0.58f * half.z),
            {0.40f * half.x, 0.36f * half.y, 0.28f * half.z}, id, group,
            0.0038f));
    }
    // Interhemispheric longitudinal fissure separation is preserved because
    // the two hemispheres use distinct surface groups (hard boundary).

    // Cerebellum: bilateral hemispheres and midline vermis in posterior fossa.
    const glm::vec3 cbCenter =
        c + glm::vec3(0.0f, -0.62f * half.y, -0.64f * half.z);
    for (int side = -1; side <= 1; side += 2) {
        const float s = static_cast<float>(side);
        out.push_back(ellipsoid(
            cbCenter + glm::vec3(s * 0.27f * half.x, 0.0f, 0.0f),
            {0.34f * half.x, 0.30f * half.y, 0.30f * half.z}, id,
            CharacterSurfaceGroupId::kBrainCerebellum, 0.0025f));
    }
    out.push_back(ellipsoid(
        cbCenter + glm::vec3(0.0f, 0.02f * half.y, 0.02f * half.z),
        {0.16f * half.x, 0.28f * half.y, 0.27f * half.z}, id,
        CharacterSurfaceGroupId::kBrainCerebellum, 0.0025f));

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

    // Ventricular/cavity check: every primitive center and radius stays
    // inside the cranial cavity half extents (brainstem ends at the foramen
    // magnum floor).
    return out;
}
