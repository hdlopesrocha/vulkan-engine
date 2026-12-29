#include "src/core/clothing/GarmentBoneBinding.hpp"

#include <cmath>
#include <cstring>

#include "src/core/character/CharacterBoneId.hpp"

namespace {

uint64_t fnvMix(uint64_t hash, const void* data, size_t size) {
    const auto* bytes = static_cast<const unsigned char*>(data);
    for (size_t i = 0; i < size; ++i) {
        hash ^= bytes[i];
        hash *= 1099511628211ull;
    }
    return hash;
}

CharacterBoneId mirroredBone(CharacterBoneId id) {
    auto paired = [&](CharacterBoneId left, CharacterBoneId right) {
        if (id == left) return right;
        if (id == right) return left;
        return id;
    };
    id = paired(CharacterBoneId::LeftShoulder, CharacterBoneId::RightShoulder);
    id = paired(CharacterBoneId::LeftElbow, CharacterBoneId::RightElbow);
    id = paired(CharacterBoneId::LeftWrist, CharacterBoneId::RightWrist);
    id = paired(CharacterBoneId::LeftHip, CharacterBoneId::RightHip);
    id = paired(CharacterBoneId::LeftKnee, CharacterBoneId::RightKnee);
    id = paired(CharacterBoneId::LeftAnkle, CharacterBoneId::RightAnkle);
    id = paired(CharacterBoneId::LeftClavicle, CharacterBoneId::RightClavicle);
    id = paired(CharacterBoneId::LeftScapula, CharacterBoneId::RightScapula);
    id = paired(CharacterBoneId::LeftHumerus, CharacterBoneId::RightHumerus);
    id = paired(CharacterBoneId::LeftRadius, CharacterBoneId::RightRadius);
    id = paired(CharacterBoneId::LeftUlna, CharacterBoneId::RightUlna);
    id = paired(CharacterBoneId::LeftCarpals, CharacterBoneId::RightCarpals);
    id = paired(CharacterBoneId::LeftFemur, CharacterBoneId::RightFemur);
    id = paired(CharacterBoneId::LeftPatella, CharacterBoneId::RightPatella);
    id = paired(CharacterBoneId::LeftTibia, CharacterBoneId::RightTibia);
    id = paired(CharacterBoneId::LeftFibula, CharacterBoneId::RightFibula);
    id = paired(CharacterBoneId::LeftTarsals, CharacterBoneId::RightTarsals);
    id = paired(CharacterBoneId::LeftMetacarpal1, CharacterBoneId::RightMetacarpal1);
    id = paired(CharacterBoneId::LeftMetacarpal2, CharacterBoneId::RightMetacarpal2);
    id = paired(CharacterBoneId::LeftMetacarpal3, CharacterBoneId::RightMetacarpal3);
    id = paired(CharacterBoneId::LeftMetacarpal4, CharacterBoneId::RightMetacarpal4);
    id = paired(CharacterBoneId::LeftMetacarpal5, CharacterBoneId::RightMetacarpal5);
    id = paired(CharacterBoneId::LeftMetatarsal1, CharacterBoneId::RightMetatarsal1);
    id = paired(CharacterBoneId::LeftMetatarsal2, CharacterBoneId::RightMetatarsal2);
    id = paired(CharacterBoneId::LeftMetatarsal3, CharacterBoneId::RightMetatarsal3);
    id = paired(CharacterBoneId::LeftMetatarsal4, CharacterBoneId::RightMetatarsal4);
    id = paired(CharacterBoneId::LeftMetatarsal5, CharacterBoneId::RightMetatarsal5);
    id = paired(CharacterBoneId::LeftThumbProximal, CharacterBoneId::RightThumbProximal);
    id = paired(CharacterBoneId::LeftThumbDistal, CharacterBoneId::RightThumbDistal);
    id = paired(CharacterBoneId::LeftIndexProximal, CharacterBoneId::RightIndexProximal);
    id = paired(CharacterBoneId::LeftIndexMiddle, CharacterBoneId::RightIndexMiddle);
    id = paired(CharacterBoneId::LeftIndexDistal, CharacterBoneId::RightIndexDistal);
    id = paired(CharacterBoneId::LeftMiddleProximal, CharacterBoneId::RightMiddleProximal);
    id = paired(CharacterBoneId::LeftMiddleMiddle, CharacterBoneId::RightMiddleMiddle);
    id = paired(CharacterBoneId::LeftMiddleDistal, CharacterBoneId::RightMiddleDistal);
    id = paired(CharacterBoneId::LeftRingProximal, CharacterBoneId::RightRingProximal);
    id = paired(CharacterBoneId::LeftRingMiddle, CharacterBoneId::RightRingMiddle);
    id = paired(CharacterBoneId::LeftRingDistal, CharacterBoneId::RightRingDistal);
    id = paired(CharacterBoneId::LeftLittleProximal, CharacterBoneId::RightLittleProximal);
    id = paired(CharacterBoneId::LeftLittleMiddle, CharacterBoneId::RightLittleMiddle);
    id = paired(CharacterBoneId::LeftLittleDistal, CharacterBoneId::RightLittleDistal);
    return id;
}

}  // namespace

void GarmentBoneBinding::sanitize() {
    if (!std::isfinite(weight) || weight < 0.0f) weight = 1.0f;
    if (glm::dot(localRotation, localRotation) < 1.0e-10f)
        localRotation = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    localRotation = glm::normalize(localRotation);
    if (!std::isfinite(localTranslation.x) ||
        !std::isfinite(localTranslation.y) ||
        !std::isfinite(localTranslation.z))
        localTranslation = glm::vec3(0.0f);
    CharacterBoneId resolved;
    if (!characterBoneFromKey(boneKey.c_str(), resolved))
        boneKey = characterBoneKey(CharacterBoneId::Root);
}

bool GarmentBoneBinding::validate(std::string* error) const {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    if (boneKey.empty()) return fail("bone binding key is empty");
    CharacterBoneId resolved;
    if (!characterBoneFromKey(boneKey.c_str(), resolved))
        return fail("unknown bone key: " + boneKey);
    if (!std::isfinite(weight) || weight < 0.0f || weight > 8.0f)
        return fail("bone binding weight out of range");
    if (!std::isfinite(localTranslation.x) ||
        !std::isfinite(localTranslation.y) ||
        !std::isfinite(localTranslation.z))
        return fail("bone binding translation is not finite");
    if (glm::dot(localRotation, localRotation) < 1.0e-10f)
        return fail("bone binding rotation is degenerate");
    return true;
}

bool GarmentBoneBinding::resolve(CharacterBoneId& out) const {
    return characterBoneFromKey(boneKey.c_str(), out);
}

uint64_t GarmentBoneBinding::contentHash() const {
    uint64_t hash = 1469598103934665603ull;
    hash = fnvMix(hash, boneKey.data(), boneKey.size());
    hash = fnvMix(hash, &weight, sizeof(weight));
    hash = fnvMix(hash, &localTranslation, sizeof(localTranslation));
    hash = fnvMix(hash, &localRotation, sizeof(localRotation));
    return hash;
}

bool garmentMirrorBoneId(CharacterBoneId bone, CharacterBoneId& out) {
    out = mirroredBone(bone);
    return true;
}

bool garmentMirrorBoneKey(const std::string& key, std::string& out) {
    CharacterBoneId bone;
    if (!characterBoneFromKey(key.c_str(), bone)) return false;
    CharacterBoneId mirrored = mirroredBone(bone);
    // General text forms such as skeleton.arm.left.shoulder also mirror by
    // replacing the side token, covering paired anatomical bones beyond the
    // explicit table.
    std::string candidate = characterBoneKey(mirrored);
    if (mirrored == bone) {
        candidate = key;
        const std::string left = ".left.";
        const std::string right = ".right.";
        const size_t pos = candidate.find(left);
        if (pos != std::string::npos)
            candidate.replace(pos, left.size(), right);
        else if ((candidate = key).find(right) != std::string::npos)
            candidate.replace(candidate.find(right), right.size(), left);
        CharacterBoneId test;
        if (!characterBoneFromKey(candidate.c_str(), test)) return false;
        mirrored = test;
        candidate = characterBoneKey(mirrored);
    }
    out = candidate;
    return true;
}
