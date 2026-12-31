#include "src/geometry/character/CharacterSkeletalGeometry.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <iterator>
#include <vector>

#include <glm/gtc/constants.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtx/quaternion.hpp>

#include "src/core/character/CharacterRegion.hpp"
#include "src/geometry/character/CharacterSurfaceGroup.hpp"
#include "src/geometry/character/CharacterMaterialStyle.hpp"
#include "src/geometry/character/CharacterCraniofacialGeometry.hpp"
#include "src/geometry/character/CharacterPelvicGirdleGeometry.hpp"
#include "src/geometry/character/CharacterThoracicCageGeometry.hpp"
#include "src/geometry/character/CharacterShoulderGirdleGeometry.hpp"
#include "src/geometry/character/CharacterUpperLimbGeometry.hpp"
#include "src/geometry/character/CharacterLowerLimbGeometry.hpp"
#include "src/geometry/character/CharacterVertebralColumnGeometry.hpp"

namespace {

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

CharacterPrimitive sphere(const glm::vec3& center, float radius,
                          CharacterBoneId bone, float blend = 0.0015f,
                          CharacterMaterialStyle style =
                              CharacterMaterialStyle::Bone,
                          AnatomicalLayer layer = AnatomicalLayer::Bone) {
    return basePrimitive(CharacterPrimitiveKind::Sphere, center,
                         glm::vec3(radius), glm::quat(1, 0, 0, 0), bone,
                         style, layer, blend);
}

}  // namespace

std::vector<CharacterPrimitive> CharacterSkeletalGeometry::build(
    const CharacterSkeleton& skeleton, const CharacterAnatomyProfile& profile) {
    const auto& restWorld = skeleton.restWorld();
    const auto rest = [&](CharacterBoneId bone) {
        return glm::vec3(restWorld[static_cast<size_t>(bone)][3]);
    };
    const float stature = std::clamp(profile.proportions.height, 1.35f, 2.15f);
    const float base = stature / 1.75f;
    std::vector<CharacterPrimitive> out;
    out.reserve(820);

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

    // ── Skull and facial skeleton (Task 02 craniofacial builder) ──────
    {
        auto skull = CharacterCraniofacialGeometry::build(skeleton, profile);
        out.insert(out.end(),
                   std::make_move_iterator(skull.begin()),
                   std::make_move_iterator(skull.end()));
    }

    // ── Vertebral column, sacrum, coccyx and intervertebral discs ─────
    {
        auto spine = CharacterVertebralColumnGeometry::build(skeleton, profile);
        out.insert(out.end(),
                   std::make_move_iterator(spine.begin()),
                   std::make_move_iterator(spine.end()));
    }

    // ── Thoracic cage: ribs, costal cartilages, sternum ─────────────────
    {
        auto cage = CharacterThoracicCageGeometry::build(skeleton, profile);
        out.insert(out.end(),
                   std::make_move_iterator(cage.begin()),
                   std::make_move_iterator(cage.end()));
    }

    // ── Shoulder girdle: bilateral clavicles, scapulae, acromion/
    //    coracoid/glenoid and SC/AC/GH cartilage (Task 04) ───────────────
    {
        auto shoulder = CharacterShoulderGirdleGeometry::build(skeleton,
                                                               profile);
        out.insert(out.end(),
                   std::make_move_iterator(shoulder.begin()),
                   std::make_move_iterator(shoulder.end()));
    }

    // ── Pelvis: bilateral os coxae, acetabula, obturator foramina,
    //    pubic symphysis and sacroiliac articular discs (Task 07) ─────────
    {
        auto pelvic = CharacterPelvicGirdleGeometry::build(skeleton, profile);
        out.insert(out.end(), pelvic.begin(), pelvic.end());
    }

    // ── Upper limbs and hands: humeri, radii, ulnae, elbow and
    //    radioulnar articular soft tissue, eight individually shaped carpals,
    //    metacarpals, phalanges, thumb and hand joints (Task 08) ───────────
    {
        auto upper = CharacterUpperLimbGeometry::build(skeleton, profile);
        out.insert(out.end(),
                   std::make_move_iterator(upper.begin()),
                   std::make_move_iterator(upper.end()));
    }

    // ── Lower limbs and feet: differentiated femora/patellae/tibiae/fibulae,
    //    hip/knee/ankle joints, seven individual tarsals, five metatarsals,
    //    fourteen phalanges per foot and foot arches (Task 09) ─────────────
    {
        auto lower = CharacterLowerLimbGeometry::build(skeleton, profile);
        out.insert(out.end(),
                   std::make_move_iterator(lower.begin()),
                   std::make_move_iterator(lower.end()));
    }
    // Remove any accidental duplicate primitives for bones outside the
    // skeletal layer domain? Coherence is validated by tests.
    for (CharacterPrimitive& p : out) {
        if (p.region == CharacterRegion::Count)
            p.region = CharacterRegion::Head;
    }
    return out;
}
